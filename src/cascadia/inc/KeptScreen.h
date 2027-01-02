// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// A program outlives a crash of Mullion if its profile keeps it running. Nobody could save its
// screen then, but its console host still has it, and prints it once more when it's asked to. What
// was saved before is older, and often ends with the same rows. This is what the console host, the
// keeper and the new window have to agree on.

#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace Mullion::KeptScreen
{
    // The signal that asks for it. See PtySignalInputThread.
    inline constexpr unsigned short Signal{ 5 };

    // The text of the rows comes first, for FindOverlap, and isn't meant to be printed. Then come
    // the rows with their colors, and everything else that belongs to the screen.
    inline constexpr std::string_view Begin{ "\x1b]9001;KeptScreen;" };
    inline constexpr std::string_view EndOfRows{ "\x1b\\" };
    inline constexpr std::string_view End{ "\x1b]9001;KeptScreenEnd\x1b\\" };
    inline constexpr char RowSeparator{ '\x1f' };

    struct Parts
    {
        std::string_view rows;
        std::string_view screen; // ...and what was printed since
        bool found = false;
    };

    // What came before the screen is on it, or has left it already. A program may print the same
    // markers, and so the last ones count.
    inline Parts Split(const std::string_view output) noexcept
    {
        const auto end = output.rfind(End);
        const auto begin = end == std::string_view::npos ? end : output.rfind(Begin, end);
        if (begin == std::string_view::npos)
        {
            return { {}, output, false };
        }
        const auto rows = begin + Begin.size();
        const auto endOfRows = output.find(EndOfRows, rows);
        if (endOfRows == std::string_view::npos || endOfRows >= end)
        {
            return { {}, output, false };
        }
        return { output.substr(rows, endOfRows - rows), output.substr(endOfRows + EndOfRows.size()), true };
    }

    inline std::wstring_view WithoutTrailingSpaces(const std::wstring_view row) noexcept
    {
        return row.substr(0, row.find_last_not_of(L' ') + 1);
    }

    inline std::vector<std::wstring_view> SplitRows(std::wstring_view text)
    {
        std::vector<std::wstring_view> rows;
        while (!text.empty())
        {
            const auto length = std::min(text.find(static_cast<wchar_t>(RowSeparator)), text.size());
            rows.push_back(WithoutTrailingSpaces(text.substr(0, length)));
            text.remove_prefix(std::min(length + 1, text.size()));
        }
        while (!rows.empty() && rows.back().empty())
        {
            rows.pop_back();
        }
        return rows;
    }

    // How many of the last rows of the saved text are on the screen as well, starting with its
    // first row. Some of them may have changed since: a clock, or a prompt with more typed into it.
    inline size_t FindOverlap(const std::vector<std::wstring_view>& saved, const std::vector<std::wstring_view>& screen)
    {
        size_t best = 0;
        size_t bestEqual = 0;
        for (size_t count = 1; count <= saved.size(); ++count)
        {
            const auto first = saved.size() - count;
            size_t equal = 0;
            size_t different = 0;
            for (size_t i = 0; i < std::min(count, screen.size()); ++i)
            {
                const auto a = WithoutTrailingSpaces(saved[first + i]);
                const auto b = WithoutTrailingSpaces(screen[i]);
                if (a != b)
                {
                    ++different;
                }
                else if (!a.empty())
                {
                    ++equal;
                }
            }
            if (equal > different && equal > bestEqual)
            {
                best = count;
                bestEqual = equal;
            }
        }
        return best;
    }
}
