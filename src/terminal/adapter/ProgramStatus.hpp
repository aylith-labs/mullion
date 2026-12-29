// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// The Program Status Protocol, OSC 7501: a program says whether it is working,
// finished or waiting for the user, so that nobody has to read it off the screen.
// https://www.superlogical.com/rex/docs/build/program-status (revision 0.4)
//
//   OSC 7501 ; state=working:app=claude-code:progress=40 ST
//
// Three more fields say why it is in that state, until when, and how many it is about:
//
//   OSC 7501 ; state=idle:detail=scheduled:until=1796901900000:count=2 ST

#pragma once

#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../parser/base64.hpp"

namespace Microsoft::Console::VirtualTerminal::ProgramStatus
{
    // In order of how much each one asks to be looked at.
    enum class State : uint8_t
    {
        None,
        Idle,
        Working,
        Done,
        Error,
        Blocked,
    };

    // What a blocked program is waiting for.
    enum class Need : uint8_t
    {
        Unspecified,
        Permission,
        Question,
        Auth,
    };

    struct Record
    {
        State state = State::None;
        Need need = Need::Unspecified;
        // 0 to 100. Empty when the program did not say how far along it is.
        std::optional<uint32_t> progress;
        // Empty for the program itself. "build/test" is a task beneath "build".
        std::wstring id;
        std::wstring app;
        std::wstring title;
        std::wstring message;
        // Why it is in this state, such as "scheduled". Any name is allowed; see ReasonOf.
        std::wstring detail;
        // When that ends, in milliseconds since 1970.
        std::optional<uint64_t> until;
        std::optional<uint32_t> count;
    };

    struct Report
    {
        // Removes the record with this id and those beneath it, or all without an id.
        bool clear = false;
        Record record;
    };

    namespace details
    {
        // The whole sequence may be 4096 bytes. This is less "ESC ] 7501 ;" and "ESC \".
        inline constexpr size_t MaxBody = 4096 - 7 - 2;
        inline constexpr size_t MaxKey = 16;
        inline constexpr size_t MaxApp = 32;
        inline constexpr size_t MaxTitleEncoded = 256;
        inline constexpr size_t MaxTitle = 192;
        inline constexpr size_t MaxMessageEncoded = 2732;
        inline constexpr size_t MaxMessage = 2048;
        inline constexpr size_t MaxId = 128;
        inline constexpr size_t MaxSegment = 32;
        inline constexpr size_t MaxDepth = 8;
        inline constexpr size_t MaxRecords = 256;
        inline constexpr size_t MaxDetail = 32;

