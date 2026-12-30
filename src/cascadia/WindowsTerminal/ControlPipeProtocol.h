// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The wire format of the control pipe (see doc/control-pipe.md): newline
// delimited UTF-8 JSON, one request object per line, one response object per
// line, in order.
//
// This header is deliberately free of Terminal types and of anything that
// touches a window, so that the parsing and formatting can be tested on their
// own - see UnitTests_Control/ControlPipeProtocolTests.cpp. ControlPipeServer
// does the I/O, WindowEmperor does the pane work.

#pragma once

#include "../inc/OutsideControlOrigin.h"
#include "../inc/OutsideControlText.h"

#include <json/json.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ControlPipe
{
    // Bumped when the shape of a response changes in a way an existing client
    // could not have coped with. Reported by `ping`. 2: every request must say
    // why it was sent and who sent it (`reason`, `caller`). 3: Mullion may ask
    // the person first, so an answer can take minutes and can be `denied`,
    // `blocked`, `no-answer` or `busy`, and a request may carry a `key`. 4: a
    // request may say who started it (`origin`). Nothing has to, and an older
    // Mullion ignores it.
    inline constexpr uint32_t ProtocolVersion = 4;

    // A client that sends us more than this on one line is not speaking the
    // protocol; there is nothing legitimate in it that comes close.
    inline constexpr size_t MaxRequestBytes = 1024 * 1024;

    enum class Op
    {
        Ping,
        ListPanes,
        CapturePane,
        SendInput,
        FocusPane,
        RunAction,
        // A hover at a cell, without the mouse: what a link there shows is shown,
        // and the answer says what that is and where.
        HoverCell,
        // Mullion's agent skill (AgentSkill.h): print it, or install it into the
        // agent harnesses found. Served on the pipe thread; no window is involved.
        Skill,
        InstallSkill,
    };

    enum class Error
    {
        BadRequest,
        NoSuchPane,
        NeedleGone,
        Disconnected,
        MissingReason,
        BadAction,
        ActionNotAllowed,
        ActionFailed,
        SkillMissing,
        NoSuchCell,
        NotVisible,
        // The four ways of not being allowed: a person said no, the program or
        // this kind of request is blocked, nobody answered, too many wait.
        Denied,
        Blocked,
        NoAnswer,
        Busy,
        // What it would end isn't what the question named any more.
        Changed,
    };

    inline std::string_view ErrorCode(Error error) noexcept
    {
        switch (error)
        {
        case Error::Denied:
            return "denied";
        case Error::Blocked:
            return "blocked";
        case Error::NoAnswer:
            return "no-answer";
        case Error::Busy:
            return "busy";
        case Error::Changed:
            return "changed";
        case Error::SkillMissing:
            return "skill-missing";
        case Error::NoSuchCell:
            return "no-such-cell";
        case Error::NotVisible:
            return "not-visible";
        case Error::MissingReason:
            return "missing-reason";
        case Error::BadAction:
            return "bad-action";
        case Error::ActionNotAllowed:
            return "action-not-allowed";
        case Error::ActionFailed:
            return "action-failed";
        case Error::NoSuchPane:
            return "no-such-pane";
        case Error::NeedleGone:
            return "needle-gone";
        case Error::Disconnected:
            return "disconnected";
        case Error::BadRequest:
        default:
            return "bad-request";
        }
    }

    // The other way round, for a code that crossed a DLL as text.
    inline Error ErrorFromCode(std::string_view code) noexcept
    {
        for (const auto error : { Error::NoSuchPane, Error::NeedleGone, Error::Disconnected, Error::MissingReason, Error::BadAction, Error::ActionNotAllowed, Error::ActionFailed, Error::SkillMissing, Error::NoSuchCell, Error::NotVisible, Error::Denied, Error::Blocked, Error::NoAnswer, Error::Busy, Error::Changed })
        {
            if (ErrorCode(error) == code)
            {
                return error;
            }
        }
        return Error::BadRequest;
    }

    // "<window>.<tabIndex>.<paneId>" - the id the client gets back from
    // list-panes and hands to capture-pane and send-input.
    struct PaneAddress
    {
        uint64_t window{};
        uint32_t tab{};
        uint32_t pane{};

        bool operator==(const PaneAddress&) const noexcept = default;
    };

    namespace details
    {
        template<typename T>
        std::optional<T> ParseUnsigned(std::string_view text) noexcept
        {
            // from_chars would happily accept a leading '+', and would stop at
            // the first bad character rather than rejecting the whole field.
            if (text.empty() || text.size() > 20)
            {
                return std::nullopt;
            }
            for (const auto ch : text)
            {
                if (ch < '0' || ch > '9')
                {
                    return std::nullopt;
                }
            }

            T value{};
            const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size())
            {
                return std::nullopt;
            }
            return value;
        }

        inline int HexDigit(char ch) noexcept
        {
            if (ch >= '0' && ch <= '9')
            {
                return ch - '0';
            }
            if (ch >= 'a' && ch <= 'f')
            {
                return ch - 'a' + 10;
            }
            if (ch >= 'A' && ch <= 'F')
            {
                return ch - 'A' + 10;
            }
            return -1;
        }

        inline std::optional<std::wstring> Widen(std::string_view utf8)
        {
            if (utf8.empty())
            {
                return std::wstring{};
            }
            if (utf8.size() > INT_MAX)
            {
                return std::nullopt;
            }

            const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
            if (length <= 0)
            {
                return std::nullopt;
            }

            std::wstring out;
            out.resize(static_cast<size_t>(length));
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), length) != length)
            {
                return std::nullopt;
            }
            return out;
        }

        inline std::string Narrow(std::wstring_view utf16)
        {
            if (utf16.empty() || utf16.size() > INT_MAX)
            {
                return {};
            }

            const auto length = WideCharToMultiByte(CP_UTF8, 0, utf16.data(), static_cast<int>(utf16.size()), nullptr, 0, nullptr, nullptr);
            if (length <= 0)
            {
                return {};
            }

            std::string out;
            out.resize(static_cast<size_t>(length));
            WideCharToMultiByte(CP_UTF8, 0, utf16.data(), static_cast<int>(utf16.size()), out.data(), length, nullptr, nullptr);
            return out;
        }

        inline std::string Serialize(const Json::Value& value)
        {
            Json::StreamWriterBuilder builder;
            builder["indentation"] = "";
            builder["commentStyle"] = "None";
            auto out = Json::writeString(builder, value);
            // We add the framing newline ourselves; jsoncpp must not sneak one in.
            while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
            {
                out.pop_back();
            }
            return out;
        }
    }

    inline std::optional<PaneAddress> ParsePaneAddress(std::string_view text) noexcept
    {
        const auto firstDot = text.find('.');
        if (firstDot == std::string_view::npos)
        {
            return std::nullopt;
        }
        const auto secondDot = text.find('.', firstDot + 1);
        if (secondDot == std::string_view::npos || text.find('.', secondDot + 1) != std::string_view::npos)
        {
            return std::nullopt;
        }

        const auto window = details::ParseUnsigned<uint64_t>(text.substr(0, firstDot));
        const auto tab = details::ParseUnsigned<uint32_t>(text.substr(firstDot + 1, secondDot - firstDot - 1));
        const auto pane = details::ParseUnsigned<uint32_t>(text.substr(secondDot + 1));
        if (!window || !tab || !pane)
        {
            return std::nullopt;
        }

        return PaneAddress{ *window, *tab, *pane };
    }

    inline std::string FormatPaneAddress(const PaneAddress& address)
    {
        return std::to_string(address.window) + '.' + std::to_string(address.tab) + '.' + std::to_string(address.pane);
    }

    // A connection session id, the GUID a shell sees in WT_SESSION. Braced (the
    // form list-panes reports) or bare, either case. Anything else is rejected
    // whole rather than half-parsed.
    inline std::optional<GUID> ParseSessionId(std::string_view text) noexcept
    {
        if (text.size() == 38 && text.front() == '{' && text.back() == '}')
        {
            text = text.substr(1, 36);
        }
        if (text.size() != 36)
        {
            return std::nullopt;
        }

        uint8_t bytes[16]{};
        size_t count = 0;
        for (size_t i = 0; i < text.size();)
        {
            if (i == 8 || i == 13 || i == 18 || i == 23)
            {
                if (text[i] != '-')
                {
                    return std::nullopt;
                }
                i++;
                continue;
            }

            const auto high = details::HexDigit(text[i]);
            const auto low = details::HexDigit(text[i + 1]);
            if (high < 0 || low < 0)
            {
                return std::nullopt;
            }
            bytes[count++] = static_cast<uint8_t>((high << 4) | low);
            i += 2;
        }

        GUID guid{};
        guid.Data1 = (uint32_t{ bytes[0] } << 24) | (uint32_t{ bytes[1] } << 16) | (uint32_t{ bytes[2] } << 8) | uint32_t{ bytes[3] };
        guid.Data2 = static_cast<uint16_t>((bytes[4] << 8) | bytes[5]);
        guid.Data3 = static_cast<uint16_t>((bytes[6] << 8) | bytes[7]);
        for (size_t i = 0; i < 8; i++)
        {
            guid.Data4[i] = bytes[8 + i];
        }
        return guid;
    }

    struct Request
    {
        Op op{ Op::Ping };
        // Set for capture-pane, send-input and hover-cell, and for focus-pane
        // and run-action when they name their pane by address.
        std::optional<PaneAddress> pane;
        // focus-pane and run-action: the pane's connection session id (WT_SESSION).
        std::optional<GUID> session;
        // list-panes filter. Empty means "no filter", which is also what an
        // absent `containing` means.
        std::wstring containing;
        // send-input payload, verbatim.
        std::wstring text;
        // The guard: optional for send-input and hover-cell, required for run-action.
        std::wstring requireContains;
        // capture-pane row count. 0 means "the whole viewport".
        int32_t lines{};
        // run-action: the action exactly as settings.json would spell it, a
        // name ("clearBuffer") or an object ({"action":"scrollUp","rowsToScroll":5}),
        // re-serialized as compact JSON. Only its shape is checked here; whether
        // it names an action is the settings model's call, on the UI thread.
        std::wstring action;
        // hover-cell: the cell, counted from 0 at the top left of what the pane
        // shows, wherever it is scrolled to. Not set when `leave` is.
        int32_t row{};
        int32_t column{};
        // hover-cell: end the hover instead, as the pointer leaving the pane does.
        bool leave{};
        // hover-cell: how long to wait before looking at what is shown. The
        // delay of the card runs in this time, as it does under a real pointer.
        uint32_t dwellMs{};

        // Required on every request, ping included: why it was sent, and the
        // program and code path that sent it. The pipe can only see the process
        // on its end, which for anything in WSL is a throwaway powershell.exe
        // under wslhost.exe - so the client has to say who it really is.
        // Parsed even when blank, so a request refused for lacking them is still
        // recorded as the op it was.
        std::wstring reason;
        std::wstring caller;
        // Whether the reason was longer than MaxReasonChars.
        bool reasonCut{};
        // Who started it, if the client says so. Only ever shown and logged.
        OutsideGate::Origin origin;

        // What Mullion handed this program when it was allowed for longer than
        // once, and whether it could keep such a thing. Never recorded.
        std::string key;
        bool canKeepKey{};
    };

    // The longest reason and caller a request may carry. The reason is Markdown
    // that a person reads before answering; more than this nobody would.
    inline constexpr size_t MaxReasonChars = OutsideGate::MaxReasonChars;
    inline constexpr size_t MaxCallerChars = OutsideGate::MaxCallerChars;

    // hover-cell: the wait when the request names none, and the longest one it
    // may ask for. The wait holds one of the pipe's few threads.
    inline constexpr uint32_t DefaultDwellMs = 1000;
    inline constexpr uint32_t MaxDwellMs = 10000;

    namespace details
    {
        inline bool IsBlank(std::wstring_view text) noexcept
        {
            return std::all_of(text.begin(), text.end(), [](wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n'; });
        }
    }

    // A request without both `reason` and `caller` is refused with
    // `missing-reason` before anything is done for it.
    inline bool HasAttribution(const Request& request) noexcept
    {
        return !details::IsBlank(request.reason) && !details::IsBlank(request.caller);
    }

    // Returns nullopt for anything we would answer with `bad-request`: not JSON,
    // not an object, an op we don't have, a malformed pane id, a field of the
    // wrong type, or text that isn't valid UTF-8.
    //
    // Unknown members are ignored on purpose, so that adding a field later
    // doesn't break a client that is already sending one we don't know yet.
    // The `origin` of a request. It is never a reason to refuse one: what isn't as
    // it should be is left out.
    inline OutsideGate::Origin ParseOrigin(const Json::Value& value)
    {
        if (!value.isObject())
        {
            return {};
        }
        const auto read = [&](const char* key) -> std::wstring {
            if (!value.isMember(key) || !value[key].isString())
            {
                return {};
            }
            return details::Widen(value[key].asString()).value_or(std::wstring{});
        };
        OutsideGate::Origin origin;
        origin.by = OutsideGate::OriginByFrom(read("by"));
        origin.app = read("app");
        origin.name = read("name");
        origin.where = read("where");
        origin.folder = read("folder");
        origin.session = read("session");
        origin.url = read("url");
        return OutsideGate::CleanOrigin(origin);
    }

    inline std::optional<Request> ParseRequest(std::string_view line)
    {
        if (line.size() > MaxRequestBytes)
        {
            return std::nullopt;
        }

        Json::Value root;
        {
            Json::CharReaderBuilder builder;
            builder["allowComments"] = false;
            builder["failIfExtra"] = true;
            const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
            std::string errors;
            if (!reader->parse(line.data(), line.data() + line.size(), &root, &errors))
            {
                return std::nullopt;
            }
        }

        if (!root.isObject())
        {
            return std::nullopt;
        }

        const auto& opValue = root["op"];
        if (!opValue.isString())
        {
            return std::nullopt;
        }

        Request request;
        const auto op = opValue.asString();
        if (op == "ping")
        {
            request.op = Op::Ping;
        }
        else if (op == "list-panes")
        {
            request.op = Op::ListPanes;
        }
        else if (op == "capture-pane")
        {
            request.op = Op::CapturePane;
        }
        else if (op == "send-input")
        {
            request.op = Op::SendInput;
        }
        else if (op == "focus-pane")
        {
            request.op = Op::FocusPane;
        }
        else if (op == "run-action")
        {
            request.op = Op::RunAction;
        }
        else if (op == "hover-cell")
        {
            request.op = Op::HoverCell;
        }
        else if (op == "skill")
        {
            request.op = Op::Skill;
        }
        else if (op == "install-skill")
        {
            request.op = Op::InstallSkill;
        }
        else
        {
            return std::nullopt;
        }

        const auto readText = [&](const char* key, std::wstring& out, bool& present) -> bool {
            present = false;
            if (!root.isMember(key))
            {
                return true;
            }
            const auto& value = root[key];
            if (!value.isString())
            {
                return false;
            }
            auto widened = details::Widen(value.asString());
            if (!widened)
            {
                return false;
            }
            out = std::move(*widened);
            present = true;
            return true;
        };

        auto present = false;
        if (!readText("containing", request.containing, present) ||
            !readText("requireContains", request.requireContains, present))
        {
            return std::nullopt;
        }

        auto hasText = false;
        if (!readText("text", request.text, hasText))
        {
            return std::nullopt;
        }

        // Absent is not malformed here: HasAttribution turns that into its own
        // error, which tells the client what it forgot rather than "bad-request".
        if (!readText("reason", request.reason, present) ||
            !readText("caller", request.caller, present))
        {
            return std::nullopt;
        }
        // A key belongs in `key`. One that was put here would end up in a
        // question, a list and a log.
        request.reason = OutsideGate::RedactKeys(request.reason);
        request.caller = OutsideGate::RedactKeys(request.caller);
        request.reasonCut = OutsideGate::CutTo(request.reason, MaxReasonChars);
        OutsideGate::CutTo(request.caller, MaxCallerChars);
        if (root.isMember("origin"))
        {
            request.origin = ParseOrigin(root["origin"]);
        }

        if (root.isMember("key"))
        {
            const auto& value = root["key"];
            if (!value.isString())
            {
                return std::nullopt;
            }
            request.key = value.asString();
        }
        if (root.isMember("canKeepKey"))
        {
            const auto& value = root["canKeepKey"];
            if (!value.isBool())
            {
                return std::nullopt;
            }
            request.canKeepKey = value.asBool();
        }

        if (root.isMember("pane"))
        {
            const auto& value = root["pane"];
            if (!value.isString())
            {
                return std::nullopt;
            }
            request.pane = ParsePaneAddress(value.asString());
            if (!request.pane)
            {
                return std::nullopt;
            }
        }

        if (root.isMember("lines"))
        {
            const auto& value = root["lines"];
            // isIntegral() is true for a bool as well, and `"lines": true` is
            // a mistake we would rather report than guess at.
            if (!value.isInt() || value.isBool())
            {
                return std::nullopt;
            }
            request.lines = std::max(0, value.asInt());
        }

        // `session` is read for focus-pane and run-action only; every other op
        // ignores it like any unknown member.
        if ((request.op == Op::FocusPane || request.op == Op::RunAction) && root.isMember("session"))
        {
            const auto& value = root["session"];
            if (!value.isString())
            {
                return std::nullopt;
            }
            request.session = ParseSessionId(value.asString());
            if (!request.session)
            {
                return std::nullopt;
            }
        }

        // `action` is read for run-action only. A name or an object is the
        // shape settings.json gives an action; anything else (a number, an
        // array, null) is a malformed field rather than an unknown action.
        auto hasAction = false;
        if (request.op == Op::RunAction && root.isMember("action"))
        {
            const auto& value = root["action"];
            if (!value.isString() && !value.isObject())
            {
                return std::nullopt;
            }
            auto widened = details::Widen(details::Serialize(value));
            if (!widened)
            {
                return std::nullopt;
            }
            request.action = std::move(*widened);
            hasAction = true;
        }

        // Read for hover-cell only. Naming a cell and leaving at once could
        // mean either, so it is one or the other.
        if (request.op == Op::HoverCell)
        {
            if (root.isMember("leave"))
            {
                if (!root["leave"].isBool())
                {
                    return std::nullopt;
                }
                request.leave = root["leave"].asBool();
            }

            const auto readCount = [&](const char* key, int32_t& out) {
                const auto& value = root[key];
                if (!value.isInt() || value.isBool() || value.asInt() < 0)
                {
                    return false;
                }
                out = value.asInt();
                return true;
            };
            if (request.leave)
            {
                if (root.isMember("row") || root.isMember("column"))
                {
                    return std::nullopt;
                }
            }
            else if (!readCount("row", request.row) || !readCount("column", request.column))
            {
                return std::nullopt;
            }

            request.dwellMs = DefaultDwellMs;
            if (root.isMember("dwellMs"))
            {
                int32_t dwell{};
                if (!readCount("dwellMs", dwell) || static_cast<uint32_t>(dwell) > MaxDwellMs)
                {
                    return std::nullopt;
                }
                request.dwellMs = static_cast<uint32_t>(dwell);
            }
        }

        // A pane op without a pane, or a send-input without text, is a client
        // bug rather than a missing pane - say so.
        if ((request.op == Op::CapturePane || request.op == Op::SendInput || request.op == Op::HoverCell) && !request.pane)
        {
            return std::nullopt;
        }
        // focus-pane and run-action name their pane exactly one way: both at
        // once could disagree.
        if ((request.op == Op::FocusPane || request.op == Op::RunAction) && request.pane.has_value() == request.session.has_value())
        {
            return std::nullopt;
        }
        // run-action must carry its guard. A positional address goes stale
        // the moment a tab closes or moves, and an action aimed at the wrong
        // pane can close it, clear it or type into it - so unlike send-input,
        // where it is merely advised, requireContains is not optional here.
        if (request.op == Op::RunAction && (!hasAction || request.requireContains.empty()))
        {
            return std::nullopt;
        }
        if (request.op == Op::SendInput && !hasText)
        {
            return std::nullopt;
        }

        return request;
    }

    // What a pane's program says it is doing (OSC 7501).
    struct PaneStatus
    {
        std::wstring state;
        std::wstring detail;
        std::wstring message;
        std::wstring app;
        std::optional<uint64_t> until;
        std::optional<uint32_t> count;
        std::optional<uint32_t> progress;
    };

    struct PaneEntry
    {
        PaneAddress address;
        std::wstring title;
        std::wstring process;
        // Focused within its tab, and its tab is the active tab.
        bool focused{};
        // That pane's window is the OS foreground window.
        bool windowFocused{};
        // The pane's process is still running. A dead pane can still be
        // captured; writing to it answers `disconnected`.
        bool alive{};
        uint32_t pid{};
        std::wstring session;
        std::optional<PaneStatus> status;
    };

    // An action the way it is compared and kept: `{"action":"closePane"}` and
    // `"closePane"` are the same one. With arguments it is another action for
    // each of them, because newTab with a command line is not newTab.
    inline std::wstring CanonicalAction(const std::wstring& action)
    {
        Json::Value root;
        Json::CharReaderBuilder builder;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        const auto narrow = details::Narrow(action);
        if (!reader->parse(narrow.data(), narrow.data() + narrow.size(), &root, nullptr) ||
            !root.isObject() || root.size() != 1 || !root["action"].isString())
        {
            return action;
        }
        return details::Widen(details::Serialize(root["action"])).value_or(action);
    }

    // The action of a run-action, read back from what SummarizeCall wrote in
    // the activity log. Nothing if it was too long to be kept whole.
    inline std::optional<std::wstring> RecordedAction(std::wstring_view summary)
    {
        // A quote inside the action or the needle has a backslash before it, so
        // the last one like this is the one between the two.
        static constexpr std::wstring_view before{ L"run-action " };
        const auto end = summary.rfind(L" requireContains \"");
        if (!summary.starts_with(before) || end == std::wstring_view::npos)
        {
            return std::nullopt;
        }
        const auto start = summary.find(L' ', before.size());
        if (start == std::wstring_view::npos || start >= end)
        {
            return std::nullopt;
        }

        const std::wstring action{ summary.substr(start + 1, end - start - 1) };
        Json::Value root;
        Json::CharReaderBuilder builder;
        builder["failIfExtra"] = true;
        builder["allowTrailingCommas"] = false;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        const auto narrow = details::Narrow(action);
        if (!reader->parse(narrow.data(), narrow.data() + narrow.size(), &root, nullptr) || !(root.isObject() || root.isString()))
        {
            return std::nullopt;
        }
        return CanonicalAction(action);
    }

    // Whether this action types a text and does nothing else.
    inline bool IsSendInput(const std::wstring& action)
    {
        return action.starts_with(L"{") && action.find(L"\"action\":\"sendInput\"") != std::wstring::npos && action.find(L"\"actions\"") == std::wstring::npos;
    }

    inline std::string ErrorResponse(Error error, std::string_view message = {})
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = false;
        root["error"] = std::string{ ErrorCode(error) };
        if (!message.empty())
        {
            root["message"] = std::string{ message };
        }
        else if (error == Error::MissingReason)
        {
            // The one error a client author meets while writing the client, so it
            // carries its own fix.
            root["message"] = "every request must carry \"reason\" (why it is being sent) and \"caller\" "
                              "(the program and code path sending it, with its pid) - see doc/control-pipe.md";
        }
        return details::Serialize(root);
    }

    // The answer to a request a person allowed for longer than once, with the
    // key that lets the next one through. Said once: Mullion keeps no copy.
    inline std::string WithKey(const std::string& response, const std::string& key)
    {
        if (key.empty())
        {
            return response;
        }
        Json::Value root;
        Json::CharReaderBuilder builder;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        if (!reader->parse(response.data(), response.data() + response.size(), &root, nullptr) || !root.isObject())
        {
            return response;
        }
        root["key"] = key;
        return details::Serialize(root);
    }

    // `asks`: whether a person may be asked before a request is done, so a
    // client knows to wait for more than a moment.
    inline std::string PingResponse(uint32_t pid, const std::vector<uint64_t>& windows, bool asks = false)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["version"] = ProtocolVersion;
        root["pid"] = pid;

        Json::Value ids{ Json::arrayValue };
        for (const auto id : windows)
        {
            ids.append(Json::Value::UInt64{ id });
        }
        root["windows"] = std::move(ids);
        root["asks"] = asks;
        // How an agent that has never heard of this pipe learns to drive it,
        // the way `shefrd --skill` is advertised in shefrd's help.
        root["skill"] = R"(send {"op":"skill"} for the agent skill that drives this pipe; skip it if you already have the mullion skill)";

        return details::Serialize(root);
    }

    // skill: SKILL.md exactly as the package carries it, as UTF-8.
    inline std::string SkillResponse(std::string_view skillMarkdown)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["name"] = "mullion";
        root["text"] = std::string{ skillMarkdown };
        return details::Serialize(root);
    }

    // install-skill: one entry per skills folder found. A folder that could not
    // be written is listed with why rather than failing the request, so one
    // unreachable WSL distribution doesn't hide the folders that did install.
    struct SkillInstallEntry
    {
        std::wstring path;
        bool ok{};
        std::wstring why;
    };

    inline std::string InstallSkillResponse(const std::vector<SkillInstallEntry>& entries)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        Json::Value installed{ Json::arrayValue };
        Json::Value skipped{ Json::arrayValue };
        for (const auto& entry : entries)
        {
            Json::Value item{ Json::objectValue };
            item["path"] = details::Narrow(entry.path);
            if (entry.ok)
            {
                installed.append(std::move(item));
            }
            else
            {
                item["why"] = details::Narrow(entry.why);
                skipped.append(std::move(item));
            }
        }
        root["installed"] = std::move(installed);
        root["skipped"] = std::move(skipped);
        return details::Serialize(root);
    }

    inline std::string ListPanesResponse(const std::vector<PaneEntry>& panes)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;

        Json::Value list{ Json::arrayValue };
        for (const auto& pane : panes)
        {
            Json::Value entry{ Json::objectValue };
            entry["id"] = FormatPaneAddress(pane.address);
            entry["window"] = Json::Value::UInt64{ pane.address.window };
            entry["tab"] = pane.address.tab;
            entry["pane"] = pane.address.pane;
            entry["title"] = details::Narrow(pane.title);
            entry["focused"] = pane.focused;
            entry["windowFocused"] = pane.windowFocused;
            entry["alive"] = pane.alive;
            entry["pid"] = pane.pid;
            entry["process"] = details::Narrow(pane.process);
            // Not part of the original contract; additive, and it lets a client
            // correlate a pane with the WT_SESSION its shell already knows.
            entry["session"] = details::Narrow(pane.session);
            if (pane.status)
            {
                Json::Value status{ Json::objectValue };
                status["state"] = details::Narrow(pane.status->state);
                if (!pane.status->detail.empty())
                {
                    status["detail"] = details::Narrow(pane.status->detail);
                }
                if (!pane.status->message.empty())
                {
                    status["message"] = details::Narrow(pane.status->message);
                }
                if (!pane.status->app.empty())
                {
                    status["app"] = details::Narrow(pane.status->app);
                }
                if (pane.status->until)
                {
                    status["until"] = Json::Value::UInt64{ *pane.status->until };
                }
                if (pane.status->count)
                {
                    status["count"] = *pane.status->count;
                }
                if (pane.status->progress)
                {
                    status["progress"] = *pane.status->progress;
                }
                entry["status"] = std::move(status);
            }
            list.append(std::move(entry));
        }
        root["panes"] = std::move(list);

        return details::Serialize(root);
    }

    inline std::string CapturePaneResponse(std::wstring_view text)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["text"] = details::Narrow(text);
        return details::Serialize(root);
    }

    inline std::string OkResponse()
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        return details::Serialize(root);
    }

    // The pane focus-pane landed on, so a client that asked by session id
    // learns its address without a second list-panes.
    inline std::string FocusPaneResponse(const PaneAddress& address)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["id"] = FormatPaneAddress(address);
        return details::Serialize(root);
    }

    // Whether anything handled the action, the same answer a key binding gets:
    // false is an action that parsed but did nothing here (copy with no
    // selection, say), which is not an error. `id` is the pane it ran in, so a
    // client that asked by session learns the address, as with focus-pane.
    // `opened` is the terminal pane a newTab or splitPane created, with its
    // session, so a launcher can watch it in list-panes - `alive:false` there
    // is a launch that exited - instead of guessing which tab it was.
    inline std::string RunActionResponse(const PaneAddress& address,
                                         bool handled,
                                         const std::optional<PaneAddress>& opened = std::nullopt,
                                         const std::wstring& openedSession = {})
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["id"] = FormatPaneAddress(address);
        root["handled"] = handled;
        if (opened)
        {
            Json::Value created{ Json::objectValue };
            created["id"] = FormatPaneAddress(*opened);
            created["session"] = details::Narrow(openedSession);
            root["opened"] = created;
        }
        return details::Serialize(root);
    }

    // What a hover has on screen.
    struct HoverShown
    {
        // "none", "line" or "card" for a link's card folded and unfolded,
        // "tooltip" for the tip of a restored line, "pane" for a preview pane.
        std::wstring kind{ L"none" };
        // The link under the cell as the pane has it, shown or not. Empty when
        // there is none.
        std::wstring link;
        // Where it is, in physical pixels of the whole desktop. Not set for "none".
        std::optional<RECT> bounds;
    };

    inline std::string HoverCellResponse(const PaneAddress& address, const HoverShown& shown)
    {
        Json::Value root{ Json::objectValue };
        root["ok"] = true;
        root["id"] = FormatPaneAddress(address);
        root["kind"] = details::Narrow(shown.kind);
        root["link"] = details::Narrow(shown.link);
        if (shown.bounds)
        {
            Json::Value bounds{ Json::objectValue };
            bounds["left"] = static_cast<Json::Int>(shown.bounds->left);
            bounds["top"] = static_cast<Json::Int>(shown.bounds->top);
            bounds["width"] = static_cast<Json::Int>(shown.bounds->right - shown.bounds->left);
            bounds["height"] = static_cast<Json::Int>(shown.bounds->bottom - shown.bounds->top);
            root["bounds"] = std::move(bounds);
        }
        return details::Serialize(root);
    }

    // ---------------------------------------------------------------------
    // Recording. Every request is written to the activity log and listed on
    // the tab row's pipe badge; these put a request into the words both of
    // them show. They live here, away from the pipe, so they can be tested.
    // ---------------------------------------------------------------------

    // The longest send-input text a record keeps. The log is this user's own,
    // but one pasted megabyte would push everything else out of a 4 MiB log.
    inline constexpr size_t MaxRecordedTextChars = 4096;
    // The most of a filter or a needle a record keeps.
    inline constexpr size_t MaxRecordedNeedleChars = 256;
    // How much of a line that would not parse is kept: enough to tell which
    // client sent it and what it got wrong.
    inline constexpr size_t MaxRecordedRawBytes = 512;

    inline std::wstring_view OpName(Op op) noexcept
    {
        switch (op)
        {
        case Op::ListPanes:
            return L"list-panes";
        case Op::CapturePane:
            return L"capture-pane";
        case Op::SendInput:
            return L"send-input";
        case Op::FocusPane:
            return L"focus-pane";
        case Op::RunAction:
            return L"run-action";
        case Op::HoverCell:
            return L"hover-cell";
        case Op::Skill:
            return L"skill";
        case Op::InstallSkill:
            return L"install-skill";
        case Op::Ping:
        default:
            return L"ping";
        }
    }

    // What a request was. `op` is the wire name, or "unparsed" for a line that
    // never became a request; `target` is the pane address or the braced
    // session id it named; `detail` is what it asked for; `reason` and `caller`
    // are what the client said about itself, verbatim (empty when it said
    // nothing, which is then the thing worth seeing). `origin` is what it said
    // about who started it, cleaned.
    struct CallDescription
    {
        std::wstring op;
        std::wstring target;
        std::wstring detail;
        std::wstring reason;
        std::wstring caller;
        OutsideGate::Origin origin;
    };

    namespace details
    {
        // Quoted, with control characters spelled out. A record that shows \r
        // says exactly what reached the pane, where a raw CR would end the line
        // it is printed on - and "did the client send the Enter" is the usual
        // question.
        inline std::wstring Quote(std::wstring_view text, size_t maxChars)
        {
            static constexpr wchar_t hex[] = L"0123456789abcdef";

            auto kept = std::min(text.size(), maxChars);
            // Never cut between the halves of a surrogate pair.
            if (kept < text.size() && kept > 0 && IS_HIGH_SURROGATE(text[kept - 1]))
            {
                kept--;
            }

            std::wstring out;
            out.reserve(kept + 2);
            out.push_back(L'"');
            for (size_t i = 0; i < kept; i++)
            {
                const auto ch = text[i];
                switch (ch)
                {
                case L'"':
                    out.append(L"\\\"");
                    break;
                case L'\\':
                    out.append(L"\\\\");
                    break;
                case L'\r':
                    out.append(L"\\r");
                    break;
                case L'\n':
                    out.append(L"\\n");
                    break;
                case L'\t':
                    out.append(L"\\t");
                    break;
                default:
                    if (ch < 0x20 || ch == 0x7f)
                    {
                        out.append(L"\\x");
                        out.push_back(hex[(ch >> 4) & 0xf]);
                        out.push_back(hex[ch & 0xf]);
                    }
                    else
                    {
                        out.push_back(ch);
                    }
                    break;
                }
            }
            out.push_back(L'"');

            if (kept < text.size())
            {
                out.append(L" ...+");
                out.append(std::to_wstring(text.size() - kept));
                out.append(L" chars");
            }
            return out;
        }

        inline std::wstring Ascii(std::string_view text)
        {
            return { text.begin(), text.end() };
        }

        inline std::wstring FormatSessionId(const GUID& guid)
        {
            wchar_t buffer[64]{};
            const auto data4 = [&](size_t i) { return static_cast<unsigned int>(guid.Data4[i]); };
            swprintf_s(buffer,
                       L"{%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}",
                       static_cast<unsigned long>(guid.Data1),
                       static_cast<unsigned int>(guid.Data2),
                       static_cast<unsigned int>(guid.Data3),
                       data4(0),
                       data4(1),
                       data4(2),
                       data4(3),
                       data4(4),
                       data4(5),
                       data4(6),
                       data4(7));
            return buffer;
        }
    }

    inline CallDescription DescribeRequest(const Request& request)
    {
        CallDescription description;
        description.op = OpName(request.op);
        description.reason = request.reason;
        description.caller = request.caller;
        description.origin = request.origin;

        if (request.pane)
        {
            description.target = details::Ascii(FormatPaneAddress(*request.pane));
        }
        else if (request.session)
        {
            description.target = details::FormatSessionId(*request.session);
        }

        switch (request.op)
        {
        case Op::ListPanes:
            if (!request.containing.empty())
            {
                description.detail = L"containing " + details::Quote(request.containing, MaxRecordedNeedleChars);
            }
            break;
        case Op::CapturePane:
            description.detail = request.lines > 0 ? L"lines " + std::to_wstring(request.lines) : std::wstring{ L"viewport" };
            break;
        case Op::SendInput:
            description.detail = details::Quote(request.text, MaxRecordedTextChars);
            if (!request.requireContains.empty())
            {
                description.detail += L" requireContains " + details::Quote(request.requireContains, MaxRecordedNeedleChars);
            }
            break;
        case Op::RunAction:
            // Kept as the JSON it was, which is already one line with its
            // control characters escaped, so it reads back as settings.json
            // would write it. A sendInput action carries text, so it gets the
            // same cap as send-input.
            if (request.action.size() <= MaxRecordedTextChars)
            {
                description.detail = request.action;
            }
            else
            {
                auto kept = MaxRecordedTextChars;
                if (IS_HIGH_SURROGATE(request.action[kept - 1]))
                {
                    kept--;
                }
                description.detail = request.action.substr(0, kept);
                description.detail.append(L" ...+");
                description.detail.append(std::to_wstring(request.action.size() - kept));
                description.detail.append(L" chars");
            }
            description.detail += L" requireContains " + details::Quote(request.requireContains, MaxRecordedNeedleChars);
            break;
        case Op::HoverCell:
            description.detail = request.leave ? std::wstring{ L"leave" } :
                                                 L"row " + std::to_wstring(request.row) + L" column " + std::to_wstring(request.column);
            description.detail += L" dwellMs " + std::to_wstring(request.dwellMs);
            if (!request.requireContains.empty())
            {
                description.detail += L" requireContains " + details::Quote(request.requireContains, MaxRecordedNeedleChars);
            }
            break;
        case Op::Ping:
        case Op::FocusPane:
        default:
            break;
        }
        description.detail = OutsideGate::RedactKeys(description.detail);
        return description;
    }

    // A line that never became a request has no op to name, so keep the start
    // of what was sent instead.
    inline CallDescription DescribeUnparsed(std::string_view line)
    {
        CallDescription description;
        description.op = L"unparsed";

        auto kept = std::min(line.size(), MaxRecordedRawBytes);
        // Back off to a character boundary, so a cut through a multi-byte
        // character does not turn the whole prefix into a conversion failure.
        while (kept > 0 && kept < line.size() && (static_cast<unsigned char>(line[kept]) & 0xC0) == 0x80)
        {
            kept--;
        }
        const auto prefix = line.substr(0, kept);

        auto widened = details::Widen(prefix);
        if (!widened)
        {
            // Not UTF-8 at all. Keep the ASCII and mark the rest, rather than
            // keeping nothing.
            widened.emplace();
            for (const auto ch : prefix)
            {
                widened->push_back(static_cast<unsigned char>(ch) < 0x80 ? static_cast<wchar_t>(ch) : L'?');
            }
        }

        description.detail = details::Quote(OutsideGate::RedactKeys(*widened), MaxRecordedRawBytes);
        if (kept < line.size())
        {
            description.detail.append(L" ...+");
            description.detail.append(std::to_wstring(line.size() - kept));
            description.detail.append(L" bytes");
        }
        return description;
    }

    // The one-line form, as the activity log's command column shows it:
    //   send-input 1.0.3 "echo hi\r"
    inline std::wstring SummarizeCall(const CallDescription& description)
    {
        std::wstring out{ description.op };
        for (const auto* part : { &description.target, &description.detail })
        {
            if (!part->empty())
            {
                out.push_back(L' ');
                out.append(*part);
            }
        }
        return out;
    }
}
