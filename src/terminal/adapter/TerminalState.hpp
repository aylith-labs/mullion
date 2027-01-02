// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Describes the state of a terminal for another one that takes its place. Most of it can be asked
// for, and the answer is in the form that sets it again. So "ask" passes a question to the parser
// of the terminal, and returns what would be sent to the program.

#pragma once

namespace Microsoft::Console::VirtualTerminal::TerminalState
{
    // The part of an answer that starts after the marker.
    inline std::wstring_view AnswerAfter(const std::wstring_view answer, const std::wstring_view marker) noexcept
    {
        const auto position = answer.find(marker);
        if (position == std::wstring_view::npos)
        {
            return {};
        }
        const auto rest = answer.substr(position + marker.size());
        // Up to the string terminator, ESC \ or the 8-bit one.
        return rest.substr(0, rest.find_first_of(L"\x1b\x9c"));
    }

    // Modes, margins and tab stops, for a terminal that was just started.
    template<typename Ask>
    void AppendModes(std::wstring& text, const til::CoordType height, Ask&& ask)
    {
        const auto isEnabled = [&](const std::wstring_view mode) {
            return ask(fmt::format(FMT_COMPILE(L"\x1b[{}$p"), mode)).find(L";1$y") != std::wstring::npos;
        };

        // Those that are off in a new terminal...
        for (const std::wstring_view mode : { L"4", L"20", L"?1", L"?5", L"?66", L"?67", L"?69", L"?80", L"?117", L"?1000", L"?1002", L"?1003", L"?1004", L"?1005", L"?1006", L"?2004", L"?9001" })
        {
            if (isEnabled(mode))
            {
                fmt::format_to(std::back_inserter(text), FMT_COMPILE(L"\x1b[{}h"), mode);
            }
        }
        // ...and those that are on.
        for (const std::wstring_view mode : { L"?7", L"?8", L"?25", L"?1007" })
        {
            fmt::format_to(std::back_inserter(text), FMT_COMPILE(L"\x1b[{}{}"), mode, isEnabled(mode) ? L'h' : L'l');
        }

        // Margins are only there if they are not the whole screen. The new one can have another size.
        if (const auto answer = ask(L"\x1bP$qr\x1b\\"); !answer.empty())
        {
            const auto margins = AnswerAfter(answer, L"1$r");
            if (margins != fmt::format(FMT_COMPILE(L"1;{}r"), height))
            {
                text.append(L"\x1b[").append(margins);
            }
        }
        if (isEnabled(L"?69"))
        {
            text.append(L"\x1b[").append(AnswerAfter(ask(L"\x1bP$qs\x1b\\"), L"1$r"));
        }

        text.append(L"\x1bP2$t").append(AnswerAfter(ask(L"\x1b[2$w"), L"2$u")).append(L"\x1b\\");
    }

    template<typename Ask>
    void AppendCursorStyle(std::wstring& text, Ask&& ask)
    {
        text.append(L"\x1b[").append(AnswerAfter(ask(L"\x1bP$q q\x1b\\"), L"1$r"));
    }

    // The cursor comes last, because some of the above moves it. This also has the character
    // sets, and whether the next character goes to the next line.
    template<typename Ask>
    void AppendCursor(std::wstring& text, Ask&& ask)
    {
        text.append(L"\x1bP1$t").append(AnswerAfter(ask(L"\x1b[1$w"), L"1$u")).append(L"\x1b\\");
        text.append(L"\x1b[").append(AnswerAfter(ask(L"\x1bP$qm\x1b\\"), L"1$r"));
    }

    // Rows of a buffer, to be printed from the top left on. After this, the cursor is anywhere.
    inline void AppendRows(std::wstring& text, const TextBuffer& buffer, const til::CoordType firstRow, const til::CoordType lastRow)
    {
        if (firstRow <= lastRow)
        {
            TextBuffer::SerializationState state;
            buffer.SerializeRows(firstRow, lastRow, SIZE_MAX, state, text);
            // Below the last row of the screen, this would scroll it.
            if (text.ends_with(L"\r\n"))
            {
                text.resize(text.size() - 2);
            }
        }
    }
}
