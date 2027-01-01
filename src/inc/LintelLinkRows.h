// Shared from Lintel paths/. Run conformance/sync-paths.mjs to update.
// Lintel: links that a program broke over several rows. The same rule as linkRows.ts.
//
// A terminal knows when it wrapped a row itself. A program that wraps its own text, inside a box
// or with an indent, prints separate rows, and the terminal sees a link that stops at the edge.
// This finds the rest. It is pure: the host supplies the rows and runs its own pattern.
#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace Lintel
{
    // Columns [start, end) of a row.
    struct LinkPart { int row = 0; int start = 0; int end = 0; };
    struct JoinedLink { std::wstring text; std::vector<LinkPart> parts; };

    // The second column of a wide glyph. Hosts fill it in, so that an index is always a column.
    inline constexpr wchar_t WideFiller = L'\xFFFF';

    namespace LinkRowsDetail
    {
        inline constexpr int MaxGap = 4;
        inline constexpr size_t MaxRows = 32;
        inline constexpr bool IsBlank(wchar_t ch) { return ch == L' ' || ch == L'\x00A0' || ch == L'\0'; }
        // Box drawing and blocks: what programs draw the sides of a box with. A "|" is a table,
        // whose rows are not broken.
        inline constexpr bool IsEdge(wchar_t ch) { return ch >= L'\x2500' && ch <= L'\x259F'; }
        inline constexpr bool IsText(wchar_t ch) { return !IsBlank(ch) && !IsEdge(ch); }
        inline constexpr bool IsUpper(wchar_t ch) { return ch >= L'A' && ch <= L'Z'; }
        inline constexpr bool IsLetter(wchar_t ch) { return (ch >= L'a' && ch <= L'z') || IsUpper(ch); }
        inline constexpr bool IsDigit(wchar_t ch) { return ch >= L'0' && ch <= L'9'; }
        inline constexpr bool IsSymbol(wchar_t ch) { return (ch >= L'\x00A1' && ch <= L'\x00BF') || (ch >= L'\x2000' && ch <= L'\x2BFF'); }
        inline std::wstring Glyphs(std::wstring_view cells)
        {
            std::wstring result{ cells };
            result.erase(std::remove(result.begin(), result.end(), WideFiller), result.end());
            return result;
        }
        // Words that follow a link far more often than they end one.
        inline bool IsWord(std::wstring_view text)
        {
            static constexpr std::array<std::wstring_view, 31> words{
                L"a", L"after", L"and", L"are", L"as", L"at", L"before", L"but", L"by", L"for", L"from",
                L"has", L"if", L"in", L"into", L"is", L"it", L"not", L"of", L"on", L"or", L"so", L"that",
                L"the", L"then", L"this", L"to", L"was", L"when", L"which", L"with"
            };
            std::wstring lower{ text };
            for (auto& ch : lower) if (IsUpper(ch)) ch = static_cast<wchar_t>(ch + (L'a' - L'A'));
            return !lower.empty() && std::find(words.begin(), words.end(), lower) != words.end();
        }
        // Whether the text begins like a link of its own.
        inline bool StartsLink(std::wstring_view text)
        {
            if (text.starts_with(L"\\\\") || text.starts_with(L"~/")) return true;
            if (text.size() >= 3 && IsLetter(text[0]) && text[1] == L':' && (text[2] == L'\\' || text[2] == L'/')) return true;
            if (text.empty() || !IsLetter(text[0])) return false;
            size_t i = 1;
            while (i < text.size() && (IsLetter(text[i]) || IsDigit(text[i]) || text[i] == L'+' || text[i] == L'.' || text[i] == L'-')) ++i;
            return text.substr(i).starts_with(L"://");
        }
        // "/home" of "/home/user/a.md".
        inline std::wstring_view FirstFolder(std::wstring_view path) { return path.substr(0, path.find(L'/', 1)); }
        // Whether the last name in a path already has an extension, as in "/tmp/a.md".
        inline bool HasExtension(std::wstring_view path)
        {
            const auto dot = path.rfind(L'.');
            if (dot == std::wstring_view::npos) return false;
            const auto extension = path.substr(dot + 1);
            return extension.size() >= 2 && extension.size() <= 5 && IsLetter(extension[0]) &&
                   std::all_of(extension.begin(), extension.end(), [](wchar_t ch) { return IsLetter(ch) || IsDigit(ch); });
        }
        // "README.md", or anything that begins like a file with an extension.
        inline bool StartsFileName(std::wstring_view text)
        {
            size_t i = 0;
            while (i < text.size() && (IsLetter(text[i]) || IsDigit(text[i]) || text[i] == L'_' || text[i] == L'-')) ++i;
            return i > 0 && i + 1 < text.size() && text[i] == L'.' && IsLetter(text[i + 1]);
        }
        // Whether `next`, the first word of the following row, reads like more of `link` and not
        // like a word of its own.
        inline bool Continues(std::wstring_view link, std::wstring_view next, bool alone, bool exact)
        {
            if (link.empty() || next.empty() || StartsLink(next)) return false;
            // Cut short by the program, or followed by a mark of some kind.
            if (link.back() == L'\x2026' || IsSymbol(next.front())) return false;
            if (link.find(L"://") == std::wstring_view::npos)
            {
                // A list of paths: each has a row of its own, and they begin alike.
                if (next.front() == L'/' && FirstFolder(next) == FirstFolder(link)) return false;
                // A list of files: the first one is complete, and so is the next.
                if (HasExtension(link) && StartsFileName(next)) return false;
            }
            const auto last = next.find_last_not_of(L".,:;!?)]}>'\"");
            if (last == std::wstring_view::npos) return false;
            const auto body = next.substr(0, last + 1);
            if (!std::all_of(body.begin(), body.end(), IsLetter)) return true;
            if (IsWord(body)) return false;
            const auto titled = IsUpper(body[0]) && std::none_of(body.begin() + 1, body.end(), IsUpper);
            return !titled && (alone || exact);
        }
    }

    // The whole of a link that starts at column `start` of `rows[row]` and was found to end before
    // `end`. `rows` holds one character for each column. `match` runs the pattern that found the
    // link on a text that starts with it, and returns how long the link is there. Returns nothing
    // when the link does not go on in the next row.
    template<typename Match>
    std::optional<JoinedLink> JoinLinkRows(const std::vector<std::wstring>& rows, int row, int start, int end, Match&& match)
    {
        using namespace LinkRowsDetail;
        if (row < 0 || row >= static_cast<int>(rows.size())) return std::nullopt;
        const std::wstring_view line{ rows[row] };
        const auto width = static_cast<int>(line.size());
        if (start < 0 || start >= end || end > width) return std::nullopt;
        auto stop = end;
        while (stop < width && IsText(line[stop])) ++stop;
        auto right = stop;
        while (right < width && IsBlank(line[right])) ++right;
        const auto gap = right - stop;
        if ((right < width && !IsEdge(line[right])) || gap > MaxGap) return std::nullopt;
        auto left = start;
        while (left > 0 && !IsEdge(line[left - 1])) --left;
        auto indent = left;
        while (indent < start && IsBlank(line[indent])) ++indent;
        auto tokenStart = start;
        while (tokenStart > left && IsText(line[tokenStart - 1])) --tokenStart;

        const auto inside = [&](int index) {
            if (index < 0 || index >= static_cast<int>(rows.size())) return false;
            const std::wstring_view cells{ rows[index] };
            return static_cast<int>(cells.size()) == width && (left == 0 || IsEdge(cells[left - 1])) && (right >= width || IsEdge(cells[right]));
        };
        const auto textEnd = [&](std::wstring_view cells) {
            auto last = right;
            while (last > left && IsBlank(cells[last - 1])) --last;
            return last;
        };
        // The link ends where the rows are broken, so no row next to it goes on further.
        if (inside(row - 1) && textEnd(rows[row - 1]) > stop) return std::nullopt;

        // Everything up to the edge so far, and how much of that is the link: a pattern leaves out
        // the full stop at the end of a row, which turns out to be part of it when the link goes on.
        auto text = Glyphs(line.substr(start, stop - start));
        size_t linked = 0;
        std::vector<LinkPart> parts{ { row, start, stop } };
        auto length = stop - tokenStart;
        auto column = -1;
        auto previousEnd = stop;
        for (auto next = row + 1; parts.size() < MaxRows && inside(next); ++next)
        {
            const std::wstring_view cells{ rows[next] };
            const auto last = textEnd(cells);
            if (last > stop) break;
            auto from = left;
            while (from < right && IsBlank(cells[from])) ++from;
            auto to = from;
            while (to < right && IsText(cells[to])) ++to;
            if (from == to) break;
            const auto aligned = column >= 0 ? from == column : (from >= indent && from <= start) || (gap == 0 && from == left);
            // A word that fits in a row is moved to the next one, not broken. Only a program that
            // fills every column, like a terminal inside this one, breaks those too.
            length += to - from;
            if (!aligned || (gap > 0 && length <= stop - from)) break;
            const auto exact = start == indent && gap == (left > 0 ? indent - left : 0);
            const auto token = Glyphs(cells.substr(from, to - from));
            if (!Continues(text, token, to >= last, exact)) break;
            const auto whole = text + token;
            const size_t found = match(std::wstring_view{ whole });
            if (found <= text.size() || found > whole.size()) break;
            // The columns of the part of the token that is in the link.
            auto used = from;
            for (auto count = found - text.size(); count > 0; ++used)
            {
                if (cells[used] != WideFiller) --count;
            }
            while (used < to && cells[used] == WideFiller) ++used;
            if (parts.size() > 1) parts.back().end = previousEnd;
            parts.push_back({ next, from, used });
            previousEnd = to;
            text = whole;
            linked = found;
            column = from;
            if (to < stop - 1 || whole.find_first_not_of(L".,:;!?-", found) != std::wstring::npos) break;
        }
        if (parts.size() < 2) return std::nullopt;
        text.resize(linked);
        return JoinedLink{ std::move(text), std::move(parts) };
    }
}
