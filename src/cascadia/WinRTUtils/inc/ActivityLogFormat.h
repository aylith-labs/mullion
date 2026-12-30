// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ActivityLogFormat.h
//
// How one ActivityLog::Entry becomes one line of activity.jsonl. Header-only and
// free of state, so Control.Unit.Tests can check the line's shape without
// linking WinRTUtils (a static library each module links its own copy of) and
// without a disk, a marker file or a clock. ActivityLog.cpp is the only writer.
//
// The shape is a contract: something outside this repo may parse the file. New
// fields go AFTER every existing one, an empty string or an absent optional is
// left out entirely, and no existing field changes its name or its type.

#pragma once

#include "ActivityLog.h"

#include <string>
#include <string_view>

namespace Microsoft::Terminal::ActivityLog
{
    namespace format
    {
        // Escape for a JSON string. Control characters have to go somewhere, and
        // a command line can legitimately contain quotes and backslashes -- which
        // on Windows it almost always does.
        inline void AppendEscaped(std::string& out, std::string_view value)
        {
            for (const auto ch : value)
            {
                switch (ch)
                {
                case '"':
                    out += "\\\"";
                    break;
                case '\\':
                    out += "\\\\";
                    break;
                case '\n':
                    out += "\\n";
                    break;
                case '\r':
                    out += "\\r";
                    break;
                case '\t':
                    out += "\\t";
                    break;
                default:
                    if (static_cast<unsigned char>(ch) < 0x20)
                    {
                        // \u00XX. fmt rather than a stringstream: this runs on a
                        // launch path and the rest of this codebase uses fmt.
                        out += fmt::format("\\u{:04x}", static_cast<unsigned int>(static_cast<unsigned char>(ch)));
                    }
                    else
                    {
                        out += ch;
                    }
                    break;
                }
            }
        }

        inline void AppendField(std::string& out, std::string_view name, std::wstring_view value)
        {
            if (value.empty())
            {
                return;
            }
            out += ",\"";
            out += name;
            out += "\":\"";
            AppendEscaped(out, til::u16u8(value));
            out += '"';
        }

        // pid-style numbers: 0 means "not known" and is left out.
        inline void AppendField(std::string& out, std::string_view name, uint32_t value)
        {
            if (value == 0)
            {
                return;
            }
            out += fmt::format(",\"{}\":{}", name, value);
        }

        // Numbers where 0 is a real answer (an exit code of 0, tab index 0):
        // present whenever the call site knew the value.
        template<typename T>
        inline void AppendField(std::string& out, std::string_view name, const std::optional<T>& value)
        {
            if (!value)
            {
                return;
            }
            out += fmt::format(",\"{}\":{}", name, *value);
        }

        // An object of its own, so that a reader of one of the fields above never
        // takes a claim for what was seen.
        inline void AppendOrigin(std::string& out, const Origin& origin)
        {
            if (origin.by.empty())
            {
                return;
            }
            out += ",\"origin\":{\"by\":\"";
            AppendEscaped(out, til::u16u8(origin.by));
            out += '"';
            AppendField(out, "app", origin.app);
            AppendField(out, "name", origin.name);
            AppendField(out, "where", origin.where);
            AppendField(out, "folder", origin.folder);
            AppendField(out, "session", origin.session);
            AppendField(out, "url", origin.url);
            out += '}';
        }
    }

    inline std::string FormatLine(const Entry& entry, std::string_view timestamp, uint32_t loggerPid)
    {
        using format::AppendField;

        std::string line;
        line.reserve(512);
        line += "{\"ts\":\"";
        line += timestamp;
        line += "\",\"kind\":\"";
        format::AppendEscaped(line, til::u16u8(entry.kind));
        line += '"';

        // The original fields, in their original order.
        AppendField(line, "exe", entry.exe);
        AppendField(line, "commandLine", entry.commandLine);
        AppendField(line, "cwd", entry.cwd);
        AppendField(line, "pid", entry.pid);
        AppendField(line, "parentPid", entry.parentPid);
        AppendField(line, "parentExe", entry.parentExe);
        AppendField(line, "profileName", entry.profileName);
        AppendField(line, "profileGuid", entry.profileGuid);
        AppendField(line, "sessionId", entry.sessionId);
        AppendField(line, "reason", entry.reason);
        AppendField(line, "op", entry.op);
        AppendField(line, "target", entry.target);
        AppendField(line, "result", entry.result);
        AppendField(line, "outcome", entry.outcome);
        AppendField(line, "caller", entry.caller);
        AppendField(line, "ancestry", entry.ancestry);

        // The lifecycle fields.
        AppendField(line, "cause", entry.cause);
        AppendField(line, "action", entry.action);
        AppendField(line, "detail", entry.detail);
        AppendField(line, "exitCode", entry.exitCode);
        AppendField(line, "windowId", entry.windowId);
        AppendField(line, "tabIndex", entry.tabIndex);
        AppendField(line, "paneId", entry.paneId);
        AppendField(line, "paneCount", entry.paneCount);
        AppendField(line, "tabCount", entry.tabCount);
        AppendField(line, "title", entry.title);
        AppendField(line, "sessions", entry.sessions);
        AppendField(line, "connectionState", entry.connectionState);
        AppendField(line, "content", entry.content);
        AppendField(line, "answer", entry.answer);
        AppendField(line, "answeredBy", entry.answeredBy);
        // 0 is left out: nobody was waited for, and there is no such date.
        AppendField(line, "answerAfterMs", entry.answerAfterMs > 0 ? std::optional{ entry.answerAfterMs } : std::nullopt);
        AppendField(line, "answerSince", entry.answerSince > 0 ? std::optional{ entry.answerSince } : std::nullopt);

        AppendField(line, "looksLike", entry.looksLike);
        format::AppendOrigin(line, entry.origin);

        // Which Terminal wrote this. With two slots registered and several
        // windows open, "which process was this" is half the question.
        line += fmt::format(",\"loggerPid\":{}", loggerPid);
        line += "}\n";
        return line;
    }
}
