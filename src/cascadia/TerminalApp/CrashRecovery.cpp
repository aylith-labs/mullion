// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "CrashRecovery.h"
#include "AppLogic.h"
#include "BuildInfo.h"
#include "../inc/RunRecord.h"
#include "../../types/inc/utils.hpp"

#include <ActivityLog.h>
#include <LibraryResources.h>
#include <WtExeUtils.h>

#include <appmodel.h>
#include <winevt.h>

using namespace winrt::Microsoft::Terminal::Settings::Model;
namespace RunRecord = ::Mullion::RunRecord;
namespace AL = ::Microsoft::Terminal::ActivityLog;

namespace
{
    // All of this belongs to the UI thread.
    std::wstring s_path; // Empty before Start and after End
    RunRecord::Run s_run;
    bool s_restoresWindows = false;
    int64_t s_endedAt = 0;
    bool s_withoutSettings = false;
    bool s_settingsOnly = false;
    std::optional<winrt::hstring> s_note;
    std::weak_ptr<void> s_settingsInFront;

    struct InFront
    {
        InFront()
        {
            _write(true);
        }
        InFront(const InFront&) = delete;
        InFront& operator=(const InFront&) = delete;
        ~InFront()
        {
            try
            {
                _write(false);
            }
            CATCH_LOG()
        }

    private:
        static void _write(const bool inFront)
        {
            s_run.settings = inFront;
            if (!s_path.empty())
            {
                RunRecord::Write(s_path, s_run);
            }
        }
    };

    std::wstring program()
    {
        return wil::GetModuleFileNameW<std::wstring>(nullptr);
    }

