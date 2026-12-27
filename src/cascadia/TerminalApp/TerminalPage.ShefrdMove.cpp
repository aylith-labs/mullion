// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// "Move to shefrd": reopening tabs as panes of the shefrd session manager.
//
// Part of the shefrd integration, and offered only while that is turned on.
// ShefrdMove.h has the conversation with shefrd itself; this file decides what
// each tab becomes, asks, and closes the tabs.
//
// A tab is closed only after its pane exists in shefrd, and its session is
// started there only after the tab's own copy has exited: two agents writing
// one conversation would corrupt it.

#include "pch.h"
#include "TerminalPage.h"
#include "ActivityCause.h"
#include "PaneSessionCapture.h"
#include "Tab.h"
#include "../../inc/ProcessCaptureImpl.h"
#include "../../types/inc/utils.hpp"

#include <LibraryResources.h>
#include <ShefrdMove.h>
#include <til/u8u16convert.h>
#include <winrt/Windows.Data.Json.h>

#include <future>

using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt
{
    namespace WUX = Windows::UI::Xaml;
    namespace WUXC = Windows::UI::Xaml::Controls;
}

namespace SessionResume = ::TerminalApp::SessionResume;

namespace
{
    constexpr unsigned long ListTimeoutMs = 15'000;
    constexpr unsigned long PrepareTimeoutMs = 45'000;
    // Includes the script's own wait of up to ten seconds for each WSL agent.
    constexpr unsigned long LaunchTimeoutMs = 90'000;
    constexpr DWORD ExitTimeoutMs = 15'000;

    enum class Outcome
    {
        Continues, // an agent, in the same conversation
        Restarts, // a program that starts again from nothing
        Shell, // an idle shell
        Stops, // a program we cannot start again; its shell is reopened
        Unknown, // WSL did not answer
        Stays, // already in a multiplexer
    };

    struct PanePlan
    {
        std::wstring SessionId;
        // From the tab, on the UI thread.
        unsigned long RootPid{ 0 };
        std::wstring Distro;
        std::wstring Cwd;
        std::wstring Commandline;
        // From looking at what runs in it.
        Outcome Result{ Outcome::Shell };
        std::wstring Program;
        bool Working{ false };
        unsigned long Pid{ 0 };
        std::string Directory;
        ShefrdMove::Launch Launch;
    };

    struct TabPlan
    {
        winrt::TerminalApp::Tab Tab{ nullptr };
        std::wstring Title;
        std::vector<PanePlan> Panes;

        bool Movable() const
        {
            return std::none_of(Panes.begin(), Panes.end(), [](const auto& pane) { return pane.Result == Outcome::Stays; });
        }
        // Whether moving it loses nothing but scrollback.
        bool Safe() const
        {
            return std::all_of(Panes.begin(), Panes.end(), [](const auto& pane) {
                return !pane.Working && (pane.Result == Outcome::Continues || pane.Result == Outcome::Shell);
            });
        }
    };

    std::string RunInWsl(const std::wstring& distro, const std::string& script, unsigned long timeoutMs)
    {
        const auto commandLine = distro.empty() ? std::wstring{ L"wsl.exe -- bash -ls" } :
                                                  fmt::format(FMT_COMPILE(LR"(wsl.exe -d "{}" -- bash -ls)"), distro);
        // The trailing exit keeps a failed last command from reading as WSL's own.
        return ::TerminalUtils::CaptureProcessEx(commandLine, script + "exit 0\n", timeoutMs).Output;
    }

    std::string JoinQuoted(const std::vector<std::wstring>& argv, size_t from)
    {
        std::string line;
        for (auto i = from; i < argv.size(); ++i)
        {
            if (!line.empty())
            {
                line.push_back(' ');
            }
            line.append(ShefrdMove::Quote(til::u16u8(argv[i])));
        }
        return line;
    }

    // Starts a Windows command line from the pane's Linux shell.
    void LaunchWindows(ShefrdMove::Launch& launch, const std::wstring& commandline)
    {
        const auto argv = SessionResume::SplitArguments(wil::ExpandEnvironmentStringsW<std::wstring>(commandline.c_str()));
        if (argv.empty())
        {
            return;
        }
        // A bare name is looked up on PATH over there, where the script adds .exe.
        const auto bare = argv[0].find_first_of(L"\\/:") == std::wstring::npos;
        launch.WindowsProgram = til::u16u8(bare ? std::wstring{ SessionResume::BaseName(argv[0]) } : argv[0]);
        launch.Arguments = JoinQuoted(argv, 1);
    }

