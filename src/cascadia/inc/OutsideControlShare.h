// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// The process with the terminals is asked and answers, and the one with the Settings shows that and
// changes it. What is kept is in outside-control.json, which both of them read and write. This is
// the rest: what holds only until Mullion closes, and what somebody pressed in the Settings about
// it. Both are the same build, see ../WindowsTerminal/SettingsProcess.h.

#pragma once

#include "OutsideControlStore.h"

namespace OutsideGate
{
    struct Shared
    {
        Time allowAllUntil{ 0 };
        std::vector<Program> temporary;
        // Programs of their own that asked lately, the newest first.
        std::vector<Entry> asked;
    };
    inline constexpr size_t MaxShared = 20;

    struct Wish
    {
        enum class What : uint8_t
        {
            // The file has changed.
            Read,
            AllowAll,
            StopAllowAll,
            Forget,
            SetRule,
        };
        What what{ What::Read };
        uint32_t minutes{ 0 };
        uint64_t program{ 0 };
        Kind kind{ Kind::See };
        Rule rule{ Rule::Unset };
    };

    namespace share
    {
        template<typename T>
        Json::Value Number(const T value)
        {
            return Json::Value::UInt64{ static_cast<uint64_t>(value) };
        }

        template<typename T>
        bool ReadEnum(const Json::Value& object, const char* name, const T last, T& out)
        {
            auto number = static_cast<uint64_t>(out);
            if (!store::ReadNumber(object, name, number) || number > static_cast<uint64_t>(last))
            {
                return false;
            }
            out = static_cast<T>(number);
            return true;
        }

        inline bool ReadHex(const Json::Value& object, const char* name, std::string& out)
        {
            std::wstring text;
            if (!store::ReadText(object, name, text))
            {
                return false;
            }
            out = store::Narrow(text);
            return true;
        }

        inline std::string Write(const Json::Value& json)
        {
            Json::StreamWriterBuilder builder;
            builder["indentation"] = "";
            return Json::writeString(builder, json);
        }

        inline std::optional<Json::Value> Read(const std::string_view text)
        {
            Json::CharReaderBuilder builder;
            builder["stackLimit"] = 32;
            const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
            Json::Value root;
            std::string errors;
            if (!reader->parse(text.data(), text.data() + text.size(), &root, &errors) || !root.isObject())
            {
                return std::nullopt;
            }
            return root;
        }

        inline std::optional<Program> ReadProgram(const Json::Value& json)
        {
            Program out;
            std::string keyHash;
            if (!json.isObject() || !json["rules"].isArray() || json["rules"].size() != KindCount || !json["grants"].isArray() ||
                !store::ReadNumber(json, "id", out.id) || out.id == 0 ||
                !ReadEnum(json, "tie", Tie::HostInTab, out.tie) || !ReadEnum(json, "host", Host::Unknown, out.host) ||
                !store::ReadText(json, "name", out.name) || !store::ReadText(json, "path", out.path) || !store::ReadText(json, "publisher", out.publisher) ||
                !ReadHex(json, "hash", out.hash) || !ReadHex(json, "key", keyHash) ||
                !store::ReadNumber(json, "since", out.since) || !store::ReadNumber(json, "last", out.lastRequest) ||
                !store::ReadNumber(json, "requests", out.requests) || !store::ReadNumber(json, "until", out.until))
            {
                return std::nullopt;
            }
            if (const auto hash = FromHex(keyHash))
            {
                out.keyHash = *hash;
            }
            for (size_t i = 0; i < KindCount; i++)
            {
                const auto& rule = json["rules"][static_cast<Json::ArrayIndex>(i)];
                if (!rule.isUInt() || rule.asUInt() > static_cast<uint32_t>(Rule::Block))
                {
                    return std::nullopt;
                }
                out.kinds[i] = static_cast<Rule>(rule.asUInt());
            }
            for (const auto& one : json["grants"])
            {
                Grant grant;
                if (!one.isObject() || !ReadEnum(one, "kind", Kind::Front, grant.kind) || !store::ReadText(one, "action", grant.action) ||
                    !store::ReadText(one, "name", grant.actionName) || !store::ReadNumber(one, "tab", grant.tab) || !store::ReadText(one, "title", grant.tabTitle))
                {
                    return std::nullopt;
                }
                out.grants.push_back(std::move(grant));
            }
            out.temporary = true;
            return out;
        }

