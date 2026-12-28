// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Mark mode with vi keys: the "viMode" setting. The keys and the motions are in
// ViMode.h; this is where they meet the buffer and the selection.

#include "pch.h"
#include "Terminal.hpp"

using namespace Microsoft::Terminal::Core;

namespace
{
    struct BufferText
    {
        const TextBuffer& Buffer;
        til::CoordType Last;

        int Width() const
        {
            return Buffer.GetSize().Width();
        }
        int LastRow() const noexcept
        {
            return Last;
        }
        bool Wraps(const int y) const
        {
            return Buffer.GetRowByOffset(y).WasWrapForced();
        }
        std::wstring_view Glyph(const int x, const int y) const
        {
            const auto& row = Buffer.GetRowByOffset(y);
            return row.DbcsAttrAt(x) == DbcsAttribute::Trailing ? std::wstring_view{} : row.GlyphAt(x);
        }
    };
}

// Below the last text there is nothing to go to, but the cursor can be there.
static BufferText _textOf(const TextBuffer& buffer)
{
    return { buffer, std::max(buffer.GetCursor().GetPosition().y, buffer.GetLastNonSpaceCharacter().y) };
}

void Terminal::SetViMode(const bool enabled, const ViMode::Keys& keys)
{
    _viModeEnabled = enabled;
    _viKeys = keys;
}

bool Terminal::InViMode() const noexcept
{
    // Selecting with the mouse takes the selection over.
    return _vi && _selectionMode == SelectionInteractionMode::Mark && _selection->active;
}

// Method Description:
// - Goes on from the selection that mark mode starts with.
void Terminal::_StartViMode()
{
    const auto text = _textOf(_activeBuffer());
    const ViMode::Motions motions{ text, _wordDelimiters };
    ViState vi;
    vi.Anchor = motions.Snap({ _selection->start.x, _selection->start.y });
    vi.Cursor = vi.Anchor;
    if (_selection->start != _selection->end)
    {
        vi.Selecting = _selection->blockSelection ? ViSelecting::Block : ViSelecting::Characters;
        vi.Cursor = _ViLast(_selection->end);
    }
    vi.Column = vi.Cursor.X;
    _vi = vi;
    _viKeys.Reset();
    _UpdateViSelection();
}

// The last character of a selection that ends before this cell.
ViMode::Point Terminal::_ViLast(const til::point end) const
{
    const auto text = _textOf(_activeBuffer());
    const ViMode::Motions motions{ text, _wordDelimiters };
    return end.x > 0 || end.y == 0 ? motions.Snap({ end.x - 1, end.y }) : motions.Snap({ text.Width() - 1, end.y - 1 });
}

// Method Description:
// - Selects what lies between where selecting began and where the cursor is. Vi
//   includes the character that the cursor is on.
void Terminal::_UpdateViSelection()
{
    const auto text = _textOf(_activeBuffer());
    const ViMode::Motions motions{ text, _wordDelimiters };
    _vi->Cursor = motions.Snap(_vi->Cursor);
    _vi->Anchor = _vi->Selecting == ViSelecting::Nothing ? _vi->Cursor : motions.Snap(_vi->Anchor);
    const auto first = std::min(_vi->Cursor, _vi->Anchor);
    const auto last = std::max(_vi->Cursor, _vi->Anchor);

    til::point start{ first.X, first.Y };
    til::point end = start;
    switch (_vi->Selecting)
    {
    case ViSelecting::Characters:
        end = { motions.After(last), last.Y };
        break;
    case ViSelecting::Lines:
        start.x = 0;
        end = { text.Width(), last.Y };
        break;
    case ViSelecting::Block:
        start.x = std::min(first.X, last.X);
        end = { std::max(motions.After(first), motions.After(last)), last.Y };
        break;
    default:
        break;
    }

    *_selection.write() = SelectionInfo{
        .start = start,
        .end = end,
        .pivot = start,
        .blockSelection = _vi->Selecting == ViSelecting::Block,
        .active = true,
    };
    _selectionEndpoint = SelectionEndpoint::End;
    _ScrollToPoint({ _vi->Cursor.X, _vi->Cursor.Y });
}

// Scrolls so that this row is the first that can be seen, as far as there are rows.
void Terminal::_ScrollViTo(const til::CoordType row)
{
    const auto top = _GetMutableViewport().Top();
    const auto offset = std::clamp(top - row, 0, top);
    if (_inAltBuffer() || offset == _scrollOffset)
    {
        return;
    }
    _scrollOffset = offset;
    _NotifyScrollEvent();
    _activeBuffer().TriggerScroll();
    _updateUrlDetection();
}

til::point Terminal::ViCursor() const noexcept
{
    return _vi ? til::point{ _vi->Cursor.X, _vi->Cursor.Y } : til::point{};
}

void Terminal::ViGoTo(const til::point position)
{
    _assertLocked();
    if (InViMode())
    {
        _vi->Cursor = { position.x, position.y };
        _vi->Column = position.x;
        _UpdateViSelection();
    }
}

bool Terminal::ViUsesKey(const std::wstring_view key) const
{
    return _viKeys.Uses(key);
}

bool Terminal::ViWaitsForCharacter() const noexcept
{
    return _viKeys.Finding();
}

