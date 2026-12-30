// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Who started a request on the control pipe, as its sender tells it (the
// `origin` member in doc/control-pipe.md), and what is left of a tab's title
// for the line it stands on.
//
// An origin is a claim, like the reason: nobody can check it. It is shown,
// listed and logged, and that is all. Nothing that decides anything may read it:
// not who a program is, not a rule or a key, not whether two requests are the
// same one, and not whether somebody is asked.
//
// No Terminal types, no JSON and no WinRT, so Control.Unit.Tests includes it
// directly.

#pragma once

#include "OutsideControlText.h"

namespace OutsideGate
{
    inline constexpr size_t MaxOriginAppChars = MaxNameChars;
    inline constexpr size_t MaxOriginNameChars = 120;
    inline constexpr size_t MaxOriginWhereChars = 80;
    inline constexpr size_t MaxOriginFolderChars = 260;
    inline constexpr size_t MaxOriginUrlChars = 300;

    enum class OriginBy : uint8_t
    {
        // It didn't say.
        None,
        Person,
        Agent,
        Schedule,
        Program,
    };

    struct Origin
    {
        OriginBy by{ OriginBy::None };
        // The agent program: "Claude Code".
        std::wstring app;
        // The session, job or thing.
        std::wstring name;
        // For a person: what was pressed, and on which page.
        std::wstring where;
        std::wstring folder;
        // WT_SESSION of the tab it came from, "{guid}" in lower case.
        std::wstring session;
        // Leads to it. https or stith, and nothing else.
        std::wstring url;

        bool operator==(const Origin&) const = default;
    };

    inline std::wstring_view WordOf(OriginBy by) noexcept
    {
        switch (by)
        {
        case OriginBy::Person:
            return L"person";
        case OriginBy::Agent:
            return L"agent";
        case OriginBy::Schedule:
            return L"schedule";
        case OriginBy::Program:
            return L"program";
        default:
            return {};
        }
    }

    inline OriginBy OriginByFrom(std::wstring_view word) noexcept
    {
        for (const auto by : { OriginBy::Person, OriginBy::Agent, OriginBy::Schedule, OriginBy::Program })
        {
            if (WordOf(by) == word)
            {
                return by;
            }
        }
        return OriginBy::None;
    }

    namespace details
    {
        // A key can't hide behind characters that are left out: those go first.
        inline std::wstring CleanMember(std::wstring_view text, size_t maxChars)
        {
            // Nobody has to clean a megabyte for one line.
            static constexpr size_t MaxRaw = 8 * 1024;
            return CleanLine(RedactKeys(CleanLine(text.substr(0, MaxRaw), std::wstring_view::npos)), maxChars);
        }

