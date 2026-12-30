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
                   by == L"link"       ? Outcome::LinkFollowed :
                   by == L"inFront"    ? Outcome::AlreadyInFront :
                                         Outcome::AllowedByYou;
        }
        if (answer == L"blocked")
        {
            return by == L"setting" ? Outcome::RefusedBySetting : Outcome::Blocked;
        }
        if (answer == L"refused")
        {
            return by == L"limit"    ? Outcome::Busy :
                   by == L"tooLong"  ? Outcome::TooLong :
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

    // ---- how it ended -------------------------------------------------------

    // One for each sentence there is about it. The list and the activity log both
    // say it with these, so that they can't say it differently.
    enum class Ending : uint8_t
    {
        // Allowed, by one of the outcomes.
        ByYou,
        EnterAfterText,
        NextTime,
        AfterLink,
        AlreadyInFront,
        Always,
        Until,
        InTab,
        Reading,
        BySetting,
        AllUntil,
        // Allowed, and then it couldn't be done: see Obstacle.
        NotDone,
        // Refused.
        NoAnswer,
        Away,
        HungUp,
        Blocked,
        SettingBlocks,
        YouRefused,
        NoReason,
        Busy,
        TooLong,
        // Nobody had to refuse it, it was never possible: see Obstacle.
        Impossible,
        // Done without a question: it changes nothing, Mullion was set not to
        // ask, or it is from before Mullion asked.
        Free,
        NotAsking,
        Before,
    };

    // What stood in the way of a request that wasn't refused by anybody.
    enum class Obstacle : uint8_t
    {
        None,
        Changed,
        NoTab,
        NoText,
        TabEnded,
        NeverAllowed,
        Unclear,
        NotOnScreen,
        Other,
    };

    struct End
    {
        Ending ending{ Ending::ByYou };
        Obstacle obstacle{ Obstacle::None };

        bool operator==(const End&) const = default;
    };

    inline bool IsRefused(Ending ending) noexcept
    {
        return ending >= Ending::NoAnswer && ending <= Ending::Impossible;
    }

    // Nothing somebody would have to look at.
    inline bool IsQuiet(Ending ending) noexcept
    {
        return ending == Ending::AlreadyInFront || ending == Ending::Reading || ending == Ending::BySetting || ending >= Ending::Free;
    }

    // From "ok", "ok, 2 panes" or the code of an error.
    inline Obstacle ObstacleOf(std::wstring_view result) noexcept
    {
        return result.empty() || result == L"ok" || result.starts_with(L"ok,") ? Obstacle::None :
               result == L"changed"                                            ? Obstacle::Changed :
               result == L"no-such-pane"                                       ? Obstacle::NoTab :
               result == L"needle-gone"                                        ? Obstacle::NoText :
               result == L"disconnected"                                       ? Obstacle::TabEnded :
               result == L"action-not-allowed"                                 ? Obstacle::NeverAllowed :
               result == L"bad-request" || result == L"bad-action"             ? Obstacle::Unclear :
               result == L"no-such-cell" || result == L"not-visible"           ? Obstacle::NotOnScreen :
                                                                                 Obstacle::Other;
    }

    // `at` as in OutcomeOf. `before`: from before Mullion could ask.
    inline End EndOf(Outcome outcome, Kind kind, Time at, std::wstring_view op, std::wstring_view result, bool before) noexcept
    {
        const auto obstacle = ObstacleOf(result);
        const auto allowed = [&](Ending ending) { return obstacle == Obstacle::None ? End{ ending } : End{ Ending::NotDone, obstacle }; };
        switch (outcome)
        {
        case Outcome::AllowedByYou:
            return allowed(Ending::ByYou);
        case Outcome::EnterFollowed:
            return allowed(Ending::EnterAfterText);
        case Outcome::AllowedNextTime:
            return allowed(Ending::NextTime);
        case Outcome::LinkFollowed:
            return allowed(Ending::AfterLink);
        case Outcome::AlreadyInFront:
            return allowed(Ending::AlreadyInFront);
        case Outcome::AlwaysAllowed:
            return allowed(Ending::Always);
        case Outcome::AllowedForNow:
            return allowed(at > 0 ? Ending::Until : Ending::InTab);
        case Outcome::AllowedBySetting:
            return allowed(kind == Kind::See ? Ending::Reading : Ending::BySetting);
        case Outcome::AllAllowed:
            return allowed(Ending::AllUntil);
        case Outcome::Blocked:
            return { Ending::Blocked };
        case Outcome::RefusedBySetting:
            return { Ending::SettingBlocks };
        case Outcome::RefusedByYou:
            return { Ending::YouRefused };
        case Outcome::NoAnswer:
            return { Ending::NoAnswer };
        case Outcome::Away:
            return { Ending::Away };
        case Outcome::HungUp:
            return { Ending::HungUp };
        case Outcome::Busy:
            return { Ending::Busy };
        case Outcome::TooLong:
            return { Ending::TooLong };
        case Outcome::NoReason:
            return { Ending::NoReason };
        case Outcome::NotAsked:
        default:
            return result == L"missing-reason"     ? End{ Ending::NoReason } :
                   obstacle != Obstacle::None      ? End{ Ending::Impossible, obstacle } :
                   before                          ? End{ Ending::Before } :
                   op == L"ping" || op == L"skill" ? End{ Ending::Free } :
                                                     End{ Ending::NotAsking };
        }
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
