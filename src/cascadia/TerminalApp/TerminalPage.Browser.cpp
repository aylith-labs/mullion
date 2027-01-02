// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a browser pane needs of its window: who opens one, which keys are the window's
// while a page has the keyboard, and the way back to the terminal.
//
// A viewer is the same pane with a page of Mullion's own in it, which shows a file.
//
// Both open because a person asked for one: a command, a shortcut, a link's menu, or
// the last window. Nothing that runs in a terminal can open one, and the control pipe
// and programs outside are refused (TerminalPage.ControlPipe.cpp,
// inc/OutsideControlActionTable.h).

#include "pch.h"
#include "TerminalPage.h"
#include "ActivityCause.h"
#include "BrowserPaneContent.h"
#include "Tab.h"
#include "../TerminalSettingsModel/AllShortcutActions.h"
#include "../../types/inc/utils.hpp"

#include <BrowserInput.h>
#include <ViewerInput.h>

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using winrt::Windows::UI::Core::CoreDispatcherPriority;
namespace BrowserInput = ::Microsoft::Terminal::BrowserInput;
namespace ViewerInput = ::Microsoft::Terminal::ViewerInput;

namespace winrt::TerminalApp::implementation
{
    static constexpr std::string_view _actionName(const ShortcutAction action) noexcept
    {
        switch (action)
        {
#define ON_ALL_ACTIONS(id)   \
    case ShortcutAction::id: \
        return #id;
            ALL_SHORTCUT_ACTIONS
            INTERNAL_SHORTCUT_ACTIONS
#undef ON_ALL_ACTIONS
        default:
            return {};
        }
    }

    winrt::com_ptr<BrowserPaneContent> TerminalPage::_MakeBrowserContent()
    {
        const auto content{ winrt::make_self<BrowserPaneContent>() };
        content->UpdateSettings(_settings, _currentWindowSettings());
        content->Initialize(_hostingHwnd ? reinterpret_cast<uint64_t>(*_hostingHwnd) : 0, IsRunningElevated());
        // For the address box and the buttons. A page has keys of its own.
        content->GetRoot().KeyDown({ get_weak(), &TerminalPage::_KeyDownHandler });
        content->KeyPressed({ get_weak(), &TerminalPage::_BrowserKeyPressed });
        content->LeaveRequested([weak = get_weak()](const TerminalApp::BrowserPaneContent& sender, auto&&) {
            if (const auto page{ weak.get() })
            {
                page->_LeaveBrowserPane(sender);
            }
        });
        content->NewPageRequested([weak = get_weak()](auto&&, const BrowserNewPage& newPage) {
            if (const auto page{ weak.get() })
            {
                page->_OpenBrowserTab(newPage);
            }
        });
        content->LinkRequested([weak = get_weak()](auto&&, const winrt::hstring& address) {
            if (const auto page{ weak.get() })
            {
                page->_OpenHyperlinkHandler(nullptr, OpenHyperlinkEventArgs{ address });
            }
        });
        return content;
    }

    // Opens the address of a link that somebody chose to see here. A tab shows its links
    // in one browser pane, where Back leads to the one before.
    void TerminalPage::_OpenInBrowserPane(const IInspectable& sender, const winrt::hstring& address)
    {
        if (BrowserInput::LeadsTo(address) == BrowserInput::Leads::OnTheWeb)
        {
            _ShowPage(sender, false, [&](auto& content) { content.OpenAddress(address); });
        }
    }

    // What a link leads to, from a card that is in a pane of its own: a file in its
    // viewer, a page in the browser, and anything else as it always opens.
    void TerminalPage::_OpenBesideTerminal(const winrt::hstring& target, const winrt::hstring& path)
    {
        if (_CanView(path))
        {
            _OpenInViewer(nullptr, path);
        }
        else if (path.empty() && BrowserInput::LeadsTo(target) == BrowserInput::Leads::OnTheWeb)
        {
            _OpenInBrowserPane(nullptr, target);
        }
        else
        {
            _OpenHyperlinkHandler(nullptr, OpenHyperlinkEventArgs{ target });
        }
    }

