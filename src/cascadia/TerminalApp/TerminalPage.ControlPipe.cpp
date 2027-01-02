// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The window-side half of the control pipe (see doc/control-pipe.md).
//
// WindowEmperor runs the named pipe server on background threads and marshals
// every request onto the UI thread before it gets here, so everything in this
// file runs on the UI thread and can touch panes directly.
//
// Two rules this file exists to keep:
//
// * Only focus-pane and run-action move focus. focus-pane because moving it is
//   its whole job; run-action only inside the window, because an action acts on
//   the focused pane and it never raises the window. Listing, capturing and
//   writing never focus, activate, summon or switch anything: a control client
//   has to be able to read and write a pane in a background tab of a minimised
//   window without the user's focus moving a pixel. hover-cell doesn't either,
//   but it shows a card, so it answers not-visible for a pane that is not on
//   screen rather than bringing it there.
// * Input goes to the connection, never through the keyboard. We call the same
//   TermControl::SendInput the sendInput action uses.

#include "pch.h"
#include "TerminalPage.h"
#include "LinkPreviewPaneContent.h"
#include "PoppedOutPaneContent.h"
#include "PaneSessionCapture.h"
#include "ControlPipeRunning.g.h"
#include "../inc/OutsideControlActionTable.h"
#include "../inc/OutsideControlOrigin.h"
#include "../inc/OutsideControlText.h"
#include "../TerminalSettingsModel/AllShortcutActions.h"

using namespace winrt;
using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Windows::Foundation::Collections;

namespace
{
    namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;

    // Whether opening this content would start an elevated terminal: the
    // args' own `elevate` when they set one, otherwise the profile they
    // resolve to. Content that is not a terminal (the settings tab, a
    // scratchpad) never elevates.
    bool OpensElevated(const MTSM::CascadiaSettings& settings, const MTSM::INewContentArgs& content)
    {
        const auto terminalArgs{ content ? content.try_as<MTSM::NewTerminalArgs>() : nullptr };
        if (content && !terminalArgs)
        {
            return false;
        }
        if (terminalArgs)
        {
            if (const auto elevate{ terminalArgs.Elevate() })
            {
                return elevate.Value();
            }
        }
        // GetProfileForArgs takes a null terminalArgs to mean the default profile.
        const auto profile{ settings.GetProfileForArgs(terminalArgs) };
        return profile && profile.Elevate();
    }

    // Whether these args would type a command into the shell they start, or
    // bring back what only Mullion knows of. Restoring a window does that; no
    // name of the action says so.
    bool BringsSomethingBack(const MTSM::INewContentArgs& content)
    {
        const auto terminalArgs{ content ? content.try_as<MTSM::NewTerminalArgs>() : nullptr };
        return terminalArgs && (!terminalArgs.ResumeCommand().empty() || terminalArgs.SessionId() != winrt::guid{} || terminalArgs.ContentId() != 0);
    }

    // A page in a browser pane may be one where the user is signed in. Only they open
    // one, and only they open a file in a viewer.
    bool OpensPage(const MTSM::INewContentArgs& content)
    {
        return content && (content.Type() == L"browser" || content.Type() == L"viewer");
    }

    // Who started a request, for what the activity log says it caused.
    ::Microsoft::Terminal::ActivityLog::Origin LoggedOrigin(const MTSM::OutsideOrigin& origin)
    {
        return {
            .by = std::wstring{ OutsideGate::WordOf(static_cast<OutsideGate::OriginBy>(origin.By)) },
            .app = std::wstring{ origin.App },
            .name = std::wstring{ origin.Name },
            .where = std::wstring{ origin.Where },
            .folder = std::wstring{ origin.Folder },
            .session = std::wstring{ origin.Session },
            .url = std::wstring{ origin.Url },
        };
    }

    bool OpensPage(const MTSM::ActionAndArgs& action)
    {
        const auto args{ action ? action.Args() : nullptr };
        if (const auto newTab{ args ? args.try_as<MTSM::NewTabArgs>() : nullptr })
        {
            return OpensPage(newTab.ContentArgs());
        }
        const auto splitPane{ args ? args.try_as<MTSM::SplitPaneArgs>() : nullptr };
        return splitPane && OpensPage(splitPane.ContentArgs());
    }