        // "{guid}" in lower case, from that or from the bare form a shell has.
        inline std::wstring CleanSession(std::wstring_view text)
        {
            if (text.size() == 38 && text.front() == L'{' && text.back() == L'}')
            {
                text = text.substr(1, 36);
            }
            if (text.size() != 36)
            {
                return {};
            }
            std::wstring out{ L"{" };
            auto isZero = true;
            for (size_t i = 0; i < text.size(); ++i)
            {
                const auto ch = Lower(text[i]);
                const auto isDash = i == 8 || i == 13 || i == 18 || i == 23;
                if (isDash ? ch != L'-' : !((ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f')))
                {
                    return {};
                }
                isZero = isZero && (isDash || ch == L'0');
                out.push_back(ch);
            }
            out.push_back(L'}');
            return isZero ? std::wstring{} : out;
        }

        // The link as it is, or nothing. Half a link leads somewhere else, so a
        // long one isn't cut, and one with anything odd in it isn't mended.
        inline std::wstring CleanLink(std::wstring_view url)
        {
            static constexpr std::wstring_view web{ L"https://" };
            static constexpr std::wstring_view stith{ L"stith://" };
            // What an address is made of. Whoever Windows hands a stith: link to
            // may put it on a command line, so nothing that means something there.
            static constexpr std::wstring_view inWeb{ L"-._~:/?#[]@!$&'()*+,;=%" };
            static constexpr std::wstring_view inStith{ L"-._~:/?#=+%" };

            const auto isWeb = StartsWithNoCase(url, web);
            if (url.size() > MaxOriginUrlChars || (!isWeb && !StartsWithNoCase(url, stith)))
            {
                return {};
            }
            const auto rest = url.substr(isWeb ? web.size() : stith.size());
            const auto host = rest.substr(0, rest.find_first_of(L"/?#"));
            // "https://example.com@elsewhere.example" isn't where it seems to lead.
            if (host.empty() || host.find(L'@') != std::wstring_view::npos)
            {
                return {};
            }
            for (const auto ch : rest)
            {
                if (!IsAlnum(ch) && (isWeb ? inWeb : inStith).find(ch) == std::wstring_view::npos)
                {
                    return {};
                }
            }
            return RedactKeys(url) == url ? std::wstring{ url } : std::wstring{};
        }
    }

    // An origin that may be shown and logged. Doing it twice changes nothing.
    inline Origin CleanOrigin(const Origin& raw)
    {
        Origin out;
        if (raw.by == OriginBy::None || raw.by > OriginBy::Program)
        {
            return out;
        }
        out.by = raw.by;
        out.app = details::CleanMember(WithoutQuotes(raw.app), MaxOriginAppChars);
        out.name = details::CleanMember(raw.name, MaxOriginNameChars);
        out.where = details::CleanMember(raw.where, MaxOriginWhereChars);
        out.folder = details::CleanMember(raw.folder, MaxOriginFolderChars);
        out.session = details::CleanSession(raw.session);
        out.url = details::CleanLink(raw.url);
        return out;
    }

    // ---- a tab's title ------------------------------------------------------

    // "work › errand · Check the login › ✓9": the path to it, the sign between
    // the two, the name, and a mark behind it that says how it is going.
    struct TitleParts
    {
        std::wstring path;
        std::wstring separator;
        std::wstring name;
        std::wstring mark;

        bool operator==(const TitleParts&) const = default;
    };

    namespace details
    {
        // Where " › " or " · " last stands in it.
        inline size_t LastSeparator(std::wstring_view title) noexcept
        {
            for (auto i = title.size(); i-- > 0;)
            {
                if ((title[i] == 0x203A || title[i] == 0x00B7) && i > 0 && i + 1 < title.size() && title[i - 1] == L' ' && title[i + 1] == L' ')
                {
                    return i;
                }
            }
            return std::wstring_view::npos;
        }

        // Signs and numbers and no word: "✓9", "×2 ✓6".
        inline bool IsTitleMark(std::wstring_view text) noexcept
        {
            auto hasSign = false;
            for (const auto ch : text)
            {
                const auto isSign = ch == 0x00D7 || ch == 0xFE0F || IS_HIGH_SURROGATE(ch) || IS_LOW_SURROGATE(ch) || (ch >= 0x0080 && !IsWord(ch) && !IsSpace(ch));
                if (!isSign && !IsSpace(ch) && !(ch >= L'0' && ch <= L'9'))
                {
                    return false;
                }
                hasSign = hasSign || isSign;
            }
            return hasSign && text.size() <= 16;
        }
    }

    // A title without one of the two signs is its own name.
    inline TitleParts SplitTitle(std::wstring_view title)
    {
        TitleParts out;
        auto at = details::LastSeparator(title);
        if (at != std::wstring_view::npos && details::IsTitleMark(details::Trim(title.substr(at + 1))))
        {
            out.mark = details::Trim(title.substr(at + 1));
            title = details::Trim(title.substr(0, at));
            at = details::LastSeparator(title);
        }
        if (at != std::wstring_view::npos)
        {
            const auto path = details::Trim(title.substr(0, at));
            const auto name = details::Trim(title.substr(at + 1));
            if (!path.empty() && !name.empty())
            {
                out.path = path;
                out.separator = title[at];
                title = name;
            }
        }
        out.name = title;
        return out;
    }
}