    // Fills in what each pane becomes. `target` is the distribution shefrd runs in.
    void Resolve(std::vector<TabPlan>& tabs, const std::wstring& target)
    {
        std::vector<SessionResume::PaneProbe> probes;
        for (const auto& tab : tabs)
        {
            for (const auto& pane : tab.Panes)
            {
                probes.push_back({ .SessionId = pane.SessionId, .RootPid = pane.RootPid, .Distro = pane.Distro, .Cwd = pane.Cwd, .IncludeRoot = true });
            }
        }
        const auto capture = SessionResume::Capture(probes, true);

        for (auto& tab : tabs)
        {
            for (auto& pane : tab.Panes)
            {
                const auto inTarget = !pane.Distro.empty() && til::equals_insensitive_ascii(pane.Distro, target);
                const auto found = std::find_if(capture.Panes.begin(), capture.Panes.end(), [&](const auto& entry) { return entry.SessionId == pane.SessionId; });

                std::string resume;
                if (std::find(capture.Unknown.begin(), capture.Unknown.end(), pane.SessionId) != capture.Unknown.end())
                {
                    pane.Result = Outcome::Unknown;
                }
                else if (found != capture.Panes.end())
                {
                    pane.Program = SessionResume::ProgramName(found->Argv);
                    pane.Pid = found->Pid;
                    pane.Working = found->Working;
                    if (SessionResume::IsMultiplexer(pane.Program))
                    {
                        pane.Result = Outcome::Stays;
                        continue;
                    }
                    // The user asked for this move, so the settings about what a
                    // restart brings back do not apply.
                    const auto plan = SessionResume::FindAgent(pane.Program) ? SessionResume::BuildPlan(*found, {}) : std::nullopt;
                    if (plan)
                    {
                        resume = til::u16u8(plan->CommandLine);
                        pane.Result = plan->ResumesAgentSession ? Outcome::Continues : Outcome::Restarts;
                    }
                    else
                    {
                        // A tab whose own command is the program, such as an
                        // ssh profile, starts again by running that command.
                        pane.Result = pane.Distro.empty() && pane.Pid == pane.RootPid ? Outcome::Restarts : Outcome::Stops;
                    }
                    if (!found->Cwd.empty())
                    {
                        pane.Cwd = found->Cwd;
                    }
                }
                // Inside WSL the shell's real directory beats what it reported.
                if (pane.Cwd.empty() || !pane.Distro.empty())
                {
                    if (const auto cwd = capture.ShellCwds.find(pane.SessionId); cwd != capture.ShellCwds.end() && !cwd->second.empty())
                    {
                        pane.Cwd = cwd->second;
                    }
                }
                pane.Directory = til::u16u8(pane.Cwd);

                if (pane.Distro.empty())
                {
                    if (resume.empty())
                    {
                        LaunchWindows(pane.Launch, pane.Commandline);
                    }
                    else
                    {
                        // BuildPlan leads with the bare program name.
                        const auto space = resume.find(' ');
                        pane.Launch.WindowsProgram = resume.substr(0, space);
                        pane.Launch.Arguments = space == std::string::npos ? std::string{} : resume.substr(space + 1);
                    }
                }
                else if (inTarget)
                {
                    // An idle shell needs nothing: the pane already is one.
                    pane.Launch.Arguments = resume;
                    pane.Launch.WaitForPid = resume.empty() ? 0 : static_cast<long>(pane.Pid);
                }
                else
                {
                    pane.Launch.WindowsProgram = "wsl";
                    pane.Launch.Arguments = "-d " + ShefrdMove::Quote(til::u16u8(pane.Distro));
                    if (!pane.Directory.empty())
                    {
                        pane.Launch.Arguments += " --cd " + ShefrdMove::Quote(pane.Directory);
                    }
                    if (!resume.empty())
                    {
                        pane.Launch.Arguments += " -- bash -lic " + ShefrdMove::Quote(resume);
                    }
                    // That path means nothing in shefrd's distribution.
                    pane.Directory.clear();
                }
            }
        }
    }

    struct SpaceChoice
    {
        winrt::hstring Id;
        winrt::hstring Label;
        bool Focused{ false };
    };

