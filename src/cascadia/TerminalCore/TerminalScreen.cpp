// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// For a program that keeps running without a window. The window it comes back in is another
// terminal, and the program doesn't know that. So this one has to look and behave the same.

#include "pch.h"
#include "Terminal.hpp"
#include "../inc/KeptScreen.h"
#include "../../terminal/adapter/TerminalState.hpp"

using namespace Microsoft::Terminal::Core;
using namespace Microsoft::Console::VirtualTerminal;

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
    TerminalState::AppendRows(screen, *_mainBuffer, top, lastRow);

    if (_inAltBuffer())
    {
        // Where the cursor is when the program leaves it.
        const auto cursor = _mainBuffer->GetCursor().GetPosition();
        fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[m\x1b[{};{}H\x1b[?1049h\x1b[H"), cursor.y - top + 1, cursor.x + 1);
        TerminalState::AppendRows(screen, *_altBuffer, 0, _altBuffer->GetLastNonSpaceCharacter(nullptr).y);
    }

    TerminalState::AppendModes(screen, _GetMutableViewport().Height(), ask);

    if (const auto answer = ask(L"\x1b[?u"); !answer.empty())
    {
        const auto flags = std::wstring_view{ answer }.substr(answer.find(L'?') + 1);
        fmt::format_to(std::back_inserter(screen), FMT_COMPILE(L"\x1b[={};1u"), flags.substr(0, flags.find(L'u')));
    }

    if (_activeBuffer().GetCursor().GetType() != GetUserDefaultCursorStyle().first)
    {
        TerminalState::AppendCursorStyle(screen, ask);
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

    TerminalState::AppendCursor(screen, ask);

    screen.append(unfinished);
    return screen;
}

// Method Description:
// - For a program that has outlived a crash. Its screen is printed next, from the top left on, and
//   the saved text above may end with some of the same rows. Moves that part, or the end of the
//   text, to the top of the viewport. See KeptScreen.h.
// Arguments:
// - rows: the text of the rows of that screen.
void Terminal::MakeRoomForScreen(const std::wstring_view rows)
{
    _assertLocked();

    const auto height = _mutableViewport.Height();
    auto lastRow = _mainBuffer->GetLastNonSpaceCharacter(nullptr).y;
    std::vector<std::wstring_view> saved;
    for (auto row = std::max(0, lastRow - height + 1); row <= lastRow; ++row)
    {
        saved.push_back(Mullion::KeptScreen::WithoutTrailingSpaces(_mainBuffer->GetRowByOffset(row).GetText()));
    }
    if (lastRow == 0 && saved.front().empty())
    {
        // There's no text at all.
        saved.clear();
        lastRow = -1;
    }

    const auto overlap = gsl::narrow_cast<til::CoordType>(Mullion::KeptScreen::FindOverlap(saved, Mullion::KeptScreen::SplitRows(rows)));
    const auto top = lastRow + 1 - overlap;
    std::wstring text{ L"\x1b[m" };
    for (auto row = _mainBuffer->GetCursor().GetPosition().y; row < top + height - 1; ++row)
    {
        text.append(L"\r\n");
    }
    _stateMachine->ProcessString(text);
}