// Method Description:
// - Presses a key in vi mode.
// Arguments:
// - key: the character it types, or its name between < and >. See ViMode.h.
// Return Value:
// - what is left to do for the caller, which is what a terminal can't do alone,
//   such as copying. None if there is nothing.
ViMode::Command Terminal::ViPress(const std::wstring_view key)
{
    using ViMode::Action;
    _assertLocked();
    if (!InViMode())
    {
        return {};
    }

    auto command = _viKeys.Press(key, _vi->Selecting != ViSelecting::Nothing);
    const auto text = _textOf(_activeBuffer());
    ViMode::Motions motions{ text, _wordDelimiters };
    const auto count = std::max(1, command.Count);

    const auto select = [&](const ViSelecting what) {
        if (_vi->Selecting == ViSelecting::Nothing)
        {
            _vi->Anchor = _vi->Cursor;
        }
        _vi->Selecting = _vi->Selecting == what ? ViSelecting::Nothing : what;
    };

    switch (command.What)
    {
    case Action::None:
        return {};
    case Action::Exit:
        if (_vi->Selecting == ViSelecting::Nothing)
        {
            return command;
        }
        _vi->Selecting = ViSelecting::Nothing;
        break;
    case Action::Select:
        select(ViSelecting::Characters);
        break;
    case Action::SelectLines:
        select(ViSelecting::Lines);
        break;
    case Action::SelectBlock:
        select(ViSelecting::Block);
        break;
    case Action::SelectAll:
        _vi->Selecting = ViSelecting::Lines;
        _vi->Anchor = { 0, 0 };
        _vi->Cursor = { 0, text.LastRow() };
        break;
    case Action::OtherEnd:
        std::swap(_vi->Cursor, _vi->Anchor);
        _vi->Column = _vi->Cursor.X;
        break;
    case Action::CopyLine:
        if (_vi->Selecting == ViSelecting::Nothing)
        {
            _vi->Anchor = _vi->Cursor;
            _vi->Cursor.Y += count - 1;
        }
        _vi->Selecting = ViSelecting::Lines;
        _UpdateViSelection();
        command.What = Action::Copy;
        return command;
    case Action::PreviousPrompt:
    case Action::NextPrompt:
    {
        std::vector<til::CoordType> rows;
        for (const auto& mark : _activeBuffer().GetMarkExtents())
        {
            rows.push_back(mark.start.y);
        }
        std::sort(rows.begin(), rows.end());
        for (auto i = 0; i < count; ++i)
        {
            if (command.What == Action::NextPrompt)
            {
                const auto it = std::upper_bound(rows.begin(), rows.end(), _vi->Cursor.Y);
                if (it == rows.end())
                {
                    break;
                }
                _vi->Cursor = { 0, *it };
            }
            else
            {
                const auto it = std::lower_bound(rows.begin(), rows.end(), _vi->Cursor.Y);
                if (it == rows.begin())
                {
                    break;
                }
                _vi->Cursor = { 0, *std::prev(it) };
            }
        }
        _vi->Column = 0;
        break;
    }
    case Action::PreviousLink:
    case Action::NextLink:
    {
        const auto before = *_selection;
        SelectHyperlink(command.What == Action::NextLink ? SearchDirection::Forward : SearchDirection::Backward);
        if (_selection->start != before.start || _selection->end != before.end)
        {
            _vi->Selecting = ViSelecting::Characters;
            _vi->Anchor = { _selection->start.x, _selection->start.y };
            _vi->Cursor = _ViLast(_selection->end);
            _vi->Column = _vi->Cursor.X;
        }
        break;
    }
    case Action::ScrollToTop:
        _ScrollViTo(_vi->Cursor.Y);
        break;
    case Action::ScrollToMiddle:
        _ScrollViTo(_vi->Cursor.Y - _GetMutableViewport().Height() / 2);
        break;
    case Action::ScrollToBottom:
        _ScrollViTo(_vi->Cursor.Y - _GetMutableViewport().Height() + 1);
        break;
    case Action::RepeatFind:
    case Action::RepeatFindBackward:
        if (_viLastFind.What == Action::None)
        {
            return {};
        }
        _vi->Cursor = motions.Repeat(_viLastFind, command.What == Action::RepeatFindBackward, command.Count, _vi->Cursor);
        _vi->Column = _vi->Cursor.X;
        break;
    case Action::Copy:
    case Action::OpenLink:
    case Action::Search:
    case Action::SearchBackward:
    case Action::NextMatch:
    case Action::PreviousMatch:
        return command;
    default:
        if (!command.Target.empty())
        {
            _viLastFind = command;
        }
        _vi->Cursor = motions.Move(command, _vi->Cursor, _vi->Column, { _VisibleStartIndex(), _VisibleEndIndex() });
        break;
    }
    _UpdateViSelection();
    return {};
}

// Method Description:
// - What to show of vi mode: where the cursor is on the screen, how wide the
//   character under it is, and the state it is in. Nothing if it is off.
std::optional<Terminal::ViInfo> Terminal::GetViInfo() const
{
    _assertLocked();
    if (!InViMode())
    {
        return std::nullopt;
    }
    const auto text = _textOf(_activeBuffer());
    const ViMode::Motions motions{ text, _wordDelimiters };
    const auto cursor = motions.Snap(_vi->Cursor);
    return ViInfo{
        .Position = { cursor.X, cursor.Y - _VisibleStartIndex() },
        .Cells = motions.After(cursor) - cursor.X,
        .Visible = cursor.Y >= _VisibleStartIndex() && cursor.Y <= _VisibleEndIndex(),
        .Selecting = _vi->Selecting,
        .Pending = _viKeys.Pending(),
    };
}
