// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Runs the vectors in RichPlacementFixtures.json, which are a copy of the protocol's own
// (2 January 2027), against something that behaves like a terminal. RichPlacementTests.cpp
// has a small one, RichPlacementTerminalTests.cpp the real one.

#pragma once

#include <RichPlacement.h>

#include <filesystem>
#include <fstream>

namespace ControlUnitTests::RichPlacementFixtures
{
    namespace RP = ::Microsoft::Terminal::RichPlacement;

    struct Subject
    {
        virtual ~Subject() = default;
        virtual void Feed(std::wstring_view output) = 0;
        virtual void Resize(int rows, int columns) = 0;
        // What was answered since the last time.
        virtual std::vector<std::wstring> Replies() = 0;
        virtual std::vector<RP::Shown> Visible() = 0;
        virtual RP::Host& Host() = 0;
        virtual std::pair<int, int> Cursor() = 0;
        virtual std::wstring Text() = 0;
    };

    struct Setup
    {
        int rows = 24;
        int columns = 80;
        int scrollback = 100;
        RP::Host::Settings settings{
            .types = { L"url", L"text/html", L"application/pdf" },
            .maxContent = 4194304,
            .self = L"desk",
        };
    };

    using Make = std::function<std::unique_ptr<Subject>(const Setup&)>;

    inline Json::Value Load()
    {
        auto folder = std::filesystem::path{ __FILE__ }.parent_path();
        const std::filesystem::path name{ L"src/cascadia/UnitTests_Control/RichPlacementFixtures.json" };
        for (auto base = std::filesystem::absolute(folder); !std::filesystem::exists(folder / L"RichPlacementFixtures.json"); base = base.parent_path())
        {
            VERIFY_IS_TRUE(base != base.parent_path(), L"the fixtures are part of the repository");
            if (std::filesystem::exists(base / name))
            {
                folder = (base / name).parent_path();
            }
        }
        Json::Value all;
        std::ifstream{ folder / L"RichPlacementFixtures.json", std::ios::binary } >> all;
        return all;
    }

    inline std::wstring Wide(const Json::Value& value)
    {
        return til::u8u16(value.asString());
    }

    // One character of such a string is one byte of output. The few above 7E are not in UTF-8
    // then, but the protocol refuses them either way.
    inline std::wstring Bytes(const Json::Value& value)
    {
        if (value.isString())
        {
            return Wide(value);
        }
        std::wstring all;
        for (const auto& part : value)
        {
            if (part.isString())
            {
                all += Wide(part);
                continue;
            }
            for (auto i = 0; i < part["repeat"][1].asInt(); i++)
            {
                all += Wide(part["repeat"][0]);
            }
        }
        return all;
    }

    inline std::wstring Print(const Json::Value& value)
    {
        Json::StreamWriterBuilder builder;
        builder["indentation"] = "";
        return til::u8u16(Json::writeString(builder, value));
    }

    inline void Same(const Json::Value& want, const Json::Value& got, const std::wstring& what)
    {
        // Through text and back, or 1 and 1u would differ.
        VERIFY_ARE_EQUAL(Print(want), Print(got), what.c_str());
    }

    inline Json::Value Number(const int value)
    {
        return Json::Value{ value };
    }

    inline Json::Value ReadReply(const std::wstring& reply)
    {
        static constexpr std::wstring_view start{ L"\x1bP6473z" };
        static constexpr std::wstring_view end{ L"\x1b\\" };
        Json::Value out;
        if (reply.starts_with(start) && reply.ends_with(end))
        {
            const auto body = reply.substr(start.size(), reply.size() - start.size() - end.size());
            if (const auto message = RP::Parse(body))
            {
                out["verb"] = til::u16u8(std::wstring_view{ &message->verb, 1 });
                for (const auto& [key, value] : message->keys)
                {
                    out[til::u16u8(key)] = til::u16u8(value);
                }
            }
        }
        return out;
    }

    inline Json::Value List(Subject& subject)
    {
        Json::Value all{ Json::arrayValue };
        for (const auto& shown : subject.Visible())
        {
            if (shown.away)
            {
                // The fixtures know only the screen that is there.
                continue;
            }
            Json::Value one;
            one["p"] = Number(shown.number);
            if (shown.hidden)
            {
                one["hidden"] = true;
            }
            else
            {
                one["top"] = Number(shown.top);
                one["left"] = Number(shown.left);
                one["shown"] = Json::Value{};
                if (const auto& part = shown.part)
                {
                    one["shown"].append(Number(part->top));
                    one["shown"].append(Number(part->left));
                    one["shown"].append(Number(part->rows));
                    one["shown"].append(Number(part->columns));
                }
            }
            all.append(one);
        }
        return all;
    }

    inline Json::Value Registered(Subject& subject)
    {
        Json::Value all{ Json::objectValue };
        for (const auto& [id, content] : subject.Host().Registered())
        {
            const auto& meta = content->meta;
            auto& one = all[til::u16u8(id)];
            one["type"] = til::u16u8(meta.type);
            one["text"] = til::u16u8(meta.text);
            one["host"] = til::u16u8(meta.host);
            if (!meta.title.empty())
            {
                one["title"] = til::u16u8(meta.title);
            }
            if (!meta.url.empty())
            {
                one["url"] = til::u16u8(meta.url);
            }
            if (meta.size)
            {
                one["size"] = Number(gsl::narrow_cast<int>(meta.size));
            }
            if (meta.png)
            {
                one["png"] = Number(gsl::narrow_cast<int>(meta.png));
            }
        }
        return all;
    }