    // What the keeper has to start. A package can't be started by the path of its program. Its alias
    // is started like any program, with the rights that the keeper has. The user can turn that off,
    // and then the shell starts the package.
    std::wstring whatToStart()
    {
        if (IsPackaged() && GetFileAttributesW(GetWtExePath().c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            return GetWtExePath();
        }
        wchar_t id[APPLICATION_USER_MODEL_ID_MAX_LENGTH]{};
        auto length = gsl::narrow_cast<UINT32>(std::size(id));
        if (GetCurrentApplicationUserModelId(&length, &id[0]) == ERROR_SUCCESS)
        {
            return fmt::format(FMT_COMPILE(L"shell:AppsFolder\\{}"), &id[0]);
        }
        return program();
    }

    // What Windows wrote down about it. It does so before the process is gone.
    std::optional<RunRecord::CrashEvent> findEvent(const RunRecord::Run& run) noexcept
    try
    {
        const wil::unique_hmodule library{ LoadLibraryExW(L"wevtapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) };
        THROW_LAST_ERROR_IF(!library);
        const auto evtQuery = GetProcAddressByFunctionDeclaration(library.get(), EvtQuery);
        const auto evtNext = GetProcAddressByFunctionDeclaration(library.get(), EvtNext);
        const auto evtRender = GetProcAddressByFunctionDeclaration(library.get(), EvtRender);
        const auto evtClose = GetProcAddressByFunctionDeclaration(library.get(), EvtClose);
        THROW_HR_IF(E_NOINTERFACE, !evtQuery || !evtNext || !evtRender || !evtClose);

        const auto milliseconds = (std::max<int64_t>(RunRecord::Now() - run.started, 0) + 60) * 1000;
        const auto query = fmt::format(FMT_COMPILE(L"*[System[Provider[@Name='Application Error'] and EventID=1000 and TimeCreated[timediff(@SystemTime) <= {}]]]"), milliseconds);
        const auto results = evtQuery(nullptr, L"Application", query.c_str(), EvtQueryChannelPath | EvtQueryReverseDirection);
        THROW_LAST_ERROR_IF(!results);
        const auto closeResults = wil::scope_exit([&]() noexcept { evtClose(results); });

        const auto name = std::filesystem::path{ program() }.filename().native();
        std::wstring xml;
        // Other programs crash as well, but not this often.
        for (auto i = 0; i < 50; ++i)
        {
            EVT_HANDLE event = nullptr;
            DWORD count = 0;
            if (!evtNext(results, 1, &event, 1000, 0, &count) || count == 0)
            {
                break;
            }
            const auto closeEvent = wil::scope_exit([&]() noexcept { evtClose(event); });

            DWORD used = 0;
            DWORD properties = 0;
            evtRender(nullptr, event, EvtRenderEventXml, 0, nullptr, &used, &properties);
            xml.resize(used / sizeof(wchar_t) + 1);
            if (!evtRender(nullptr, event, EvtRenderEventXml, gsl::narrow_cast<DWORD>(xml.size() * sizeof(wchar_t)), xml.data(), &used, &properties))
            {
                continue;
            }
            auto crash = RunRecord::ParseCrashEvent(xml);
            if (crash && crash->processId == run.processId && til::compare_ordinal_insensitive(crash->program, name) == 0)
            {
                return crash;
            }
        }
        return std::nullopt;
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return std::nullopt;
    }

    // The place where Windows puts dumps when it was told to keep them.
    std::wstring findDump(const uint32_t processId)
    {
        const auto folder = wil::TryGetEnvironmentVariableW<std::wstring>(L"LOCALAPPDATA");
        if (folder.empty())
        {
            return {};
        }
        const auto name = std::filesystem::path{ program() }.filename().native();
        auto path = std::filesystem::path{ folder } / L"CrashDumps" / fmt::format(FMT_COMPILE(L"{}.{}.dmp"), name, processId);
        std::error_code error;
        return std::filesystem::exists(path, error) ? path.native() : std::wstring{};
    }

    void record(const uint32_t processId, std::wstring reason, const std::optional<uint32_t> exitCode, const std::optional<RunRecord::CrashEvent>& event, const std::string& commit) noexcept
    try
    {
        if (event)
        {
            fmt::format_to(std::back_inserter(reason), FMT_COMPILE(L": exception {:#010x} in {} at {:#x}"), event->exception, event->module, event->offset);
        }
        fmt::format_to(std::back_inserter(reason), FMT_COMPILE(L"; build {}"), til::u8u16(commit));
        if (const auto dump = findDump(processId); !dump.empty())
        {
            reason.append(L"; dump ").append(dump);
        }
        AL::Record({
            .kind = AL::Kind::AppCrash,
            .exe = program(),
            .pid = processId,
            .reason = std::move(reason),
            .exitCode = exitCode,
        });
    }
    CATCH_LOG()

    // Windows can take longer to write down what happened than the keeper to start us again.
    safe_void_coroutine recordSoon(const RunRecord::Run run, std::wstring reason, std::optional<RunRecord::CrashEvent> event)
    {
        co_await winrt::resume_background();
        for (auto i = 0; i < 10 && !event; ++i)
        {
            if (i != 0)
            {
                co_await winrt::resume_after(std::chrono::milliseconds{ 500 });
            }
            event = findEvent(run);
        }
        record(run.processId, std::move(reason), run.exitCode, event, run.commit);
    }

    void describe(const RunRecord::Run& last, const RunRecord::Verdict& verdict)
    {
        std::wstring note;
        const auto add = [&](const std::wstring_view sentence) {
            if (!note.empty())
            {
                note.append(L" ");
            }
            note.append(sentence);
        };
        const auto appLogic = winrt::TerminalApp::implementation::AppLogic::Current();
        const auto layouts = ApplicationState::SharedInstance().PersistedWindowLayouts();
        if (last.programsEndedCount)
        {
            std::wstring names;
            for (const auto& name : last.programsEnded)
            {
                names.append(names.empty() ? L"" : L", ").append(til::u8u16(name));
            }
            add(last.programsEndedCount > last.programsEnded.size() ? RS_fmt(L"CrashNoteMoreProgramsEnded", names, last.programsEndedCount - last.programsEnded.size()) : RS_fmt(L"CrashNoteProgramsEnded", names));
        }
        else if (verdict.leftPrograms && layouts && layouts.Size() > 0)
        {
            add(RS_(L"CrashNoteProgramsRunning"));
        }
        else if (appLogic && appLogic->Settings().GlobalSettings().ShouldUsePersistedLayout() && layouts && layouts.Size() > 0)
        {
            add(RS_(L"CrashNoteRestored"));
        }
        if (verdict.settingsToBlame)
        {
            add(RS_(L"CrashNoteSettings"));
        }
        s_note = winrt::hstring{ note };
    }
}

void TerminalApp::CrashRecovery::Start(const bool elevated)
try
{
    const std::filesystem::path directory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
    s_path = (directory / (elevated ? L"elevated-last-run.txt" : L"last-run.txt")).native();

    auto last = RunRecord::Read(s_path);
    RunRecord::Verdict verdict;
    if (last)
    {
        std::optional<RunRecord::CrashEvent> event;
        if (!last->exitCode || RunRecord::IsCrash(*last->exitCode))
        {
            event = findEvent(*last);
        }
        if (!last->exitCode)
        {
            // The keeper wasn't there to see it.
            last->ended = RunRecord::Now();
        }
        verdict = RunRecord::Judge(*last, event);
        s_restoresWindows = verdict.leftPrograms;
        s_endedAt = last->ended;
        if (verdict.crashed)
        {
            std::wstring reason{ verdict.settingsToBlame ? L"Mullion crashed while the Settings were open" : L"Mullion crashed" };
            if (last->programsEndedCount)
            {
                fmt::format_to(std::back_inserter(reason), FMT_COMPILE(L", and {} of its programs were ended after a day without a window"), last->programsEndedCount);
            }
            recordSoon(*last, std::move(reason), event);
            describe(*last, verdict);
        }
    }

    s_run = RunRecord::Next(last, verdict, GetCurrentProcessId(), til::u16u8(std::wstring_view{ TerminalApp::BuildInfo::Commit() }), RunRecord::Now());
    s_withoutSettings = verdict.twice || s_run.settingsApart;
    if (RunRecord::Write(s_path, s_run) && !elevated)
    {
        winrt::Microsoft::Terminal::TerminalConnection::ConptyConnection::StartAgainAfterCrash(winrt::hstring{ s_path }, winrt::hstring{ whatToStart() });
    }
}
CATCH_LOG()

void TerminalApp::CrashRecovery::Leave() noexcept
try
{
    if (!s_path.empty())
    {
        s_run.leaving = true;
        RunRecord::Write(s_path, s_run);
    }
}
CATCH_LOG()

void TerminalApp::CrashRecovery::End() noexcept
try
{
    if (const auto path = std::exchange(s_path, {}); !path.empty())
    {
        s_run.exitCode = 0;
        s_run.ended = RunRecord::Now();
        RunRecord::Write(path, s_run);
    }
}
CATCH_LOG()

bool TerminalApp::CrashRecovery::RestoresWindows() noexcept
{
    return s_restoresWindows;
}

int64_t TerminalApp::CrashRecovery::EndedAt() noexcept
{
    return s_endedAt;
}

bool TerminalApp::CrashRecovery::WithoutSettings() noexcept
{
    return s_withoutSettings;
}

// A layout is a list of actions. Tabs with nothing but Settings have one of their own, and the
// index of the tab that was open counts them.
void TerminalApp::CrashRecovery::LeaveOutSettings(std::vector<ActionAndArgs>& actions)
{
    const auto isSettings = [](const INewContentArgs& content) { return content && content.Type() == L"settings"; };

    std::vector<ActionAndArgs> kept;
    std::vector<uint32_t> removed;
    uint32_t tabs = 0;
    auto afterSettings = false;
    for (auto& action : actions)
    {
        const auto wasAfterSettings = std::exchange(afterSettings, false);
        switch (action.Action())
        {
        case ShortcutAction::OpenSettings:
            removed.push_back(tabs++);
            afterSettings = true;
            continue;
        case ShortcutAction::ToggleTabPinned:
            if (wasAfterSettings)
            {
                continue;
            }
            break;
        case ShortcutAction::NewTab:
            tabs++;
            // Next to other panes. They need something in its place.
            if (const auto args = action.Args().try_as<NewTabArgs>(); args && isSettings(args.ContentArgs()))
            {
                action.Args(NewTabArgs{ NewTerminalArgs{} });
            }
            break;
        case ShortcutAction::SplitPane:
            if (const auto args = action.Args().try_as<SplitPaneArgs>(); args && isSettings(args.ContentArgs()))
            {
                action.Args(SplitPaneArgs{ args.SplitMode(), args.SplitDirection(), args.SplitSize(), NewTerminalArgs{} });
            }
            break;
        case ShortcutAction::SwitchToTab:
            if (const auto args = action.Args().try_as<SwitchToTabArgs>(); args && !removed.empty())
            {
                const auto before = gsl::narrow_cast<uint32_t>(std::ranges::count_if(removed, [&](const auto index) { return index < args.TabIndex(); }));
                const auto left = tabs - gsl::narrow_cast<uint32_t>(removed.size());
                action.Args(SwitchToTabArgs{ std::min(args.TabIndex() - before, left ? left - 1 : 0) });
            }
            break;
        default:
            break;
        }
        kept.emplace_back(std::move(action));
    }

    if (!removed.empty() && tabs == removed.size())
    {
        // There was nothing else, and a window needs a tab.
        kept.emplace(kept.begin(), ShortcutAction::NewTab, NewTabArgs{ NewTerminalArgs{} });
    }
    actions = std::move(kept);
}

std::optional<winrt::hstring> TerminalApp::CrashRecovery::TakeNote() noexcept
{
    return std::exchange(s_note, std::nullopt);
}

std::shared_ptr<void> TerminalApp::CrashRecovery::SettingsInFront() noexcept
try
{
    auto inFront = s_settingsInFront.lock();
    if (!inFront)
    {
        inFront = std::make_shared<InFront>();
        s_settingsInFront = inFront;
    }
    return inFront;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return nullptr;
}

bool TerminalApp::CrashRecovery::SettingsApart() noexcept
{
    return s_run.settingsApart && !s_settingsOnly;
}

void TerminalApp::CrashRecovery::SettingsCrashed(const uint32_t processId, const uint32_t exitCode)
{
    RunRecord::Run run{ .processId = processId, .started = RunRecord::Now() };
    run.exitCode = exitCode;
    run.commit = til::u16u8(std::wstring_view{ TerminalApp::BuildInfo::Commit() });
    recordSoon(run, L"the Settings crashed, in a process of their own", std::nullopt);
}

bool TerminalApp::CrashRecovery::IsSettingsOnly() noexcept
{
    return s_settingsOnly;
}

void TerminalApp::CrashRecovery::SettingsOnly() noexcept
{
    s_settingsOnly = true;
}
