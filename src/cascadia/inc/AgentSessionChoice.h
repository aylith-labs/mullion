// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which conversation a running Claude Code has open, when it has not recorded
// that itself (see ClaudeRecordOf in PaneSessionCapture.cpp): what its command
// line says, or the only one it can be. Never the most likely one. Opening the
// wrong conversation is worse than opening none, because two panes can then
// work in the same one.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace AgentSessionChoice
{
    // Ids are GUIDs. --resume also takes a name or words to search for, and
    // those do not say which conversation came of it.
    inline bool IsSessionId(std::wstring_view text) noexcept
    {
        if (text.size() != 36)
        {
            return false;
        }
        for (size_t i = 0; i < text.size(); ++i)
        {
            const auto ch = text[i];
            const auto dash = i == 8 || i == 13 || i == 18 || i == 23;
            const auto hex = (ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F');
            if (dash ? ch != L'-' : !hex)
            {
                return false;
            }
        }
        return true;
    }

    // `claude doctor` and the like: one bare word right after the program.
    inline bool IsSubcommand(const std::vector<std::wstring>& argv) noexcept
    {
        return argv.size() > 1 && !argv[1].empty() && argv[1].front() != L'-' &&
               std::ranges::all_of(argv[1], [](const auto ch) { return (ch >= L'a' && ch <= L'z') || ch == L'-'; });
    }

    inline bool Forks(const std::vector<std::wstring>& argv) noexcept
    {
        return std::ranges::find(argv, std::wstring_view{ L"--fork-session" }) != argv.end();
    }

    // The conversation the command line names. A fork is a new conversation
    // that only starts out like the one it resumes.
    inline std::wstring FromArguments(const std::vector<std::wstring>& argv)
    {
        const auto valueOf = [&](const std::wstring_view flag) -> std::wstring {
            for (size_t i = 1; i < argv.size(); ++i)
            {
                const std::wstring_view arg{ argv[i] };
                auto value = arg == flag && i + 1 < argv.size() ? std::wstring_view{ argv[i + 1] } : std::wstring_view{};
                if (arg.size() > flag.size() && arg.starts_with(flag) && arg[flag.size()] == L'=')
                {
                    value = arg.substr(flag.size() + 1);
                }
                if (IsSessionId(value))
                {
                    return std::wstring{ value };
                }
            }
            return {};
        };

        auto id = valueOf(L"--session-id");
        if (id.empty() && !Forks(argv))
        {
            id = valueOf(L"--resume");
            if (id.empty())
            {
                id = valueOf(L"-r");
            }
        }
        return id;
    }

    struct Transcript
    {
        uint64_t Written{}; // a FILETIME
        std::wstring Id;
    };

    // The one conversation of a folder that a process can have open: written
    // since it started, and not one that belongs to another process. Empty when
    // there is none, or more than one.
    inline std::wstring OnlyOne(const std::vector<Transcript>& transcripts, uint64_t startedAt, const std::vector<std::wstring>& taken)
    {
        if (startedAt == 0)
        {
            return {};
        }
        std::wstring only;
        for (const auto& transcript : transcripts)
        {
            if (transcript.Written < startedAt || std::ranges::find(taken, transcript.Id) != taken.end())
            {
                continue;
            }
            if (!only.empty())
            {
                return {};
            }
            only = transcript.Id;
        }
        return only;
    }
}