    // As OutsideControlActionTable.h knows it: refused there, or not there at all.
    bool IsRefusedByName(const MTSM::ShortcutAction action) noexcept
    {
        switch (action)
        {
#define ON_ALL_ACTIONS(name)           \
    case MTSM::ShortcutAction::name: \
        return ::OutsideGate::IsActionRefused(#name);
            ALL_SHORTCUT_ACTIONS
            INTERNAL_SHORTCUT_ACTIONS
#undef ON_ALL_ACTIONS
        default:
            return true;
        }
    }

    // The actions run-action refuses, answered `action-not-allowed` before
    // anything is done. Everything else a key binding can do, the pipe can
    // do. doc/control-pipe.md mirrors the list. When the pipe asks,
    // OutsideControlActionTable.h refuses some more, by name.
    //
    // This looks at one action. The ones inside multipleActions and wt are
    // TerminalPage::_controlPipeRefuses' part.
    bool IsRefusedOverPipe(const MTSM::ActionAndArgs& action, const MTSM::CascadiaSettings& settings, const MTSM::SettingsUIHost settingsUIHost)
    {
        const auto args{ action.Args() };
        switch (action.Action())
        {
        // TrackPopupMenu runs a nested modal message loop, and run-action runs
        // inside the pipe thread's SendMessage to the emperor: under the menu,
        // the emperor's window procedure would be re-entered for every message
        // that arrives, pipe requests and window closes included - the
        // re-entrancy WindowEmperor's WM_CLOSE_TERMINAL_WINDOW handler has to
        // defer Close() to survive.
        case MTSM::ShortcutAction::OpenSystemMenu:
        // These open a new window, which the pipe never does.
        case MTSM::ShortcutAction::NewWindow:
        case MTSM::ShortcutAction::OpenWorkspace:
        case MTSM::ShortcutAction::PopOutPane:
        // Ends what runs in every window, and the pipe is about one pane.
        case MTSM::ShortcutAction::Quit:
        // Types whatever is on the clipboard when it gets there, which any
        // program can put there: nobody can say beforehand what that is.
        // send-input says what it types.
        case MTSM::ShortcutAction::PasteText:
        // These hand a URL or a folder to the shell, which opens a browser or
        // an Explorer window in front of whatever the user is doing.
        case MTSM::ShortcutAction::SearchForText:
        case MTSM::ShortcutAction::OpenCWD:
        // Writes settings.json. The pipe does not change settings.
        case MTSM::ShortcutAction::SaveSnippet:
        // DebugBreak with no debugger attached takes the whole process down.
        case MTSM::ShortcutAction::BreakIntoDebugger:
        // Moves the keyboard onto the question about what a program outside
        // wants. Only a person goes there.
        case MTSM::ShortcutAction::OpenOutsideControl:
            return true;

        // Moving a tab or a pane to another window, or to a new one, opens or
        // raises that window. Moving within this window is fine.
        case MTSM::ShortcutAction::MoveTab:
        {
            const auto moveArgs{ args ? args.try_as<MTSM::MoveTabArgs>() : nullptr };
            return moveArgs && !moveArgs.Window().empty();
        }
        case MTSM::ShortcutAction::MovePane:
        {
            const auto moveArgs{ args ? args.try_as<MTSM::MovePaneArgs>() : nullptr };
            return moveArgs && !moveArgs.Window().empty();
        }
        case MTSM::ShortcutAction::MoveTabGroup:
        {
            const auto moveArgs{ args ? args.try_as<MTSM::MoveTabGroupArgs>() : nullptr };
            return moveArgs && !moveArgs.Window().empty();
        }

        // A settings *file* (or the folder) opens in an external editor or
        // Explorer. The settings UI is fine as a tab, or as a dialog; with
        // settingsUIHost set to "window" it would open a window, so only the
        // always-a-tab target is let through then.
        case MTSM::ShortcutAction::OpenSettings:
        {
            const auto settingsArgs{ args ? args.try_as<MTSM::OpenSettingsArgs>() : nullptr };
            const auto target{ settingsArgs ? settingsArgs.Target() : MTSM::SettingsTarget::SettingsFile };
            if (target == MTSM::SettingsTarget::SettingsUITab)
            {
                return false;
            }
            if (target == MTSM::SettingsTarget::SettingsUI)
            {
                return settingsUIHost == MTSM::SettingsUIHost::Window;
            }
            return true;
        }

        // The window would drop down over whatever is in front.
        case MTSM::ShortcutAction::RenameWindow:
        {
            const auto renameArgs{ args ? args.try_as<MTSM::RenameWindowArgs>() : nullptr };
            return renameArgs && ::OutsideGate::IsDropDownName(renameArgs.Name());
        }

        // Without a path it shows a file picker, a modal dialog of its own.
        // With one it writes the file and returns.
        case MTSM::ShortcutAction::ExportBuffer:
        {
            const auto exportArgs{ args ? args.try_as<MTSM::ExportBufferArgs>() : nullptr };
            return !exportArgs || exportArgs.Path().empty();
        }

        // An elevated terminal means a UAC prompt and a new elevated window.
        case MTSM::ShortcutAction::NewTab:
        {
            const auto tabArgs{ args ? args.try_as<MTSM::NewTabArgs>() : nullptr };
            const auto content{ tabArgs ? tabArgs.ContentArgs() : nullptr };
            return BringsSomethingBack(content) || OpensPage(content) || OpensElevated(settings, content);
        }
        case MTSM::ShortcutAction::SplitPane:
        {
            const auto splitArgs{ args ? args.try_as<MTSM::SplitPaneArgs>() : nullptr };
            if (splitArgs && (BringsSomethingBack(splitArgs.ContentArgs()) || OpensPage(splitArgs.ContentArgs())))
            {
                return true;
            }
            // A duplicate copies the focused pane, which is never elevated
            // unless this window already is. Its content args can replace the
            // command and directory (GH#17481), never the elevation.
            if (splitArgs && splitArgs.SplitMode() == MTSM::SplitType::Duplicate)
            {
                return false;
            }
            return OpensElevated(settings, splitArgs ? splitArgs.ContentArgs() : nullptr);
        }

        default:
            return false;
        }
    }

    // One action as settings.json would hold it under "command", or null.
    // Deserialize reads an "actions" array of exactly that. Invalid is what the
    // model makes of an unknown name, of "unbound", and of arguments its parser
    // refused.
    MTSM::ActionAndArgs ParseAction(const std::wstring_view action)
    try
    {
        const auto list = MTSM::ActionAndArgs::Deserialize(hstring{ L"{\"actions\":[" + std::wstring{ action } + L"]}" });
        if (list && list.Size() == 1 && list.GetAt(0).Action() != MTSM::ShortcutAction::Invalid)
        {
            return list.GetAt(0);
        }
        return nullptr;
    }
    catch (...)
    {
        // A client's malformed action is the client's error, answered as
        // bad-action; it is not worth an app error in the log.
        return nullptr;
    }
}

namespace winrt::TerminalApp::implementation
{
    struct ControlPipeRunning : ControlPipeRunningT<ControlPipeRunning>
    {
        ControlPipeRunning(std::vector<unsigned long> roots, hstring which) :
            _roots{ std::move(roots) }, _which{ std::move(which) } {}

