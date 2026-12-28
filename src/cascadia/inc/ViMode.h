// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Vi keys for mark mode: which keys do what, and where a motion ends up. What
// is on screen is only ever asked for one cell at a time, so that all of this
// can be tested without a terminal.

#pragma once

#include <algorithm>
#include <array>
#include <compare>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ViMode
{
    enum class Action
    {
        None,
        Left,
        Down,
        Up,
        Right,
        NextWord,
        PreviousWord,
        WordEnd,
        NextBigWord,
        PreviousBigWord,
        BigWordEnd,
        LineStart,
        TextStart,
        LineEnd,
        Top,
        Bottom,
        ScreenTop,
        ScreenMiddle,
        ScreenBottom,
        HalfPageUp,
        HalfPageDown,
        PageUp,
        PageDown,
        PreviousParagraph,
        NextParagraph,
        FindForward,
        FindBackward,
        TillForward,
        TillBackward,
        RepeatFind,
        RepeatFindBackward,
        // From here on it isn't a motion.
        PreviousPrompt,
        NextPrompt,
        PreviousLink,
        NextLink,
        ScrollToTop,
        ScrollToMiddle,
        ScrollToBottom,
        Select,
        SelectLines,
        SelectBlock,
        OtherEnd,
        SelectAll,
        Copy,
        CopyLine,
        OpenLink,
        Search,
        SearchBackward,
        NextMatch,
        PreviousMatch,
        Exit,
    };

    inline constexpr std::array ActionNames{
        std::pair{ std::wstring_view{ L"left" }, Action::Left },
        std::pair{ std::wstring_view{ L"down" }, Action::Down },
        std::pair{ std::wstring_view{ L"up" }, Action::Up },
        std::pair{ std::wstring_view{ L"right" }, Action::Right },
        std::pair{ std::wstring_view{ L"nextWord" }, Action::NextWord },
        std::pair{ std::wstring_view{ L"previousWord" }, Action::PreviousWord },
        std::pair{ std::wstring_view{ L"wordEnd" }, Action::WordEnd },
        std::pair{ std::wstring_view{ L"nextBigWord" }, Action::NextBigWord },
        std::pair{ std::wstring_view{ L"previousBigWord" }, Action::PreviousBigWord },
        std::pair{ std::wstring_view{ L"bigWordEnd" }, Action::BigWordEnd },
        std::pair{ std::wstring_view{ L"lineStart" }, Action::LineStart },
        std::pair{ std::wstring_view{ L"textStart" }, Action::TextStart },
        std::pair{ std::wstring_view{ L"lineEnd" }, Action::LineEnd },
        std::pair{ std::wstring_view{ L"top" }, Action::Top },
        std::pair{ std::wstring_view{ L"bottom" }, Action::Bottom },
        std::pair{ std::wstring_view{ L"screenTop" }, Action::ScreenTop },
        std::pair{ std::wstring_view{ L"screenMiddle" }, Action::ScreenMiddle },
        std::pair{ std::wstring_view{ L"screenBottom" }, Action::ScreenBottom },
        std::pair{ std::wstring_view{ L"halfPageUp" }, Action::HalfPageUp },
        std::pair{ std::wstring_view{ L"halfPageDown" }, Action::HalfPageDown },
        std::pair{ std::wstring_view{ L"pageUp" }, Action::PageUp },
        std::pair{ std::wstring_view{ L"pageDown" }, Action::PageDown },
        std::pair{ std::wstring_view{ L"previousParagraph" }, Action::PreviousParagraph },
        std::pair{ std::wstring_view{ L"nextParagraph" }, Action::NextParagraph },
        std::pair{ std::wstring_view{ L"findForward" }, Action::FindForward },
        std::pair{ std::wstring_view{ L"findBackward" }, Action::FindBackward },
        std::pair{ std::wstring_view{ L"tillForward" }, Action::TillForward },
        std::pair{ std::wstring_view{ L"tillBackward" }, Action::TillBackward },
        std::pair{ std::wstring_view{ L"repeatFind" }, Action::RepeatFind },
        std::pair{ std::wstring_view{ L"repeatFindBackward" }, Action::RepeatFindBackward },
        std::pair{ std::wstring_view{ L"previousPrompt" }, Action::PreviousPrompt },
        std::pair{ std::wstring_view{ L"nextPrompt" }, Action::NextPrompt },
        std::pair{ std::wstring_view{ L"previousLink" }, Action::PreviousLink },
        std::pair{ std::wstring_view{ L"nextLink" }, Action::NextLink },
        std::pair{ std::wstring_view{ L"scrollToTop" }, Action::ScrollToTop },
        std::pair{ std::wstring_view{ L"scrollToMiddle" }, Action::ScrollToMiddle },
        std::pair{ std::wstring_view{ L"scrollToBottom" }, Action::ScrollToBottom },
        std::pair{ std::wstring_view{ L"select" }, Action::Select },
        std::pair{ std::wstring_view{ L"selectLines" }, Action::SelectLines },
        std::pair{ std::wstring_view{ L"selectBlock" }, Action::SelectBlock },
        std::pair{ std::wstring_view{ L"otherEnd" }, Action::OtherEnd },
        std::pair{ std::wstring_view{ L"selectAll" }, Action::SelectAll },
        std::pair{ std::wstring_view{ L"copy" }, Action::Copy },
        std::pair{ std::wstring_view{ L"copyLine" }, Action::CopyLine },
        std::pair{ std::wstring_view{ L"openLink" }, Action::OpenLink },
        std::pair{ std::wstring_view{ L"search" }, Action::Search },
        std::pair{ std::wstring_view{ L"searchBackward" }, Action::SearchBackward },
        std::pair{ std::wstring_view{ L"nextMatch" }, Action::NextMatch },
        std::pair{ std::wstring_view{ L"previousMatch" }, Action::PreviousMatch },
        std::pair{ std::wstring_view{ L"exit" }, Action::Exit },
    };

    // The keys of a shortcut are written one after the other: "gg", "zt",
    // "<ctrl+d>". A key that types nothing, and a character held down with ctrl,
    // has its name between < and >.
    inline constexpr std::array DefaultKeys{
        std::pair{ std::wstring_view{ L"h" }, Action::Left },
        std::pair{ std::wstring_view{ L"<left>" }, Action::Left },
        std::pair{ std::wstring_view{ L"<backspace>" }, Action::Left },
        std::pair{ std::wstring_view{ L"j" }, Action::Down },
        std::pair{ std::wstring_view{ L"<down>" }, Action::Down },
        std::pair{ std::wstring_view{ L"k" }, Action::Up },
        std::pair{ std::wstring_view{ L"<up>" }, Action::Up },
        std::pair{ std::wstring_view{ L"l" }, Action::Right },
        std::pair{ std::wstring_view{ L"<right>" }, Action::Right },
        std::pair{ std::wstring_view{ L" " }, Action::Right },
        std::pair{ std::wstring_view{ L"w" }, Action::NextWord },
        std::pair{ std::wstring_view{ L"<ctrl+right>" }, Action::NextWord },
        std::pair{ std::wstring_view{ L"b" }, Action::PreviousWord },
        std::pair{ std::wstring_view{ L"<ctrl+left>" }, Action::PreviousWord },
        std::pair{ std::wstring_view{ L"e" }, Action::WordEnd },
        std::pair{ std::wstring_view{ L"W" }, Action::NextBigWord },
        std::pair{ std::wstring_view{ L"B" }, Action::PreviousBigWord },
        std::pair{ std::wstring_view{ L"E" }, Action::BigWordEnd },
        std::pair{ std::wstring_view{ L"0" }, Action::LineStart },
        std::pair{ std::wstring_view{ L"<home>" }, Action::LineStart },
        std::pair{ std::wstring_view{ L"^" }, Action::TextStart },
        std::pair{ std::wstring_view{ L"$" }, Action::LineEnd },
        std::pair{ std::wstring_view{ L"<end>" }, Action::LineEnd },
        std::pair{ std::wstring_view{ L"gg" }, Action::Top },
        std::pair{ std::wstring_view{ L"<ctrl+home>" }, Action::Top },
        std::pair{ std::wstring_view{ L"G" }, Action::Bottom },
        std::pair{ std::wstring_view{ L"<ctrl+end>" }, Action::Bottom },
        std::pair{ std::wstring_view{ L"H" }, Action::ScreenTop },
        std::pair{ std::wstring_view{ L"M" }, Action::ScreenMiddle },
        std::pair{ std::wstring_view{ L"L" }, Action::ScreenBottom },
        std::pair{ std::wstring_view{ L"<ctrl+u>" }, Action::HalfPageUp },
        std::pair{ std::wstring_view{ L"<ctrl+d>" }, Action::HalfPageDown },
        std::pair{ std::wstring_view{ L"<ctrl+b>" }, Action::PageUp },
        std::pair{ std::wstring_view{ L"<pageup>" }, Action::PageUp },
        std::pair{ std::wstring_view{ L"<ctrl+f>" }, Action::PageDown },
        std::pair{ std::wstring_view{ L"<pagedown>" }, Action::PageDown },
        std::pair{ std::wstring_view{ L"{" }, Action::PreviousParagraph },
        std::pair{ std::wstring_view{ L"}" }, Action::NextParagraph },
        std::pair{ std::wstring_view{ L"f" }, Action::FindForward },
        std::pair{ std::wstring_view{ L"F" }, Action::FindBackward },
        std::pair{ std::wstring_view{ L"t" }, Action::TillForward },
        std::pair{ std::wstring_view{ L"T" }, Action::TillBackward },
        std::pair{ std::wstring_view{ L";" }, Action::RepeatFind },
        std::pair{ std::wstring_view{ L"," }, Action::RepeatFindBackward },
        std::pair{ std::wstring_view{ L"[[" }, Action::PreviousPrompt },
        std::pair{ std::wstring_view{ L"]]" }, Action::NextPrompt },
        std::pair{ std::wstring_view{ L"<shift+tab>" }, Action::PreviousLink },
        std::pair{ std::wstring_view{ L"<tab>" }, Action::NextLink },
        std::pair{ std::wstring_view{ L"zt" }, Action::ScrollToTop },
        std::pair{ std::wstring_view{ L"zz" }, Action::ScrollToMiddle },
        std::pair{ std::wstring_view{ L"zb" }, Action::ScrollToBottom },
        std::pair{ std::wstring_view{ L"v" }, Action::Select },
        std::pair{ std::wstring_view{ L"V" }, Action::SelectLines },
        std::pair{ std::wstring_view{ L"<ctrl+v>" }, Action::SelectBlock },
        std::pair{ std::wstring_view{ L"o" }, Action::OtherEnd },
        std::pair{ std::wstring_view{ L"<ctrl+a>" }, Action::SelectAll },
        std::pair{ std::wstring_view{ L"y" }, Action::Copy },
        std::pair{ std::wstring_view{ L"<enter>" }, Action::Copy },
        std::pair{ std::wstring_view{ L"yy" }, Action::CopyLine },
        std::pair{ std::wstring_view{ L"Y" }, Action::CopyLine },
        std::pair{ std::wstring_view{ L"gx" }, Action::OpenLink },
        std::pair{ std::wstring_view{ L"<ctrl+enter>" }, Action::OpenLink },
        std::pair{ std::wstring_view{ L"/" }, Action::Search },
        std::pair{ std::wstring_view{ L"?" }, Action::SearchBackward },
        std::pair{ std::wstring_view{ L"n" }, Action::NextMatch },
        std::pair{ std::wstring_view{ L"N" }, Action::PreviousMatch },
        std::pair{ std::wstring_view{ L"i" }, Action::Exit },
        std::pair{ std::wstring_view{ L"q" }, Action::Exit },
        std::pair{ std::wstring_view{ L"<esc>" }, Action::Exit },
    };

    // Nothing, if there is no such action. "none" takes a key away.
    inline std::optional<Action> ActionFromName(const std::wstring_view name)
    {
        if (name == L"none")
        {
            return Action::None;
        }
        const auto it = std::find_if(ActionNames.begin(), ActionNames.end(), [&](const auto& pair) { return pair.first == name; });
        return it == ActionNames.end() ? std::nullopt : std::optional{ it->second };
    }

    // Method Description:
    // - Reads a shortcut from the settings: the keys, a space and the action, such
    //   as "H lineStart" or "<ctrl+e> down".
    // Return Value:
    // - nothing, if it isn't one.
    inline std::optional<std::pair<std::wstring, Action>> ParseBinding(const std::wstring_view text)
    {
        const auto space = text.find_last_of(L' ');
        if (space == std::wstring_view::npos || space == 0)
        {
            return std::nullopt;
        }
        const auto action = ActionFromName(text.substr(space + 1));
        if (!action)
        {
            return std::nullopt;
        }

        std::wstring keys;
        for (auto rest = text.substr(0, space); !rest.empty();)
        {
            size_t size = 1;
            if (rest.front() == L'<')
            {
                size = rest.find(L'>') + 1;
                if (size < 3)
                {
                    return std::nullopt;
                }
            }
            else if (rest.front() == L' ')
            {
                return std::nullopt;
            }
            const auto key = rest.substr(0, size);
            keys.append(key == L"<space>" ? std::wstring_view{ L" " } : key);
            rest.remove_prefix(size);
        }
        return std::pair{ std::move(keys), *action };
    }

    struct Command
    {
        Action What{ Action::None };
        // How often, or which line for Top and Bottom. 0 if no number was typed.
        int Count{ 0 };
        // What FindForward and its like look for.
        std::wstring Target;
    };

    // Turns the keys, as they are pressed, into commands.
    class Keys
    {
    public:
        Keys()
        {
            for (const auto& [keys, action] : DefaultKeys)
            {
                _bindings.emplace(keys, action);
            }
        }

        void Bind(const std::wstring_view keys, const Action action)
        {
            if (keys.empty())
            {
                return;
            }
            if (action == Action::None)
            {
                _bindings.erase(std::wstring{ keys });
            }
            else
            {
                _bindings.insert_or_assign(std::wstring{ keys }, action);
            }
        }

        // Whether any shortcut has this key in it.
        bool Uses(const std::wstring_view key) const
        {
            return std::any_of(_bindings.begin(), _bindings.end(), [&](const auto& pair) { return pair.first.find(key) != std::wstring::npos; });
        }

        // Whether the next key is a character to look for, whatever it is.
        bool Finding() const noexcept
        {
            return _find != Action::None;
        }

        // Method Description:
        // - Takes one more key.
        // Arguments:
        // - key: the character it types, or its name between < and >.
        // - selecting: whether something is selected, so that y copies that
        //   rather than waiting for the second y.
        // Return Value:
        // - what to do now. Its action is None if there is more to come, or if the
        //   keys mean nothing.
        Command Press(const std::wstring_view key, const bool selecting)
        {
            if (_find != Action::None)
            {
                Command command{ std::exchange(_find, Action::None), _count, {} };
                Reset();
                if (key.size() > 1 && key.front() == L'<')
                {
                    // Not a character. Escape is how one gets out of this.
                    return {};
                }
                command.Target = key;
                return command;
            }

            if (_pressed.empty() && key.size() == 1 && ((key[0] >= L'1' && key[0] <= L'9') || (key[0] == L'0' && _count)))
            {
                _count = std::min(_count * 10 + (key[0] - L'0'), 99999);
                return {};
            }

            const auto waiting = !_pressed.empty() || _count;
            _pressed.append(key);

            const auto exact = _bindings.find(_pressed);
            const auto next = _bindings.upper_bound(_pressed);
            const auto more = next != _bindings.end() && next->first.starts_with(_pressed);
            if (exact != _bindings.end() && (!more || (exact->second == Action::Copy && selecting)))
            {
                const Command command{ exact->second, _count, {} };
                if (command.What >= Action::FindForward && command.What <= Action::TillBackward)
                {
                    _find = command.What;
                    return {};
                }
                Reset();
                if (command.What == Action::Exit && waiting)
                {
                    // Only takes the number back.
                    return {};
                }
                return command;
            }
            if (!more)
            {
                Reset();
            }
            return {};
        }

        // What was pressed and still waits for more.
        std::wstring Pending() const
        {
            // What f and its like were typed with is gone by now, but it is one of these.
            const auto find = _find == Action::FindForward ? L"f" : _find == Action::FindBackward ? L"F" : _find == Action::TillForward ? L"t" : _find == Action::TillBackward ? L"T" : L"";
            return (_count ? std::to_wstring(_count) : std::wstring{}) + (_find == Action::None ? _pressed : std::wstring{ find });
        }

        void Reset() noexcept
        {
            _count = 0;
            _pressed.clear();
            _find = Action::None;
        }

    private:
        std::map<std::wstring, Action, std::less<>> _bindings;
        std::wstring _pressed;
        int _count{ 0 };
        Action _find{ Action::None };
    };

    struct Point
    {
        int X{ 0 };
        int Y{ 0 };
        auto operator<=>(const Point& other) const noexcept
        {
            return std::pair{ Y, X } <=> std::pair{ other.Y, other.X };
        }
        bool operator==(const Point&) const noexcept = default;
    };

    // Which rows can be seen.
    struct Screen
    {
        int Top{ 0 };
        int Bottom{ 0 };
    };

    // Moves over text. What it moves over has to have
    //   int Width() and int LastRow(), of cells and rows,
    //   std::wstring_view Glyph(int x, int y): what is in a cell, and nothing in
    //     the second half of a wide one,
    //   bool Wraps(int y): whether the row goes on in the next one.
    template<typename Text>
    class Motions
    {
    public:
        explicit Motions(const Text& text, const std::wstring_view delimiters) :
            _text{ text }, _delimiters{ delimiters } {}

        // Method Description:
        // - Where a motion ends. Stays where it is if there is nowhere to go.
        // Arguments:
        // - column: the column that up and down try to stay in.
        Point Move(const Command& command, Point at, int& column, const Screen screen)
        {
            at = Snap(at);
            const auto count = std::max(1, command.Count);
            const auto page = std::max(1, screen.Bottom - screen.Top + 1);
            const auto vertical = [&](const int rows) {
                const auto y = std::clamp(at.Y + rows, 0, _text.LastRow());
                return Snap({ std::min(column, std::max(0, _text.Width() - 1)), y });
            };

            switch (command.What)
            {
            case Action::Down:
                return vertical(count);
            case Action::Up:
                return vertical(-count);
            case Action::HalfPageDown:
                return vertical(count * std::max(1, page / 2));
            case Action::HalfPageUp:
                return vertical(-count * std::max(1, page / 2));
            case Action::PageDown:
                return vertical(count * page);
            case Action::PageUp:
                return vertical(-count * page);
            default:
                break;
            }

            const auto to = _Horizontal(command, at, count, screen);
            column = command.What == Action::LineEnd ? _text.Width() - 1 : to.X;
            return to;
        }

        // The first cell of the character that a cell is part of.
        Point Snap(Point at) const
        {
            at.Y = std::clamp(at.Y, 0, _text.LastRow());
            at.X = std::clamp(at.X, 0, std::max(0, _text.Width() - 1));
            while (at.X > 0 && _text.Glyph(at.X, at.Y).empty())
            {
                --at.X;
            }
            return at;
        }

        // The cell after a character, which may be one past the end of the row.
        int After(const Point at) const
        {
            auto x = at.X + 1;
            while (x < _text.Width() && _text.Glyph(x, at.Y).empty())
            {
                ++x;
            }
            return x;
        }

        // The last character of a row that isn't a space, or the first cell.
        int LastText(const int y) const
        {
            auto x = _text.Width() - 1;
            while (x > 0 && _IsSpace({ x, y }))
            {
                --x;
            }
            return Snap({ x, y }).X;
        }

    private:
        enum class Kind
        {
            Space,
            Delimiter,
            Word,
        };

        bool _IsSpace(const Point at) const
        {
            const auto glyph = _text.Glyph(at.X, at.Y);
            return glyph == L" " || (glyph.empty() && at.X == 0);
        }

        Kind _KindOf(const Point at, const bool big) const
        {
            const auto cell = Snap(at);
            if (_IsSpace(cell))
            {
                return Kind::Space;
            }
            const auto glyph = _text.Glyph(cell.X, cell.Y);
            return !big && glyph.size() == 1 && _delimiters.find(glyph[0]) != std::wstring_view::npos ? Kind::Delimiter : Kind::Word;
        }

        // One character on or back, over the ends of rows. False at the end of all.
        bool _Next(Point& at) const
        {
            if (const auto x = After(at); x < _text.Width())
            {
                at.X = x;
                return true;
            }
            if (at.Y >= _text.LastRow())
            {
                return false;
            }
            at = { 0, at.Y + 1 };
            return true;
        }

        bool _Previous(Point& at) const
        {
            if (at.X > 0)
            {
                at = Snap({ at.X - 1, at.Y });
                return true;
            }
            if (at.Y <= 0)
            {
                return false;
            }
            at = Snap({ _text.Width() - 1, at.Y - 1 });
            return true;
        }

        // Whether a word can't go on from one of these to the other, because a
        // row that isn't wrapped ends between them.
        bool _Apart(const Point a, const Point b) const
        {
            return a.Y != b.Y && !_text.Wraps(std::min(a.Y, b.Y));
        }

        Point _NextWord(const Point from, const bool big) const
        {
            auto at = from;
            const auto kind = _KindOf(at, big);
            auto left = kind == Kind::Space;
            for (auto last = at; _Next(at); last = at)
            {
                const auto now = _KindOf(at, big);
                left = left || now != kind || _Apart(last, at);
                if (left && now != Kind::Space)
                {
                    return at;
                }
            }
            return from;
        }

        Point _WordEnd(const Point from, const bool big) const
        {
            auto at = from;
            do
            {
                if (!_Next(at))
                {
                    return from;
                }
            } while (_KindOf(at, big) == Kind::Space);
            const auto kind = _KindOf(at, big);
            for (auto next = at; _Next(next) && _KindOf(next, big) == kind && !_Apart(at, next);)
            {
                at = next;
            }
            return at;
        }

        Point _PreviousWord(const Point from, const bool big) const
        {
            auto at = from;
            do
            {
                if (!_Previous(at))
                {
                    return from;
                }
            } while (_KindOf(at, big) == Kind::Space);
            const auto kind = _KindOf(at, big);
            for (auto next = at; _Previous(next) && _KindOf(next, big) == kind && !_Apart(at, next);)
            {
                at = next;
            }
            return at;
        }

        bool _Blank(const int y) const
        {
            return LastText(y) == 0 && _IsSpace({ 0, y });
        }

        // To the empty row before or after the text that this is in.
        Point _Paragraph(const Point from, const int step) const
        {
            auto y = from.Y;
            while (y >= 0 && y <= _text.LastRow() && _Blank(y))
            {
                y += step;
            }
            while (y >= 0 && y <= _text.LastRow() && !_Blank(y))
            {
                y += step;
            }
            return y < 0 ? Point{ 0, 0 } : y > _text.LastRow() ? Point{ LastText(_text.LastRow()), _text.LastRow() } : Point{ 0, y };
        }

        Point _FirstText(const int y) const
        {
            Point at{ 0, y };
            while (at.X < _text.Width() - 1 && _IsSpace(at))
            {
                ++at.X;
            }
            return _IsSpace(at) ? Point{ 0, y } : at;
        }

        // Only within the row, as vi does.
        Point _Find(const Command& command, const Point from, const int count, const bool again) const
        {
            const auto forward = command.What == Action::FindForward || command.What == Action::TillForward;
            const auto till = command.What == Action::TillForward || command.What == Action::TillBackward;
            auto at = from;
            const auto step = [&]() {
                if (forward)
                {
                    const auto x = After(at);
                    if (x >= _text.Width())
                    {
                        return false;
                    }
                    at.X = x;
                    return true;
                }
                if (at.X == 0)
                {
                    return false;
                }
                at = Snap({ at.X - 1, at.Y });
                return true;
            };
            auto found = 0;
            auto before = at;
            auto first = true;
            while (step())
            {
                // Repeating "till" from right before the character would never get on.
                if (_text.Glyph(at.X, at.Y) == command.Target && !(again && till && first) && ++found == count)
                {
                    return till ? before : at;
                }
                first = false;
                before = at;
            }
            return from;
        }

        Point _Horizontal(const Command& command, Point at, const int count, const Screen screen)
        {
            const auto times = [&](auto&& once) {
                for (auto i = 0; i < count; ++i)
                {
                    const auto to = once(at);
                    if (to == at)
                    {
                        break;
                    }
                    at = to;
                }
                return at;
            };

            switch (command.What)
            {
            case Action::Left:
                return times([&](const Point p) { return p.X ? Snap({ p.X - 1, p.Y }) : p; });
            case Action::Right:
                return times([&](const Point p) { const auto x = After(p); return x < _text.Width() ? Point{ x, p.Y } : p; });
            case Action::NextWord:
            case Action::NextBigWord:
                return times([&](const Point p) { return _NextWord(p, command.What == Action::NextBigWord); });
            case Action::PreviousWord:
            case Action::PreviousBigWord:
                return times([&](const Point p) { return _PreviousWord(p, command.What == Action::PreviousBigWord); });
            case Action::WordEnd:
            case Action::BigWordEnd:
                return times([&](const Point p) { return _WordEnd(p, command.What == Action::BigWordEnd); });
            case Action::PreviousParagraph:
                return times([&](const Point p) { return _Paragraph(p, -1); });
            case Action::NextParagraph:
                return times([&](const Point p) { return _Paragraph(p, 1); });
            case Action::LineStart:
                return { 0, at.Y };
            case Action::TextStart:
                return _FirstText(at.Y);
            case Action::LineEnd:
            {
                const auto y = std::min(at.Y + count - 1, _text.LastRow());
                return { LastText(y), y };
            }
            case Action::Top:
                return _FirstText(std::min(count - 1, _text.LastRow()));
            case Action::Bottom:
                return _FirstText(command.Count ? std::min(count - 1, _text.LastRow()) : _text.LastRow());
            case Action::ScreenTop:
                return _FirstText(std::clamp(screen.Top + count - 1, screen.Top, _LastSeen(screen)));
            case Action::ScreenMiddle:
                return _FirstText((screen.Top + _LastSeen(screen)) / 2);
            case Action::ScreenBottom:
                return _FirstText(std::clamp(_LastSeen(screen) - count + 1, screen.Top, _LastSeen(screen)));
            case Action::FindForward:
            case Action::FindBackward:
            case Action::TillForward:
            case Action::TillBackward:
                return _Find(command, at, count, false);
            default:
                return at;
            }
        }

        int _LastSeen(const Screen screen) const
        {
            return std::max(screen.Top, std::min(screen.Bottom, _text.LastRow()));
        }

    public:
        // ; and , do the last f, F, t or T again.
        Point Repeat(Command last, const bool backward, const int count, const Point at) const
        {
            if (backward)
            {
                switch (last.What)
                {
                case Action::FindForward:
                    last.What = Action::FindBackward;
                    break;
                case Action::FindBackward:
                    last.What = Action::FindForward;
                    break;
                case Action::TillForward:
                    last.What = Action::TillBackward;
                    break;
                default:
                    last.What = Action::TillForward;
                    break;
                }
            }
            return _Find(last, Snap(at), std::max(1, count), true);
        }

    private:
        const Text& _text;
        std::wstring_view _delimiters;
    };
}
