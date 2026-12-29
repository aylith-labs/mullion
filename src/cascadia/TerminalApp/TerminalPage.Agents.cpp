// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which coding agent runs in each pane, so that its tab can show the agent's mark.
//
// An agent that reports a status (OSC 7501) says who it is. For the others the processes of the
// pane are looked at, but never on a timer: only when something about a pane changed that also
// changes when a program starts, and only for panes where the program last found is gone.

#include "pch.h"
#include "TerminalPage.h"
#include "Tab.h"
#include "TerminalPaneContent.h"
#include "PaneSessionCapture.h"
#include "../inc/KnownAgents.h"
#include "../../types/inc/utils.hpp"

using namespace winrt::Microsoft::Terminal::Settings::Model;
namespace Agents = ::Mullion::Agents;
namespace SessionResume = ::TerminalApp::SessionResume;

// Looking inside a WSL distribution starts a program there, so it is not done often.
static constexpr std::chrono::minutes WslLookAfterProgram{ 3 };
static constexpr std::chrono::minutes WslLookAfterNothing{ 1 };

namespace winrt::TerminalApp::implementation
{
    static_assert(std::ranges::all_of(SessionResume::AgentTable, [](const auto& row) {
                      const auto agent = Agents::Find(row.Name);
                      return agent && agent->Resumes;
                  }),
                  "An agent whose conversation can be reopened is missing from KnownAgents.h");

    static std::map<std::wstring, winrt::com_ptr<TerminalPaneContent>> _panesBySession(const Windows::Foundation::Collections::IObservableVector<winrt::TerminalApp::Tab>& tabs)
    {
        std::map<std::wstring, winrt::com_ptr<TerminalPaneContent>> panes;
        for (const auto& tab : tabs)
        {
            const auto root = winrt::get_self<Tab>(tab)->GetRootPane();
            if (!root)
            {
                continue;
            }
            root->WalkTree([&](const auto& pane) {
                const auto content = pane->GetContent().try_as<winrt::TerminalApp::TerminalPaneContent>();
                const auto connection = content ? content.GetTermControl().Connection() : nullptr;
                if (connection)
                {
                    panes.emplace(::Microsoft::Console::Utils::GuidToPlainString(connection.SessionId()),
                                  winrt::get_self<TerminalPaneContent>(content)->get_strong());
                }
            });
        }
        return panes;
    }

    // Method Description:
    // - The icon of the agent with this name. The ones from the settings come first, so that a
    //   known agent can get another icon.
    static std::wstring _iconOfAgent(const std::wstring_view name, const Windows::Foundation::Collections::IVector<winrt::hstring>& moreAgents)
    {
        if (name.empty())
        {
            return {};
        }
        if (moreAgents)
        {
            for (const auto& entry : moreAgents)
            {
                if (const auto own = Agents::ParseOwn(entry); Agents::details::Same(own.Name, name))
                {
                    return Agents::IconOf(own);
                }
            }
        }
        const auto agent = Agents::Find(name);
        return agent ? Agents::IconOf(*agent) : std::wstring{};
    }

    // Method Description:
    // - The icon of the agent in this pane, when it runs one and the user wants to see it.
    // Return Value:
    // - empty when the tab should keep the icon it has
    winrt::hstring TerminalPage::_AgentIcon(const winrt::TerminalApp::IPaneContent& content) const
    {
        if (_settings.GlobalSettings().AgentIcons() == AgentIconStyle::Off)
        {
            return {};
        }
        const auto terminal = content.try_as<winrt::TerminalApp::TerminalPaneContent>();
        if (!terminal)
        {
            return {};
        }
        const auto moreAgents = _settings.GlobalSettings().MoreAgents();
        if (const auto status = terminal.GetTermControl().GetProgramStatus())
        {
            if (const auto icon = _iconOfAgent(status.App(), moreAgents); !icon.empty())
            {
                return winrt::hstring{ icon };
            }
        }
        return winrt::hstring{ _iconOfAgent(winrt::get_self<TerminalPaneContent>(terminal)->Foreground.Program, moreAgents) };
    }

    // Method Description:
    // - How a tab says that its program is working.
    winrt::Microsoft::Terminal::UI::WorkingLook TerminalPage::_WorkingLook() const
    {
        using winrt::Microsoft::Terminal::UI::WorkingLook;
        static_assert(static_cast<int>(WorkingLook::Ring) == static_cast<int>(WorkingAnimation::Ring) &&
                      static_cast<int>(WorkingLook::Dots) == static_cast<int>(WorkingAnimation::Dots) &&
                      static_cast<int>(WorkingLook::Bars) == static_cast<int>(WorkingAnimation::Bars) &&
                      static_cast<int>(WorkingLook::Pulse) == static_cast<int>(WorkingAnimation::Pulse) &&
                      static_cast<int>(WorkingLook::Orbit) == static_cast<int>(WorkingAnimation::Orbit) &&
                      static_cast<int>(WorkingLook::Braille) == static_cast<int>(WorkingAnimation::Braille));

        const auto globals = _settings.GlobalSettings();
        return globals.WorkingIndicator() == WorkingIndicatorStyle::Static || !_MotionEnabled() ?
                   WorkingLook::Static :
                   static_cast<WorkingLook>(globals.WorkingAnimation());
    }