    inline Setup ReadSetup(const Json::Value& host, Setup setup)
    {
        setup.rows = host.get("rows", setup.rows).asInt();
        setup.columns = host.get("cols", setup.columns).asInt();
        setup.scrollback = host.get("scrollback", setup.scrollback).asInt();
        setup.settings.maxContent = host.get("maxBody", gsl::narrow_cast<int>(setup.settings.maxContent)).asInt();
        for (const auto& [name, list] : { std::pair{ "types", &setup.settings.types }, std::pair{ "routes", &setup.settings.routes } })
        {
            if (host.isMember(name))
            {
                list->clear();
                for (const auto& each : host[name])
                {
                    list->push_back(Wide(each));
                }
            }
        }
        return setup;
    }

    // What a parser makes of some output: the bodies of the messages, and the text. A test
    // without a parser of its own leaves the text out.
    struct Split
    {
        std::vector<std::wstring> bodies;
        std::optional<std::wstring> text;
    };

    inline void RunParse(const std::function<Split(std::wstring_view)>& parse)
    {
        const auto all = Load();
        for (const auto& fixture : all["parse"])
        {
            const auto name = Wide(fixture["name"]);
            const auto bytes = Bytes(fixture["bytes"]);
            const auto split = parse(bytes);
            Json::Value messages{ Json::arrayValue };
            for (const auto& body : split.bodies)
            {
                const auto message = RP::Parse(body);
                if (!message)
                {
                    continue;
                }
                Json::Value one;
                one["verb"] = til::u16u8(std::wstring_view{ &message->verb, 1 });
                if (message->version)
                {
                    one["version"] = Number(message->version);
                }
                for (const auto& [key, value] : message->keys)
                {
                    one["keys"][til::u16u8(key)] = til::u16u8(value);
                }
                if (!message->data.empty())
                {
                    one["dataLength"] = Number(gsl::narrow_cast<int>(message->data.size()));
                }
                messages.append(one);
            }
            Same(fixture["messages"], messages, name);
            if (split.text)
            {
                VERIFY_ARE_EQUAL(Wide(fixture["text"]), *split.text, name.c_str());
            }
        }
    }

    inline void RunSession(const Make& make)
    {
        const auto all = Load();
        for (const auto& fixture : all["session"])
        {
            const auto name = Wide(fixture["name"]);
            const auto subject = make(ReadSetup(fixture["host"], {}));
            auto n = 0;
            for (const auto& step : fixture["steps"])
            {
                subject->Feed(Bytes(step["send"]));
                Json::Value replies{ Json::arrayValue };
                for (const auto& reply : subject->Replies())
                {
                    replies.append(ReadReply(reply));
                }
                Same(step["replies"], replies, name + L": replies to step " + std::to_wstring(++n));
            }
            if (fixture.isMember("registered"))
            {
                Same(fixture["registered"], Registered(*subject), name + L": registered");
            }
            if (fixture.isMember("placements"))
            {
                Same(fixture["placements"], List(*subject), name + L": placements");
            }
            if (fixture.isMember("text"))
            {
                VERIFY_ARE_EQUAL(Wide(fixture["text"]), subject->Text(), name.c_str());
            }
        }
    }

    inline void RunGrid(const Make& make)
    {
        const auto all = Load();
        for (const auto& fixture : all["grid"])
        {
            const auto name = Wide(fixture["name"]);
            const auto subject = make(ReadSetup(fixture["host"], { .rows = 6, .columns = 20, .scrollback = 3 }));
            subject->Feed(Bytes(all["gridSetup"]));
            auto n = 0;
            for (const auto& step : fixture["steps"])
            {
                const auto where = name + L": step " + std::to_wstring(++n);
                if (step.isMember("resize"))
                {
                    subject->Resize(step["resize"][0].asInt(), step["resize"][1].asInt());
                }
                if (step.isMember("send"))
                {
                    subject->Feed(Bytes(step["send"]));
                }
                if (step.isMember("placements"))
                {
                    Same(step["placements"], List(*subject), where);
                }
                if (step.isMember("cursor"))
                {
                    const auto [y, x] = subject->Cursor();
                    VERIFY_ARE_EQUAL(step["cursor"][0].asInt(), y, where.c_str());
                    VERIFY_ARE_EQUAL(step["cursor"][1].asInt(), x, where.c_str());
                }
                if (step.isMember("fallback"))
                {
                    VERIFY_ARE_EQUAL(step["fallback"].asString() == "text", subject->Visible().at(0).blank, where.c_str());
                }
                if (step.isMember("registrations"))
                {
                    VERIFY_ARE_EQUAL(step["registrations"].asUInt(), gsl::narrow_cast<unsigned>(subject->Host().Registered().size()), where.c_str());
                }
            }
        }
    }
}
