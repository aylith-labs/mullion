// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads a line that gives characters a font of their own, such as
//   U+E000-U+F8FF=Symbols Nerd Font Mono
//   U+2600, U+4E00-9FFF = Noto Sans Mono CJK JP

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Microsoft::Terminal::FontRanges
{
    struct Entry
    {
        // First and last character of each range.
        std::vector<std::pair<char32_t, char32_t>> ranges;
        std::wstring font;
    };

    inline std::wstring_view Trim(std::wstring_view text) noexcept
    {
        while (!text.empty() && (text.front() == L' ' || text.front() == L'\t'))
        {
            text.remove_prefix(1);
        }
        while (!text.empty() && (text.back() == L' ' || text.back() == L'\t'))
        {
            text.remove_suffix(1);
        }
        return text;
    }

    inline std::optional<char32_t> ParseCharacter(std::wstring_view text, const bool needsPrefix) noexcept
    {
        text = Trim(text);
        if (text.size() > 2 && (text[0] == L'U' || text[0] == L'u') && text[1] == L'+')
        {
            text.remove_prefix(2);
        }
        else if (needsPrefix)
        {
            return std::nullopt;
        }
        if (text.empty() || text.size() > 6)
        {
            return std::nullopt;
        }

        uint32_t value = 0;
        for (const auto ch : text)
        {
            uint32_t digit = 0;
            if (ch >= L'0' && ch <= L'9')
            {
                digit = ch - L'0';
            }
            else if (ch >= L'a' && ch <= L'f')
            {
                digit = ch - L'a' + 10;
            }
            else if (ch >= L'A' && ch <= L'F')
            {
                digit = ch - L'A' + 10;
            }
            else
            {
                return std::nullopt;
            }
            value = value * 16 + digit;
        }
        if (value > 0x10FFFF)
        {
            return std::nullopt;
        }
        return static_cast<char32_t>(value);
    }

    // Returns nothing if any part of the line can't be understood.
    inline std::optional<Entry> Parse(const std::wstring_view line)
    {
        const auto separator = line.find(L'=');
        if (separator == std::wstring_view::npos)
        {
            return std::nullopt;
        }

        Entry entry;
        entry.font = Trim(line.substr(separator + 1));
        if (entry.font.empty())
        {
            return std::nullopt;
        }

        for (auto rest = line.substr(0, separator);;)
        {
            const auto comma = rest.find(L',');
            const auto range = rest.substr(0, comma);
            const auto dash = range.find(L'-');
            const auto first = ParseCharacter(range.substr(0, dash), true);
            const auto last = dash == std::wstring_view::npos ? first : ParseCharacter(range.substr(dash + 1), false);
            if (!first || !last || *first > *last)
            {
                return std::nullopt;
            }
            entry.ranges.emplace_back(*first, *last);
            if (comma == std::wstring_view::npos)
            {
                return entry;
            }
            rest.remove_prefix(comma + 1);
        }
    }
}
