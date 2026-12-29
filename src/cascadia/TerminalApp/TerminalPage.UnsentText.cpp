// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Keeps text typed into a coding agent and not sent (`keepUnsentText`).
//
// No agent writes its draft down, so a restart, a crash or a shutdown loses it. While the
// setting is on, the prompt of every pane that runs an agent is read off the screen every
// LookEvery, and what is in it is saved beside the settings as "unsent_{session}.txt". When the
// pane is restored and its agent resumed, the text is pasted back into the prompt, without
// Enter. An agent whose prompt we cannot read is left alone. See ../inc/PromptBox.h.

#include "pch.h"
#include "TerminalPage.h"
#include "Tab.h"
#include "TerminalPaneContent.h"
#include "PaneSessionCapture.h"
#include "../inc/KnownAgents.h"
#include "../../types/inc/CodepointWidthDetector.hpp"
#include "../../types/inc/utils.hpp"

#include <til/io.h>

using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Microsoft::Terminal::Settings::Model;
namespace Agents = ::Mullion::Agents;
namespace PromptBox = ::Mullion::PromptBox;
namespace SessionResume = ::TerminalApp::SessionResume;

namespace winrt::TerminalApp::implementation
{
    static constexpr std::chrono::seconds LookEvery{ 2 };

    static size_t _columnsOf(const std::wstring_view text)
    {
        auto& detector = CodepointWidthDetector::Singleton();
        GraphemeState state;
        size_t columns = 0;
        for (auto more = !text.empty(); more;)
        {
            more = detector.GraphemeNext(state, text);
            columns += gsl::narrow_cast<size_t>(state.width);
        }
        return columns;
    }

    // The agent in a pane, or null: the one that says who it is, else the program last found there.
    static const Agents::Agent* _agentIn(const winrt::TerminalApp::TerminalPaneContent& content)
    {
        if (const auto status = content.GetTermControl().GetProgramStatus())
        {
            if (const auto agent = Agents::Find(status.App()))
            {
                return agent;
            }
        }
        return Agents::Find(winrt::get_self<TerminalPaneContent>(content)->Foreground.Program);
    }

    // Method Description:
    // - Writing to a program that does not read can block, so never on the UI thread.
    // - Only to this pane: a draft is not typed into the other panes of a broadcast.
    static safe_void_coroutine _writeInBackground(const winrt::Microsoft::Terminal::Control::TermControl control, const winrt::hstring text)
    {
        co_await winrt::resume_background();
        control.WriteInputStringWithoutBroadcast(text, winrt::Microsoft::Terminal::Control::WriteInputStringType::Raw);
    }

    // An elevated window has its own files, which only an elevated one can write.
    static std::wstring_view _unsentTextPrefix(const bool elevated) noexcept
    {
        return elevated ? std::wstring_view{ L"unsent-elevated_" } : std::wstring_view{ L"unsent_" };
    }

    static std::filesystem::path _unsentTextPath(const winrt::guid& session, const bool elevated)
    {
        const std::filesystem::path directory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
        return directory / fmt::format(FMT_COMPILE(L"{}{}.txt"), _unsentTextPrefix(elevated), session);
    }

    // Method Description:
    // - Starts or stops looking, as the setting says. Off means nothing typed is left on disk.
    void TerminalPage::_SetUpUnsentText()
    {
        if (_settings.GlobalSettings().KeepUnsentText())
        {
            if (!_unsentTextTimer.IsEnabled())
            {
                _unsentTextTimer.Interval(LookEvery);
                _unsentTextTimer.Tick([weakThis = get_weak()](auto&&, auto&&) {
                    if (const auto page = weakThis.get())
                    {
                        page->_LookForUnsentText();
                    }
                });
                _unsentTextTimer.Start();
            }
            return;
        }

        _unsentTextTimer.Stop();
        try
        {
            const std::filesystem::path directory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
            const auto prefix = _unsentTextPrefix(IsRunningElevated());
            std::error_code ec;
            for (std::filesystem::directory_iterator it{ directory, ec }, end; !ec && it != end; it.increment(ec))
            {
                if (it->path().filename().native().starts_with(prefix))
                {
                    std::error_code ignored;
                    std::filesystem::remove(it->path(), ignored);
                }
            }
        }
        CATCH_LOG();
    }

    void TerminalPage::_LookForUnsentText()
    {
        if (!_settings || !_settings.GlobalSettings().KeepUnsentText())
        {
            return;
        }
        for (const auto& tab : _tabs)
        {
            const auto tabImpl = _GetTabImpl(tab);
            const auto root = tabImpl ? tabImpl->GetRootPane() : nullptr;
            if (!root)
            {
                continue;
            }
            root->WalkTree([&](const auto& pane) {
                if (const auto content = pane->GetContent().try_as<winrt::TerminalApp::TerminalPaneContent>())
                {
                    try
                    {
                        _LookAtPrompt(content);
                    }
                    CATCH_LOG();
                }
            });
        }
    }