    // A file on this machine, or in WSL, of a kind that there is a viewer for.
    bool TerminalPage::_CanView(const winrt::hstring& path)
    {
        return ViewerInput::KindOf(path) != ViewerInput::Kind::None &&
               std::filesystem::path{ std::wstring_view{ path } }.is_absolute() &&
               !::Microsoft::Console::Utils::IsRemoteUncPath(path);
    }

    // Opens a file that somebody chose to see here. A tab has one viewer as well.
    void TerminalPage::_OpenInViewer(const IInspectable& sender, const winrt::hstring& path)
    {
        if (_CanView(path))
        {
            _ShowPage(sender, true, [&](auto& content) { content.OpenFile(path); });
        }
    }

    // In the pane that this tab has for it, or else in a new one.
    void TerminalPage::_ShowPage(const IInspectable& sender, const bool viewer, const std::function<void(BrowserPaneContent&)>& show)
    {
        if (const auto home{ _HomeOfPoppedOut() })
        {
            // A small window is for the one pane it was made for.
            home->_ShowPage(nullptr, viewer, show);
            home->SummonWindowRequested.raise(*home, nullptr);
            return;
        }

        const auto tab{ _senderOrFocusedTab(sender) };
        if (const auto root{ tab ? tab->GetRootPane() : nullptr })
        {
            std::shared_ptr<Pane> found;
            root->WalkTree([&](const auto& pane) {
                const auto content{ pane->GetContent() };
                const auto browser{ content ? content.try_as<TerminalApp::BrowserPaneContent>() : nullptr };
                if (browser && winrt::get_self<BrowserPaneContent>(browser)->IsViewer() == viewer)
                {
                    found = pane;
                }
                return found != nullptr;
            });
            if (found)
            {
                show(*winrt::get_self<BrowserPaneContent>(found->GetContent().as<TerminalApp::BrowserPaneContent>()));
                if (const auto id{ found->Id() })
                {
                    _UnZoomIfNeeded();
                    tab->FocusPane(*id);
                }
                return;
            }
        }

        const auto content{ _MakeBrowserContent() };
        show(*content);
        const auto pane{ std::make_shared<Pane>(*content) };
        const winrt::Windows::Foundation::Size space{ static_cast<float>(_tabContent.ActualWidth()), static_cast<float>(_tabContent.ActualHeight()) };
        if (tab && *tab != _settingsTab && tab->PreCalculateCanSplit(SplitDirection::Automatic, 0.5f, space))
        {
            _SplitPane(tab, SplitDirection::Automatic, 0.5f, pane);
        }
        else
        {
            // There is no room beside it.
            _CreateNewTabFromPane(pane);
        }
    }

    // A page opened another one. Not right away: the page that asked waits for an answer,
    // and a new tab changes what has the focus.
    void TerminalPage::_OpenBrowserTab(const BrowserNewPage& newPage)
    {
        Dispatcher().RunAsync(CoreDispatcherPriority::Normal, [weak = get_weak(), newPage]() {
            if (const auto page{ weak.get() })
            {
                const auto content{ page->_MakeBrowserContent() };
                content->Adopt(newPage);
                page->_CreateNewTabFromPane(std::make_shared<Pane>(*content));
            }
        });
    }

