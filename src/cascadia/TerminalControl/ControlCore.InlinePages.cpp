// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What this terminal tells programs about live pages and files over the output. See
// doc/inline-pages.md.

#include "pch.h"
#include "ControlCore.h"
#include "HyperlinkHtmlHost.h"
#include "OrzmaSocket.h"

#include "../../types/inc/utils.hpp"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // Nothing is looked up before a program sends its first message about a page.
    void ControlCore::_updatePageTypesUnderLock()
    {
        const auto show = _settings.ShowPagesInOutput();
        if (_showPages == show)
        {
            return;
        }
        _showPages = show;
        if (!show)
        {
            _terminal->RemoveAllPlacements();
        }
        _terminal->SetPlacementTypesCallback([show]() -> std::vector<std::wstring> {
            // A page is no stronger than the program that asks for it. Elevated, that is too strong.
            if (!show || ::Microsoft::Console::Utils::IsRunningElevated() || !HyperlinkHtmlHost::IsAvailable())
            {
                return {};
            }
            return {
                L"url",
                L"text/html",
                L"application/pdf",
                L"image/svg+xml",
                L"video/mp4",
                L"video/webm",
                L"model/gltf-binary",
                L"model/obj",
                L"model/stl",
            };
        });
    }

    void ControlCore::PageShowing(const uint64_t serial, const ::Microsoft::Terminal::RichPlacement::Showing showing)
    {
        const auto lock = _terminal->LockForWriting();
        _terminal->Placements().SetShowing(serial, showing);
    }

    void ControlCore::ProgramPageFocused(const bool focused)
    {
        if (_keyboardInPage.exchange(focused) != focused)
        {
            _keyboardHere ? GotFocus() : LostFocus();
        }
    }

    namespace Orzma = ::Microsoft::Terminal::Orzma;
    namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;

    // What programs written for orzma reach of this terminal. Each of them calls from a thread
    // of its own, and may still do so when the terminal is gone.
    class ControlCore::ProgramPane final : public Orzma::IPane
    {
    public:
        explicit ProgramPane(winrt::weak_ref<ControlCore> core) :
            _core{ std::move(core) }
        {
        }

        bool Add(const std::shared_ptr<Orzma::Program>& program, const std::shared_ptr<const Orzma::Registration>& registration, const std::wstring& instance) override
        {
            const auto core = _core.get();
            if (!core || core->_closing)
            {
                return false;
            }
            {
                const auto lock = core->_terminal->LockForReading();
                if (!core->_showPages.value_or(false))
                {
                    return false;
                }
            }
            auto content = std::make_shared<RichPlacement::Content>();
            content->id = instance;
            content->meta.type = registration->kind == Orzma::Kind::Url ? L"url" : L"text/html";
            content->meta.host = ::Microsoft::Terminal::Core::Terminal::ThisMachine();
            content->meta.url = registration->url;
            content->program = std::make_shared<Orzma::Source>(Orzma::Source{ registration, instance, program, program->Path() });
            const std::scoped_lock lock{ _mutex };
            _pages.insert_or_assign(instance, std::move(content));
            return true;
        }

        void Remove(const std::vector<std::wstring>& instances) override
        {
            {
                const std::scoped_lock lock{ _mutex };
                for (const auto& instance : instances)
                {
                    _pages.erase(instance);
                }
            }
            _unmount(instances);
        }

        void Mount(const std::wstring& instance, const Orzma::Place& place) override
        {
            std::shared_ptr<const RichPlacement::Content> content;
            {
                const std::scoped_lock lock{ _mutex };
                if (const auto it = _pages.find(instance); it != _pages.end())
                {
                    content = it->second;
                }
            }
            if (const auto core = _core.get(); core && content)
            {
                const auto lock = core->_terminal->LockForWriting();
                if (core->_showPages.value_or(false))
                {
                    core->_terminal->MountPage(std::move(content), place);
                }
            }
        }

        void Unmount(const std::wstring& instance) override
        {
            _unmount({ instance });
        }

        void Focus(const std::optional<std::wstring>& instance) override
        {
            if (const auto layer = _layer())
            {
                layer->FocusPage(instance);
            }
        }

        void Navigate(const std::wstring& instance, const Orzma::Navigation& navigation) override
        {
            if (const auto layer = _layer())
            {
                layer->NavigatePage(instance, navigation);
            }
        }

        void Tell(const std::vector<std::wstring>& instances, const std::string& message) override
        {
            if (const auto layer = _layer())
            {
                layer->TellPages(instances, message);
            }
        }

    private:
        winrt::weak_ref<ControlCore> _core;
        std::mutex _mutex;
        std::map<std::wstring, std::shared_ptr<const RichPlacement::Content>> _pages;

        void _unmount(const std::vector<std::wstring>& instances)
        {
            if (const auto core = _core.get())
            {
                const auto lock = core->_terminal->LockForWriting();
                core->_terminal->UnmountPages(instances);
            }
        }

        std::shared_ptr<::Microsoft::Terminal::WebViews::IPageLayer> _layer()
        {
            const auto core = _core.get();
            if (!core)
            {
                return nullptr;
            }
            const auto lock = core->_terminal->LockForReading();
            return core->_pageLayer;
        }
    };

    void ControlCore::_connectPrograms()
    {
        if (!_programPane)
        {
            _programPane = std::make_shared<ProgramPane>(get_weak());
        }
        Orzma::Connect(_connection.SessionId(), _programPane);
    }

    // As if it had been pressed in the terminal.
    void ControlCore::SendPressedKey(const Orzma::PressedKey& key)
    {
        using ::Microsoft::Terminal::Core::ControlKeyStates;
        const auto vkey = gsl::narrow_cast<WORD>(key.vkey);
        const auto scanCode = gsl::narrow_cast<WORD>(MapVirtualKeyW(vkey, MAPVK_VK_TO_VSC));
        ControlKeyStates states;
        const auto add = [&](const bool held, const auto state) {
            if (held)
            {
                states |= state;
            }
        };
        add(key.held & Orzma::Held::Alt, ControlKeyStates::LeftAltPressed);
        add(key.held & Orzma::Held::Ctrl, ControlKeyStates::LeftCtrlPressed);
        add(key.held & Orzma::Held::Shift, ControlKeyStates::ShiftPressed);
        add(key.held & Orzma::Held::Meta, ControlKeyStates::LeftWinPressed);
        add(key.typed, ControlKeyStates::RightAltPressed);
        add(key.typed, ControlKeyStates::LeftCtrlPressed);
        add((vkey >= VK_PRIOR && vkey <= VK_DOWN) || vkey == VK_DELETE, ControlKeyStates::EnhancedKey);

        if (!TrySendKeyEvent(vkey, scanCode, states, true))
        {
            if (const auto sign = key.Sign())
            {
                SendCharEvent(sign, scanCode, states);
            }
        }
        TrySendKeyEvent(vkey, scanCode, states, false);
    }
}