        inline Json::Value WriteProgram(const Program& program)
        {
            Json::Value out{ Json::objectValue };
            out["id"] = Number(program.id);
            out["tie"] = Number(program.tie);
            out["host"] = Number(program.host);
            out["name"] = store::Narrow(program.name);
            out["path"] = store::Narrow(program.path);
            out["publisher"] = store::Narrow(program.publisher);
            out["hash"] = program.hash;
            out["key"] = ToHex(program.keyHash);
            out["since"] = Number(program.since);
            out["last"] = Number(program.lastRequest);
            out["requests"] = Number(program.requests);
            out["until"] = Number(program.until);
            out["rules"] = Json::Value{ Json::arrayValue };
            for (const auto rule : program.kinds)
            {
                out["rules"].append(static_cast<uint32_t>(rule));
            }
            out["grants"] = Json::Value{ Json::arrayValue };
            for (const auto& grant : program.grants)
            {
                Json::Value one{ Json::objectValue };
                one["kind"] = Number(grant.kind);
                one["action"] = store::Narrow(grant.action);
                one["name"] = store::Narrow(grant.actionName);
                one["tab"] = Number(grant.tab);
                one["title"] = store::Narrow(grant.tabTitle);
                out["grants"].append(std::move(one));
            }
            return out;
        }
    }

    inline std::string WriteShared(const Shared& shared)
    {
        Json::Value root{ Json::objectValue };
        root["all"] = share::Number(shared.allowAllUntil);
        root["temporary"] = Json::Value{ Json::arrayValue };
        for (const auto& program : shared.temporary)
        {
            root["temporary"].append(share::WriteProgram(program));
        }
        root["asked"] = Json::Value{ Json::arrayValue };
        for (const auto& entry : shared.asked)
        {
            Json::Value one{ Json::objectValue };
            one["when"] = share::Number(entry.when);
            one["name"] = store::Narrow(entry.name);
            one["path"] = store::Narrow(entry.client.path);
            one["publisher"] = store::Narrow(entry.client.publisher);
            one["hash"] = entry.client.hash;
            root["asked"].append(std::move(one));
        }
        return share::Write(root);
    }

    inline std::optional<Shared> ReadShared(const std::string_view text)
    try
    {
        const auto root = share::Read(text);
        Shared out;
        if (!root || !(*root)["temporary"].isArray() || !(*root)["asked"].isArray() || !store::ReadNumber(*root, "all", out.allowAllUntil))
        {
            return std::nullopt;
        }
        for (const auto& json : (*root)["temporary"])
        {
            auto program = share::ReadProgram(json);
            if (!program)
            {
                return std::nullopt;
            }
            out.temporary.push_back(std::move(*program));
        }
        for (const auto& json : (*root)["asked"])
        {
            Entry entry;
            entry.client.host = Host::None;
            if (!json.isObject() || !store::ReadNumber(json, "when", entry.when) || !store::ReadText(json, "name", entry.name) ||
                !store::ReadText(json, "path", entry.client.path) || !store::ReadText(json, "publisher", entry.client.publisher) || !share::ReadHex(json, "hash", entry.client.hash))
            {
                return std::nullopt;
            }
            out.asked.push_back(std::move(entry));
        }
        return out;
    }
    catch (...)
    {
        // jsoncpp reports a depth it won't follow by throwing.
        return std::nullopt;
    }

    inline std::string WriteWish(const Wish& wish)
    {
        Json::Value root{ Json::objectValue };
        root["what"] = share::Number(wish.what);
        root["minutes"] = share::Number(wish.minutes);
        root["program"] = share::Number(wish.program);
        root["kind"] = share::Number(wish.kind);
        root["rule"] = share::Number(wish.rule);
        return share::Write(root);
    }

    inline std::optional<Wish> ReadWish(const std::string_view text)
    try
    {
        const auto root = share::Read(text);
        Wish out;
        if (!root || !share::ReadEnum(*root, "what", Wish::What::SetRule, out.what) || !store::ReadNumber(*root, "minutes", out.minutes) ||
            !store::ReadNumber(*root, "program", out.program) || !share::ReadEnum(*root, "kind", Kind::Front, out.kind) || !share::ReadEnum(*root, "rule", Rule::Block, out.rule))
        {
            return std::nullopt;
        }
        return out;
    }
    catch (...)
    {
        return std::nullopt;
    }
}