        constexpr bool IsNameChar(const wchar_t ch) noexcept
        {
            return (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9') ||
                   ch == L'_' || ch == L'.' || ch == L'+' || ch == L'-';
        }

        constexpr bool IsValueChar(const wchar_t ch) noexcept
        {
            return IsNameChar(ch) || ch == L',' || ch == L'/' || ch == L'=';
        }

        inline bool IsName(const std::wstring_view text, const size_t maxLength) noexcept
        {
            return !text.empty() && text.size() <= maxLength && std::all_of(text.begin(), text.end(), IsNameChar);
        }

        inline bool IsId(std::wstring_view id) noexcept
        {
            if (id.size() > MaxId)
            {
                return false;
            }
            for (size_t depth = 1; depth <= MaxDepth; ++depth)
            {
                const auto slash = id.find(L'/');
                if (!IsName(id.substr(0, slash), MaxSegment))
                {
                    return false;
                }
                if (slash == std::wstring_view::npos)
                {
                    return true;
                }
                id.remove_prefix(slash + 1);
            }
            return false;
        }

        inline std::wstring_view Trim(std::wstring_view text) noexcept
        {
            static constexpr std::wstring_view whitespace{ L" \t\r\n" };
            const auto first = text.find_first_not_of(whitespace);
            if (first == std::wstring_view::npos)
            {
                return {};
            }
            return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
        }

        // Characters that show nothing themselves but can reorder or hide the text around them.
        // The two joiners stay: emoji and several scripts are written with them.
        constexpr bool IsInvisibleFormatting(const wchar_t ch) noexcept
        {
            return ch == 0x00AD || ch == 0x061C || ch == 0x200B || ch == 0x200E || ch == 0x200F ||
                   (ch >= 0x2028 && ch <= 0x202E) || (ch >= 0x2060 && ch <= 0x206F) || ch == 0xFEFF;
        }

        // Empty unless the text is a name such as "waiting_on_agents".
        constexpr std::wstring_view AsDetail(const std::wstring_view text) noexcept
        {
            const auto isStart = [](const wchar_t ch) { return (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9'); };
            if (text.empty() || text.size() > MaxDetail || !isStart(text.front()) ||
                !std::all_of(text.begin(), text.end(), [&](const auto ch) { return isStart(ch) || ch == L'_' || ch == L'-'; }))
            {
                return {};
            }
            return text;
        }

        // Empty unless the text is a whole number of that type.
        template<typename T>
        constexpr std::optional<T> AsNumber(const std::wstring_view text) noexcept
        {
            if (text.empty())
            {
                return std::nullopt;
            }
            T value = 0;
            for (const auto ch : text)
            {
                if (ch < L'0' || ch > L'9')
                {
                    return std::nullopt;
                }
                const auto digit = static_cast<T>(ch - L'0');
                if (value > (std::numeric_limits<T>::max() - digit) / 10)
                {
                    return std::nullopt;
                }
                value = value * 10 + digit;
            }
            return value;
        }

        // False when the report that carries this text has to be thrown away.
        inline bool DecodeText(const std::wstring_view encoded, const size_t maxBytes, std::wstring& text)
        {
            if (encoded.empty())
            {
                return true;
            }
            if (FAILED(Base64::Decode(encoded, text)) || til::u16u8(text).size() > maxBytes)
            {
                return false;
            }
            for (const auto ch : text)
            {
                // U+FFFD is what bytes that aren't UTF-8 turn into.
                if (ch < 0x20 || (ch >= 0x7F && ch <= 0x9F) || ch == 0xFFFD)
                {
                    return false;
                }
            }
            std::erase_if(text, IsInvisibleFormatting);
            return true;
        }
    }

    // Method Description:
    // - Why the program is in the state it is in: its detail, unless that is a known one that
    //   belongs to other states. "scheduled" says nothing about a program that is working.
    //   A name that isn't known is passed on as the program wrote it.
    inline std::wstring_view ReasonOf(const Record& record) noexcept
    {
        static constexpr std::wstring_view atRest[]{ L"asleep", L"held", L"exited", L"errored", L"scheduled", L"listening", L"waiting_on_agents", L"waiting_for_you" };
        static constexpr std::wstring_view blocked[]{ L"permission", L"question", L"auth", L"blocked" };
        static constexpr std::wstring_view working[]{ L"working", L"starting", L"backgrounded" };
        static constexpr std::wstring_view unknown[]{ L"unknown", L"not_read" };

        const auto isOneOf = [&](const auto& names) { return std::find(std::begin(names), std::end(names), record.detail) != std::end(names); };
        const auto fits = isOneOf(atRest)  ? record.state == State::Idle || record.state == State::Done || record.state == State::Error :
                          isOneOf(blocked) ? record.state == State::Blocked :
                          isOneOf(working) ? record.state == State::Working :
                                             !isOneOf(unknown);
        return fits ? std::wstring_view{ record.detail } : std::wstring_view{};
    }

    // Reads what follows "7501;". Empty when the report is to be ignored.
    inline std::optional<Report> Parse(const std::wstring_view body)
    {
        using namespace details;

        if (body.size() > MaxBody)
        {
            return std::nullopt;
        }

        std::wstring_view state, kind, progress, id, app, title, message, detail, until, count;
        for (auto rest = body; !rest.empty();)
        {
            const auto end = rest.find(L':');
            const auto pair = rest.substr(0, end);
            rest = end == std::wstring_view::npos ? std::wstring_view{} : rest.substr(end + 1);

            const auto equals = pair.find(L'=');
            if (equals == std::wstring_view::npos)
            {
                continue;
            }
            const auto key = Trim(pair.substr(0, equals));
            const auto value = Trim(pair.substr(equals + 1));
            if (key.size() > MaxKey)
            {
                return std::nullopt;
            }
            if (key == L"id")
            {
                // Dropping only the id would make this a report about the program itself,
                // and a "clear" would then remove everything.
                if (!IsId(value))
                {
                    return std::nullopt;
                }
                id = value;
                continue;
            }
            // Of these, the last one counts even when it can't be read.
            if (key == L"detail")
            {
                detail = value;
                continue;
            }
            if (key == L"until")
            {
                until = value;
                continue;
            }
            if (key == L"count")
            {
                count = value;
                continue;
            }
            if (!std::all_of(value.begin(), value.end(), IsValueChar))
            {
                continue;
            }

            if (key == L"state")
            {
                state = value;
            }
            else if (key == L"kind")
            {
                kind = value;
            }
            else if (key == L"progress")
            {
                progress = value;
            }
            else if (key == L"app")
            {
                app = value;
            }
            else if (key == L"title")
            {
                title = value;
            }
            else if (key == L"msg")
            {
                message = value;
            }
        }

        if (app.size() > MaxApp || title.size() > MaxTitleEncoded || message.size() > MaxMessageEncoded)
        {
            return std::nullopt;
        }

        Report report;
        auto& record = report.record;
        if (!DecodeText(title, MaxTitle, record.title) || !DecodeText(message, MaxMessage, record.message))
        {
            return std::nullopt;
        }
        record.id = id;

        if (state == L"clear")
        {
            report.clear = true;
            return report;
        }
        else if (state == L"idle")
        {
            record.state = State::Idle;
        }
        else if (state == L"working")
        {
            record.state = State::Working;
        }
        else if (state == L"done")
        {
            record.state = State::Done;
        }
        else if (state == L"error")
        {
            record.state = State::Error;
        }
        else if (state == L"blocked")
        {
            record.state = State::Blocked;
        }
        else
        {
            // Missing, or from a later revision. Not something to guess at.
            return std::nullopt;
        }

        if (IsName(app, MaxApp))
        {
            record.app = app;
        }
        record.detail = AsDetail(detail);
        record.until = AsNumber<uint64_t>(until);
        record.count = AsNumber<uint32_t>(count);
        if (record.state == State::Blocked)
        {
            if (kind != L"permission" && kind != L"question" && kind != L"auth")
            {
                kind = record.detail;
            }
            record.need = kind == L"permission" ? Need::Permission :
                          kind == L"question"   ? Need::Question :
                          kind == L"auth"       ? Need::Auth :
                                                  Need::Unspecified;
        }
        if ((record.state == State::Blocked || record.state == State::Working) && !progress.empty() && progress.size() <= 3 &&
            std::all_of(progress.begin(), progress.end(), [](const auto ch) { return ch >= L'0' && ch <= L'9'; }))
        {
            uint32_t value = 0;
            for (const auto ch : progress)
            {
                value = value * 10 + (ch - L'0');
            }
            if (value <= 100)
            {
                record.progress = value;
            }
        }
        return report;
    }

    // What the programs in one terminal last said. Every method that can change that
    // returns whether it did.
    class Records
    {
    public:
        bool Apply(const Report& report)
        {
            const auto& id = report.record.id;
            if (report.clear)
            {
                const auto beneath = id + L'/';
                return std::erase_if(_records, [&](const auto& record) {
                           return id.empty() || record.id == id || record.id.starts_with(beneath);
                       }) > 0;
            }

            // A report replaces its record whole.
            std::erase_if(_records, [&](const auto& record) { return record.id == id; });
            if (_records.size() >= details::MaxRecords)
            {
                _records.erase(_records.begin());
            }
            _records.push_back(report.record);
            return true;
        }

        // The program exited, or its shell is back at a prompt. What is finished
        // stays, for the user to find.
        bool EndProgram()
        {
            auto changed = std::erase_if(_records, [](const auto& record) {
                               return record.state != State::Done && record.state != State::Error;
                           }) > 0;
            for (auto& record : _records)
            {
                // It isn't there anymore to wait for anything.
                changed = changed || !record.detail.empty();
                record.detail.clear();
                record.until.reset();
                record.count.reset();
            }
            return changed;
        }

        // The user has seen what finished.
        bool MarkSeen() noexcept
        {
            auto changed = false;
            for (auto& record : _records)
            {
                if (record.state == State::Done || record.state == State::Error)
                {
                    record.state = State::Idle;
                    changed = true;
                }
            }
            return changed;
        }

        // The record that asks most to be looked at. The latest one, when several do.
        std::optional<Record> Current() const
        {
            const Record* current = nullptr;
            for (const auto& record : _records)
            {
                if (!current || record.state >= current->state)
                {
                    current = &record;
                }
            }
            if (!current)
            {
                return std::nullopt;
            }

            auto result = *current;
            // A task that doesn't name its program belongs to that of the nearest task above it.
            for (std::wstring_view id{ current->id }; result.app.empty() && !id.empty();)
            {
                const auto slash = id.rfind(L'/');
                id = slash == std::wstring_view::npos ? std::wstring_view{} : id.substr(0, slash);
                const auto above = std::find_if(_records.begin(), _records.end(), [&](const auto& record) { return record.id == id; });
                if (above != _records.end())
                {
                    result.app = above->app;
                }
            }
            return result;
        }

    private:
        // The least recently updated comes first.
        std::vector<Record> _records;
    };
}