    // A key that was pressed in a page, which waits to hear whether it gets it. The
    // shortcuts of the window work here as well, except those about a terminal's text.
    void TerminalPage::_BrowserKeyPressed(const TerminalApp::BrowserPaneContent& sender, const BrowserKeyEventArgs& e)
    {
        if (!e.VirtualKey() && !e.ScanCode())
        {
            return;
        }

        using Match = AppKeyBindings::Match;
        const KeyChord keys{ e.Ctrl(), e.Alt(), e.Shift(), e.Win(), e.VirtualKey(), e.ScanCode() };
        Command command{ nullptr };
        const auto expected{ _bindings->Peek(keys, command) };
        if (expected == Match::None ||
            (expected == Match::Action && (!command || !command.ActionAndArgs() || BrowserInput::IsAboutTerminalText(_actionName(command.ActionAndArgs().Action())))))
        {
            return;
        }

        e.Handled(true);
        _ReleaseBrowserFocus();
        const auto content{ winrt::get_self<BrowserPaneContent>(sender)->get_strong() };
        content->HoldFocus(true);
        _focusHeldFrom = winrt::make_weak(sender);

        const auto match{ _bindings->Press(keys, command) };
        const auto action{ match == Match::Action && command ? command.ActionAndArgs() : nullptr };
        const auto pressed{ _bindings->PressedKeys() };
        // An action may close the page, and that can't be done while it waits.
        Dispatcher().RunAsync(CoreDispatcherPriority::Normal, [weak = get_weak(), content, match, action, pressed, keys]() {
            const auto page{ weak.get() };
            if (!page)
            {
                return;
            }
            // XAML has to have the keyboard before it can give it to something else.
            content->ReturnFocus();
            if (action)
            {
                ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"keybinding", .detail = std::wstring{ KeyChordSerialization::ToString(pressed) } } };
                if (!page->_actionDispatch->DoAction(action))
                {
                    content->GoThroughHistory(keys);
                }
            }
            if (match != Match::Waiting)
            {
                page->_ReleaseBrowserFocus();
            }
        });
    }

    // The page gets the keyboard back, if nothing else has taken it since.
    void TerminalPage::_ReleaseBrowserFocus()
    {
        if (const auto held{ std::exchange(_focusHeldFrom, nullptr).get() })
        {
            winrt::get_self<BrowserPaneContent>(held)->HoldFocus(false);
        }
    }

    // Back to the terminal: the last one used in this tab, or else the last tab with one.
    void TerminalPage::_LeaveBrowserPane(const TerminalApp::BrowserPaneContent& sender)
    {
        const auto content{ winrt::get_self<BrowserPaneContent>(sender) };
        const auto [tab, pane]{ _FindPaneWith(sender) };
        if (!tab)
        {
            return;
        }
        content->ReturnFocus();

        if (const auto root{ tab->GetRootPane() })
        {
            auto ids{ tab->GetMruPanes() };
            // Those that never had the focus come last.
            root->WalkTree([&](const auto& other) {
                if (const auto id{ other->Id() })
                {
                    ids.push_back(*id);
                }
                return false;
            });
            for (const auto id : ids)
            {
                if (const auto other{ root->FindPane(id) }; other && other->GetTerminalControl())
                {
                    if (tab == _GetFocusedTabImpl())
                    {
                        _UnZoomIfNeeded();
                    }
                    tab->FocusPane(id);
                    return;
                }
            }
        }

        for (const auto& other : _mruTabs)
        {
            if (const auto otherImpl{ _GetTabImpl(other) }; otherImpl && otherImpl != tab && otherImpl->ShowsTerminal())
            {
                _SetFocusedTab(other);
                return;
            }
        }
        content->FocusAddress();
    }

    // A page draws its lists and its menus in windows of their own, which have to know
    // where this one is.
    void TerminalPage::WindowMoved()
    {
        for (const auto& tab : _tabs)
        {
            const auto tabImpl{ _GetTabImpl(tab) };
            if (const auto root{ tabImpl ? tabImpl->GetRootPane() : nullptr })
            {
                root->WalkTree([](const auto& pane) {
                    const auto content{ pane->GetContent() };
                    if (const auto browser{ content ? content.try_as<TerminalApp::BrowserPaneContent>() : nullptr })
                    {
                        winrt::get_self<BrowserPaneContent>(browser)->WindowMoved();
                    }
                    return false;
                });
            }
        }
    }
}
