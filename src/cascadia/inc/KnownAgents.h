// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The coding agents Mullion knows by name: what they are called, how to tell that a pane runs
// one, and the mark that is shown for it. How a conversation is reopened is in
// TerminalApp\PaneSessionCapture.h.

#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "AgentIcons.g.h"

namespace Mullion::Agents
{
    struct Agent
    {
        std::wstring_view Id; // Also the usual name of its program
        std::wstring_view Name;
        std::wstring_view Program; // The name of its program, when it is another one
        std::wstring_view App; // What it calls itself when it reports a status, when it is another one
        std::wstring_view Icon; // Path data in a box of 16 by 16. Empty when there is none to use.
        uint32_t Color; // 0xRRGGBB. NoColor when its mark is black or white.
        bool Resumes; // Mullion can reopen its conversation
    };

    inline constexpr uint32_t NoColor = 0xFFFFFFFF;

    inline constexpr std::array<Agent, 23> Known{ {
        { L"claude", L"Claude Code", L"", L"claude-code", AgentIcons::Claude, 0xD97757, true },
        { L"codex", L"Codex", L"", L"codex-cli", AgentIcons::Codex, 0x6C84FF, true },
        { L"copilot", L"GitHub Copilot", L"", L"copilot-cli", AgentIcons::Copilot, NoColor, true },
        { L"cursor", L"Cursor", L"cursor-agent", L"cursor-agent", AgentIcons::Cursor, NoColor, true },
        { L"opencode", L"OpenCode", L"", L"", AgentIcons::OpenCode, NoColor, true },
        { L"agy", L"Antigravity", L"", L"antigravity", AgentIcons::Antigravity, 0x3186FF, true },
        { L"devin", L"Devin", L"", L"", AgentIcons::Devin, 0x3969CA, true },
        { L"droid", L"Droid", L"", L"", L"", NoColor, true },
        { L"grok", L"Grok", L"", L"", AgentIcons::Grok, NoColor, true },
        { L"hermes", L"Hermes", L"", L"", AgentIcons::Hermes, NoColor, true },
        { L"kilo", L"Kilo Code", L"", L"kilo-code", AgentIcons::Kilo, NoColor, true },
        { L"kimi", L"Kimi", L"", L"kimi-cli", AgentIcons::Kimi, 0x1783FF, true },
        { L"mastracode", L"Mastra Code", L"", L"", AgentIcons::Mastra, NoColor, true },
        { L"omp", L"Oh My Pi", L"", L"oh-my-pi", L"", NoColor, true },
        { L"pi", L"Pi", L"", L"", AgentIcons::Pi, NoColor, true },
        { L"qodercli", L"Qoder", L"", L"qoder", AgentIcons::Qoder, 0x2ADB5C, true },
        { L"qwen", L"Qwen Code", L"", L"qwen-code", AgentIcons::Qwen, 0x615CED, true },
        { L"aider", L"Aider", L"", L"", L"", NoColor, false },
        { L"amp", L"Amp", L"", L"", AgentIcons::Amp, 0xF34E3F, false },
        { L"cline", L"Cline", L"", L"", AgentIcons::Cline, NoColor, false },
        { L"crush", L"Crush", L"", L"", L"", NoColor, false },
        { L"gemini", L"Gemini CLI", L"", L"gemini-cli", AgentIcons::Gemini, 0x207CFE, false },
        { L"goose", L"Goose", L"", L"", AgentIcons::Goose, NoColor, false },
    } };

    namespace details
    {
        constexpr wchar_t Lower(const wchar_t ch) noexcept
        {
            return ch >= L'A' && ch <= L'Z' ? static_cast<wchar_t>(ch + (L'a' - L'A')) : ch;
        }

        constexpr bool Same(const std::wstring_view a, const std::wstring_view b) noexcept
        {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const wchar_t x, const wchar_t y) { return Lower(x) == Lower(y); });
        }
    }

    // By its name, that of its program, or what it calls itself. Null when it is not one we know.
    constexpr const Agent* Find(const std::wstring_view name) noexcept
    {
        if (!name.empty())
        {
            for (const auto& agent : Known)
            {
                if (details::Same(name, agent.Id) || details::Same(name, agent.Name) || details::Same(name, agent.Program) || details::Same(name, agent.App))
                {
                    return &agent;
                }
            }
        }
        return nullptr;
    }

    // Stands in for the path of an icon, to get the mark of an agent: "agent:claude".
    inline constexpr std::wstring_view IconScheme{ L"agent:" };

    constexpr bool IsIcon(const std::wstring_view icon) noexcept
    {
        return icon.size() > IconScheme.size() && details::Same(icon.substr(0, IconScheme.size()), IconScheme);
    }

    constexpr const Agent* FromIcon(const std::wstring_view icon) noexcept
    {
        return IsIcon(icon) ? Find(icon.substr(IconScheme.size())) : nullptr;
    }

    // An agent from the setting moreAgents: "my-agent" or "my-agent=🤖".
    struct OwnAgent
    {
        std::wstring_view Name;
        std::wstring_view Icon; // An emoji or a path. A robot when there is none.
    };

    constexpr OwnAgent ParseOwn(const std::wstring_view text) noexcept
    {
        constexpr auto trim = [](std::wstring_view part) {
            while (part.starts_with(L' '))
            {
                part.remove_prefix(1);
            }
            while (part.ends_with(L' '))
            {
                part.remove_suffix(1);
            }
            return part;
        };
        const auto equals = text.find(L'=');
        OwnAgent own{ trim(text.substr(0, equals)), equals == std::wstring_view::npos ? std::wstring_view{} : trim(text.substr(equals + 1)) };
        if (own.Icon.empty())
        {
            own.Icon = L"\xE99A";
        }
        return own;
    }

    // "agent:=🤖" is an icon like any other, but on a tab it is treated as that of an agent.
    inline constexpr std::wstring_view OwnIconScheme{ L"agent:=" };

    inline std::wstring IconOf(const OwnAgent& agent)
    {
        std::wstring icon{ OwnIconScheme };
        icon += agent.Icon;
        return icon;
    }

    // Return Value:
    // - the icon itself for one of those, and any other icon as it is
    constexpr std::wstring_view PlainIcon(const std::wstring_view icon) noexcept
    {
        return icon.starts_with(OwnIconScheme) ? icon.substr(OwnIconScheme.size()) : icon;
    }

    inline std::wstring IconOf(const Agent& agent)
    {
        std::wstring icon{ IconScheme };
        icon += agent.Id;
        return icon;
    }
}
