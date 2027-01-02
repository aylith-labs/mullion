// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// A small file that says how Mullion is doing, for the time when it can't say so itself. Mullion
// writes it when it starts, and the keeper adds how it ended. From that the next start knows
// whether there was a crash, whether the Settings are to blame, and whether to start again at all.

#pragma once

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <wil/resource.h>

namespace Mullion::RunRecord
{
    // Two crashes within this time, and Mullion doesn't start by itself again.
    inline constexpr int64_t SecondsBetweenCrashes{ 60 };

    // Starts a Mullion that shows the Settings and nothing else, next to the one with the
    // terminals. That's for a build in which the Settings have ended the whole of it before.
    inline constexpr std::wstring_view SettingsOnlyArgument{ L"--settings-only" };

    struct Run
    {
        uint32_t processId = 0;
        int64_t started = 0; // Unix seconds, like all times here
        std::string commit; // ...of the build
        bool settings = false; // They are being opened, or what the user looks at
        bool settingsApart = false; // They have ended this build before
        int64_t crashBefore = 0; // When the run before this one crashed, if it did
        bool leaving = false; // The user has closed it
        std::optional<uint32_t> exitCode;
        int64_t ended = 0;
        // Programs that the keeper has ended since, because no window took them back: the names of
        // the first few, in UTF-8, and how many there were.
        std::vector<std::string> programsEnded;
        uint32_t programsEndedCount = 0;

        void AddEnded(const std::wstring_view name)
        {
            programsEndedCount++;
            if (programsEnded.size() >= 3)
            {
                return;
            }
            const auto length = static_cast<int>(std::min<size_t>(name.size(), 60));
            std::string text(static_cast<size_t>(length) * 3, '\0');
            text.resize(static_cast<size_t>(length ? WideCharToMultiByte(CP_UTF8, 0, name.data(), length, text.data(), static_cast<int>(text.size()), nullptr, nullptr) : 0));
            std::ranges::replace_if(text, [](const char ch) { return ch >= 0 && ch < ' '; }, ' ');
            programsEnded.push_back(text.empty() ? std::string{ "?" } : std::move(text));
        }
    };

    inline int64_t Now()
    {
        return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    inline std::string Serialize(const Run& run)
    {
        std::string text;
        const auto add = [&](const std::string_view name, const std::string_view value) {
            text.append(name).append("=").append(value).append("\n");
        };
        add("processId", std::to_string(run.processId));
        add("started", std::to_string(run.started));
        add("commit", run.commit);
        add("settings", run.settings ? "1" : "0");
        add("settingsApart", run.settingsApart ? "1" : "0");
        add("crashBefore", std::to_string(run.crashBefore));
        add("leaving", run.leaving ? "1" : "0");
        if (run.exitCode)
        {
            add("exitCode", std::to_string(*run.exitCode));
            add("ended", std::to_string(run.ended));
        }
        for (const auto& name : run.programsEnded)
        {
            add("programEnded", name);
        }
        if (run.programsEndedCount)
        {
            add("programsEnded", std::to_string(run.programsEndedCount));
        }
        return text;
    }

    inline std::optional<Run> Parse(std::string_view text)
    {
        Run run;
        const auto number = [](const std::string_view value, auto& result) {
            std::from_chars(value.data(), value.data() + value.size(), result);
        };
        while (!text.empty())
        {
            const auto length = std::min(text.find('\n'), text.size());
            auto line = text.substr(0, length);
            text.remove_prefix(std::min(length + 1, text.size()));
            if (line.ends_with('\r'))
            {
                line.remove_suffix(1);
            }
            const auto equals = line.find('=');
            if (equals == std::string_view::npos)
            {
                continue;
            }
            const auto name = line.substr(0, equals);
            const auto value = line.substr(equals + 1);
            if (name == "processId")
            {
                number(value, run.processId);
            }
            else if (name == "started")
            {
                number(value, run.started);
            }
            else if (name == "commit")
            {
                run.commit = value;
            }
            else if (name == "settings")
            {
                run.settings = value == "1";
            }
            else if (name == "settingsApart")
            {
                run.settingsApart = value == "1";
            }
            else if (name == "crashBefore")
            {
                number(value, run.crashBefore);
            }
            else if (name == "leaving")
            {
                run.leaving = value == "1";
            }
            else if (name == "exitCode")
            {
                uint32_t code = 0;
                number(value, code);
                run.exitCode = code;
            }
            else if (name == "ended")
            {
                number(value, run.ended);
            }
            else if (name == "programEnded")
            {
                run.programsEnded.emplace_back(value);
            }
            else if (name == "programsEnded")
            {
                number(value, run.programsEndedCount);
            }
        }
        return run.processId ? std::optional{ std::move(run) } : std::nullopt;
    }

    inline std::optional<Run> Read(const std::wstring& path)
    {
        const wil::unique_hfile file{ CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        char text[4096];
        DWORD length = 0;
        if (!file || !ReadFile(file.get(), &text[0], sizeof(text), &length, nullptr))
        {
            return std::nullopt;
        }
        return Parse({ &text[0], length });
    }

    // Never half of it: a crash can come at any time.
    inline bool Write(const std::wstring& path, const Run& run)
    {
        const auto temporary = path + L".tmp";
        {
            const auto text = Serialize(run);
            const wil::unique_hfile file{ CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) };
            DWORD written = 0;
            if (!file || !WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr) || written != text.size())
            {
                return false;
            }
        }
        return MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    }

