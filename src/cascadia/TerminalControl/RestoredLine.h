// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// The "[Restored · saved ...]" line a restored pane prints between what was
// saved and what comes next.
//
// Its text is an OSC 8 link whose address holds the two times and leads
// nowhere. The buffer keeps that with the text and writes it out when the pane
// is saved again, so an older line can still say how long ago it was after the
// next restart. Everything that opens or labels links has to pass over it, and
// the hover card shows the times instead of an address.

#pragma once

namespace Microsoft::Terminal::RestoredLine
{
    inline constexpr std::wstring_view Scheme{ L"mullion-restored:" };

    // Unix seconds.
    struct Times
    {
        int64_t saved{ 0 };
        int64_t restored{ 0 };

        bool operator==(const Times&) const = default;
    };

    inline std::wstring Uri(const Times& times)
    {
        return fmt::format(FMT_COMPILE(L"{}{}/{}"), Scheme, times.saved, times.restored);
    }

    // Any program can print this scheme, so nothing but two plain numbers counts.
    inline std::optional<Times> Parse(std::wstring_view uri) noexcept
    {
        if (!uri.starts_with(Scheme))
        {
            return std::nullopt;
        }
        uri.remove_prefix(Scheme.size());

        const auto number = [](const std::wstring_view digits) -> std::optional<int64_t> {
            // Eleven digits of seconds reach past the year 5000.
            if (digits.empty() || digits.size() > 11)
            {
                return std::nullopt;
            }
            int64_t value = 0;
            for (const auto ch : digits)
            {
                if (ch < L'0' || ch > L'9')
                {
                    return std::nullopt;
                }
                value = value * 10 + (ch - L'0');
            }
            return value;
        };

        const auto slash = uri.find(L'/');
        if (slash == std::wstring_view::npos)
        {
            return std::nullopt;
        }
        const auto saved = number(uri.substr(0, slash));
        const auto restored = number(uri.substr(slash + 1));
        if (!saved || !restored)
        {
            return std::nullopt;
        }
        return Times{ *saved, *restored };
    }

    // White on bright black across the whole row, the link only under the words.
    inline std::wstring Message(const std::wstring_view text, const Times& times)
    {
        return fmt::format(FMT_COMPILE(L"\x1b[100;37m  \x1b]8;;{}\x1b\\[{}]\x1b]8;;\x1b\\\x1b[K\x1b[m\r\n"), Uri(times), text);
    }

    // The same words the About dialog uses for the age of a build.
    inline std::wstring Age(const int64_t when, const int64_t now)
    {
        const auto seconds = now - when;
        if (seconds < 60)
        {
            // A clock that was set back also ends up here.
            return L"just now";
        }
        const auto count = seconds < 3600 ? seconds / 60 : seconds < 86400 ? seconds / 3600 :
                                                                             seconds / 86400;
        const auto unit = seconds < 3600 ? L"minute" : seconds < 86400 ? L"hour" :
                                                                         L"day";
        return fmt::format(FMT_COMPILE(L"{} {}{} ago"), count, unit, count == 1 ? L"" : L"s");
    }

    // The user's own short date and time, or with the day written out. Empty if Windows
    // cannot say.
    inline std::wstring DateAndTime(const int64_t when, const bool longDate = false)
    {
        // Unix seconds to a FILETIME, which counts 100 ns from 1601.
        ULARGE_INTEGER ticks{};
        ticks.QuadPart = (static_cast<uint64_t>(when) + 11'644'473'600ull) * 10'000'000ull;
        const FILETIME utcFile{ ticks.LowPart, ticks.HighPart };
        SYSTEMTIME utc{};
        SYSTEMTIME local{};
        std::array<wchar_t, 128> date{};
        std::array<wchar_t, 128> time{};
        if (FileTimeToSystemTime(&utcFile, &utc) &&
            SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local) &&
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, longDate ? DATE_LONGDATE : DATE_SHORTDATE, &local, nullptr, date.data(), static_cast<int>(date.size()), nullptr) &&
            GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, time.data(), static_cast<int>(time.size())))
        {
            return fmt::format(FMT_COMPILE(L"{}{} {}"), std::wstring_view{ date.data() }, longDate ? L"," : L"", std::wstring_view{ time.data() });
        }
        return {};
    }

    inline int64_t FromFileTime(const FILETIME& time) noexcept
    {
        const ULARGE_INTEGER ticks{ { time.dwLowDateTime, time.dwHighDateTime } };
        return static_cast<int64_t>(ticks.QuadPart / 10'000'000ull) - 11'644'473'600ll;
    }
}
