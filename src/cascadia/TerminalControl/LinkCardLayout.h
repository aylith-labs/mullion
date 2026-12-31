// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Everything about the link card that is arithmetic: how large it is and where it
// goes, which of its edges can be dragged, what its one line drops as it gets
// narrow, how the rows of fields are edited, and how a time or a size is written.
// No XAML and no WinRT in here, so the unit tests can include it on its own.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace Microsoft::Terminal::LinkCard
{
    // In the order of Control::HyperlinkCardKind.
    enum class Shape
    {
        Item = 0,
        Message,
        File,
        Image,
        Page,
        Link,
    };

    struct Extent
    {
        double width{ 0 };
        double height{ 0 };

        bool operator==(const Extent&) const = default;
    };

    struct Box
    {
        double left{ 0 };
        double top{ 0 };
        double right{ 0 };
        double bottom{ 0 };
    };

    // Between the card and the edge of the pane, and between the card and its link.
    inline constexpr double PanePadding = 8;
    inline constexpr double LinkGap = 4;
    // The arrow, the icon and the buttons of the first line.
    inline constexpr double LineHeight = 40;
    inline constexpr double MinLineWidth = 360;
    inline constexpr double MinCardWidth = 320;
    inline constexpr double MinCardHeight = 256;
    // Under this many DIPs of movement a press is still a click.
    inline constexpr double ResizeThreshold = 3;
    inline constexpr double MoveThreshold = 5;
    inline constexpr double KeyStep = 16;
    inline constexpr double KeyStepLarge = 80;

    // hyperlink.tooltipMaxWidth and tooltipMaxHeight as they ship. A card has its own
    // default for each kind, so only a value the user chose says anything about it.
    inline constexpr double ShippedMaxWidth = 640;
    inline constexpr double ShippedMaxHeight = 720;

    // The size of a card nobody has resized. The two limits come from the settings;
    // zero or less is "no limit". `live` is for the web page itself, which is made for a
    // window and not for a card.
    inline Extent DefaultSize(const Shape shape, const bool line, const double maxWidth = 0, const double maxHeight = 0, const bool live = false)
    {
        auto size = shape == Shape::Link    ? Extent{ 640, 0 } :
                    line                    ? Extent{ 760, 0 } :
                    shape == Shape::Message ? Extent{ 440, 320 } :
                    shape == Shape::File    ? Extent{ 480, 380 } :
                    shape == Shape::Image   ? Extent{ 440, 420 } :
                    shape == Shape::Page    ? (live ? Extent{ 800, 560 } : Extent{ 480, 420 }) :
                                              Extent{ 480, 360 };
        if (maxWidth > 0 && maxWidth != ShippedMaxWidth)
        {
            size.width = std::min(size.width, maxWidth);
        }
        if (maxHeight > 0 && maxHeight != ShippedMaxHeight)
        {
            size.height = std::min(size.height, maxHeight);
        }
        return size;
    }

    // std::clamp, for limits that may cross in a very small pane. The lower one wins.
    constexpr double Limit(const double value, const double low, const double high) noexcept
    {
        return std::max(low, std::min(value, high));
    }

    // What XAML takes as a width or a height. It throws at a negative one, and a pane may be
    // narrower than the margins that were taken from it.
    constexpr double Length(const double value) noexcept
    {
        return value > 0 ? value : 0;
    }

    // Whether these keys make a shortcut of the next one. Together they are AltGr, which is
    // how many keyboards write a letter or an @.
    constexpr bool IsShortcut(const bool control, const bool alt) noexcept
    {
        return control != alt;
    }

    // A character somebody typed, and not what Ctrl+C, Esc or Backspace come with.
    constexpr bool IsTyped(const wchar_t character) noexcept
    {
        return character >= L' ' && character != 0x7f;
    }

#pragma region The link in the text

    // The first and last column of the link at `column` of a row. `same` says whether a
    // column is of that link.
    template<typename Same>
    std::pair<int32_t, int32_t> LinkColumns(const int32_t column, const int32_t columns, Same&& same)
    {
        auto first = column;
        auto last = column;
        while (first > 0 && same(first - 1))
        {
            --first;
        }
        while (last + 1 < columns && same(last + 1))
        {
            ++last;
        }
        return { first, last };
    }

    struct Cell
    {
        int32_t column{ 0 };
        int32_t row{ 0 };
    };

    // Whether two cells belong to one and the same link on screen, which may go on over the
    // end of a row, and not to two links with the same address.
    template<typename Same>
    bool IsSameLink(Cell from, Cell to, const int32_t columns, Same&& same)
    {
        if (std::tie(from.row, from.column) > std::tie(to.row, to.column))
        {
            std::swap(from, to);
        }
        if (columns <= 0 || to.row - from.row > 8)
        {
            return false;
        }
        for (; from.row < to.row || (from.row == to.row && from.column < to.column); ++from.column)
        {
            if (from.column >= columns)
            {
                from = { -1, from.row + 1 };
                continue;
            }
            if (!same(from))
            {
                return false;
            }
        }
        return true;
    }

#pragma endregion

#pragma region Where the card goes

    enum class Side
    {
        Below,
        Above,
    };

    // What is decided once, when the card opens, and stays as it folds and unfolds.
    struct Anchor
    {
        Side side{ Side::Below };
        bool growsLeft{ false };
        double left{ 0 };
    };

    inline double RoomFor(const Side side, const Box& link, const double paneHeight)
    {
        return side == Side::Below ? paneHeight - link.bottom - LinkGap - PanePadding :
                                     link.top - LinkGap - PanePadding;
    }

    // Below the link when the full card fits there, or when there is no more room above.
    inline Side ChooseSide(const Box& link, const double paneHeight, const double fullHeight)
    {
        const auto below = RoomFor(Side::Below, link, paneHeight);
        return below >= std::min(fullHeight, 420.0) || below >= RoomFor(Side::Above, link, paneHeight) ? Side::Below : Side::Above;
    }

    // The left edge a card starts from: just left of the pointer, or near the start of
    // the link when the keyboard opened it.
    inline double StartOf(const Box& link, const std::optional<double> pointer)
    {
        return pointer ? *pointer - 12 : link.left + 24;
    }

    // `widest` is the width of the card in whichever form is wider, so that unfolding it
    // rarely has to move its left edge. See LineLeft for a line that is narrower.
    inline Anchor Place(const Box& link, const std::optional<double> pointer, const Extent& pane, const double widest, const double fullHeight)
    {
        const auto start = StartOf(link, pointer);
        Anchor anchor;
        anchor.side = ChooseSide(link, pane.height, fullHeight);
        anchor.growsLeft = start > pane.width * 0.62;
        const auto left = anchor.growsLeft ? std::min(pane.width - PanePadding, start + 24) - widest : start;
        anchor.left = Limit(left, PanePadding, pane.width - PanePadding - widest);
        return anchor;
    }

    // Where one line goes when the full card, which may be much wider, would start at `left`.
    // As near to that as it can be without ending before its link or starting after it.
    inline double LineLeft(const Box& link, const std::optional<double> pointer, const double left, const double width)
    {
        const auto start = StartOf(link, pointer);
        return Limit(left, start + 24 - width, start);
    }

    inline double WidthFor(const double wanted, const bool line, const double paneWidth)
    {
        const auto most = paneWidth - 2 * PanePadding;
        return Limit(wanted, std::min(line ? MinLineWidth : MinCardWidth, most), most);
    }

    // `natural` is how tall the content is. A card is never taller than its text needs,
    // unless it is still waiting for that text.
    inline double HeightFor(const double wanted, const double natural, const double room, const bool keepWanted)
    {
        const auto least = std::min(keepWanted ? MinCardHeight : std::min(MinCardHeight, natural), room);
        return std::max(least, std::min(keepWanted ? wanted : std::min(wanted, natural), room));
    }

    inline double TopFor(const Side side, const Box& link, const double height)
    {
        return side == Side::Below ? link.bottom + LinkGap : link.top - LinkGap - height;
    }

#pragma endregion

#pragma region Resizing

    // Which way an edge or a corner pulls: -1, 0 or 1 in each direction.
    struct Grip
    {
        int x{ 0 };
        int y{ 0 };
        // The one that is drawn, and that the keyboard reaches.
        bool main{ false };

        bool operator==(const Grip&) const = default;
    };

    // The side at the link never moves, so it has no grips. A card that was moved away
    // from its link can be resized from every side.
    inline std::vector<Grip> GripsFor(const bool widthOnly, const Side side, const bool growsLeft, const bool moved)
    {
        if (widthOnly)
        {
            return { { -1, 0 }, { 1, 0, true } };
        }
        const auto y = side == Side::Below ? 1 : -1;
        const auto x = growsLeft ? -1 : 1;
        std::vector<Grip> grips{ { -1, 0 }, { 1, 0 }, { 0, y } };
        if (moved)
        {
            grips.insert(grips.end(), { { 0, -y }, { 1, -y }, { -1, -y } });
        }
        grips.insert(grips.end(), { { -x, y }, { x, y, true } });
        return grips;
    }

    // The size and the left edge after dragging a grip by (dx, dy). `start` is the card
    // when the drag began, `least` how small it may get, `room` how tall it may get.
    struct Resized
    {
        double left{ 0 };
        double top{ 0 };
        Extent size;
    };
    inline Resized Resize(const Grip grip, const Box& start, const double dx, const double dy, const Extent& least, const Extent& pane, const double room, const bool moved)
    {
        const Extent old{ start.right - start.left, start.bottom - start.top };
        Resized result{ start.left, start.top, old };
        if (grip.x != 0)
        {
            const auto most = grip.x < 0 ? start.right - PanePadding : pane.width - PanePadding - start.left;
            result.size.width = Limit(old.width + dx * grip.x, least.width, most);
            if (grip.x < 0)
            {
                result.left = start.right - result.size.width;
            }
        }
        if (grip.y != 0)
        {
            const auto most = !moved ? room : grip.y < 0 ? start.bottom - PanePadding : pane.height - PanePadding - start.top;
            result.size.height = Limit(old.height + dy * grip.y, std::min(least.height, most), most);
            if (grip.y < 0)
            {
                result.top = start.bottom - result.size.height;
            }
        }
        return result;
    }

    // The width to remember for the one-line view. A line is only as wide as its text, so
    // letting go of one that shows all of its text says nothing about how wide a longer
    // one may be.
    inline double LineWidthToSave(const double saved, const double width, const double natural)
    {
        return width >= natural ? std::max(saved, width) : width;
    }

#pragma endregion

#pragma region What the first line shows

    struct LineLook
    {
        // The time goes first, then the project and number, the open button and the words
        // on buttons, then the word on the state.
        bool time{ true };
        bool number{ true };
        bool stateWord{ true };
    };
    constexpr LineLook LineLookFor(const double width) noexcept
    {
        return { width >= 660, width >= 560, width >= 440 };
    }

    struct FullLook
    {
        bool owner{ true };
        // Under 400: no icon, author's name, time and dimensions, and "For you" for
        // what is asked.
        bool roomy{ true };
    };
    constexpr FullLook FullLookFor(const double width) noexcept
    {
        return { width >= 560, width >= 400 };
    }

    // How many of the groups under Details go side by side in `room`: as many as leave
    // every value on one line. `widths` is what each group takes when nothing wraps.
    inline int32_t GroupColumns(const std::vector<double>& widths, const double room, const double gap)
    {
        constexpr auto Least = 190.0;
        const auto widest = widths.empty() ? 0.0 : *std::max_element(widths.begin(), widths.end());
        for (auto columns = static_cast<int32_t>(widths.size()); columns > 1; --columns)
        {
            // At 150% XAML rounds widths to thirds of a unit.
            if ((room - gap * (columns - 1)) / columns >= std::max(Least, widest + 1))
            {
                return columns;
            }
        }
        return 1;
    }

    // A part of the line. `yields` 0 keeps its width, 1 shortens when it has to, 2 gives
    // way before any of those.
    struct Part
    {
        double natural{ 0 };
        int yields{ 0 };
    };

    // The width of each part when they share `available`, with `gap` between them.
    inline std::vector<double> FitLine(const std::vector<Part>& parts, const double gap, const double available)
    {
        std::vector<double> widths;
        widths.reserve(parts.size());
        auto total = parts.empty() ? 0.0 : gap * static_cast<double>(parts.size() - 1);
        for (const auto& part : parts)
        {
            widths.push_back(part.natural);
            total += part.natural;
        }
        for (const auto level : { 2, 1 })
        {
            const auto over = total - available;
            if (over <= 0)
            {
                break;
            }
            auto givable = 0.0;
            for (const auto& part : parts)
            {
                givable += part.yields == level ? part.natural : 0.0;
            }
            if (givable <= 0)
            {
                continue;
            }
            const auto keep = std::max(0.0, 1.0 - over / givable);
            for (size_t i = 0; i < parts.size(); ++i)
            {
                if (parts[i].yields == level)
                {
                    widths[i] = std::floor(parts[i].natural * keep + 1e-6);
                }
            }
            total -= std::min(over, givable);
        }
        return widths;
    }

    // How many fields of a row fit whole. The rest are counted at its end, which takes
    // `more`. The first one always stays, however narrow the card.
    inline size_t FitFields(const std::vector<double>& widths, const double gap, const double more, const double available)
    {
        auto total = 0.0;
        for (size_t i = 0; i < widths.size(); ++i)
        {
            total += widths[i] + (i ? gap : 0.0);
        }
        auto count = widths.size();
        while (count > 1 && total + (count < widths.size() ? gap + more : 0.0) > available)
        {
            --count;
            total -= widths[count] + gap;
        }
        return count;
    }

#pragma endregion

#pragma region Editing the rows of fields

    // The rows being edited, and which field is selected. An empty row can exist while
    // editing and is dropped when saved.
    struct RowEditor
    {
        using Rows = std::vector<std::vector<std::wstring>>;

        Rows rows;
        Rows saved;
        size_t row{ 0 };
        size_t column{ 0 };

        explicit RowEditor(Rows start = {}) :
            rows{ start }, saved{ std::move(start) }
        {
            if (rows.empty())
            {
                rows.emplace_back();
            }
        }

        static Rows Filled(const Rows& from)
        {
            Rows result;
            std::copy_if(from.begin(), from.end(), std::back_inserter(result), [](const auto& r) { return !r.empty(); });
            return result;
        }

        bool Changed() const { return Filled(rows) != Filled(saved); }
        bool HasSelection() const { return row < rows.size() && column < rows[row].size(); }

        // Puts the selection back on something that exists.
        void Select(const size_t r, const size_t c)
        {
            row = rows.empty() ? 0 : std::min(r, rows.size() - 1);
            const auto count = rows.empty() ? 0 : rows[row].size();
            column = count == 0 ? 0 : std::min(c, count - 1);
        }

        // Where a field is used already, for "in row N".
        std::optional<size_t> RowOf(const std::wstring_view key) const
        {
            for (size_t i = 0; i < rows.size(); ++i)
            {
                if (std::find(rows[i].begin(), rows[i].end(), key) != rows[i].end())
                {
                    return i;
                }
            }
            return std::nullopt;
        }

        // The arrow keys: to the neighbour in the row, or to the nearest row that has a
        // field in it.
        void Step(const int down, const int right)
        {
            if (rows.empty())
            {
                return;
            }
            if (right != 0)
            {
                const auto next = static_cast<int64_t>(column) + right;
                if (next >= 0 && next < static_cast<int64_t>(rows[row].size()))
                {
                    column = static_cast<size_t>(next);
                }
                return;
            }
            for (auto next = static_cast<int64_t>(row) + down; down != 0 && next >= 0 && next < static_cast<int64_t>(rows.size()); next += down)
            {
                if (!rows[static_cast<size_t>(next)].empty())
                {
                    Select(static_cast<size_t>(next), column);
                    return;
                }
            }
        }

        bool CanMoveRow(const int down) const
        {
            if (!HasSelection())
            {
                return false;
            }
            const auto atEdge = down < 0 ? row == 0 : row + 1 == rows.size();
            return !atEdge || rows[row].size() > 1;
        }

        // Moves the selected field. Off the first or the last row it starts a new one,
        // unless it is alone in its row: that would only trade one row for another.
        void Move(const int down, const int right)
        {
            if (!HasSelection())
            {
                return;
            }
            if (right != 0)
            {
                const auto next = static_cast<int64_t>(column) + right;
                if (next >= 0 && next < static_cast<int64_t>(rows[row].size()))
                {
                    std::swap(rows[row][column], rows[row][static_cast<size_t>(next)]);
                    column = static_cast<size_t>(next);
                }
                return;
            }
            if (down == 0 || !CanMoveRow(down))
            {
                return;
            }
            if (down < 0 && row == 0)
            {
                rows.emplace(rows.begin());
                ++row;
            }
            else if (down > 0 && row + 1 == rows.size())
            {
                rows.emplace_back();
            }
            MoveTo(down < 0 ? row - 1 : row + 1, column);
        }

        // Dragging: the selected field to this place, counted without the field itself.
        void MoveTo(const size_t toRow, const size_t toColumn)
        {
            if (!HasSelection() || toRow >= rows.size())
            {
                return;
            }
            const auto key = rows[row][column];
            rows[row].erase(rows[row].begin() + static_cast<ptrdiff_t>(column));
            const auto at = std::min(toColumn, rows[toRow].size());
            rows[toRow].insert(rows[toRow].begin() + static_cast<ptrdiff_t>(at), key);
            row = toRow;
            column = at;
        }

        void MoveToNewRow()
        {
            if (HasSelection() && rows[row].size() > 1)
            {
                rows.emplace_back();
                MoveTo(rows.size() - 1, 0);
            }
        }

        void Insert(const size_t r, const size_t c, const std::wstring_view key)
        {
            if (r < rows.size())
            {
                const auto at = std::min(c, rows[r].size());
                rows[r].emplace(rows[r].begin() + static_cast<ptrdiff_t>(at), key);
                Select(r, at);
            }
        }

        void Replace(const std::wstring_view key)
        {
            if (HasSelection())
            {
                rows[row][column] = key;
            }
        }

        void Remove()
        {
            if (HasSelection())
            {
                rows[row].erase(rows[row].begin() + static_cast<ptrdiff_t>(column));
                Select(row, column);
            }
        }

        void AddRow()
        {
            rows.emplace_back();
            Select(rows.size() - 1, 0);
        }

        void RemoveRow(const size_t r)
        {
            if (r < rows.size())
            {
                rows.erase(rows.begin() + static_cast<ptrdiff_t>(r));
                Select(r == 0 ? 0 : r - 1, 0);
            }
        }
    };

#pragma endregion

#pragma region Words

    // Both in Unix seconds. Short, because it shares a line with a title; the exact
    // time is in the tooltip.
    inline std::wstring Ago(const int64_t when, const int64_t now)
    {
        const auto seconds = now - when;
        const auto count = [&](const int64_t unit, const wchar_t* name) {
            return std::to_wstring(seconds / unit) + L" " + name + L" ago";
        };
        constexpr int64_t minute = 60;
        constexpr int64_t hour = 60 * minute;
        constexpr int64_t day = 24 * hour;
        // A clock that was set back also ends up at "just now".
        return seconds < minute    ? L"just now" :
               seconds < hour      ? count(minute, L"min") :
               seconds < day       ? count(hour, L"h") :
               seconds < 2 * day   ? L"yesterday" :
               seconds < 30 * day  ? count(day, L"d") :
               seconds < 365 * day ? count(30 * day, L"mo") :
                                     count(365 * day, L"y");
    }

    inline std::wstring StartUpper(std::wstring text)
    {
        if (!text.empty() && text.front() >= L'a' && text.front() <= L'z')
        {
            text.front() = static_cast<wchar_t>(text.front() - L'a' + L'A');
        }
        return text;
    }

    // A label in the middle of a sentence: "pull requests", but "Jira tickets" and "GitHub
    // checks". A name keeps its capital: that of the service, and any first word that has a
    // capital further on.
    inline std::wstring InSentence(const std::wstring_view label, const std::wstring_view service)
    {
        std::wstring text{ label };
        const auto isUpper = [](const wchar_t ch) { return ch >= L'A' && ch <= L'Z'; };
        if (text.empty() || !isUpper(text.front()))
        {
            return text;
        }
        const auto isService = !service.empty() && label.starts_with(service) && (label.size() == service.size() || label[service.size()] == L' ');
        const auto word = label.substr(1, label.find(L' ') - 1);
        if (!isService && std::none_of(word.begin(), word.end(), isUpper))
        {
            text.front() = static_cast<wchar_t>(text.front() - L'A' + L'a');
        }
        return text;
    }

    // "412 KB", "3.1 KB", "1.8 MB": two digits are enough to tell files apart.
    inline std::wstring FileSize(const uint64_t bytes)
    {
        if (bytes < 1024)
        {
            return std::to_wstring(bytes) + (bytes == 1 ? L" byte" : L" bytes");
        }
        static constexpr std::array<const wchar_t*, 5> units{ L" KB", L" MB", L" GB", L" TB", L" PB" };
        auto value = static_cast<double>(bytes) / 1024;
        size_t unit = 0;
        // 1023.6 KB would be written as 1024 KB.
        while (value >= 1023.5 && unit + 1 < units.size())
        {
            value /= 1024;
            ++unit;
        }
        const auto tenths = std::llround(value * 10);
        if (tenths < 100 && tenths % 10 != 0)
        {
            return std::to_wstring(tenths / 10) + L"." + std::to_wstring(tenths % 10) + units[unit];
        }
        return std::to_wstring(std::llround(value)) + units[unit];
    }

    inline std::wstring Dimensions(const int32_t width, const int32_t height)
    {
        return width > 0 && height > 0 ? std::to_wstring(width) + L" \u00d7 " + std::to_wstring(height) : std::wstring{};
    }

    inline std::wstring SizeText(const Extent& size, const bool widthOnly)
    {
        const auto width = std::to_wstring(std::llround(size.width));
        return widthOnly ? width + L" wide" : width + L" \u00d7 " + std::to_wstring(std::llround(size.height));
    }

    // An address in the three weights it is shown in: the scheme quiet, the host strong.
    // Text that is no web address is all `rest`.
    struct Address
    {
        std::wstring scheme;
        std::wstring host;
        std::wstring rest;
    };
    inline Address SplitAddress(const std::wstring_view text)
    {
        const auto scheme = text.find(L"://");
        if (scheme == std::wstring_view::npos || scheme == 0)
        {
            return { {}, {}, std::wstring{ text } };
        }
        const auto start = scheme + 3;
        const auto end = std::min(text.find_first_of(L"/?#\n", start), text.size());
        // Whatever stands before an @ is a name, not the host, however much it looks
        // like one.
        const auto at = text.substr(start, end - start).rfind(L'@');
        const auto host = at == std::wstring_view::npos ? start : start + at + 1;
        return { std::wstring{ text.substr(0, host) }, std::wstring{ text.substr(host, end - host) }, std::wstring{ text.substr(end) } };
    }

    // A host that is too long loses its start. Whose site it is stands at the end, and the
    // start is whatever its owner likes.
    inline std::wstring HostEnd(const std::wstring_view host, const size_t most)
    {
        if (host.size() <= most)
        {
            return std::wstring{ host };
        }
        const auto end = host.substr(host.size() - most);
        return L"\u2026" + std::wstring{ end.substr(end.starts_with(L'.') ? 1 : 0) };
    }

    // How many letters of a host the first line shows. The title shares the rest.
    constexpr size_t HostRoom(const double width) noexcept
    {
        return width >= 660 ? 40 : width >= 440 ? 28 : 20;
    }

    // Whether the name a site gives itself is no more than its address, which is there already.
    inline bool IsHostName(std::wstring_view name, std::wstring_view host)
    {
        const auto bare = [](std::wstring_view text) {
            std::wstring lower{ text };
            for (auto& c : lower)
            {
                c = c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
            }
            return lower.starts_with(L"www.") ? lower.substr(4) : lower;
        };
        return bare(name) == bare(host);
    }

    // Whether a picture cannot be made out on a surface: nearly all that can be seen of it
    // has nearly the same brightness. Pixels are B, G, R, A, not premultiplied.
    inline bool IsLostOn(const std::span<const uint8_t> pixels, const uint8_t red, const uint8_t green, const uint8_t blue)
    {
        const auto luminance = [](const uint8_t r, const uint8_t g, const uint8_t b) {
            const auto linear = [](const uint8_t value) {
                const auto part = value / 255.0;
                return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b);
        };
        const auto surface = luminance(red, green, blue) + 0.05;
        auto seen = 0.0;
        auto lost = 0.0;
        for (size_t i = 0; i + 3 < pixels.size(); i += 4)
        {
            const auto weight = pixels[i + 3] / 255.0;
            const auto light = luminance(pixels[i + 2], pixels[i + 1], pixels[i]) + 0.05;
            seen += weight;
            lost += std::max(light, surface) / std::min(light, surface) < 1.7 ? weight : 0.0;
        }
        return seen > 0 && lost / seen > 0.75;
    }

#pragma endregion
}