    void TerminalPage::_SetUpAgentLookup()
    {
        _lookForAgents = std::make_shared<ThrottledFunc<>>(
            winrt::Windows::System::DispatcherQueue::GetForCurrentThread(),
            til::throttled_func_options{
                .delay = std::chrono::seconds{ 3 },
                .leading = true,
                .trailing = true,
            },
            [weakThis = get_weak()]() {
                if (const auto page = weakThis.get())
                {
                    page->_LookForAgents();
                }
            });
    }

    // Method Description:
    // - The things that also change when a program starts or ends in this pane. They are raised
    //   on any thread, and some programs change their title many times a second.
    void TerminalPage::_WatchForAgents(const winrt::Microsoft::Terminal::Control::TermControl& control)
    {
        const auto look = [weak = std::weak_ptr<ThrottledFunc<>>{ _lookForAgents }](auto&&, auto&&) {
            if (const auto func = weak.lock())
            {
                func->Run();
            }
        };
        control.TitleChanged(look);
        control.SetTaskbarProgress(look);
        control.ProgramStatusChanged(look);
    }

    // Method Description:
    // - Looks again as soon as this program ended. Knows nothing of the page: this can end on
    //   any thread, long after the window is gone.
    static safe_void_coroutine _runWhenGone(const wil::shared_handle process, const std::weak_ptr<ThrottledFunc<>> look)
    {
        co_await winrt::resume_on_signal(process.get());
        if (const auto func = look.lock())
        {
            func->Run();
        }
    }

    void TerminalPage::_UpdateAllTabIcons()
    {
        for (const auto& tab : _tabs)
        {
            if (const auto tabImpl = _GetTabImpl(tab))
            {
                _UpdateTabIcon(*tabImpl);
            }
        }
    }

    // Method Description:
    // - Finds out what runs in the panes we don't know that of, and gives the tabs their icons.
    safe_void_coroutine TerminalPage::_LookForAgents()
    {
        if (!_settings || _settings.GlobalSettings().AgentIcons() == AgentIconStyle::Off)
        {
            co_return;
        }

        const auto strongThis = get_strong();

        // What a program says about itself needs no looking.
        _UpdateAllTabIcons();

        if (_lookingForAgents)
        {
            _lookForAgentsAgain = true;
            co_return;
        }

        const auto now = std::chrono::steady_clock::now();
        auto probes = _collectResumeProbes();
        {
            const auto panes = _panesBySession(_tabs);
            std::erase_if(probes, [&](const auto& probe) {
                const auto pane = panes.find(probe.SessionId);
                if (pane == panes.end())
                {
                    return true;
                }
                const auto& foreground = pane->second->Foreground;
                if (foreground.Process && WaitForSingleObject(foreground.Process.get(), 0) == WAIT_TIMEOUT)
                {
                    return true;
                }
                return !probe.Distro.empty() && now < foreground.NextLook;
            });
        }
        if (probes.empty())
        {
            co_return;
        }

        _lookingForAgents = true;
        const auto dispatcher = Dispatcher();
        co_await winrt::resume_background();

        std::optional<SessionResume::CaptureOutput> output;
        std::map<std::wstring, wil::shared_handle> processes;
        try
        {
            output = SessionResume::Capture(probes);
            for (const auto& found : output->Panes)
            {
                const auto probe = std::ranges::find(probes, found.SessionId, &SessionResume::PaneProbe::SessionId);
                if (probe != probes.end() && probe->Distro.empty() && found.Pid != 0)
                {
                    // Fails for a program with more rights than we have. That one is looked at again.
                    if (wil::shared_handle process{ OpenProcess(SYNCHRONIZE, FALSE, found.Pid) })
                    {
                        processes.emplace(found.SessionId, std::move(process));
                    }
                }
            }
        }
        CATCH_LOG();

        co_await wil::resume_foreground(dispatcher);
        _lookingForAgents = false;

        if (output)
        {
            const auto later = std::chrono::steady_clock::now();
            const auto panes = _panesBySession(_tabs);
            for (const auto& probe : probes)
            {
                const auto pane = panes.find(probe.SessionId);
                if (pane == panes.end())
                {
                    continue;
                }
                auto& foreground = pane->second->Foreground;
                if (std::ranges::find(output->Unknown, probe.SessionId) != output->Unknown.end())
                {
                    // WSL was busy. What we knew still stands.
                    foreground.NextLook = later + WslLookAfterNothing;
                    continue;
                }

                const auto found = std::ranges::find(output->Panes, probe.SessionId, &SessionResume::CapturedPane::SessionId);
                const auto runs = found != output->Panes.end();
                foreground.Program = runs ? SessionResume::ProgramName(found->Argv) : std::wstring_view{};
                foreground.NextLook = later + (runs ? WslLookAfterProgram : WslLookAfterNothing);
                foreground.Process.reset();
                if (const auto process = processes.find(probe.SessionId); process != processes.end())
                {
                    foreground.Process = process->second;
                    _runWhenGone(process->second, _lookForAgents);
                }
            }
            _RememberResumeCommands(*output);
            _UpdateAllTabIcons();
        }

        if (std::exchange(_lookForAgentsAgain, false))
        {
            _lookForAgents->Run();
        }
    }
}