        hstring Describe() const
        {
            // A question has room for a few of them, and for how many more.
            static constexpr size_t shown = 5;
            static constexpr size_t maxChars = 200;

            const auto running = ::TerminalApp::SessionResume::RunningIn(_roots);
            std::wstring out;
            for (size_t i = 0; i < std::min(shown, running.size()); i++)
            {
                out += out.empty() ? L"" : L"; ";
                out += ::OutsideGate::CleanLine(::OutsideGate::RedactKeys(running[i]), maxChars);
            }
            if (running.size() > shown)
            {
                out += fmt::format(FMT_COMPILE(L"; +{}"), running.size() - shown);
            }
            return hstring{ out };
        }

        hstring Which() const
        {
            return _which;
        }

    private:
        std::vector<unsigned long> _roots;
        hstring _which;
    };
}

namespace winrt::TerminalApp::implementation
{
    // Find the leaf pane with this id in this tab. Returns nullptr if either the
    // tab index or the pane id doesn't name a live pane.
    std::shared_ptr<Pane> TerminalPage::_controlPipeFindPane(uint32_t tabIndex, uint32_t paneId) const
    {
        if (tabIndex >= _tabs.Size())
        {
            return nullptr;
        }

        const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
        if (!tabImpl)
        {
            return nullptr;
        }

        const auto rootPane = tabImpl->GetRootPane();
        if (!rootPane)
        {
            return nullptr;
        }

        return rootPane->FindPane(paneId);
    }

    // The words of OSC 7501, which is where a client may know them from.
    static winrt::hstring _nameOfState(const ProgramState state)
    {
        switch (state)
        {
        case ProgramState::Idle:
            return L"idle";
        case ProgramState::Working:
            return L"working";
        case ProgramState::Done:
            return L"done";
        case ProgramState::Error:
            return L"error";
        case ProgramState::Blocked:
            return L"blocked";
        default:
            return {};
        }
    }

    static winrt::hstring _nameOfNeed(const ProgramNeed need)
    {
        switch (need)
        {
        case ProgramNeed::Permission:
            return L"permission";
        case ProgramNeed::Question:
            return L"question";
        case ProgramNeed::Auth:
            return L"auth";
        default:
            return {};
        }
    }

    IVector<TerminalApp::ControlPipePaneInfo> TerminalPage::ControlPipeListPanes(hstring containing)
    {
        auto results = single_threaded_vector<TerminalApp::ControlPipePaneInfo>();
        const auto focusedTabIndex = _GetFocusedTabIndex();

        for (uint32_t tabIndex = 0; tabIndex < _tabs.Size(); tabIndex++)
        {
            const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
            if (!tabImpl)
            {
                continue;
            }

            const auto rootPane = tabImpl->GetRootPane();
            if (!rootPane)
            {
                continue;
            }

            const auto tabIsActive = focusedTabIndex.has_value() && focusedTabIndex.value() == tabIndex;
            const auto activePane = tabImpl->GetActivePane();

            rootPane->WalkTree([&](const auto& pane) {
                const auto id = pane->Id();
                if (!id)
                {
                    // A parent node in the split tree, not a pane you can address.
                    return;
                }

                const auto control = pane->GetTerminalControl();
                if (!control)
                {
                    // Some other kind of pane content (the settings tab, a
                    // scratchpad). It has no buffer and no connection, so
                    // there's nothing a control client could do with it.
                    return;
                }

                // The filter runs in here, against the pane's own screen, so
                // that a polling client never has to pull buffers across the
                // pipe just to find the one pane it cares about.
                if (!containing.empty() && !control.ViewportContains(containing))
                {
                    return;
                }

                TerminalApp::ControlPipePaneInfo info{};
                info.TabIndex = tabIndex;
                info.PaneId = id.value();
                info.ContentId = control.ContentId();
                info.Focused = tabIsActive && activePane && activePane == pane;
                info.TabSelected = tabIsActive;

                if (const auto content = pane->GetContent())
                {
                    info.Title = content.Title();
                }

                if (const auto connection = control.Connection())
                {
                    info.SessionId = connection.SessionId();
                    // The same test send-input uses, so a client that checks
                    // this first and a client that just writes and reads the
                    // error can never disagree about a pane.
                    info.Alive = connection.State() == ConnectionState::Connected;

                    if (const auto conpty = connection.try_as<ConptyConnection>())
                    {
                        if (const auto handle = conpty.RootProcessHandle())
                        {
                            info.ProcessId = ::GetProcessId(reinterpret_cast<HANDLE>(handle));
                        }
                    }
                }

                info.Count = -1;
                info.Progress = -1;
                if (const auto status = control.GetProgramStatus())
                {
                    info.State = _nameOfState(status.State());
                    info.Reason = status.Reason();
                    if (info.Reason.empty() && status.State() == ProgramState::Blocked)
                    {
                        info.Reason = _nameOfNeed(status.Need());
                    }
                    info.Message = status.Message();
                    info.App = status.App();
                    if (const auto until = status.Until())
                    {
                        info.Until = until.Value();
                    }
                    if (const auto count = status.Count())
                    {
                        info.Count = count.Value();
                    }
                    if (const auto progress = status.Progress())
                    {
                        info.Progress = gsl::narrow_cast<int32_t>(progress.Value());
                    }
                }

                results.Append(info);
            });
        }

        return results;
    }