    std::vector<SpaceChoice> ParseSpaces(const std::string& text)
    {
        namespace Json = winrt::Windows::Data::Json;
        std::vector<SpaceChoice> spaces;
        Json::JsonObject json{ nullptr };
        if (Json::JsonObject::TryParse(winrt::hstring{ til::u8u16(text) }, json) && json)
        {
            const auto result = json.GetNamedObject(L"result", Json::JsonObject{});
            for (const auto& value : result.GetNamedArray(L"workspaces", Json::JsonArray{}))
            {
                if (value.ValueType() != Json::JsonValueType::Object)
                {
                    continue;
                }
                const auto space = value.GetObject();
                const auto id = space.GetNamedString(L"workspace_id", L"");
                if (!id.empty())
                {
                    spaces.push_back({ id, space.GetNamedString(L"label", id), space.GetNamedBoolean(L"focused", false) });
                }
            }
        }
        return spaces;
    }

    std::wstring Describe(const PanePlan& pane)
    {
        const std::wstring_view program{ pane.Program };
        switch (pane.Result)
        {
        case Outcome::Continues:
            return pane.Working ? RS_fmt(L"ShefrdMove_PaneWorking", program) : RS_fmt(L"ShefrdMove_PaneContinues", program);
        case Outcome::Restarts:
            return RS_fmt(L"ShefrdMove_PaneRestarts", program);
        case Outcome::Stops:
            return RS_fmt(L"ShefrdMove_PaneStops", program);
        case Outcome::Stays:
            return RS_fmt(L"ShefrdMove_PaneStays", program);
        case Outcome::Unknown:
            return std::wstring{ RS_(L"ShefrdMove_PaneUnknown") };
        default:
            return std::wstring{ RS_(L"ShefrdMove_PaneShell") };
        }
    }
}

namespace winrt::TerminalApp::implementation
{
    bool TerminalPage::ShefrdIntegrationEnabled(const CascadiaSettings& settings)
    {
        const auto map = settings ? settings.GlobalSettings().Integrations() : nullptr;
        const auto entry = map ? map.TryLookup(L"shefrd") : nullptr;
        return entry && entry.Enabled();
    }

    void TerminalPage::_HandleMoveTabToShefrd(const IInspectable& sender, const ActionEventArgs& args)
    {
        if (const auto tab{ _senderOrFocusedTab(sender) })
        {
            _moveTabsToShefrd({ *tab });
        }
        args.Handled(true);
    }

    void TerminalPage::_HandleMoveAllTabsToShefrd(const IInspectable& /*sender*/, const ActionEventArgs& args)
    {
        _moveTabsToShefrd({ begin(_tabs), end(_tabs) });
        args.Handled(true);
    }

    winrt::Windows::Foundation::IAsyncAction TerminalPage::_showShefrdMessage(winrt::hstring text)
    {
        WUXC::TextBlock body;
        body.Text(text);
        body.TextWrapping(WUX::TextWrapping::Wrap);
        body.IsTextSelectionEnabled(true);

        WUXC::ContentDialog dialog;
        dialog.Title(box_value(RS_(L"ShefrdMove_Title")));
        dialog.Content(body);
        dialog.CloseButtonText(RS_(L"ShefrdMove_Close"));
        if (const auto presenter{ _dialogPresenter.get() })
        {
            co_await presenter.ShowDialog(dialog);
        }
    }