    void TerminalPage::_LookAtPrompt(const winrt::TerminalApp::TerminalPaneContent& content)
    {
        const auto control = content.GetTermControl();
        const auto connection = control.Connection();
        // When Windows shuts down the programs go first. What was on the screen then is not a
        // prompt anymore, and what we saved before must stay.
        if (!connection || connection.State() != ConnectionState::Connected || connection.SessionId() == winrt::guid{})
        {
            return;
        }

        const auto impl = winrt::get_self<TerminalPaneContent>(content);
        auto agent = _agentIn(content);
        if (!agent && !impl->ResumeCommand().empty())
        {
            // With the agents' icons off nothing else looks at what runs here.
            agent = Agents::Find(SessionResume::ProgramName(SessionResume::SplitArguments(std::wstring{ impl->ResumeCommand() })));
        }
        if (!agent || !PromptBox::Find(agent->Id))
        {
            return;
        }

        const auto size = control.ViewportSize();
        const auto prompt = PromptBox::Read(agent->Id,
                                            control.ReadViewportText(0),
                                            gsl::narrow_cast<size_t>(std::max(0, size.Width)),
                                            gsl::narrow_cast<size_t>(std::max(0, size.Height)),
                                            _columnsOf);

        auto& keeper = impl->UnsentText;
        switch (keeper.Look(prompt, control.BracketedPasteEnabled() && !control.ReadOnly()))
        {
        case PromptBox::Keeper::Step::Save:
        {
            const auto elevated = IsRunningElevated();
            const auto path = _unsentTextPath(connection.SessionId(), elevated);
            const auto text = til::u16u8(keeper.Kept());
            if (elevated)
            {
                til::io::write_utf8_string_to_file(path, text, true);
            }
            else
            {
                til::io::write_utf8_string_to_file_atomic(path, text);
            }
            break;
        }
        case PromptBox::Keeper::Step::Forget:
        {
            std::error_code ignored;
            std::filesystem::remove(_unsentTextPath(connection.SessionId(), IsRunningElevated()), ignored);
            break;
        }
        case PromptBox::Keeper::Step::PutBack:
        {
            using namespace ::Microsoft::Console::Utils;
            auto text = FilterStringForPaste(keeper.Kept(), CarriageReturnNewline | ControlCodes);
            text.insert(0, L"\x1b[200~");
            text.append(L"\x1b[201~");
            _writeInBackground(control, winrt::hstring{ text });
            break;
        }
        default:
            break;
        }
    }

    // Method Description:
    // - The agent of this pane was just started again. Has its text put back once its prompt is there.
    void TerminalPage::_OweUnsentText(const winrt::Microsoft::Terminal::Control::TermControl& control)
    {
        const auto connection = control.Connection();
        const auto content = _ContentOf(control.ContentId());
        if (!connection || !content || !_settings.GlobalSettings().KeepUnsentText())
        {
            return;
        }
        const auto elevated = IsRunningElevated();
        const auto text = til::io::read_file_as_utf8_string_if_exists(_unsentTextPath(connection.SessionId(), elevated), elevated);
        if (!text.empty() && text.size() <= 4 * PromptBox::Keeper::Longest)
        {
            content->UnsentText.Owe(til::u8u16(text));
        }
    }

    // Method Description:
    // - An agent shows a long paste only as a stand-in, so what it stands for is kept here.
    void TerminalPage::_RememberPaste(const uint64_t contentId, const std::wstring_view text)
    {
        if (_settings.GlobalSettings().KeepUnsentText())
        {
            if (const auto content = _ContentOf(contentId))
            {
                content->UnsentText.Pasted(text);
            }
        }
    }

    winrt::com_ptr<TerminalPaneContent> TerminalPage::_ContentOf(const uint64_t contentId) const
    {
        winrt::com_ptr<TerminalPaneContent> found;
        for (const auto& tab : _tabs)
        {
            const auto tabImpl = _GetTabImpl(tab);
            const auto root = tabImpl ? tabImpl->GetRootPane() : nullptr;
            if (!root)
            {
                continue;
            }
            root->WalkTree([&](const auto& pane) {
                const auto content = pane->GetContent().try_as<winrt::TerminalApp::TerminalPaneContent>();
                if (content && content.GetTermControl().ContentId() == contentId)
                {
                    found = winrt::get_self<TerminalPaneContent>(content)->get_strong();
                }
            });
        }
        return found;
    }
}
