// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The words of the notification for a finished command. No WinRT and no app
// state in here, so the unit tests can include it on its own.

#pragma once

#include <chrono>
#include <string>
#include <string_view>

namespace TerminalApp::CommandFinish
{
    // "42s", "2m 14s", "3h 5m". Seconds stop mattering after an hour.
    inline std::wstring FormatDuration(const std::chrono::seconds duration)
    {
        const auto total = duration.count() < 0 ? 0 : duration.count();
        const auto hours = total / 3600;
        const auto minutes = total / 60 % 60;
        const auto seconds = total % 60;
        if (hours > 0)
        {
            return std::to_wstring(hours) + L"h " + std::to_wstring(minutes) + L"m";
        }
        if (minutes > 0)
        {
            return std::to_wstring(minutes) + L"m " + std::to_wstring(seconds) + L"s";
        }
        return std::to_wstring(seconds) + L"s";
    }

    // A command line for one line of a notification. The text comes out of the
    // screen buffer, so a command that wrapped or spans lines has runs of padding
    // in it: every run of white space becomes one space.
    inline std::wstring Shorten(const std::wstring_view command, const size_t maxLength = 100)
    {
        std::wstring result;
        bool pendingSpace = false;
        for (const auto ch : command)
        {
            if (ch <= L' ' || ch == L'\u00A0')
            {
                pendingSpace = !result.empty();
                continue;
            }
            if (pendingSpace)
            {
                result.push_back(L' ');
                pendingSpace = false;
            }
            result.push_back(ch);
        }

        if (result.size() > maxLength)
        {
            auto length = maxLength;
            // Don't leave half a surrogate pair at the cut.
            if (length > 0 && result[length - 1] >= 0xD800 && result[length - 1] <= 0xDBFF)
            {
                length--;
            }
            result.resize(length);
            result.push_back(L'\u2026');
        }
        return result;
    }
}