    safe_void_coroutine TerminalPage::_moveTabsToShefrd(std::vector<winrt::TerminalApp::Tab> tabs)
    {
        if (_movingToShefrd)
        {
            co_return;
        }
        _movingToShefrd = true;

        const auto strongThis{ get_strong() };
        const auto dispatcher = Dispatcher();
        const auto running = wil::scope_exit([this]() noexcept { _movingToShefrd = false; });

        if (!ShefrdIntegrationEnabled(_settings))
        {
            co_await _showShefrdMessage(RS_(L"ShefrdMove_TurnOn"));
            co_return;
        }

        std::wstring distro;
        if (const auto values = _settings.GlobalSettings().Integrations().Lookup(L"shefrd").Values())
        {
            distro = values.TryLookup(L"distro").value_or(L"");
            std::erase(distro, L'"');
        }

        std::vector<TabPlan> plans;
        for (const auto& tab : tabs)
        {
            const auto impl = _GetTabImpl(tab);
            const auto root = impl ? impl->GetRootPane() : nullptr;
            if (!root)
            {
                continue;
            }
            TabPlan plan;
            plan.Tab = tab;
            plan.Title = tab.Title();
            root->WalkTree([&](const auto& pane) {
                const auto control = pane->GetTerminalControl();
                const auto connection = control ? control.Connection() : nullptr;
                const auto conpty = connection ? connection.try_as<ConptyConnection>() : nullptr;
                if (!conpty || connection.State() != ConnectionState::Connected)
                {
                    return;
                }
                PanePlan entry;
                entry.SessionId = ::Microsoft::Console::Utils::GuidToPlainString(connection.SessionId());
                entry.Cwd = control.WorkingDirectory();
                entry.Commandline = conpty.Commandline();
                if (const auto handle = conpty.RootProcessHandle())
                {
                    entry.RootPid = ::GetProcessId(reinterpret_cast<HANDLE>(handle));
                }
                const auto settings = control.Settings();
                entry.Distro = ::Microsoft::Console::Utils::WslDistroForCommandline(
                    entry.Commandline,
                    settings && settings.PathTranslationStyle() == winrt::Microsoft::Terminal::Control::PathTranslationStyle::WSL);
                plan.Panes.push_back(std::move(entry));
            });
            // Settings and other pages have nothing to move.
            if (!plan.Panes.empty())
            {
                plans.push_back(std::move(plan));
            }
        }
        if (plans.empty())
        {
            co_await _showShefrdMessage(RS_(L"ShefrdMove_Nothing"));
            co_return;
        }

        // Look at the panes and ask shefrd for its spaces, at the same time.
        ShefrdMove::Reply listed;
        co_await winrt::resume_background();
        try
        {
            auto listing = std::async(std::launch::async, [&] { return ShefrdMove::ParseReply(RunInWsl(distro, ShefrdMove::ListScript(), ListTimeoutMs)); });
            Resolve(plans, distro.empty() ? ::Microsoft::Console::Utils::DefaultWslDistro() : distro);
            listed = listing.get();
        }
        CATCH_LOG();
        co_await wil::resume_foreground(dispatcher);

        if (listed.SpacesJson.empty())
        {
            co_await _showShefrdMessage(listed.Missing         ? RS_(L"ShefrdMove_Missing") :
                                        listed.Error.empty() ? RS_(L"ShefrdMove_NoAnswer") :
                                                               winrt::hstring{ RS_fmt(L"ShefrdMove_Error", til::u8u16(listed.Error)) });
            co_return;
        }
        const auto spaces = ParseSpaces(listed.SpacesJson);

        // ---- ask

        const auto several = plans.size() > 1;
        WUXC::StackPanel content;
        content.Spacing(12);
        content.MinWidth(420);

        WUXC::ComboBox spaceBox;
        spaceBox.Header(box_value(RS_(L"ShefrdMove_Space")));
        spaceBox.HorizontalAlignment(WUX::HorizontalAlignment::Stretch);
        auto preselected = static_cast<int32_t>(spaces.size());
        for (size_t i = 0; i < spaces.size(); ++i)
        {
            spaceBox.Items().Append(box_value(spaces[i].Label));
            if (spaces[i].Focused)
            {
                preselected = static_cast<int32_t>(i);
            }
        }
        spaceBox.Items().Append(box_value(RS_(L"ShefrdMove_NewSpace")));
        content.Children().Append(spaceBox);

        WUXC::TextBox nameBox;
        nameBox.Header(box_value(RS_(L"ShefrdMove_SpaceName")));
        nameBox.Text(L"Mullion");
        content.Children().Append(nameBox);

        const auto newSpaceIndex = static_cast<int32_t>(spaces.size());
        spaceBox.SelectionChanged([weakName = winrt::make_weak(nameBox), newSpaceIndex](const auto& sender, const auto&) {
            if (const auto name = weakName.get())
            {
                const auto isNew = sender.template as<WUXC::ComboBox>().SelectedIndex() == newSpaceIndex;
                name.Visibility(isNew ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
            }
        });
        nameBox.Visibility(preselected == newSpaceIndex ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        spaceBox.SelectedIndex(preselected);

        WUXC::ComboBox arrangeBox;
        if (several)
        {
            arrangeBox.Header(box_value(RS_(L"ShefrdMove_Arrange")));
            arrangeBox.HorizontalAlignment(WUX::HorizontalAlignment::Stretch);
            arrangeBox.Items().Append(box_value(RS_(L"ShefrdMove_OneTab")));
            arrangeBox.Items().Append(box_value(RS_(L"ShefrdMove_TabEach")));
            arrangeBox.SelectedIndex(0);
            content.Children().Append(arrangeBox);
        }

        WUXC::ContentDialog dialog;
        WUXC::StackPanel rows;
        std::vector<WUXC::CheckBox> checks;
        const auto weakDialog = winrt::make_weak(dialog);
        const auto weakRows = winrt::make_weak(rows);
        const auto update = [weakDialog, weakRows](const auto&, const auto&) {
            const auto panel = weakRows.get();
            const auto owner = weakDialog.get();
            if (!panel || !owner)
            {
                return;
            }
            auto any = false;
            for (const auto& child : panel.Children())
            {
                const auto check = child.try_as<WUXC::CheckBox>();
                any = any || (check && check.IsChecked() && check.IsChecked().Value());
            }
            owner.IsPrimaryButtonEnabled(any);
        };
        for (const auto& plan : plans)
        {
            std::wstring note;
            for (const auto& pane : plan.Panes)
            {
                note.append(note.empty() ? L"" : L" + ").append(Describe(pane));
            }

            WUXC::TextBlock title;
            title.Text(plan.Title);
            title.TextTrimming(WUX::TextTrimming::CharacterEllipsis);
            title.MaxWidth(260);
            WUXC::TextBlock detail;
            detail.Text(note);
            detail.Opacity(0.7);
            detail.TextTrimming(WUX::TextTrimming::CharacterEllipsis);
            WUXC::StackPanel row;
            row.Orientation(WUXC::Orientation::Horizontal);
            row.Spacing(8);
            row.Children().Append(title);
            row.Children().Append(detail);

            const auto movable = plan.Movable();
            WUXC::CheckBox check;
            check.Content(row);
            check.IsEnabled(movable);
            // One tab was picked by hand. Of many, only those that lose nothing.
            check.IsChecked(movable && (!several || plan.Safe()));
            const winrt::hstring full{ plan.Title + L"\n" + note + L"\n" + plan.Panes[0].Cwd };
            WUXC::ToolTipService::SetToolTip(check, box_value(full));
            WUX::Automation::AutomationProperties::SetName(check, winrt::hstring{ plan.Title + L", " + note });
            check.Checked(update);
            check.Unchecked(update);
            rows.Children().Append(check);
            checks.push_back(check);
        }
        WUXC::ScrollViewer scroller;
        scroller.MaxHeight(260);
        scroller.VerticalScrollBarVisibility(WUXC::ScrollBarVisibility::Auto);
        scroller.Content(rows);
        content.Children().Append(scroller);

        WUXC::TextBlock footnote;
        footnote.Text(RS_(L"ShefrdMove_Footnote"));
        footnote.TextWrapping(WUX::TextWrapping::Wrap);
        footnote.Opacity(0.7);
        footnote.FontSize(12);
        content.Children().Append(footnote);

        dialog.Title(box_value(RS_(L"ShefrdMove_Title")));
        dialog.Content(content);
        dialog.PrimaryButtonText(RS_(L"ShefrdMove_Move"));
        dialog.CloseButtonText(RS_(L"ShefrdMove_Cancel"));
        dialog.DefaultButton(WUXC::ContentDialogButton::Primary);
        update(nullptr, nullptr);

        auto answer = WUXC::ContentDialogResult::None;
        if (const auto presenter{ _dialogPresenter.get() })
        {
            answer = co_await presenter.ShowDialog(dialog);
        }
        if (answer != WUXC::ContentDialogResult::Primary)
        {
            co_return;
        }

        // ---- make the panes

        std::vector<TabPlan> chosen;
        for (size_t i = 0; i < plans.size(); ++i)
        {
            if (checks[i].IsChecked() && checks[i].IsChecked().Value())
            {
                chosen.push_back(std::move(plans[i]));
            }
        }
        const auto oneTab = several && chosen.size() > 1 && arrangeBox.SelectedIndex() == 0;
        const auto spaceIndex = spaceBox.SelectedIndex();
        const auto spaceId = spaceIndex >= 0 && spaceIndex < newSpaceIndex ? til::u16u8(spaces[static_cast<size_t>(spaceIndex)].Id) : std::string{};
        const auto spaceName = ShefrdMove::Label(til::u16u8(nameBox.Text()));

        std::vector<ShefrdMove::Tab> wanted;
        size_t paneCount = 0;
        for (auto& plan : chosen)
        {
            if (wanted.empty() || !oneTab)
            {
                wanted.push_back({ oneTab ? std::string{ "Mullion" } : ShefrdMove::Label(til::u16u8(plan.Title)), {} });
            }
            for (auto& pane : plan.Panes)
            {
                wanted.back().Panes.push_back({ pane.Directory });
                pane.Launch.Pane = paneCount++;
            }
        }

        ShefrdMove::Reply prepared;
        co_await winrt::resume_background();
        try
        {
            prepared = ShefrdMove::ParseReply(RunInWsl(distro, ShefrdMove::PrepareScript(spaceId, spaceName, wanted), PrepareTimeoutMs));
        }
        CATCH_LOG();
        co_await wil::resume_foreground(dispatcher);

        if (!prepared.Done || prepared.Panes.size() != paneCount)
        {
            // Nothing has been closed.
            co_await _showShefrdMessage(prepared.Error.empty() ? RS_(L"ShefrdMove_NoAnswer") :
                                                                 winrt::hstring{ RS_fmt(L"ShefrdMove_Error", til::u8u16(prepared.Error)) });
            co_return;
        }

        // ---- close the tabs here

        // Closing the last tab closes the window, and this with it, before the
        // sessions are started. Show shefrd in its place.
        if (chosen.size() >= _tabs.Size())
        {
            NewTerminalArgs newArgs;
            newArgs.Commandline(distro.empty() ? winrt::hstring{ L"wsl.exe --cd ~ -- bash -lic shefrd" } :
                                                 winrt::hstring{ fmt::format(FMT_COMPILE(LR"(wsl.exe -d "{}" --cd ~ -- bash -lic shefrd)"), distro) });
            newArgs.TabTitle(L"shefrd");
            if (FAILED_LOG(_OpenNewTab(newArgs)))
            {
                co_return;
            }
        }

        struct Leaving
        {
            std::wstring Title;
            ShefrdMove::Launch Launch;
            wil::unique_handle Process;
            bool Exited{ true };
        };
        std::vector<Leaving> leaving;
        for (auto& plan : chosen)
        {
            std::vector<Leaving> mine;
            for (auto& pane : plan.Panes)
            {
                Leaving item{ plan.Title, std::move(pane.Launch), {}, true };
                if (pane.Distro.empty() && pane.Pid != 0)
                {
                    item.Process.reset(OpenProcess(SYNCHRONIZE, FALSE, pane.Pid));
                }
                mine.push_back(std::move(item));
            }

            winrt::Windows::Foundation::IAsyncAction closing{ nullptr };
            {
                ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"tabMenu", .detail = L"Move to shefrd" } };
                closing = _HandleCloseTabRequested(plan.Tab, /*skipConfirmClose*/ true);
            }
            co_await closing;

            // A read-only tab asks first, and the answer can be no.
            if (!_GetTabIndex(plan.Tab))
            {
                std::move(mine.begin(), mine.end(), std::back_inserter(leaving));
            }
            plan.Tab = nullptr;
        }

        // ---- start the sessions there

        std::vector<size_t> started;
        co_await winrt::resume_background();
        try
        {
            const auto deadline = GetTickCount64() + ExitTimeoutMs;
            std::vector<ShefrdMove::Launch> launches;
            for (auto& item : leaving)
            {
                if (item.Process)
                {
                    const auto now = GetTickCount64();
                    item.Exited = WaitForSingleObject(item.Process.get(), now < deadline ? static_cast<DWORD>(deadline - now) : 0) == WAIT_OBJECT_0;
                }
                if (item.Exited)
                {
                    launches.push_back(item.Launch);
                }
            }
            started = ShefrdMove::ParseReply(RunInWsl(distro, ShefrdMove::LaunchScript(prepared.Panes, launches), LaunchTimeoutMs)).Started;
        }
        CATCH_LOG();
        co_await wil::resume_foreground(dispatcher);

        std::wstring failed;
        for (const auto& item : leaving)
        {
            const auto nothingToStart = item.Launch.WindowsProgram.empty() && item.Launch.Arguments.empty();
            if (!nothingToStart && std::find(started.begin(), started.end(), item.Launch.Pane) == started.end())
            {
                failed.append(L"\n\n").append(item.Title).append(L"\n").append(til::u8u16(item.Launch.WindowsProgram + " " + item.Launch.Arguments));
            }
        }
        if (!failed.empty())
        {
            co_await _showShefrdMessage(winrt::hstring{ RS_fmt(L"ShefrdMove_NotStarted", failed) });
        }
    }
}
