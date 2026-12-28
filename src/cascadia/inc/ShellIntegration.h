// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Starting a shell with Mullion's shell integration (src/cascadia/ShellIntegration).
//
// A command line is only changed when it starts a shell that we know and does
// nothing else: one with a command of its own, a script or an option that isn't
// listed here runs exactly as it is written.

#pragma once

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ShellIntegration
{
    inline constexpr std::wstring_view FolderVariable{ L"MULLION_SHELL_INTEGRATION" };

    struct Launch
    {
        std::wstring Commandline;
        std::vector<std::pair<std::wstring, std::wstring>> Environment;
        // FolderVariable has to reach a WSL distribution, as a path there.
        bool Wsl{ false };
    };

    namespace details
    {
        inline std::wstring Lower(std::wstring_view text)
        {
            std::wstring out{ text };
            for (auto& ch : out)
            {
                ch = ch >= L'A' && ch <= L'Z' ? static_cast<wchar_t>(ch | 0x20) : ch;
            }
            return out;
        }

        // What a word is without its quotes, and where the next one starts.
        inline std::pair<std::wstring, size_t> Word(std::wstring_view text, size_t at)
        {
            std::wstring word;
            auto quoted = false;
            for (; at < text.size() && (quoted || (text[at] != L' ' && text[at] != L'\t')); ++at)
            {
                if (text[at] == L'"')
                {
                    quoted = !quoted;
                }
                else
                {
                    word.push_back(text[at]);
                }
            }
            while (at < text.size() && (text[at] == L' ' || text[at] == L'\t'))
            {
                ++at;
            }
            return { std::move(word), at };
        }
    }

    // Method Description:
    // - Works out how to start the shell of a command line with the integration.
    // Arguments:
    // - commandline: as it would be started, with its variables expanded.
    // - folder: where the scripts are.
    // - prompt: what PROMPT is for the new process. Only cmd has a use for it.
    // - env: what ENV is, if it is set. Bash finds our script through that one.
    // Return Value:
    // - nothing, if the command line has to stay as it is.
    inline std::optional<Launch> Prepare(const std::wstring_view commandline,
                                         const std::wstring_view folder,
                                         const std::wstring_view prompt = {},
                                         const std::wstring_view env = {})
    {
        const auto begin = commandline.find_first_not_of(L" \t");
        if (begin == std::wstring_view::npos)
        {
            return std::nullopt;
        }
        auto [program, at] = details::Word(commandline, begin);
        const auto argumentsAt = at;

        std::vector<std::wstring> words;
        while (at < commandline.size())
        {
            auto [word, next] = details::Word(commandline, at);
            words.push_back(details::Lower(word));
            at = next;
        }

        const auto path = details::Lower(program);
        const auto slash = path.find_last_of(L"\\/");
        auto name = slash == std::wstring::npos ? path : path.substr(slash + 1);
        if (name.ends_with(L".exe"))
        {
            name.resize(name.size() - 4);
        }

        // Whether there is nothing but these options, some of which take a value.
        const auto onlyHas = [&](std::initializer_list<std::wstring_view> alone, std::initializer_list<std::wstring_view> withValue) {
            for (size_t i = 0; i < words.size(); ++i)
            {
                const auto is = [&](const auto& option) { return words[i] == option; };
                if (std::any_of(withValue.begin(), withValue.end(), is))
                {
                    if (++i == words.size())
                    {
                        return false;
                    }
                }
                else if (std::none_of(alone.begin(), alone.end(), is))
                {
                    return false;
                }
            }
            return true;
        };

        Launch launch;
        launch.Commandline = commandline;
        while (launch.Commandline.ends_with(L' ') || launch.Commandline.ends_with(L'\t'))
        {
            launch.Commandline.pop_back();
        }

        if (name == L"pwsh" || name == L"powershell")
        {
            if (!onlyHas({ L"-nologo", L"-nol", L"-noprofile", L"-nop", L"-login", L"-l", L"-noexit", L"-noe" }, { L"-executionpolicy", L"-ep", L"-ex" }))
            {
                return std::nullopt;
            }
            // Read and then run, rather than run as a file: the execution policy
            // may allow no scripts, and this isn't one the user has to allow.
            launch.Commandline.append(LR"( -NoExit -Command "try { iex (gc -Raw -LiteralPath ($env:MULLION_SHELL_INTEGRATION + '\mullion.ps1')) } catch {}")");
            launch.Environment.emplace_back(FolderVariable, folder);
            return launch;
        }

        if (name == L"cmd")
        {
            if (!words.empty())
            {
                return std::nullopt;
            }
            // All that cmd can do is show something with each prompt, so there is
            // no exit code, and no mark where output begins.
            std::wstring marked{ L"$e]133;D$e\\$e]133;A$e\\$e]9;9;$P$e\\" };
            marked.append(prompt.empty() ? std::wstring_view{ L"$P$G" } : prompt);
            marked.append(L"$e]133;B$e\\");
            if (prompt.find(L"]133;") != std::wstring_view::npos)
            {
                return std::nullopt;
            }
            launch.Environment.emplace_back(L"PROMPT", std::move(marked));
            return launch;
        }

        if (name == L"wsl")
        {
            if (!onlyHas({ L"~" }, { L"-d", L"--distribution", L"--distribution-id", L"-u", L"--user", L"--cd" }))
            {
                return std::nullopt;
            }
            // If the distribution can't see Windows' drives, its shell starts as ever.
            launch.Commandline.append(LR"( -e /bin/sh -c "[ -r \"$MULLION_SHELL_INTEGRATION/start.sh\" ] && exec /bin/sh \"$MULLION_SHELL_INTEGRATION/start.sh\"; exec \"${SHELL:-/bin/sh}\" -l")");
            launch.Environment.emplace_back(FolderVariable, folder);
            launch.Wsl = true;
            return launch;
        }

        if (name == L"bash")
        {
            // Git for Windows. The one in System32 starts WSL, and without a path
            // there is no telling which one it is.
            if (slash == std::wstring::npos || path.find(L"\\windows\\") != std::wstring::npos || path.find(L"\\windowsapps\\") != std::wstring::npos ||
                !onlyHas({ L"-i", L"-l", L"-il", L"-li", L"--login" }, {}))
            {
                return std::nullopt;
            }
            // The long option has to come first.
            launch.Commandline.insert(std::min(argumentsAt, launch.Commandline.size()), words.empty() ? L" --posix" : L"--posix ");

            std::wstring script{ folder };
            std::replace(script.begin(), script.end(), L'\\', L'/');
            script.append(L"/mullion.bash");
            launch.Environment.emplace_back(L"ENV", std::move(script));
            if (!env.empty())
            {
                launch.Environment.emplace_back(L"MULLION_ENV", env);
            }
            return launch;
        }

        return std::nullopt;
    }
}