    // Windows ends a process that crashes with the code of its exception: an error, or a
    // breakpoint that nobody caught. Somebody who ends it in the Task Manager doesn't want it back.
    inline constexpr bool IsCrash(const uint32_t exitCode) noexcept
    {
        switch (exitCode)
        {
        case 0xFFFFFFFF: // Stop-Process, and many others
        case 0xC000013A: // Ctrl+C
        case 0xC0000142: // Started while Windows was shutting down
            return false;
        case 0x80000003: // A breakpoint
        case 0xE06D7363: // A C++ exception
            return true;
        default:
            return (exitCode & 0xF0000000) == 0xC0000000;
        }
    }

    // What Windows wrote into its event log.
    struct CrashEvent
    {
        std::wstring program;
        std::wstring module;
        uint32_t exception = 0;
        uint64_t offset = 0;
        uint32_t processId = 0;
    };

    // Takes an event 1000 of "Application Error". Older versions of Windows don't name its values,
    // but their order is the same.
    inline std::optional<CrashEvent> ParseCrashEvent(const std::wstring_view xml)
    {
        std::vector<std::wstring> values;
        for (size_t position = xml.find(L"<EventData>"); position != std::wstring_view::npos;)
        {
            position = xml.find(L"<Data", position);
            const auto begin = xml.find(L'>', position);
            if (position == std::wstring_view::npos || begin == std::wstring_view::npos)
            {
                break;
            }
            if (xml[begin - 1] == L'/')
            {
                values.emplace_back();
                position = begin;
                continue;
            }
            const auto end = xml.find(L"</Data>", begin);
            if (end == std::wstring_view::npos)
            {
                break;
            }
            values.emplace_back(xml.substr(begin + 1, end - begin - 1));
            position = end;
        }
        if (values.size() < 9)
        {
            return std::nullopt;
        }
        const auto hex = [](const std::wstring& value) { return std::wcstoull(value.c_str(), nullptr, 16); };
        return CrashEvent{
            .program = values[0],
            .module = values[3],
            .exception = static_cast<uint32_t>(hex(values[6])),
            .offset = hex(values[7]),
            .processId = static_cast<uint32_t>(hex(values[8])),
        };
    }

    struct Verdict
    {
        bool crashed = false;
        bool twice = false; // ...in a short time
        bool settingsToBlame = false;
        // The keeper has its programs, and they need their windows back. That's so whatever is to
        // be restored after a clean end, and also if somebody has killed it.
        bool leftPrograms = false;
    };

    inline Verdict Judge(const Run& last, const std::optional<CrashEvent>& event)
    {
        Verdict verdict;
        // A clean end is never a crash, whatever else has happened to have the same number.
        verdict.crashed = last.exitCode ? IsCrash(*last.exitCode) : event.has_value();
        if (verdict.crashed)
        {
            verdict.twice = last.crashBefore != 0 && last.ended - last.crashBefore < SecondsBetweenCrashes;
            verdict.settingsToBlame = last.settings || (event && event->module == L"Microsoft.Terminal.Settings.Editor.dll");
        }
        verdict.leftPrograms = last.exitCode && *last.exitCode != 0 && !last.leaving;
        return verdict;
    }

    // The record of a new run that comes after this one.
    inline Run Next(const std::optional<Run>& last, const Verdict& verdict, const uint32_t processId, const std::string_view commit, const int64_t now)
    {
        Run run{ .processId = processId, .started = now, .commit = std::string{ commit } };
        if (last)
        {
            // Another build may have it fixed.
            run.settingsApart = last->commit == commit && (last->settingsApart || verdict.settingsToBlame);
            run.crashBefore = verdict.crashed ? last->ended : 0;
        }
        return run;
    }

    // For the keeper, which has just added how it ended.
    inline bool MayStartAgain(const Run& run)
    {
        const auto verdict = Judge(run, std::nullopt);
        return verdict.crashed && !verdict.twice && !run.leaving;
    }
}
