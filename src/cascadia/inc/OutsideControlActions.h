// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads the action in a control pipe request the way a question shows it
// (doc/control-pipe.md, "Asking first"): each argument by its name in
// settings.json, with its whole value. An action's own GenerateName isn't used,
// because it leaves out what it finds uninteresting. What would be too long to
// show is refused, never cut.
//
// It reads the request's JSON, on the pipe's thread, before a window is asked
// for anything. TerminalPage looks again at what the settings model made of it,
// which is the only way to see into a wt command line.

#pragma once

#include "OutsideControlActionTable.h"
#include "OutsideControlText.h"

#include <json/json.h>

namespace OutsideGate
{
    // More than this nobody reads, and that is where something would be hidden.
    inline constexpr size_t MaxActionChars = 1000;
    inline constexpr size_t MaxActionSteps = 20;

    // One line that shows a value whole. What has no picture of its own is
    // named between angle brackets, and so are those brackets. A quote in it has
    // a backslash before it, so that it can't end early, and so has a backslash.
    inline std::wstring ShownWhole(std::wstring_view text)
    {
        std::wstring out{ L"\"" };
        for (const auto& run : DescribeTyped(text))
        {
            if (run.named)
            {
                out += L"\x27E8" + run.text + L"\x27E9";
                continue;
            }
            for (const auto ch : run.text)
            {
                if (ch == L'\x27E8' || ch == L'\x27E9')
                {
                    out += ch == L'\x27E8' ? L"\x27E8" L"U+27E8\x27E9" : L"\x27E8" L"U+27E9\x27E9";
                    continue;
                }
                if (ch == L'"' || ch == L'\\')
                {
                    out.push_back(L'\\');
                }
                out.push_back(ch);
            }
        }
        out.push_back(L'"');
        return out;
    }

    // An action as a question needs it.
    struct ReadActionResult
    {
        enum class Status
        {
            Ok,
            // Not an action, or none the table knows.
            Bad,
            Refused,
            // Longer than anybody would read.
            TooLong,
        };

        Status status{ Status::Bad };
        // In words, with every argument.
        std::wstring name;
        // What it types. An action that does types nothing else, and does
        // nothing else.
        std::wstring types;
        bool onlyTypes{ false };
        // It ends what runs somewhere, if anything does.
        bool closes{ false };
        // It can put the window above others.
        bool comesToFront{ false };
    };

    namespace details
    {
        inline std::wstring WideOf(std::string_view text)
        {
            std::wstring out;
            if (!text.empty())
            {
                const auto size = static_cast<int>(text.size());
                out.resize(std::max(0, MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0)));
                MultiByteToWideChar(CP_UTF8, 0, text.data(), size, out.data(), static_cast<int>(out.size()));
            }
            return out;
        }

        // "closeOtherTabs" reads "Close other tabs".
        inline std::wstring WordsOfKey(std::string_view key)
        {
            std::wstring out;
            for (const auto ch : key)
            {
                if (ch >= 'A' && ch <= 'Z')
                {
                    out.push_back(L' ');
                    out.push_back(static_cast<wchar_t>(ch + 32));
                }
                else
                {
                    out.push_back(out.empty() && ch >= 'a' && ch <= 'z' ? static_cast<wchar_t>(ch - 32) : static_cast<wchar_t>(ch));
                }
            }
            return out;
        }

        struct Steps
        {
            size_t count{ 0 };
            // Nothing may come after the one just read.
            bool isOver{ false };
        };

