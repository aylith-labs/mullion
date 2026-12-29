// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads the text typed into an agent's prompt, and not sent, off its screen.
//
// Every agent draws its prompt its own way, so each has a description here, written from
// screens captured from the real program (UnitTests_Control/PromptScreens.h). Anything that
// does not match its description is Unknown, and text that is only partly on the screen is
// Partly: neither is ever taken for a draft.
//
// The same reader is in shefrd's src/prompt_box.rs. Keep the descriptions the same.

#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Mullion::PromptBox
{
    enum class State
    {
        // No prompt this agent is known to draw.
        Unknown,
        // The prompt is drawn and holds nothing.
        Empty,
        // Everything typed. A long paste may be there as the agent's stand-in.
        Text,
        // Something is typed and part of it is off the screen.
        Partly,
    };

    struct Prompt
    {
        State What{ State::Unknown };
        std::wstring Text;

        bool operator==(const Prompt&) const = default;
    };

    // How many columns a piece of text takes.
    using Measure = size_t (*)(std::wstring_view);

    enum class Frame
    {
        // A row of Top above and a row of Bottom below.
        Rows,
        // As Rows, in the middle of the screen: the lower row says how wide.
        Centred,
        // As Rows, with a Side down both edges.
        Sides,
        // A Side down the left, ending in Bottom.
        Bar,
        // As Bar, but the box starts with a blank row and ends in one and a row naming the model.
        BarWithStatus,
        // No frame: from the last row that starts with a mark, down to the blank row above the footer.
        Open,
        // From a last row that starts with a mark and a dash, down to the last row.
        Corner,
    };

    struct Hint
    {
        std::wstring_view Start;
        std::wstring_view End;
    };

    struct Description
    {
        // As in KnownAgents.h.
        std::wstring_view Agent;
        Frame Kind{ Frame::Rows };
        wchar_t Top{ 0 };
        wchar_t Bottom{ 0 };
        wchar_t Side{ 0 };
        // What the first row starts with, followed by a space. Later rows are indented as far.
        // Empty when the text starts at the edge.
        std::wstring_view Marks{};
        // Columns at the right that text never reaches.
        size_t Right{ 0 };
        // Extra columns a word needs to stay on its row.
        size_t Slack{ 0 };
        // What stands for a line break typed into the text.
        wchar_t LineBreak{ 0 };
        // What an empty prompt says.
        Hint Says{};
        // How many rows it grows to before it scrolls: the larger of GrowsTo and this share of
        // the screen's height. A box at that height may have more above it, with no sign of it.
        // Both zero when it says so itself.
        size_t GrowsTo{ 0 };
        size_t GrowsToTenths{ 0 };
        // Shows a paste in a way that is not read here. Text holding this is never whole.
        std::wstring_view Unread{};
    };

    // clang-format off
    inline constexpr std::array Descriptions{
        // `>` is what it draws in a console it does not know.
        Description{ .Agent = L"claude", .Top = L'─', .Bottom = L'─', .Marks = L"❯>", .Right = 2, .Says = { L"Try \"", L"\"" } },
        Description{ .Agent = L"cline", .Kind = Frame::Centred, .Top = L'─', .Bottom = L'─', .Marks = L"❯", .Says = { L"What can I do for you?", L"" }, .GrowsTo = 5 },
        Description{ .Agent = L"omp", .Kind = Frame::Corner, .Marks = L"╰", .Says = { L"⇧⇥ ", L"" }, .GrowsTo = 8, .Unread = L"📄 #" },
        Description{ .Agent = L"letta", .Top = L'─', .Bottom = L'─', .Marks = L"›", .LineBreak = L'↵' },
        // The pi editor, which mastracode and kimi are built on.
        Description{ .Agent = L"pi", .Top = L'─', .Bottom = L'─', .Right = 1, .Slack = 1, .GrowsTo = 5, .GrowsToTenths = 3 },
        Description{ .Agent = L"mastracode", .Top = L'▄', .Bottom = L'▀', .Marks = L"→", .Right = 2, .Slack = 1, .GrowsTo = 5, .GrowsToTenths = 3 },
        Description{ .Agent = L"kimi", .Kind = Frame::Sides, .Top = L'╭', .Bottom = L'╰', .Side = L'│', .Marks = L">", .Right = 5, .Slack = 1, .GrowsTo = 5, .GrowsToTenths = 3 },
        Description{ .Agent = L"qwen", .Top = L'─', .Bottom = L'─', .Marks = L">", .Right = 2, .Says = { L"Type your message or @path/to/file", L"" }, .GrowsTo = 10 },
        Description{ .Agent = L"gemini", .Top = L'▄', .Bottom = L'▀', .Marks = L">", .Right = 3, .Says = { L"Type your message or @path/to/file", L"" }, .GrowsTo = 10 },
        Description{ .Agent = L"codex", .Kind = Frame::Open, .Marks = L"›", .Right = 1, .Says = { L"Ask Codex to do anything", L"" } },
        Description{ .Agent = L"copilot", .Kind = Frame::Bar, .Bottom = L'╹', .Side = L'┃', .Right = 1, .GrowsToTenths = 4 },
        // A third of the height; three tenths is never more than that.
        Description{ .Agent = L"opencode", .Kind = Frame::BarWithStatus, .Bottom = L'╹', .Side = L'┃', .Right = 2, .Says = { L"Ask anything", L"\"" }, .GrowsTo = 6, .GrowsToTenths = 3 },
        Description{ .Agent = L"kilo", .Kind = Frame::BarWithStatus, .Bottom = L'╹', .Side = L'┃', .Right = 2, .Says = { L"Ask anything", L"\"" }, .GrowsTo = 6, .GrowsToTenths = 3 },
    };
    // clang-format on

    inline const Description* Find(const std::wstring_view agent) noexcept
    {
        const auto found = std::ranges::find(Descriptions, agent, &Description::Agent);
        return found == Descriptions.end() ? nullptr : &*found;
    }

    namespace details
    {
        constexpr bool IsSpace(const wchar_t c) noexcept
        {
            return c == L' ' || c == L'\t' || c == L'\u00a0';
        }

        inline bool IsBlank(const std::wstring_view row) noexcept
        {
            return std::ranges::all_of(row, IsSpace);
        }

        inline size_t FirstInk(const std::wstring_view row) noexcept
        {
            return static_cast<size_t>(std::ranges::find_if_not(row, IsSpace) - row.begin());
        }

        inline std::wstring_view TrimEnd(std::wstring_view row) noexcept
        {
            while (!row.empty() && IsSpace(row.back()))
            {
                row.remove_suffix(1);
            }
            return row;
        }

        inline std::wstring_view Skip(const std::wstring_view row, const size_t count) noexcept
        {
            return row.substr(std::min(count, row.size()));
        }

        // A frame row starts with `edge` and is otherwise a line across the box.
        inline bool IsEdge(const std::wstring_view row, const wchar_t edge) noexcept
        {
            const auto at = FirstInk(row);
            return at < row.size() && row[at] == edge &&
                   std::ranges::count_if(row, [](const auto c) { return c == L'─' || c == L'▀' || c == L'▄'; }) >= 10;
        }

        // The last of the first `count` rows that fits, or nothing.
        template<typename F>
        std::optional<size_t> LastRow(const std::vector<std::wstring_view>& rows, const size_t count, F&& fits)
        {
            for (auto i = count; i-- > 0;)
            {
                if (fits(rows[i]))
                {
                    return i;
                }
            }
            return std::nullopt;
        }

        struct Body
        {
            std::vector<std::wstring_view> Rows;
            // The column the text starts in, and the one it stops before.
            size_t Left{ 0 };
            size_t End{ 0 };
        };

        // The rows between the frame. Partly without a Body: its top is off the screen.
        inline State FindBody(const Description& known, const std::vector<std::wstring_view>& rows, const size_t width, Body& body)
        {
            const auto between = [&](const size_t from, const size_t to) {
                body.Rows.assign(rows.begin() + from, rows.begin() + to);
            };
            const auto starts = [&](const std::wstring_view row) {
                return !row.empty() && known.Marks.find(row.front()) != std::wstring_view::npos;
            };
            body.End = width;

            switch (known.Kind)
            {
            case Frame::Rows:
            case Frame::Centred:
            case Frame::Sides:
            {
                const auto foot = LastRow(rows, rows.size(), [&](const auto row) { return IsEdge(row, known.Bottom); });
                if (!foot)
                {
                    return State::Unknown;
                }
                const auto head = LastRow(rows, *foot, [&](const auto row) { return IsEdge(row, known.Top); });
                if (!head)
                {
                    return known.Kind == Frame::Centred ? State::Unknown : State::Partly;
                }
                between(*head + 1, *foot);
                if (known.Kind == Frame::Centred)
                {
                    body.End = rows[*foot].size();
                }
                if (known.Kind == Frame::Sides && !body.Rows.empty())
                {
                    const auto column = FirstInk(body.Rows.front());
                    for (auto& row : body.Rows)
                    {
                        if (column >= row.size() || row[column] != known.Side || row.back() != known.Side)
                        {
                            return State::Unknown;
                        }
                        row.remove_suffix(1);
                        row = TrimEnd(Skip(row, column + 1));
                    }
                    body.Left = column + 1;
                }
                break;
            }
            case Frame::Bar:
            case Frame::BarWithStatus:
            {
                const auto status = known.Kind == Frame::BarWithStatus;
                const auto foot = LastRow(rows, rows.size(), [&](const auto row) { return IsEdge(row, known.Bottom); });
                if (!foot)
                {
                    return State::Unknown;
                }
                const auto column = FirstInk(rows[*foot]);
                const auto above = LastRow(rows, *foot, [&](const auto row) { return column >= row.size() || row[column] != known.Side; });
                between(above ? *above + 1 : 0, *foot);
                const size_t inset = status ? 2 : 1;
                for (auto& row : body.Rows)
                {
                    row.remove_prefix(column + 1);
                    if (!IsBlank(row.substr(0, inset)))
                    {
                        return State::Unknown;
                    }
                    row = Skip(row, inset);
                }
                if (status)
                {
                    // blank, the text, blank, the model
                    if (body.Rows.size() < 4 || !IsBlank(body.Rows.front()) || !IsBlank(body.Rows[body.Rows.size() - 2]))
                    {
                        return State::Unknown;
                    }
                    body.Rows.resize(body.Rows.size() - 2);
                    body.Rows.erase(body.Rows.begin());
                    // The box can be narrower than the screen: its foot says how wide.
                    body.End = rows[*foot].size();
                }
                body.Left = column + 1 + inset;
                break;
            }
            case Frame::Open:
            {
                const auto head = LastRow(rows, rows.size(), starts);
                const auto last = LastRow(rows, rows.size(), [](const auto row) { return !IsBlank(row); });
                if (!head || !last)
                {
                    return State::Unknown;
                }
                // The footer is the last block of rows, one or two of them.
                const auto foot = LastRow(rows, *last + 1, IsBlank);
                if (!foot || *foot <= *head || *last - *foot > 2)
                {
                    return State::Unknown;
                }
                between(*head, *foot);
                break;
            }
            case Frame::Corner:
            {
                const auto head = LastRow(rows, rows.size(), [&](const auto row) {
                    return starts(row) && row.size() > 1 && row[1] == L'─' && (row.size() == 2 || row[2] == L' ');
                });
                if (!head)
                {
                    return State::Unknown;
                }
                const auto last = LastRow(rows, rows.size(), [](const auto row) { return !IsBlank(row); });
                between(*head, *last + 1);
                break;
            }
            }
            return body.Rows.empty() ? State::Unknown : State::Text;
        }

        // The rows as typed. An agent wraps between words, so a row whose next word would not
        // have fitted was wrapped, and any other ends in a line break. A line break typed just
        // where the row would have wrapped reads as a space.
        inline std::wstring Join(const Description& known, const std::vector<std::wstring_view>& rows, const size_t width, const Measure measure)
        {
            std::wstring text{ rows.front() };
            for (size_t i = 1; i < rows.size(); ++i)
            {
                const auto row = rows[i - 1];
                const auto next = rows[i];
                const auto word = measure(next.substr(0, static_cast<size_t>(std::ranges::find_if(next, IsSpace) - next.begin())));
                auto tail = row.size();
                while (tail > 0 && !IsSpace(row[tail - 1]))
                {
                    --tail;
                }
                const auto used = measure(row);
                if (word > 0 && used >= width && measure(row.substr(tail)) + word > width)
                {
                    // A word longer than a row is cut wherever the row ends.
                }
                else if (word > 0 && used > 0 && used + 1 + word + known.Slack > width)
                {
                    text.push_back(L' ');
                }
                else
                {
                    text.push_back(L'\n');
                }
                text.append(next);
            }
            if (known.LineBreak)
            {
                std::ranges::replace(text, known.LineBreak, L'\n');
            }
            return text;
        }
    }

    // Function Description:
    // - What is in this agent's prompt.
    // Arguments:
    // - agent: its id in KnownAgents.h
    // - screen: the whole screen from its top, a line for each row. Rows left out at the bottom are blank.
    // - width, height: of the screen, in cells
    inline Prompt Read(const std::wstring_view agent, const std::wstring_view screen, const size_t width, const size_t height, const Measure measure)
    {
        using namespace details;

        const auto known = Find(agent);
        if (!known)
        {
            return {};
        }

        std::wstring text{ screen };
        if (known->Kind == Frame::Open)
        {
            // Codex animates a field of braille dots behind its empty prompt.
            std::ranges::replace_if(text, [](const auto c) { return c >= L'\u2800' && c <= L'\u28ff'; }, L' ');
        }
        std::vector<std::wstring_view> rows;
        for (std::wstring_view rest{ text }; !rest.empty();)
        {
            const auto end = std::min(rest.find(L'\n'), rest.size());
            rows.emplace_back(TrimEnd(rest.substr(0, end)));
            rest = Skip(rest, end + 1);
        }

        Body body;
        if (const auto found = FindBody(*known, rows, width, body); found != State::Text)
        {
            return { found, {} };
        }

        if (!known->Marks.empty())
        {
            // The mark is on the text's first row, so without it that row is off the screen.
            const auto front = body.Rows.front();
            const auto column = FirstInk(front);
            if (column >= front.size() || known->Marks.find(front[column]) == std::wstring_view::npos)
            {
                return { State::Partly, {} };
            }
            const auto indent = column + (known->Kind == Frame::Corner ? 3 : 2);
            for (size_t i = 0; i < body.Rows.size(); ++i)
            {
                if (i > 0 && !IsBlank(body.Rows[i].substr(0, indent)))
                {
                    return {};
                }
                body.Rows[i] = Skip(body.Rows[i], indent);
            }
            body.Left += indent;
        }

        if (const auto most = std::max(known->GrowsTo, height * known->GrowsToTenths / 10); most > 0 && body.Rows.size() >= most)
        {
            return { State::Partly, {} };
        }
        if (body.End < known->Right + body.Left)
        {
            return {};
        }

        auto typed = Join(*known, body.Rows, body.End - known->Right - body.Left, measure);
        while (!typed.empty() && (IsSpace(typed.back()) || typed.back() == L'\n'))
        {
            typed.pop_back();
        }
        const auto shown = std::wstring_view{ typed }.substr(std::min(typed.find_first_not_of(L" \t\n\u00a0"), typed.size()));
        if (!known->Unread.empty() && shown.find(known->Unread) != std::wstring_view::npos)
        {
            return { State::Partly, {} };
        }
        if (shown.empty() || (!known->Says.Start.empty() && shown.starts_with(known->Says.Start) && shown.ends_with(known->Says.End)))
        {
            return { State::Empty, {} };
        }
        return { State::Text, std::move(typed) };
    }

    // Pastes. An agent shows a long one only as a stand-in: `[Pasted text #1 +29 lines]`,
    // `[Pasted ~30 lines]`, `[paste #1 +30 lines]`, `[Pasted Content 409 chars]`, and Cline's
    // `[how it starts... Pasted +30 lines]`.
    namespace details
    {
        inline constexpr std::wstring_view CutPaste{ L"... pasted +" };

        inline std::wstring Lower(const std::wstring_view text)
        {
            std::wstring lower{ text };
            std::ranges::transform(lower, lower.begin(), [](const auto c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
            return lower;
        }

        // The number just before `unit`.
        inline std::optional<size_t> CountOf(const std::wstring_view lower, const std::wstring_view unit)
        {
            const auto end = lower.find(unit);
            if (end == std::wstring_view::npos)
            {
                return std::nullopt;
            }
            auto start = end;
            size_t value = 0;
            size_t scale = 1;
            while (start > 0 && lower[start - 1] >= L'0' && lower[start - 1] <= L'9' && end - start < 9)
            {
                --start;
                value += (lower[start] - L'0') * scale;
                scale *= 10;
            }
            return start == end ? std::nullopt : std::optional{ value };
        }

        inline bool StandsFor(const std::wstring_view standIn, const std::wstring_view paste)
        {
            auto lower = Lower(standIn);
            if (const auto cut = lower.rfind(CutPaste); cut != std::wstring::npos)
            {
                lower.erase(0, cut);
            }
            if (lower.starts_with(L"[image"))
            {
                return false;
            }
            if (const auto lines = CountOf(lower, L" line"))
            {
                // Claude Code counts the line breaks, the others the lines.
                const auto actual = static_cast<size_t>(std::ranges::count(paste, L'\n')) + (paste.ends_with(L'\n') ? 0 : 1);
                return *lines == actual || *lines + 1 == actual;
            }
            if (const auto chars = CountOf(lower, L" char"))
            {
                return *chars == paste.size();
            }
            return true;
        }
    }

    // Function Description:
    // - The text with every stand-in replaced by what was pasted, or by a note where that is not known.
    // Arguments:
    // - pastes: in the order they were pasted, with \n for a line break
    inline std::wstring Fill(const std::wstring_view text, const std::vector<std::wstring>& pastes)
    {
        using namespace details;

        std::wstring out;
        size_t next = 0;
        for (size_t at = 0; at < text.size();)
        {
            const auto start = text.find(L'[', at);
            const auto end = start == std::wstring_view::npos ? start : text.find(L']', start);
            if (end == std::wstring_view::npos)
            {
                out.append(text.substr(at));
                break;
            }
            const auto standIn = text.substr(start, end + 1 - start);
            const auto name = Lower(standIn);
            if (!name.starts_with(L"[paste") && !name.starts_with(L"[image") && name.find(CutPaste) == std::wstring::npos)
            {
                out.append(text.substr(at, start + 1 - at));
                at = start + 1;
                continue;
            }
            out.append(text.substr(at, start - at));
            auto found = next;
            while (found < pastes.size() && !StandsFor(standIn, pastes[found]))
            {
                ++found;
            }
            if (found < pastes.size())
            {
                out.append(pastes[found]);
                next = found + 1;
            }
            else
            {
                out.append(name.starts_with(L"[image") ? L"[a picture was here]" : L"[a paste was here]");
            }
            at = end + 1;
        }
        return out;
    }

    // What one pane's prompt holds, look after look, and what to do about it.
    class Keeper
    {
    public:
        enum class Step
        {
            Nothing,
            // Write Kept() to disk.
            Save,
            // Remove what is on disk.
            Forget,
            // Paste Kept() into the prompt.
            PutBack,
        };

        // Of the text on disk: the most that is kept, and the most of what was pasted.
        static constexpr size_t Longest = 200'000;

        const std::wstring& Kept() const noexcept
        {
            return _kept;
        }

        // The pane's agent was started again, and this is what its prompt held.
        void Owe(std::wstring text)
        {
            *this = {};
            _kept = std::move(text);
            _owed = !_kept.empty();
        }

        // The user pasted this.
        void Pasted(const std::wstring_view text)
        {
            std::wstring paste;
            for (size_t i = 0; i < text.size(); ++i)
            {
                const auto c = text[i];
                if (c != L'\r')
                {
                    paste.push_back(c);
                }
                else if (i + 1 == text.size() || text[i + 1] != L'\n')
                {
                    paste.push_back(L'\n');
                }
            }
            _pastes.emplace_back(std::move(paste));

            size_t total = 0;
            auto oldest = _pastes.size();
            while (oldest > 0 && total + _pastes[oldest - 1].size() <= Longest)
            {
                total += _pastes[--oldest].size();
            }
            _pastes.erase(_pastes.begin(), _pastes.begin() + static_cast<ptrdiff_t>(oldest));
        }

        // Arguments:
        // - prompt: what the prompt holds now
        // - takesPaste: whether a paste can have line breaks in it. Without that they would send it.
        Step Look(const Prompt& prompt, const bool takesPaste)
        {
            switch (prompt.What)
            {
            case State::Empty:
                ++_emptyLooks;
                if (!_owed)
                {
                    _pastes.clear();
                    return _forget();
                }
                if (_putBack)
                {
                    // It is on its way, or this agent does not want it.
                    return _emptyLooks < 5 ? Step::Nothing : _forget();
                }
                // Once can be an agent that is still reading its conversation.
                if (_emptyLooks < 2 || !takesPaste)
                {
                    return Step::Nothing;
                }
                _putBack = true;
                _emptyLooks = 0;
                _pastes.assign(1, _kept);
                return Step::PutBack;
            case State::Partly:
                // The last text that was seen whole is better than none.
                _emptyLooks = 0;
                _owed = false;
                return Step::Nothing;
            case State::Text:
            {
                // While text is owed: it arrived, the agent put it back by itself, or the user
                // was faster. In each case this is what counts now.
                _emptyLooks = 0;
                _owed = false;
                auto text = Fill(prompt.Text, _pastes);
                if (text.size() > Longest || _isCommand(text))
                {
                    return _forget();
                }
                if (text == _kept)
                {
                    return Step::Nothing;
                }
                _kept = std::move(text);
                _onDisk = true;
                return Step::Save;
            }
            default:
                return Step::Nothing;
            }
        }

    private:
        std::wstring _kept;
        std::vector<std::wstring> _pastes;
        size_t _emptyLooks{ 0 };
        bool _owed{ false };
        bool _putBack{ false };
        // Not known at first: an earlier run can have left some.
        bool _onDisk{ true };

        Step _forget()
        {
            _kept.clear();
            _owed = false;
            _putBack = false;
            return std::exchange(_onDisk, false) ? Step::Forget : Step::Nothing;
        }

        // `/exit` half typed is not worth putting back.
        static bool _isCommand(const std::wstring_view text) noexcept
        {
            return text.starts_with(L'/') && text.find_first_of(L" \n\t") == std::wstring_view::npos;
        }
    };
}