    // Whether the pipe refuses this action, or one inside it. `nested` is on
    // when the pipe asks: a question must be about everything that would
    // happen. Without it only the action itself is looked at, as it was before
    // there were questions.
    bool TerminalPage::_controlPipeRefuses(const MTSM::ActionAndArgs& action, bool nested) const
    {
        if (!action)
        {
            return false;
        }

        // With no closed tab or pane left in this window, restoreLastClosed opens
        // the last closed window instead, and the pipe never opens a window. Nor a
        // page: what gets around this, such as one of several actions, ends in
        // _MakePane.
        if ((action.Action() == MTSM::ShortcutAction::RestoreLastClosed &&
             (_previouslyClosedPanesAndTabs.empty() || std::ranges::any_of(_previouslyClosedPanesAndTabs.back(), [](const auto& one) { return OpensPage(one); }))) ||
            (nested && IsRefusedByName(action.Action())) ||
            IsRefusedOverPipe(action, _settings, _currentWindowSettings().SettingsUIHost()))
        {
            return true;
        }

        const auto args{ action.Args() };
        if (!nested || !args)
        {
            return false;
        }
        if (const auto many{ args.try_as<MTSM::MultipleActionsArgs>() })
        {
            if (const auto actions{ many.Actions() })
            {
                for (const auto& one : actions)
                {
                    if (_controlPipeRefuses(one, nested))
                    {
                        return true;
                    }
                }
            }
        }
        else if (const auto commandline{ args.try_as<MTSM::ExecuteCommandlineArgs>() })
        {
            for (const auto& one : ConvertExecuteCommandlineToActions(commandline))
            {
                // A question about typing shows the text, and this one doesn't.
                if (one.Action() == MTSM::ShortcutAction::SendInput || _controlPipeRefuses(one, nested))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // The panes this action would close or restart, the one it runs in first,
    // and each once however many actions close it. With their tabs, because one
    // that has nothing running in it can take the place of another one, too.
    void TerminalPage::_controlPipeWouldEnd(const MTSM::ActionAndArgs& action, uint32_t tabIndex, const std::shared_ptr<Pane>& pane, ControlPipeEnding& ending) const
    {
        const auto add = [&](const std::shared_ptr<Pane>& one) {
            auto control = one ? one->GetTerminalControl() : nullptr;
            if (one && !control)
            {
                // The place of a pane in a small window of its own. Closing it
                // closes the program there.
                const auto place = PoppedOutPaneContent::Find(one->GetContent());
                const auto program = place ? place->Program() : nullptr;
                control = program ? program.GetTermControl() : nullptr;
            }
            if (!control)
            {
                return;
            }
            const auto connection = control.Connection();
            const auto conpty = connection ? connection.try_as<ConptyConnection>() : nullptr;
            const auto handle = conpty ? conpty.RootProcessHandle() : 0;
            const auto pid = handle ? ::GetProcessId(reinterpret_cast<HANDLE>(handle)) : 0;
            if (pid && std::find(ending.roots.begin(), ending.roots.end(), pid) == ending.roots.end())
            {
                ending.roots.push_back(pid);
            }
            // With the process, because a pane can have been restarted.
            ending.which.emplace(fmt::format(FMT_COMPILE(L"pane {} {}"), control.ContentId(), pid));
        };
        const auto addTab = [&](uint32_t index, const std::shared_ptr<Pane>& except = nullptr) {
            const auto tabImpl = index < _tabs.Size() ? _GetTabImpl(_tabs.GetAt(index)) : nullptr;
            if (tabImpl && !except)
            {
                ending.which.emplace(fmt::format(FMT_COMPILE(L"tab {}"), tabImpl->OutsideId()));
            }
            if (const auto root = tabImpl ? tabImpl->GetRootPane() : nullptr)
            {
                root->WalkTree([&](const auto& one) {
                    if (one != except)
                    {
                        add(one);
                    }
                });
            }
        };
        const auto indexOr = [&](const Windows::Foundation::IReference<uint32_t>& index) {
            return index ? index.Value() : tabIndex;
        };

        const auto args{ action.Args() };
        switch (action.Action())
        {
        case MTSM::ShortcutAction::ClosePane:
        case MTSM::ShortcutAction::RestartConnection:
            add(pane);
            break;
        // Mullion asks once more before it closes the tabs it moved.
        case MTSM::ShortcutAction::MoveTabToShefrd:
            add(pane);
            addTab(tabIndex);
            break;
        case MTSM::ShortcutAction::CloseOtherPanes:
            addTab(tabIndex, pane);
            break;
        case MTSM::ShortcutAction::CloseTab:
        {
            const auto closeArgs{ args ? args.try_as<MTSM::CloseTabArgs>() : nullptr };
            const auto index = closeArgs ? indexOr(closeArgs.Index()) : tabIndex;
            if (index == tabIndex)
            {
                add(pane);
            }
            addTab(index);
            break;
        }
        case MTSM::ShortcutAction::CloseOtherTabs:
        case MTSM::ShortcutAction::CloseTabsAfter:
        {
            const auto after = action.Action() == MTSM::ShortcutAction::CloseTabsAfter;
            auto index = tabIndex;
            if (const auto others{ args ? args.try_as<MTSM::CloseOtherTabsArgs>() : nullptr })
            {
                index = indexOr(others.Index());
            }
            else if (const auto later{ args ? args.try_as<MTSM::CloseTabsAfterArgs>() : nullptr })
            {
                index = indexOr(later.Index());
            }
            for (uint32_t i = 0; i < _tabs.Size(); i++)
            {
                // Neither closes a pinned tab.
                if ((after ? i > index : i != index) && !_tabs.GetAt(i).IsPinned())
                {
                    addTab(i);
                }
            }
            break;
        }
        case MTSM::ShortcutAction::CloseTabGroup:
        {
            const auto groupOf = [&](uint32_t index) {
                const auto tabImpl = index < _tabs.Size() ? _GetTabImpl(_tabs.GetAt(index)) : nullptr;
                return tabImpl ? tabImpl->Group() : nullptr;
            };
            if (const auto group = groupOf(tabIndex))
            {
                add(pane);
                for (uint32_t i = 0; i < _tabs.Size(); i++)
                {
                    if (groupOf(i) == group)
                    {
                        addTab(i);
                    }
                }
            }
            break;
        }
        // Ends other windows too, but the pipe refuses it.
        case MTSM::ShortcutAction::Quit:
        case MTSM::ShortcutAction::CloseWindow:
        case MTSM::ShortcutAction::MoveAllTabsToShefrd:
            add(pane);
            for (uint32_t i = 0; i < _tabs.Size(); i++)
            {
                addTab(i);
            }
            break;
        case MTSM::ShortcutAction::MultipleActions:
            if (const auto many{ args ? args.try_as<MTSM::MultipleActionsArgs>() : nullptr })
            {
                if (const auto actions{ many.Actions() })
                {
                    for (const auto& one : actions)
                    {
                        _controlPipeWouldEnd(one, tabIndex, pane, ending);
                    }
                }
            }
            break;
        default:
            break;
        }
    }

    TerminalApp::ControlPipeRunning TerminalPage::ControlPipeWouldEnd(uint32_t tabIndex, uint32_t paneId, hstring action)
    {
        const auto parsed = ParseAction(action);
        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        ControlPipeEnding ending;
        if (parsed && pane)
        {
            _controlPipeWouldEnd(parsed, tabIndex, pane, ending);
        }
        if (ending.which.empty())
        {
            return nullptr;
        }
        std::wstring which;
        for (const auto& one : ending.which)
        {
            which += one + L";";
        }
        return winrt::make<implementation::ControlPipeRunning>(std::move(ending.roots), hstring{ which });
    }

    // Looks a request up for the question about it (doc/control-pipe.md,
    // "Asking first") and does nothing. An action that can't be, or that the
    // pipe refuses, is said first: no answer changes that. The pane is found
    // and its screen checked again when the request is done.
    TerminalApp::ControlPipeInspection TerminalPage::ControlPipeInspect(uint32_t tabIndex, uint32_t paneId, hstring action, hstring requireContains, bool writes)
    {
        TerminalApp::ControlPipeInspection result{};
        const auto as = [&](const TerminalApp::ControlPipeStatus status) {
            result.Status = status;
            return result;
        };

        MTSM::ActionAndArgs parsed{ nullptr };
        if (!action.empty())
        {
            parsed = ParseAction(action);
            if (!parsed)
            {
                return as(TerminalApp::ControlPipeStatus::BadAction);
            }
            if (_controlPipeRefuses(parsed, true))
            {
                return as(TerminalApp::ControlPipeStatus::ActionNotAllowed);
            }
        }

        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        const auto control = pane ? pane->GetTerminalControl() : nullptr;
        if (!control)
        {
            return as(TerminalApp::ControlPipeStatus::NoSuchPane);
        }

        // _controlPipeFindPane already proved the tab exists.
        const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
        result.Pane = control.ContentId();
        result.Tab = tabImpl->OutsideId();
        result.TabTitle = tabImpl->Title();
        const auto connection = control.Connection();
        if (connection)
        {
            result.SessionId = connection.SessionId();
        }
        if (writes && (!connection || connection.State() != ConnectionState::Connected))
        {
            return as(TerminalApp::ControlPipeStatus::Disconnected);
        }
        if (!requireContains.empty() && !control.ViewportContains(requireContains))
        {
            return as(TerminalApp::ControlPipeStatus::NeedleGone);
        }
        return as(TerminalApp::ControlPipeStatus::Ok);
    }

    TerminalApp::ControlPipeCaptureResult TerminalPage::ControlPipeCapturePane(uint32_t tabIndex, uint32_t paneId, int32_t lines)
    {
        TerminalApp::ControlPipeCaptureResult result{};
        result.Status = TerminalApp::ControlPipeStatus::NoSuchPane;

        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        if (!pane)
        {
            return result;
        }

        const auto control = pane->GetTerminalControl();
        if (!control)
        {
            return result;
        }

        result.Status = TerminalApp::ControlPipeStatus::Ok;
        result.Text = control.ReadViewportText(lines);
        return result;
    }

    TerminalApp::ControlPipeStatus TerminalPage::ControlPipeSendInput(uint32_t tabIndex, uint32_t paneId, hstring text, hstring requireContains)
    {
        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        if (!pane)
        {
            return TerminalApp::ControlPipeStatus::NoSuchPane;
        }

        const auto control = pane->GetTerminalControl();
        if (!control)
        {
            return TerminalApp::ControlPipeStatus::NoSuchPane;
        }

        const auto connection = control.Connection();
        if (!connection || connection.State() != ConnectionState::Connected)
        {
            return TerminalApp::ControlPipeStatus::Disconnected;
        }

        // The guard, and the reason this is one call rather than a
        // capture-then-send pair on the client: between a client's find and its
        // write, tabs can be reordered, panes closed and pane ids reused. Every
        // one of those turns a correct pane address into a wrong one, and the
        // failure mode of a wrong pane address is a command typed into somebody
        // else's shell. Re-checking here means the pane cannot change identity
        // between the check and the write - we never yield in between.
        if (!requireContains.empty() && !control.ViewportContains(requireContains))
        {
            return TerminalApp::ControlPipeStatus::NeedleGone;
        }

        // Verbatim: no newline appended, no bracketed paste, no escaping. The
        // caller sends exactly the characters it wants the shell to receive,
        // and sends the Enter as its own call - a lot of TUIs treat one write
        // containing both text and \r as a bulk paste and never submit it.
        //
        // Into this pane and no other: with broadcast on, WriteInputString would
        // hand it to every pane of the tab, and the request, its guard and
        // the question about it are all about one.
        control.WriteInputStringWithoutBroadcast(text, WriteInputStringType::Raw);
        return TerminalApp::ControlPipeStatus::Ok;
    }

    // Selects the pane's tab and focuses the pane within it. Raising the window
    // is WindowEmperor's half, since only it can summon an AppHost.
    TerminalApp::ControlPipeStatus TerminalPage::ControlPipeFocusPane(uint32_t tabIndex, uint32_t paneId)
    {
        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        if (!pane || !pane->GetTerminalControl())
        {
            return TerminalApp::ControlPipeStatus::NoSuchPane;
        }

        // _controlPipeFindPane already proved the tab and its root exist.
        const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
        _SelectTab(tabIndex);

        // A zoomed tab shows only its active pane. Unzoom only when the target
        // is some other pane, so focusing the zoomed pane itself keeps the zoom.
        if (tabImpl->IsZoomed() && tabImpl->GetActivePane() != pane)
        {
            _UnZoomIfNeeded();
        }
        tabImpl->FocusPane(paneId);
        return TerminalApp::ControlPipeStatus::Ok;
    }

    // Runs one action as if its key binding had been pressed in that pane.
    //
    // The vocabulary is settings.json's, because the parse is the settings
    // model's own: ActionAndArgs::Deserialize is what reads a serialized action
    // list everywhere else, so a name or an argument it would not accept in a
    // settings file is refused here the same way.
    //
    // A key binding is dispatched with no sender, so its handler acts on the
    // focused tab and its active pane. Making the target that pane first is
    // therefore what "in that pane" means, and it is done the way
    // ControlPipeFocusPane does it minus the summon: the tab is selected and
    // the pane made active inside this window, and the window itself is
    // neither raised nor activated. Each step is skipped when it is already
    // true, so an action on the pane the user is looking at moves nothing.
    //
    // Nothing at all happens - no focus move, no parse that matters - unless
    // the pane's screen still contains requireContains, which the protocol
    // makes mandatory here: a positional address goes stale when tabs close or
    // move, and closePane or sendInput aimed at the wrong pane is somebody
    // else's shell gone or typed into. Then the action has to parse, and must
    // not be one the pipe refuses (IsRefusedOverPipe, above).
    TerminalApp::ControlPipeActionResult TerminalPage::ControlPipeRunAction(uint32_t tabIndex, uint32_t paneId, hstring action, hstring requireContains, hstring caller, hstring reason, Microsoft::Terminal::Settings::Model::OutsideOrigin origin)
    {
        TerminalApp::ControlPipeActionResult result{};
        result.Status = TerminalApp::ControlPipeStatus::NoSuchPane;

        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        const auto control = pane ? pane->GetTerminalControl() : nullptr;
        if (!control)
        {
            return result;
        }

        // Unlike send-input, a pane whose connection has closed is still a
        // target: restartConnection is exactly for that pane.
        if (requireContains.empty() || !control.ViewportContains(requireContains))
        {
            result.Status = TerminalApp::ControlPipeStatus::NeedleGone;
            return result;
        }

        const auto parsed = ParseAction(action);
        if (!parsed)
        {
            result.Status = TerminalApp::ControlPipeStatus::BadAction;
            return result;
        }

        if (_controlPipeRefuses(parsed, _settings.GlobalSettings().ControlPipeAsks()))
        {
            result.Status = TerminalApp::ControlPipeStatus::ActionNotAllowed;
            return result;
        }
        // The same as send-input. Whoever may type may not bring a tab to the
        // front: a person could be typing in another one.
        if (const auto input{ parsed.Args() ? parsed.Args().try_as<MTSM::SendInputArgs>() : nullptr })
        {
            result.Status = ControlPipeSendInput(tabIndex, paneId, input.Input(), requireContains);
            result.Handled = result.Status == TerminalApp::ControlPipeStatus::Ok;
            return result;
        }

        // _controlPipeFindPane already proved the tab and its root exist.
        const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
        if (const auto focusedTab = _GetFocusedTabIndex(); !focusedTab || *focusedTab != tabIndex)
        {
            _SelectTab(tabIndex);
        }
        if (tabImpl->GetActivePane() != pane)
        {
            if (tabImpl->IsZoomed())
            {
                _UnZoomIfNeeded();
            }
            tabImpl->FocusPane(paneId);
        }

        // Every terminal pane's connection session before the action, so a pane
        // the action opened is the one whose session is new afterwards. Ids
        // cannot answer that: a closed pane's id is reused.
        std::vector<winrt::guid> before;
        _controlPipeForEachTerminalPane([&](uint32_t, uint32_t, const winrt::guid& session) {
            before.push_back(session);
        });

        // A handler that throws must not read back as "parsed, nothing took
        // it": the action may have done part of its work, and the client
        // should be told it failed rather than that it was declined.
        try
        {
            // Whatever this action closes or opens is recorded as the pipe's
            // doing, with the client's own caller and reason: the same two
            // strings as on the controlPipe row for this request.
            ::TerminalApp::ActivityCause::Scope activityScope{ { .cause = L"controlPipe",
                                                                 .detail = fmt::format(FMT_COMPILE(L"run-action on pane {}.{}"), tabIndex, paneId),
                                                                 .caller = std::wstring{ caller },
                                                                 .reason = std::wstring{ reason },
                                                                 .origin = LoggedOrigin(origin) } };
            _isRunningForPipe = true;
            const auto over = wil::scope_exit([&]() { _isRunningForPipe = false; });
            result.Handled = _actionDispatch->DoAction(parsed);
            result.Status = TerminalApp::ControlPipeStatus::Ok;
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            result.Handled = false;
            result.Status = TerminalApp::ControlPipeStatus::ActionFailed;
        }

        if (result.Status == TerminalApp::ControlPipeStatus::Ok && result.Handled)
        {
            _controlPipeForEachTerminalPane([&](uint32_t openedTab, uint32_t openedPane, const winrt::guid& session) {
                if (result.Opened || session == winrt::guid{} ||
                    std::find(before.begin(), before.end(), session) != before.end())
                {
                    return;
                }
                result.Opened = true;
                result.OpenedTabIndex = openedTab;
                result.OpenedPaneId = openedPane;
                result.OpenedSessionId = session;
            });
        }
        return result;
    }

    // Hovers one cell of a pane without the mouse. It joins the pointer's own path
    // at TermControl::HoverCell, where a position has just become a cell, so which
    // link is there, what it shows and after how long are decided by the same code.
    // Showing is all it does: the pane is not focused and no link is followed.
    TerminalApp::ControlPipeStatus TerminalPage::ControlPipeHoverCell(uint32_t tabIndex, uint32_t paneId, int32_t row, int32_t column, hstring requireContains, hstring caller, hstring reason, Microsoft::Terminal::Settings::Model::OutsideOrigin origin)
    {
        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        const auto control = pane ? pane->GetTerminalControl() : nullptr;
        if (!control)
        {
            return TerminalApp::ControlPipeStatus::NoSuchPane;
        }
        if (!_controlPipePaneIsShown(tabIndex, pane))
        {
            return TerminalApp::ControlPipeStatus::NotVisible;
        }
        if (!requireContains.empty() && !control.ViewportContains(requireContains))
        {
            return TerminalApp::ControlPipeStatus::NeedleGone;
        }
        if (const auto size = control.ViewportSize(); row < 0 || column < 0 || row >= size.Height || column >= size.Width)
        {
            return TerminalApp::ControlPipeStatus::NoSuchCell;
        }

        // With "show in a pane" as the preferred surface a hover opens one, and
        // that is then recorded as this request's doing.
        ::TerminalApp::ActivityCause::Scope activityScope{ { .cause = L"controlPipe",
                                                             .detail = fmt::format(FMT_COMPILE(L"hover-cell on pane {}.{}"), tabIndex, paneId),
                                                             .caller = std::wstring{ caller },
                                                             .reason = std::wstring{ reason },
                                                             .origin = LoggedOrigin(origin) } };
        control.HoverCell({ column, row });
        return TerminalApp::ControlPipeStatus::Ok;
    }

    // The pointer leaving the pane. Allowed for a pane that is no longer shown, so
    // a hover never has to be left behind.
    TerminalApp::ControlPipeStatus TerminalPage::ControlPipeEndHover(uint32_t tabIndex, uint32_t paneId, hstring requireContains)
    {
        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        const auto control = pane ? pane->GetTerminalControl() : nullptr;
        if (!control)
        {
            return TerminalApp::ControlPipeStatus::NoSuchPane;
        }
        if (!requireContains.empty() && !control.ViewportContains(requireContains))
        {
            return TerminalApp::ControlPipeStatus::NeedleGone;
        }
        control.EndHoverCell();
        return TerminalApp::ControlPipeStatus::Ok;
    }

    TerminalApp::ControlPipeHoverResult TerminalPage::ControlPipeReadHover(uint32_t tabIndex, uint32_t paneId)
    {
        TerminalApp::ControlPipeHoverResult result{};
        result.Status = TerminalApp::ControlPipeStatus::NoSuchPane;
        result.Kind = L"none";

        const auto pane = _controlPipeFindPane(tabIndex, paneId);
        const auto control = pane ? pane->GetTerminalControl() : nullptr;
        if (!control)
        {
            return result;
        }
        result.Status = TerminalApp::ControlPipeStatus::Ok;
        result.Link = control.HoveredLink();
        if (!_controlPipePaneIsShown(tabIndex, pane))
        {
            return result;
        }

        auto shown = control.HoverElement();
        auto kind = control.HoverKind();
        if (kind == L"pane")
        {
            // The control only knows that it asked for one. There is one per tab.
            _GetTabImpl(_tabs.GetAt(tabIndex))->GetRootPane()->WalkTree([&](const auto& other) {
                if (const auto content = other->GetContent().template try_as<LinkPreviewPaneContent>())
                {
                    shown = content->GetRoot();
                }
            });
        }
        if (shown && shown.ActualWidth() > 0 && shown.ActualHeight() > 0)
        {
            result.Kind = kind;
            result.Bounds = shown.TransformToVisual(nullptr).TransformBounds(
                { 0, 0, static_cast<float>(shown.ActualWidth()), static_cast<float>(shown.ActualHeight()) });
        }
        return result;
    }

    // Whether the pane is one of those on screen in this window: its tab is the
    // selected one, and no other pane is zoomed over it.
    bool TerminalPage::_controlPipePaneIsShown(uint32_t tabIndex, const std::shared_ptr<Pane>& pane) const
    {
        if (const auto focusedTab = _GetFocusedTabIndex(); !focusedTab || *focusedTab != tabIndex)
        {
            return false;
        }
        const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
        return tabImpl && (!tabImpl->IsZoomed() || tabImpl->GetActivePane() == pane);
    }

    // Every terminal pane in this window that has a connection: its tab index,
    // pane id and connection session id.
    void TerminalPage::_controlPipeForEachTerminalPane(const std::function<void(uint32_t, uint32_t, const winrt::guid&)>& visit)
    {
        for (uint32_t tabIndex = 0; tabIndex < _tabs.Size(); tabIndex++)
        {
            const auto tabImpl = _GetTabImpl(_tabs.GetAt(tabIndex));
            const auto rootPane = tabImpl ? tabImpl->GetRootPane() : nullptr;
            if (!rootPane)
            {
                continue;
            }
            rootPane->WalkTree([&](const auto& pane) {
                const auto id = pane->Id();
                const auto control = id ? pane->GetTerminalControl() : nullptr;
                const auto connection = control ? control.Connection() : nullptr;
                if (connection)
                {
                    visit(tabIndex, id.value(), connection.SessionId());
                }
            });
        }
    }

    // A request was answered on this process's pipe. The tab row counts it and
    // lists the latest few; recording it durably already happened, in the
    // activity log, on the pipe thread.
    void TerminalPage::ControlPipeCallRecorded(const TerminalApp::ControlPipeCall& call)
    {
        // Where somebody is asked, the outside control list has it already.
        if (_tabRow && !_outside)
        {
            _tabRow.AddControlPipeCall(call);
        }
    }

    // "Show all" under the badge's list: the Activity page, narrowed to pipe
    // requests. OpenSettingsUI makes or focuses the settings tab, and either way
    // leaves _settingsUI live - the same route the link tooltip's rule link takes.
    void TerminalPage::_ShowAllControlPipeCallsRequested(const Windows::Foundation::IInspectable& /*sender*/, const Windows::Foundation::IInspectable& /*args*/)
    {
        OpenSettingsUI();

        if (const auto sui = _settingsUI.get())
        {
            sui.NavigateToActivity(L"controlPipe");
        }
    }
}
