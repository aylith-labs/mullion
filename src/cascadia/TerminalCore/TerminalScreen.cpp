// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// For a program that keeps running without a window. The window it comes back in is another
// terminal, and the program doesn't know that. So this one has to look and behave the same.

#include "pch.h"
#include "Terminal.hpp"

using namespace Microsoft::Terminal::Core;
using namespace Microsoft::Console::VirtualTerminal;

// The part of an answer that starts after the marker.
static std::wstring_view _answerAfter(const std::wstring_view answer, const std::wstring_view marker) noexcept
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

// Rows of a buffer, to be printed from the top left on. After this, the cursor is anywhere.
static void _appendRows(const TextBuffer& buffer, const til::CoordType firstRow, std::wstring& text)
{
    const auto lastRow = buffer.GetLastNonSpaceCharacter(nullptr).y;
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

// Method Description:
// - Describes the screen and the state of the terminal, for a new terminal with the same
//   history: one that got the text of SerializeMainBuffer, but without its last line break.
//   This terminal is of no use afterwards.
// Return Value:
// - What to print there, before anything else the program prints.
std::wstring Terminal::SerializeScreen()
{
    _assertLocked();

    // The rest of it is what the program prints next.
    const auto unfinished = _stateMachine->TakeUnfinishedSequence();

    // A terminal can be asked for most of its state, and gives it in the form that sets it again.
    const auto ask = [&](const std::wstring_view question) {
        std::wstring answer;
        auto previous = std::exchange(_pfnWriteInput, [&](const std::wstring_view text) { answer.append(text); });
        const auto restore = wil::scope_exit([&]() noexcept { _pfnWriteInput = std::move(previous); });
        _stateMachine->ProcessString(question);
        return answer;
    };
    const auto isEnabled = [&](const std::wstring_view mode) {
        return ask(fmt::format(FMT_COMPILE(L"\x1b[{}$p"), mode)).find(L";1$y") != std::wstring::npos;
    };

    std::wstring screen;
    const auto height = _mutableViewport.Height();
    const auto top = _mutableViewport.Top();

    // The other terminal ends with the last row that has text. Go down from there, until the
    // same row is at the top. What's on the screen is in the history as well, and replaced.
    const auto lastRow = _mainBuffer->GetLastNonSpaceCharacter(nullptr).y;
    screen.append(L"\x1b[m");
    for (auto row = lastRow; row < top + height - 1; ++row)
    {
        screen.append(L"\r\n");
    }
    screen.append(L"\x1b[H\x1b[J");
    _appendRows(*_mainBuffer, top, screen);

    if (_inAltBuffer())
    {
        // Where the cursor is when the program leaves it.
        const auto cursor = _mainBuffer->GetCursor().GetPosition();
        fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[m\x1b[{};{}H\x1b[?1049h\x1b[H"), cursor.y - top + 1, cursor.x + 1);
        _appendRows(*_altBuffer, 0, screen);
    }

    // Those that are off in a new terminal...
    for (const std::wstring_view mode : { L"4", L"20", L"?1", L"?5", L"?66", L"?67", L"?69", L"?80", L"?117", L"?1000", L"?1002", L"?1003", L"?1004", L"?1005", L"?1006", L"?2004", L"?9001" })
    {
        if (isEnabled(mode))
        {
            fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[{}h"), mode);
        }
    }
    // ...and those that are on.
    for (const std::wstring_view mode : { L"?7", L"?8", L"?25", L"?1007" })
    {
        fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[{}{}"), mode, isEnabled(mode) ? L'h' : L'l');
    }

    if (const auto answer = ask(L"\x1b[?u"); !answer.empty())
    {
        const auto flags = std::wstring_view{ answer }.substr(answer.find(L'?') + 1);
        fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[={};1u"), flags.substr(0, flags.find(L'u')));
    }

    // Margins are only there if they are not the whole screen. The new one can have another size.
    if (const auto answer = ask(L"\x1bP$qr\x1b\\"); !answer.empty())
    {
        const auto margins = _answerAfter(answer, L"1$r");
        if (margins != fmt::format(FMT_COMPILE(L"1;{}r"), _GetMutableViewport().Height()))
        {
            screen.append(L"\x1b[").append(margins);
        }
    }
    if (isEnabled(L"?69"))
    {
        screen.append(L"\x1b[").append(_answerAfter(ask(L"\x1bP$qs\x1b\\"), L"1$r"));
    }

    screen.append(L"\x1bP2$t").append(_answerAfter(ask(L"\x1b[2$w"), L"2$u")).append(L"\x1b\\");

    if (_activeBuffer().GetCursor().GetType() != GetUserDefaultCursorStyle().first)
    {
        screen.append(L"\x1b[").append(_answerAfter(ask(L"\x1bP$q q\x1b\\"), L"1$r"));
    }

    // Colors that a program has changed. The others follow the color scheme.
    const auto& colors = _renderSettings.GetColorTable();
    const auto& defaultColors = _renderSettings.GetDefaultColorTable();
    const auto appendColor = [&](const size_t index, const std::wstring_view command) {
        const til::color color{ til::at(colors, index) };
        if (til::at(colors, index) != til::at(defaultColors, index) && til::at(colors, index) != INVALID_COLOR)
        {
            fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b]{};rgb:{:02x}/{:02x}/{:02x}\x1b\\"), command, color.r, color.g, color.b);
        }
    };
    for (size_t i = 0; i < 256; ++i)
    {
        appendColor(i, fmt::format(FMT_COMPILE(L"4;{}"), i));
    }
    appendColor(TextColor::DEFAULT_FOREGROUND, L"10");
    appendColor(TextColor::DEFAULT_BACKGROUND, L"11");
    appendColor(TextColor::CURSOR_COLOR, L"12");

    if (_title)
    {
        screen.append(L"\x1b]2;").append(*_title).append(L"\x1b\\");
    }

    // The cursor comes last, because some of the above moves it. This also has the character
    // sets, and whether the next character goes to the next line.
    screen.append(L"\x1bP1$t").append(_answerAfter(ask(L"\x1b[1$w"), L"1$u")).append(L"\x1b\\");
    screen.append(L"\x1b[").append(_answerAfter(ask(L"\x1bP$qm\x1b\\"), L"1$r"));

    screen.append(unfinished);
    return screen;
}
