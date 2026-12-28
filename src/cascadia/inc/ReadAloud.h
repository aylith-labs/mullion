// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Turns what a terminal shows into text that can be read aloud.

#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace ReadAloud
{
    namespace details
    {
        inline bool IsSpace(const wchar_t ch) noexcept
        {
            return ch == L' ' || ch == L'\t' || ch == L'\x00a0';
        }

        // Frames, bars and icons. A voice names some of them, or stumbles.
        inline bool IsDecoration(const wchar_t ch) noexcept
        {
            return ch < L' ' ||
                   (ch >= 0x2500 && ch <= 0x259F) ||
                   (ch >= 0x2800 && ch <= 0x28FF) ||
                   (ch >= 0xE000 && ch <= 0xF8FF);
        }

        inline bool IsRuled(const wchar_t ch) noexcept
        {
            return std::wstring_view{ L"-=_*~#.+|<>^/\\" }.find(ch) != std::wstring_view::npos;
        }

        // The words of a line, with one space between them.
        inline std::wstring Clean(const std::wstring_view line)
        {
            std::wstring out;
            for (size_t i = 0; i < line.size();)
            {
                const auto ch = line[i];
                auto end = i + 1;
                while (end < line.size() && line[end] == ch)
                {
                    ++end;
                }

                // Four of the same is a line that was drawn, as in "----".
                if (IsSpace(ch) || IsDecoration(ch) || (IsRuled(ch) && end - i >= 4))
                {
                    if (!out.empty() && out.back() != L' ')
                    {
                        out.push_back(L' ');
                    }
                }
                else
                {
                    out.append(line.substr(i, end - i));
                }
                i = end;
            }
            while (!out.empty() && out.back() == L' ')
            {
                out.pop_back();
            }

            // Nothing but signs, such as "|  |".
            for (const auto ch : out)
            {
                if (ch != L' ' && !IsRuled(ch))
                {
                    return out;
                }
            }
            return {};
        }

        inline bool EndsSentence(const wchar_t ch) noexcept
        {
            return std::wstring_view{ L".!?:;\x3002\xff01\xff1f" }.find(ch) != std::wstring_view::npos;
        }
    }

    // Method Description:
    // - Leaves out what can't be read, and puts a pause where a line ends, unless
    //   the sentence goes on in the next one.
    // Arguments:
    // - text: with a line break after each line.
    // - limit: how long a part may be. The first words are heard sooner when the
    //   voice doesn't get everything at once.
    // Return Value:
    // - the parts, in the order to read them. None if there is nothing to read.
    inline std::vector<std::wstring> Prepare(const std::wstring_view text, const size_t limit = 600)
    {
        std::vector<std::wstring> parts;
        std::wstring part;
        const auto finish = [&]() {
            if (!part.empty())
            {
                parts.push_back(std::move(part));
                part.clear();
            }
        };

        auto paragraph = false;
        for (size_t begin = 0; begin < text.size();)
        {
            const auto end = std::min(text.find_first_of(L"\r\n", begin), text.size());
            auto line = details::Clean(text.substr(begin, end - begin));
            begin = end + (text.substr(end, 2) == L"\r\n" ? 2 : 1);
            if (line.empty())
            {
                paragraph = true;
                continue;
            }

            if (!part.empty())
            {
                const auto goesOn = !paragraph && ((line[0] >= L'a' && line[0] <= L'z') || part.back() == L',');
                if (!goesOn && !details::EndsSentence(part.back()))
                {
                    part.push_back(L'.');
                }
                if (!goesOn && part.size() + line.size() > limit)
                {
                    finish();
                }
                else
                {
                    part.push_back(goesOn ? L' ' : L'\n');
                }
            }
            paragraph = false;

            // A line may be endless.
            while (part.size() + line.size() > limit * 2)
            {
                const auto room = part.size() < limit ? limit - part.size() : 0;
                auto cut = line.rfind(L' ', room);
                if (cut == std::wstring::npos || cut == 0)
                {
                    cut = std::min(line.size(), std::max<size_t>(room, 1));
                    // Not between the halves of a character.
                    if (cut < line.size() && line[cut] >= 0xDC00 && line[cut] <= 0xDFFF)
                    {
                        ++cut;
                    }
                }
                part.append(line, 0, cut);
                line.erase(0, cut + (cut < line.size() && line[cut] == L' ' ? 1 : 0));
                finish();
            }
            part.append(line);
        }
        finish();
        return parts;
    }
}