        inline void ReadStep(const Json::Value& json, Steps& steps, bool inList, ReadActionResult& out)
        {
            using Status = ReadActionResult::Status;

            if (++steps.count > MaxActionSteps)
            {
                out.status = Status::TooLong;
                return;
            }
            const auto& key = json.isObject() ? json["action"] : json;
            const auto known = key.isString() ? FindAction(key.asString()) : nullptr;
            if (!known)
            {
                out.status = Status::Bad;
                return;
            }
            if (known->refused)
            {
                out.status = Status::Refused;
                return;
            }

            const auto isList = known->key == "multipleActions";
            const auto isTyping = known->key == "sendInput";
            if (!isList)
            {
                const auto place = PlaceInList(known->name);
                if (inList && (steps.isOver || place == InList::Never))
                {
                    out.status = Status::Refused;
                    return;
                }
                steps.isOver = place != InList::Anywhere;
                out.closes |= EndsPrograms(known->name);
                out.comesToFront |= ComesToFront(known->name);
                out.name += out.name.empty() ? L"" : L"; ";
                out.name += known->label.empty() ? WordsOfKey(known->key) : std::wstring{ known->label };
            }
            if (known->key == "exportBuffer")
            {
                // Without one it opens a dialog to choose a file.
                const auto path = json.isObject() ? json["path"] : Json::Value{};
                if (!path.isString() || path.asString().empty())
                {
                    out.status = Status::Refused;
                    return;
                }
            }
            auto separator = L": ";
            for (const auto& argument : json.isObject() ? json.getMemberNames() : Json::Value::Members{})
            {
                if (argument == "action")
                {
                    continue;
                }
                if (!TakesArgument(*known, argument))
                {
                    out.status = Status::Refused;
                    return;
                }
                const auto& value = json[argument];
                if (known->key == "renameWindow" && value.isString() && IsDropDownName(WideOf(value.asString())))
                {
                    out.status = Status::Refused;
                    return;
                }
                if (isList)
                {
                    if (!value.isArray())
                    {
                        out.status = Status::Bad;
                        return;
                    }
                    for (const auto& one : value)
                    {
                        ReadStep(one, steps, true, out);
                        if (out.status != Status::Ok)
                        {
                            return;
                        }
                    }
                    continue;
                }
                if (isTyping && value.isString())
                {
                    // Shown on its own, like every text to type.
                    out.types += WideOf(value.asString());
                    continue;
                }
                std::wstring shown;
                if (value.isString())
                {
                    shown = ShownWhole(WideOf(value.asString()));
                }
                else
                {
                    Json::StreamWriterBuilder builder;
                    builder["indentation"] = "";
                    builder["emitUTF8"] = true;
                    shown = WideOf(Json::writeString(builder, value));
                    if (value.isObject() || value.isArray())
                    {
                        shown = ShownWhole(shown);
                    }
                }
                out.name += separator + WideOf(argument) + L" " + shown;
                separator = L", ";
                if (out.name.size() > MaxActionChars)
                {
                    out.status = Status::TooLong;
                    return;
                }
            }
            if (out.name.size() > MaxActionChars)
            {
                out.status = Status::TooLong;
            }
            out.onlyTypes = isTyping;
        }
    }

    // `action` as JSON, as the pipe has it.
    inline ReadActionResult ReadAction(std::wstring_view action)
    try
    {
        std::string narrow;
        if (!action.empty())
        {
            const auto size = static_cast<int>(action.size());
            narrow.resize(std::max(0, WideCharToMultiByte(CP_UTF8, 0, action.data(), size, nullptr, 0, nullptr, nullptr)));
            WideCharToMultiByte(CP_UTF8, 0, action.data(), size, narrow.data(), static_cast<int>(narrow.size()), nullptr, nullptr);
        }
        Json::CharReaderBuilder builder;
        builder["allowComments"] = false;
        builder["failIfExtra"] = true;
        builder["rejectDupKeys"] = true;
        builder["stackLimit"] = 32;
        const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
        Json::Value json;
        if (!reader->parse(narrow.data(), narrow.data() + narrow.size(), &json, nullptr))
        {
            return {};
        }
        ReadActionResult out;
        out.status = ReadActionResult::Status::Ok;
        details::Steps steps;
        details::ReadStep(json, steps, false, out);
        if (out.status == ReadActionResult::Status::Ok && out.name.empty())
        {
            // A list without anything in it.
            out.status = ReadActionResult::Status::Bad;
        }
        if (out.status != ReadActionResult::Status::Ok)
        {
            return { out.status };
        }
        return out;
    }
    catch (...)
    {
        // jsoncpp reports a depth it won't follow by throwing.
        return {};
    }
}
