// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// The Settings run in a process of their own, so that nothing that goes wrong there can end the
// terminals. That's the same program with another argument. The two tell each other what's new by
// WM_COPYDATA, between their message windows. See ../WindowsTerminal/SettingsProcess.h.

#pragma once

#include <cstdint>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>

namespace Mullion::SettingsProcess
{
    inline constexpr std::wstring_view Argument{ L"--settings-only" };
    // ...and doesn't show them until it's told to.
    inline constexpr std::wstring_view HiddenArgument{ L"--hidden" };
    // Added to the class of the message window.
    inline constexpr std::wstring_view ClassSuffix{ L" Settings" };
    inline constexpr uintptr_t Magic{ 0x4D535431 };

    enum class Kind : uint32_t
    {
        // To the Settings
        Hello, // This is the Mullion with the terminals, after the one before it has crashed
        Show, // "window" is the one that asks
        Leave, // ...unless the user is looking at them
        // From the Settings
        Ready, // "on" if the user can see them
        State, // "argument" has what they keep for themselves in state.json
        OutsideTest,
        // Both ways
        StreamerMode, // "on"
        OutsideControl, // "argument" as in OutsideControlShare.h: to the Settings what holds, and from them what to do
    };

    struct Message
    {
        Kind kind = Kind::Ready;
        bool on = false;
        int32_t index = -1;
        uint64_t window = 0;
        std::wstring page; // Empty for the one that's open
        std::wstring argument;
    };

    // Fields with a null character after each of them. Both sides are normally the same build, but
    // after an update the Settings can be older, if they have unsaved changes.
    inline std::wstring Serialize(const Message& message)
    {
        std::wstring text;
        const auto add = [&](const std::wstring_view field) {
            text.append(field.substr(0, field.find(L'\0'))).push_back(L'\0');
        };
        add(std::to_wstring(static_cast<uint32_t>(message.kind)));
        add(message.on ? L"1" : L"0");
        add(std::to_wstring(message.index));
        add(std::to_wstring(message.window));
        add(message.page);
        add(message.argument);
        return text;
    }

    inline std::optional<Message> Parse(std::wstring_view text)
    {
        std::wstring fields[6];
        for (auto& field : fields)
        {
            const auto length = text.find(L'\0');
            if (length == std::wstring_view::npos)
            {
                return std::nullopt;
            }
            field = text.substr(0, length);
            text.remove_prefix(length + 1);
        }
        const auto kind = std::wcstoul(fields[0].c_str(), nullptr, 10);
        if (fields[0].empty() || kind > static_cast<uint32_t>(Kind::OutsideControl))
        {
            return std::nullopt;
        }
        return Message{
            .kind = static_cast<Kind>(kind),
            .on = fields[1] == L"1",
            .index = static_cast<int32_t>(std::wcstol(fields[2].c_str(), nullptr, 10)),
            .window = std::wcstoull(fields[3].c_str(), nullptr, 10),
            .page = std::move(fields[4]),
            .argument = std::move(fields[5]),
        };
    }

    enum class Then
    {
        Leave,
        Ask, // The user may have unsaved changes
        Stay,
    };

    // What the Settings do once the terminals are gone. After a crash those are back in a moment.
    inline constexpr Then WhenTerminalsEnd(const bool cleanly, const bool visible) noexcept
    {
        return !visible ? Then::Leave : cleanly ? Then::Ask : Then::Stay;
    }

    // Starting takes too long to do it only when somebody asks for them. But if they crash before
    // anybody has seen them, they would only do so again.
    inline constexpr bool KeepsReady(const bool wanted, const bool failed, const bool visible) noexcept
    {
        return wanted && (!failed || visible);
    }
}
