// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads what the activity log kept about a request over the control pipe back
// into what it was. The other way around is OutsideGate::WordsOf and
// ControlPipe::SummarizeCall. Pure functions, so that a test needs no log.

#pragma once

#include "OutsideControlGate.h"

namespace OutsideGate
{
    // "2026-12-29T03:23:11.123Z" in milliseconds since 1970. 0: not a date.
    inline Time MomentOf(const std::wstring& timestamp) noexcept
    {
        int year{}, month{}, day{}, hour{}, minute{}, second{}, milliseconds{};
        if (swscanf_s(timestamp.c_str(), L"%4d-%2d-%2dT%2d:%2d:%2d.%3dZ", &year, &month, &day, &hour, &minute, &second, &milliseconds) != 7)
        {
            return 0;
        }
        SYSTEMTIME time{};
        time.wYear = static_cast<WORD>(year);
        time.wMonth = static_cast<WORD>(month);
        time.wDay = static_cast<WORD>(day);
        time.wHour = static_cast<WORD>(hour);
        time.wMinute = static_cast<WORD>(minute);
        time.wSecond = static_cast<WORD>(second);
        time.wMilliseconds = static_cast<WORD>(milliseconds);
        FILETIME file{};
        if (!SystemTimeToFileTime(&time, &file))
        {
            return 0;
        }
        const auto ticks = (static_cast<uint64_t>(file.dwHighDateTime) << 32) | file.dwLowDateTime;
        return static_cast<Time>(ticks / 10'000) - 11'644'473'600'000;
    }

    inline Kind KindOfOp(std::wstring_view op) noexcept
    {
        return op == L"send-input"                            ? Kind::Type :
               op == L"focus-pane"                            ? Kind::Front :
               op == L"run-action" || op == L"install-skill" ? Kind::Act :
                                                                Kind::See;
    }

    // `at` is since or until when the answer holds, `when` when the request was.
    inline Outcome OutcomeOf(std::wstring_view answer, std::wstring_view by, Time at, Time when) noexcept
    {
        if (answer == L"allowed")
        {
            return by == L"saved"      ? (at != 0 && at <= when ? Outcome::AlwaysAllowed : Outcome::AllowedForNow) :
                   by == L"setting"    ? Outcome::AllowedBySetting :
                   by == L"allowAll"   ? Outcome::AllAllowed :
                   by == L"nextTime"   ? Outcome::AllowedNextTime :
                   by == L"textBefore" ? Outcome::EnterFollowed :
                                         Outcome::AllowedByYou;
        }
        if (answer == L"blocked")
        {
            return by == L"setting" ? Outcome::RefusedBySetting : Outcome::Blocked;
        }
        if (answer == L"refused")
        {
            return by == L"limit"    ? Outcome::Busy :
                   by == L"noReason" ? Outcome::NoReason :
                                       Outcome::RefusedByYou;
        }
        if (answer == L"noAnswer")
        {
            return by == L"away"   ? Outcome::Away :
                   by == L"hungUp" ? Outcome::HungUp :
                                     Outcome::NoAnswer;
        }
        return Outcome::NotAsked;
    }

    // The text of `send-input 1.0.3 "git status\r" requireContains "$"`, with
    // its keys as they were. Ends in an ellipsis if the log kept only the start.
    inline std::wstring TextOf(std::wstring_view summary)
    {
        static constexpr std::wstring_view op{ L"send-input " };
        const auto start = summary.find(L'"');
        if (!summary.starts_with(op) || start == std::wstring_view::npos)
        {
            return {};
        }
        std::wstring out;
        size_t i = start + 1;
        for (; i < summary.size() && summary[i] != L'"'; ++i)
        {
            if (summary[i] != L'\\' || i + 1 == summary.size())
            {
                out.push_back(summary[i]);
                continue;
            }
            switch (const auto ch = summary[++i])
            {
            case L'r':
                out.push_back(L'\r');
                break;
            case L'n':
                out.push_back(L'\n');
                break;
            case L't':
                out.push_back(L'\t');
                break;
            case L'x':
            {
                const auto digit = [](wchar_t c) { return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10 : -1; };
                const auto high = i + 2 < summary.size() ? digit(summary[i + 1]) : -1;
                const auto low = i + 2 < summary.size() ? digit(summary[i + 2]) : -1;
                if (high < 0 || low < 0)
                {
                    out.append(L"\\x");
                    break;
                }
                out.push_back(static_cast<wchar_t>(high * 16 + low));
                i += 2;
                break;
            }
            default:
                out.push_back(ch);
                break;
            }
        }
        if (i + 1 < summary.size() && summary.substr(i + 1).starts_with(L" ...+"))
        {
            out.push_back(L'\x2026');
        }
        return out;
    }
}
