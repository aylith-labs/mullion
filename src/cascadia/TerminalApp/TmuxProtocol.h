/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- TmuxProtocol.h

Abstract:
- What tmux writes and reads in control mode (tmux -CC), without anything that knows about
  windows: lines, ids, layouts, the text of a pane, keys, and what brings back the state of
  a pane. TmuxControl.cpp does the rest.
--*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Mullion::Tmux
{
    // Takes what arrives in pieces of any size and hands out whole lines, without their line end.
    // The ESC that ends control mode is a line of its own.
    class LineReader
    {
    public:
        template<typename F>
        void Feed(std::wstring_view text, F&& onLine)
        {
            while (!text.empty())
            {
                const auto end = text.find_first_of(L"\n\x1b");
                _line.append(text.substr(0, end));
                if (end == std::wstring_view::npos)
                {
                    return;
                }
                const auto escape = text[end] == L'\x1b';
                text.remove_prefix(end + 1);

                if (!_line.empty() && _line.back() == L'\r')
                {
                    _line.pop_back();
                }
                if (!escape || !_line.empty())
                {
                    onLine(std::exchange(_line, {}));
                }
                if (escape)
                {
                    onLine(std::wstring{ L"\x1b" });
                }
            }
        }

        void Clear() noexcept
        {
            _line.clear();
        }

    private:
        std::wstring _line;
    };

    // The next word of a line, which is taken off it.
    inline std::wstring_view NextWord(std::wstring_view& line) noexcept
    {
        const auto end = std::min(line.size(), line.find(L' '));
        const auto word = line.substr(0, end);
        line.remove_prefix(std::min(line.size(), end + 1));
        return word;
    }

    inline std::optional<int64_t> Number(const std::wstring_view text) noexcept
    {
        if (text.empty() || text.size() > 10)
        {
            return std::nullopt;
        }
        int64_t value = 0;
        for (const auto ch : text)
        {
            if (ch < L'0' || ch > L'9')
            {
                return std::nullopt;
            }
            value = value * 10 + (ch - L'0');
        }
        return value;
    }

    // $1 is a session, @1 a window and %1 a pane.
    inline std::optional<int64_t> Id(const wchar_t kind, const std::wstring_view text) noexcept
    {
        return text.size() > 1 && text.front() == kind ? Number(text.substr(1)) : std::nullopt;
    }

    // How a window is divided. Sizes are in cells; there is one cell between two panes.
    //   120x29,0,0,2                                  one pane, %2
    //   120x29,0,0{60x29,0,0,0,59x29,61,0,1}          two side by side
    //   120x29,0,0[120x14,0,0,0,120x14,0,15,1]        two on top of each other
    struct Layout
    {
        enum class Kind
        {
            Pane,
            Columns,
            Rows,
        };

        Kind kind{ Kind::Pane };
        int width{ 0 };
        int height{ 0 };
        int64_t pane{ -1 };
        std::vector<Layout> children;

        // Whether the same panes are at the same places. They may have other sizes.
        bool SameShape(const Layout& other) const noexcept
        {
            return kind == other.kind && pane == other.pane &&
                   std::equal(children.begin(), children.end(), other.children.begin(), other.children.end(), [](const auto& a, const auto& b) { return a.SameShape(b); });
        }

        template<typename F>
        void ForEachPane(F&& f) const
        {
            if (kind == Kind::Pane)
            {
                f(*this);
                return;
            }
            for (const auto& child : children)
            {
                child.ForEachPane(f);
            }
        }

        bool Contains(const int64_t id) const
        {
            auto found = false;
            ForEachPane([&](const Layout& leaf) { found = found || leaf.pane == id; });
            return found;
        }

        int Panes() const
        {
            auto count = 0;
            ForEachPane([&](const Layout&) { ++count; });
            return count;
        }

        int64_t FirstPane() const noexcept
        {
            return kind == Kind::Pane ? pane : children.front().FirstPane();
        }

        // The part that the children from `begin` to `middle` have of what the ones from `begin`
        // to `end` take. Each has the cell between it and the next one on its side.
        float Share(const size_t begin, const size_t middle, const size_t end) const noexcept
        {
            const auto sum = [&](const size_t from, const size_t to) {
                auto cells = 0;
                for (auto i = from; i < to; ++i)
                {
                    cells += (kind == Kind::Columns ? children[i].width : children[i].height) + 1;
                }
                return static_cast<float>(cells);
            };
            return sum(begin, middle) / sum(begin, end);
        }

        // The part that this pane is a child of, and which one it is.
        std::pair<const Layout*, size_t> ParentOf(const int64_t id) const noexcept
        {
            for (size_t i = 0; i < children.size(); ++i)
            {
                if (children[i].kind == Kind::Pane)
                {
                    if (children[i].pane == id)
                    {
                        return { this, i };
                    }
                }
                else if (const auto found = children[i].ParentOf(id); found.first)
                {
                    return found;
                }
            }
            return {};
        }
    };

    namespace details
    {
        inline std::optional<int64_t> LayoutNumber(std::wstring_view& text) noexcept
        {
            const auto end = std::min(text.size(), text.find_first_not_of(L"0123456789"));
            const auto value = Number(text.substr(0, end));
            text.remove_prefix(end);
            return value;
        }

        inline bool Skip(std::wstring_view& text, const wchar_t ch) noexcept
        {
            if (text.empty() || text.front() != ch)
            {
                return false;
            }
            text.remove_prefix(1);
            return true;
        }

        inline std::optional<Layout> ParseCell(std::wstring_view& text, const int depth)
        {
            Layout cell;
            const auto width = LayoutNumber(text);
            const auto height = width && Skip(text, L'x') ? LayoutNumber(text) : std::nullopt;
            const auto x = height && Skip(text, L',') ? LayoutNumber(text) : std::nullopt;
            const auto y = x && Skip(text, L',') ? LayoutNumber(text) : std::nullopt;
            if (!y || depth > 64)
            {
                return std::nullopt;
            }
            cell.width = static_cast<int>(*width);
            cell.height = static_cast<int>(*height);

            if (Skip(text, L','))
            {
                const auto id = LayoutNumber(text);
                if (!id)
                {
                    return std::nullopt;
                }
                cell.pane = *id;
                return cell;
            }

            const auto columns = Skip(text, L'{');
            if (!columns && !Skip(text, L'['))
            {
                return std::nullopt;
            }
            cell.kind = columns ? Layout::Kind::Columns : Layout::Kind::Rows;
            do
            {
                auto child = ParseCell(text, depth + 1);
                if (!child)
                {
                    return std::nullopt;
                }
                cell.children.emplace_back(std::move(*child));
            } while (Skip(text, L','));
            if (!Skip(text, columns ? L'}' : L']'))
            {
                return std::nullopt;
            }
            return cell;
        }
    }

    // text starts with a checksum: cafd,120x29,0,0,0
    inline std::optional<Layout> ParseLayout(std::wstring_view text)
    {
        const auto comma = text.find(L',');
        if (comma == std::wstring_view::npos)
        {
            return std::nullopt;
        }
        text.remove_prefix(comma + 1);
        auto layout = details::ParseCell(text, 0);
        return text.empty() ? std::move(layout) : std::nullopt;
    }

    // tmux writes control characters and the backslash as \ooo, and in a captured pane
    // the backslash as two of them.
    inline std::wstring Unescape(const std::wstring_view text)
    {
        std::wstring out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            const auto digit = [&](const size_t at) {
                return at < text.size() && text[at] >= L'0' && text[at] <= L'7';
            };
            if (text[i] == L'\\' && digit(i + 1) && digit(i + 2) && digit(i + 3))
            {
                out.push_back(static_cast<wchar_t>((text[i + 1] - L'0') * 64 + (text[i + 2] - L'0') * 8 + (text[i + 3] - L'0')));
                i += 3;
                continue;
            }
            out.push_back(text[i]);
            if (text[i] == L'\\' && i + 1 < text.size() && text[i + 1] == L'\\')
            {
                ++i;
            }
        }
        return out;
    }

    // A text as one argument of a command, whatever is in it.
    inline std::wstring Quote(const std::wstring_view text)
    {
        std::wstring out{ L"'" };
        for (const auto ch : text)
        {
            if (ch == L'\'')
            {
                out += L"'\\''";
            }
            else if (ch >= L' ')
            {
                out.push_back(ch);
            }
        }
        return out + L"'";
    }

    // The commands that type `keys` into a pane. A long text, such as something that was pasted,
    // takes more than one.
    inline std::vector<std::wstring> SendKeys(const int64_t pane, const std::wstring_view keys)
    {
        static constexpr size_t atOnce = 500;
        std::vector<std::wstring> commands;
        size_t count = 0;
        for (size_t i = 0; i < keys.size(); ++i)
        {
            uint32_t ch = keys[i];
            if (ch >= 0xD800 && ch < 0xDC00 && i + 1 < keys.size() && keys[i + 1] >= 0xDC00 && keys[i + 1] < 0xE000)
            {
                ch = 0x10000 + ((ch - 0xD800) << 10) + (static_cast<uint32_t>(keys[++i]) - 0xDC00);
            }
            if (count % atOnce == 0)
            {
                commands.emplace_back(L"send-keys -t %" + std::to_wstring(pane));
            }
            ++count;

            wchar_t hex[12];
            swprintf_s(hex, L" 0x%x", ch);
            commands.back().append(hex);
        }
        for (auto& command : commands)
        {
            command.push_back(L'\n');
        }
        return commands;
    }

    // What list-panes says about each pane, so that a program finds its terminal as it left it.
    // A word that this tmux doesn't know about is empty.
    inline constexpr std::wstring_view PaneStateFormat{
        L"pane=#{pane_id} history=#{history_size} x=#{cursor_x} y=#{cursor_y} rows=#{pane_height} alt=#{alternate_on} savedx=#{alternate_saved_x} savedy=#{alternate_saved_y} "
        L"top=#{scroll_region_upper} bottom=#{scroll_region_lower} cursor=#{cursor_flag} insert=#{insert_flag} origin=#{origin_flag} wrap=#{wrap_flag} "
        L"cursorkeys=#{keypad_cursor_flag} keypad=#{keypad_flag} click=#{mouse_standard_flag} drag=#{mouse_button_flag} move=#{mouse_all_flag} "
        L"utf8=#{mouse_utf8_flag} sgr=#{mouse_sgr_flag} paste=#{bracket_paste_flag}"
    };

    struct PaneState
    {
        int64_t pane{ -1 };
        int64_t history{ 0 };
        int64_t x{ 0 };
        int64_t y{ 0 };
        int64_t rows{ 0 };
        int64_t savedX{ 0 };
        int64_t savedY{ 0 };
        int64_t top{ 0 };
        int64_t bottom{ -1 };
        bool alternate{ false };
        bool cursor{ true };
        bool insert{ false };
        bool origin{ false };
        bool wrap{ true };
        bool cursorKeys{ false };
        bool keypad{ false };
        bool click{ false };
        bool drag{ false };
        bool move{ false };
        bool utf8{ false };
        bool sgr{ false };
        bool paste{ false };

        static std::optional<PaneState> Parse(std::wstring_view line)
        {
            PaneState state;
            while (!line.empty())
            {
                const auto word = NextWord(line);
                const auto equals = word.find(L'=');
                if (equals == std::wstring_view::npos)
                {
                    continue;
                }
                const auto name = word.substr(0, equals);
                const auto text = word.substr(equals + 1);
                if (name == L"pane")
                {
                    state.pane = Id(L'%', text).value_or(-1);
                    continue;
                }
                const auto value = Number(text);
                if (!value)
                {
                    continue;
                }
                const std::pair<std::wstring_view, int64_t*> numbers[]{
                    { L"history", &state.history }, { L"x", &state.x }, { L"y", &state.y }, { L"rows", &state.rows }, { L"savedx", &state.savedX }, { L"savedy", &state.savedY }, { L"top", &state.top }, { L"bottom", &state.bottom }
                };
                const std::pair<std::wstring_view, bool*> flags[]{
                    { L"alt", &state.alternate }, { L"cursor", &state.cursor }, { L"insert", &state.insert }, { L"origin", &state.origin }, { L"wrap", &state.wrap }, { L"cursorkeys", &state.cursorKeys }, { L"keypad", &state.keypad }, { L"click", &state.click }, { L"drag", &state.drag }, { L"move", &state.move }, { L"utf8", &state.utf8 }, { L"sgr", &state.sgr }, { L"paste", &state.paste }
                };
                for (const auto& [key, target] : numbers)
                {
                    if (key == name)
                    {
                        *target = *value;
                    }
                }
                for (const auto& [key, target] : flags)
                {
                    if (key == name)
                    {
                        *target = *value != 0;
                    }
                }
            }
            return state.pane >= 0 ? std::optional{ state } : std::nullopt;
        }

        // What makes an empty terminal look like the pane: the lines that scrolled out of it, the
        // screen that a program which uses the alternate one goes back to, and what is on screen.
        std::wstring Restore(const std::vector<std::wstring>& scrolled, const std::vector<std::wstring>& saved, const std::vector<std::wstring>& screen) const
        {
            std::wstring out;
            // tmux answers with the first line of the screen when there is no history.
            if (history > 0)
            {
                _append(out, scrolled);
                out += L"\x1b[m\r\n";
            }
            if (alternate)
            {
                _append(out, saved);
                out += L"\x1b[m" + _at(savedX, savedY) + L"\x1b[?1049h\x1b[H";
            }
            _append(out, screen);
            out += L"\x1b[m";
            const auto region = bottom > top && (top > 0 || (rows > 0 && bottom < rows - 1));
            if (region)
            {
                out += L"\x1b[" + std::to_wstring(top + 1) + L";" + std::to_wstring(bottom + 1) + L"r";
            }
            const std::pair<bool, std::wstring_view> modes[]{
                { insert, L"\x1b[4h" },
                { cursorKeys, L"\x1b[?1h" },
                { keypad, L"\x1b=" },
                { !wrap, L"\x1b[?7l" },
                { click, L"\x1b[?1000h" },
                { drag, L"\x1b[?1002h" },
                { move, L"\x1b[?1003h" },
                { utf8, L"\x1b[?1005h" },
                { sgr, L"\x1b[?1006h" },
                { paste, L"\x1b[?2004h" },
                { origin, L"\x1b[?6h" },
                { !cursor, L"\x1b[?25l" },
            };
            for (const auto& [on, sequence] : modes)
            {
                if (on)
                {
                    out += sequence;
                }
            }
            // With origin mode the first row is that of the scroll region.
            return out + _at(x, origin ? std::max<int64_t>(0, y - top) : y);
        }

    private:
        static void _append(std::wstring& out, const std::vector<std::wstring>& lines)
        {
            for (size_t i = 0; i < lines.size(); ++i)
            {
                if (i != 0)
                {
                    out += L"\r\n";
                }
                out += Unescape(lines[i]);
            }
        }

        static std::wstring _at(const int64_t column, const int64_t row)
        {
            return L"\x1b[" + std::to_wstring(row + 1) + L";" + std::to_wstring(column + 1) + L"H";
        }
    };

    // How many cells fit side by side, counting the one between two panes that each pane has room for.
    inline int CellsIn(const double space, const double cell) noexcept
    {
        return cell > 0 ? std::max(2, static_cast<int>(std::floor(space / cell)) - 1) : 2;
    }
}
