// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlRecord.h"
#include "../WindowsTerminal/ControlPipeProtocol.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // Who started a request, as its sender tells it: what is left of it once it
    // may be shown, and that nothing is ever decided by it. And what the cards say
    // about a request that nobody answered.
    class OutsideControlOriginTests
    {
        BEGIN_TEST_CLASS(OutsideControlOriginTests)
        END_TEST_CLASS()

        static constexpr Time now = 1'800'000'000'000;
        static constexpr Time rested = now + RestTime;

        struct World
        {
            std::vector<Decision> told;
            Gate gate{ [this](const Decision& decision) { told.push_back(decision); } };

            Answered Answer(OutsideGate::Answer answer, Time at = rested)
            {
                const auto& question = gate.Questions().at(0);
                const auto id = question.id;
                const auto revision = question.revision;
                gate.Shown(id, revision, at - RestTime);
                return gate.Give(id, revision, answer, at);
            }
        };

        static Client _own()
        {
            Client client;
            client.host = Host::None;
            client.path = L"C:\\Program Files\\Deck\\Deck.exe";
            client.publisher = L"Example Corp";
            client.product = L"Stream Deck";
            client.pid = 10;
            client.started = 100;
            return client;
        }

        static Client _script(Host host = Host::Wsl)
        {
            Client client;
            client.host = host;
            client.path = L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";
            client.pid = 20;
            client.started = 100;
            return client;
        }

        static Request _front(std::wstring caller = L"deck-server main.ts focus (pid 4)", uint64_t tab = 1)
        {
            Request request;
            request.kind = Kind::Front;
            request.op = L"focus-pane";
            request.tab = tab;
            request.session = L"session-" + std::to_wstring(tab);
            request.reason = L"because";
            request.caller = std::move(caller);
            return request;
        }

        static Origin _agent(std::wstring app = L"Claude Code")
        {
            Origin origin;
            origin.by = OriginBy::Agent;
            origin.app = std::move(app);
            origin.name = L"Check the staging login";
            origin.folder = L"~/projects/shop";
            return origin;
        }

        static Request _by(Request request, Origin origin)
        {
            request.origin = std::move(origin);
            return request;
        }

        // Of a request that carries this as its `origin`. It must be one.
        static Origin _parsed(const std::string& origin)
        {
            const auto request = ControlPipe::ParseRequest(R"({"op":"ping","reason":"r","caller":"c","origin":)" + origin + "}");
            VERIFY_IS_TRUE(request.has_value());
            return request ? request->origin : Origin{};
        }

        static std::wstring _url(const std::string& url)
        {
            return _parsed(R"({"by":"agent","url":")" + url + R"("})").url;
        }

        TEST_METHOD(SaysWhoStartedIt)
        {
            const auto agent = _parsed(R"({"by":"agent","app":"Claude Code","name":"Check the staging login","folder":"~/projects/shop","session":"6F1A2B3C-4d5e-6f70-8192-a3b4c5d6e7f8","url":"stith://focus/6f1a2b3c","later":{"x":1}})");
            VERIFY_IS_TRUE(agent.by == OriginBy::Agent);
            VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, agent.app);
            VERIFY_ARE_EQUAL(std::wstring{ L"Check the staging login" }, agent.name);
            VERIFY_ARE_EQUAL(std::wstring{ L"~/projects/shop" }, agent.folder);
            VERIFY_ARE_EQUAL(std::wstring{ L"{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8}" }, agent.session);
            VERIFY_ARE_EQUAL(std::wstring{ L"stith://focus/6f1a2b3c" }, agent.url);

            const auto person = _parsed(R"({"by":"person","where":"Focus on the Sessions page"})");
            VERIFY_IS_TRUE(person.by == OriginBy::Person);
            VERIFY_ARE_EQUAL(std::wstring{ L"Focus on the Sessions page" }, person.where);
            VERIFY_IS_TRUE(_parsed(R"({"by":"schedule","name":"Nightly check"})").by == OriginBy::Schedule);
            VERIFY_IS_TRUE(_parsed(R"({"by":"program"})").by == OriginBy::Program);
            for (const auto by : { OriginBy::Person, OriginBy::Agent, OriginBy::Schedule, OriginBy::Program })
            {
                VERIFY_IS_TRUE(OriginByFrom(WordOf(by)) == by);
            }
        }

        TEST_METHOD(ABrokenOriginIsLeftOutAndNeverRefused)
        {
            for (const auto* text : { "null", "7", "true", "[]", R"(["agent"])", R"("agent")", "{}", R"({"name":"x"})", R"({"by":"robot","name":"x"})", R"({"by":"Agent"})", R"({"by":"agent ","name":"x"})", R"({"by":7,"name":"x"})", R"({"by":null})", R"({"by":["agent"]})" })
            {
                VERIFY_IS_TRUE(_parsed(text) == Origin{}, NoThrowString().Format(L"%hs", text));
            }
            // Only what is wrong goes.
            const auto some = _parsed(R"({"by":"agent","app":7,"name":["x"],"where":{"a":1},"folder":"~/x","session":12,"url":false})");
            VERIFY_IS_TRUE(some.by == OriginBy::Agent);
            VERIFY_IS_TRUE(some.app.empty() && some.name.empty() && some.where.empty() && some.session.empty() && some.url.empty());
            VERIFY_ARE_EQUAL(std::wstring{ L"~/x" }, some.folder);
            const auto invalid = _parsed("{\"by\":\"agent\",\"name\":\"a\xff\xfe\",\"folder\":\"~/x\"}");
            VERIFY_IS_TRUE(invalid.by == OriginBy::Agent && invalid.name.empty());
            VERIFY_ARE_EQUAL(std::wstring{ L"~/x" }, invalid.folder);
        }

        TEST_METHOD(OneLineAndNothingUnseen)
        {
            const auto origin = _parsed(R"({"by":"agent","app":"“Claude\"\u202e Code”","name":"a\r\n\tb\u202ec\u200b\u2066d\u0007","where":"  x  y  ","folder":"\u2028~/x"})");
            VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, origin.app);
            VERIFY_ARE_EQUAL(std::wstring{ L"a bcd" }, origin.name);
            VERIFY_ARE_EQUAL(std::wstring{ L"x y" }, origin.where);
            for (const auto* text : { &origin.app, &origin.name, &origin.where, &origin.folder })
            {
                VERIFY_IS_TRUE(std::none_of(text->begin(), text->end(), [](wchar_t ch) { return ch < 0x20 || ch == 0x202E || ch == 0x200B || ch == 0x2066 || ch == 0x2028; }));
            }
        }

        TEST_METHOD(HugeValuesAreCut)
        {
            const std::string huge(100'000, 'x');
            const auto origin = _parsed(R"({"by":"agent","app":")" + huge + R"(","name":")" + huge + R"(","where":")" + huge + R"(","folder":")" + huge + R"(","session":")" + huge + R"(","url":"https://example.net/)" + huge + R"("})");
            VERIFY_IS_TRUE(origin.by == OriginBy::Agent);
            VERIFY_IS_LESS_THAN_OR_EQUAL(origin.app.size(), MaxOriginAppChars);
            VERIFY_IS_LESS_THAN_OR_EQUAL(origin.name.size(), MaxOriginNameChars);
            VERIFY_IS_LESS_THAN_OR_EQUAL(origin.where.size(), MaxOriginWhereChars);
            VERIFY_IS_LESS_THAN_OR_EQUAL(origin.folder.size(), MaxOriginFolderChars);
            VERIFY_IS_FALSE(origin.name.empty());
            VERIFY_IS_TRUE(origin.session.empty());
            // Half a link leads somewhere else.
            VERIFY_IS_TRUE(origin.url.empty());
            const std::string start{ "https://example.net/" };
            VERIFY_ARE_EQUAL(MaxOriginUrlChars, _url(start + std::string(MaxOriginUrlChars - start.size(), 'a')).size());
            VERIFY_IS_TRUE(_url(start + std::string(MaxOriginUrlChars - start.size() + 1, 'a')).empty());
            // Cleaning it again, as the settings model does, changes nothing.
            VERIFY_IS_TRUE(CleanOrigin(origin) == origin);
            const auto agent = CleanOrigin(_agent());
            VERIFY_IS_TRUE(agent == _agent() && CleanOrigin(agent) == agent);
        }

        TEST_METHOD(NoKeyIsShown)
        {
            const auto key = MakeKey();
            const std::wstring wide{ key.begin(), key.end() };
            const auto origin = _parsed(R"({"by":"agent","app":")" + key + R"(","name":"with )" + key + R"( in it","where":")" + key + R"(","folder":"~/)" + key + R"(","url":"https://example.net/)" + key + R"("})");
            for (const auto* text : { &origin.app, &origin.name, &origin.where, &origin.folder, &origin.url })
            {
                VERIFY_IS_TRUE(text->find(wide.substr(0, 12)) == std::wstring::npos);
            }
            VERIFY_IS_TRUE(origin.url.empty());
            // Not in two halves with something unseen between them either.
            const auto split = _parsed(R"({"by":"agent","name":")" + key.substr(0, 2) + R"(\u200b)" + key.substr(2) + R"("})");
            VERIFY_IS_TRUE(split.name.find(wide.substr(3, 12)) == std::wstring::npos);
        }

        TEST_METHOD(OnlyAWebOrAStithAddressLeadsSomewhere)
        {
            for (const std::string url : { "https://example.net/a?b=c&d=%20#e", "HTTPS://example.net", "stith://focus/6f1a2b3c-4d5e", "https://[::1]:8080/x" })
            {
                VERIFY_ARE_EQUAL(std::wstring(url.begin(), url.end()), _url(url));
            }
            for (const auto* url : {
                     "javascript:alert(1)",
                     "file:///C:/Windows/System32/calc.exe",
                     "http://example.net/",
                     "ms-settings:privacy",
                     "mullion://x",
                     "https:example.net",
                     "https:///x",
                     "https://",
                     "stith:focus/1",
                     "stith://",
                     " https://example.net/",
                     "https://example.com@elsewhere.example/",
                     "https://example.net/a b",
                     "https://example.net/\\\"--x",
                     "https://example.net\\\\@x",
                     "https://example.net/\\u202egnp.exe",
                     "https://ex\\u0430mple.net/",
                     "https://example.net/\\r\\nx",
                     "stith://focus/1\\\" --run calc",
                     "stith://focus/1&calc",
                     "stith://focus/$(calc)",
                     "stith://focus/'1'",
                 })
            {
                VERIFY_IS_TRUE(_url(url).empty(), NoThrowString().Format(L"%hs", url));
            }
        }

        TEST_METHOD(ASessionIsAGuidOrNothing)
        {
            const auto session = [](const std::string& text) { return _parsed(R"({"by":"agent","session":")" + text + R"("})").session; };
            const std::wstring wanted{ L"{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8}" };
            VERIFY_ARE_EQUAL(wanted, session("6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8"));
            VERIFY_ARE_EQUAL(wanted, session("{6F1A2B3C-4D5E-6F70-8192-A3B4C5D6E7F8}"));
            for (const auto* text : { "", "6f1a2b3c", "{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8", "6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7fg", "6f1a2b3c44d5e-6f70-8192-a3b4c5d6e7f8", "00000000-0000-0000-0000-000000000000" })
            {
                VERIFY_IS_TRUE(session(text).empty());
            }
        }

        TEST_METHOD(ItDecidesNothing)
        {
            Origin mine;
            mine.by = OriginBy::Person;
            mine.where = L"Always on the question";
            // Every one of these is asked, whoever is said to have started it.
            for (const auto& origin : { Origin{}, _agent(), _agent(L"Mullion"), _agent(L"Stream Deck"), mine })
            {
                World world;
                VERIFY_IS_TRUE(world.gate.Submit(_script(), _by(_front(), origin), now, false).verdict == Verdict::Waiting);
                VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, world.gate.Questions().at(0).name);
                VERIFY_IS_TRUE(world.gate.Submit(_script(), _by(_front(), origin), now, true).outcome == Outcome::Away);
                world.gate.SetKind(Kind::Front, Rule::Block);
                VERIFY_IS_TRUE(world.gate.Submit(_script(), _by(_front(), origin), now, false).outcome == Outcome::RefusedBySetting);
            }

            // A block holds under another origin, and an answer isn't lost by one.
            World blocked;
            blocked.gate.Submit(_script(), _by(_front(), _agent()), now, false);
            VERIFY_IS_TRUE(blocked.Answer(Answer::Block).done);
            VERIFY_IS_TRUE(blocked.gate.Submit(_script(), _by(_front(), _agent(L"Codex")), rested, false).outcome == Outcome::Blocked);
            VERIFY_IS_TRUE(blocked.gate.Submit(_script(), _front(), rested, false).outcome == Outcome::Blocked);
            // And it is of the name in caller: the agent isn't blocked with it.
            VERIFY_IS_TRUE(blocked.gate.Submit(_script(), _by(_front(L"other"), _agent()), rested, false).verdict == Verdict::Waiting);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, blocked.gate.Programs().at(0).name);

            World always;
            always.gate.Submit(_own(), _by(_front(), _agent()), now, false);
            always.Answer(Answer::Always);
            VERIFY_IS_TRUE(always.gate.Submit(_own(), _by(_front(), mine), rested, false).verdict == Verdict::Allowed);
            VERIFY_IS_TRUE(always.gate.Submit(_script(), _by(_front(), _agent()), rested, false).verdict == Verdict::Waiting);
        }

        TEST_METHOD(ItDoesNotMakeAnotherRequest)
        {
            // Two of one program go into one question, whatever they say.
            World world;
            world.gate.Submit(_script(), _by(_front(), _agent()), now, false);
            world.gate.Submit(_script(), _by(_front(L"deck-server main.ts focus", 2), _agent(L"Codex")), now, false);
            VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions().size());

            // "Allow next time" is for the same request, whoever starts it then.
            World later;
            const auto first = _by(_front(), _agent());
            const auto away = later.gate.Submit(_script(), first, now, true);
            later.gate.Finished(_script(), first, away, false, L"no-answer", now, now);
            VERIFY_IS_TRUE(later.gate.AllowNextTime(later.gate.Activity().front().id, true, now + Hour));
            VERIFY_IS_TRUE(later.gate.Submit(_script(), _front(), now + 1, true).outcome == Outcome::AllowedNextTime);
        }

        TEST_METHOD(AnAgentIsNamedUnlessWindowsKnowsBetter)
        {
            World world;
            const auto decision = world.gate.Submit(_script(), _by(_front(), _agent()), now, false);
            VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, world.gate.Questions().at(0).shown);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, world.gate.Questions().at(0).name);
            world.gate.Finished(_script(), _by(_front(), _agent()), decision, true, L"ok", now, now);
            VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, world.gate.Activity().front().name);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, world.gate.Activity().front().sentWith);
            VERIFY_IS_TRUE(world.gate.Activity().front().request.origin == _agent());

            // Two agents in one question: neither is what it is called.
            world.gate.Submit(_script(), _by(_front(L"deck-server main.ts focus", 2), _agent(L"Codex")), now, false);
            VERIFY_ARE_EQUAL(world.gate.Questions().at(0).name, world.gate.Questions().at(0).shown);

            World own;
            own.gate.Submit(_own(), _by(_front(), _agent()), now, false);
            VERIFY_ARE_EQUAL(std::wstring{ L"Stream Deck" }, own.gate.Questions().at(0).shown);

            // Only an agent has an app.
            auto person = _agent();
            person.by = OriginBy::Person;
            World pressed;
            pressed.gate.Submit(_script(), _by(_front(), person), now, false);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, pressed.gate.Questions().at(0).shown);

            // A key keeps its name.
            World keyed;
            auto keeps = _front();
            keeps.canKeepKey = true;
            keyed.gate.Submit(_script(), keeps, now, false);
            keyed.Answer(Answer::Always);
            auto typing = _by(_front(L"anything"), _agent());
            typing.kind = Kind::Type;
            typing.op = L"send-input";
            typing.text = L"dir";
            typing.key = keyed.told.at(0).key;
            keyed.gate.Submit(_script(), typing, rested, false);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck-server main.ts focus" }, keyed.gate.Questions().at(0).shown);
        }

        TEST_METHOD(ALinkLetsOneThingBack)
        {
            World world;
            world.gate.ExpectFocus(now);
            // Nothing but a tab coming to the front.
            auto typing = _front();
            typing.kind = Kind::Type;
            typing.op = L"send-input";
            typing.text = L"dir";
            VERIFY_IS_TRUE(world.gate.Submit(_script(), typing, now, true).outcome == Outcome::Away);
            const auto back = world.gate.Submit(_script(), _front(), now + LinkTime - 1, false);
            VERIFY_IS_TRUE(back.verdict == Verdict::Allowed && back.outcome == Outcome::LinkFollowed);
            VERIFY_IS_TRUE(world.gate.Submit(_script(), _front(), now + LinkTime - 1, false).verdict == Verdict::Waiting);

            World late;
            late.gate.ExpectFocus(now);
            VERIFY_IS_TRUE(late.gate.Submit(_script(), _front(), now + LinkTime, false).verdict == Verdict::Waiting);

            // A block is a block, and one Windows can't tell is asked.
            World blocked;
            blocked.gate.SetKind(Kind::Front, Rule::Block);
            blocked.gate.ExpectFocus(now);
            VERIFY_IS_TRUE(blocked.gate.Submit(_script(), _front(), now, false).outcome == Outcome::RefusedBySetting);
            World unknown;
            unknown.gate.ExpectFocus(now);
            VERIFY_IS_TRUE(unknown.gate.Submit(_script(Host::Unknown), _front(), now, false).verdict == Verdict::Waiting);

            // It came, and was allowed anyway: nobody else gets in after it.
            World saved;
            saved.gate.AddProgram(_own(), Kind::Front, {}, {}, now);
            saved.gate.ExpectFocus(now);
            VERIFY_IS_TRUE(saved.gate.Submit(_own(), _front(), now, false).outcome == Outcome::AlwaysAllowed);
            VERIFY_IS_TRUE(saved.gate.Submit(_script(), _front(), now, false).verdict == Verdict::Waiting);

            // The question stays, and so does its time.
            World asking;
            asking.gate.Submit(_script(), _front(), now, false);
            const auto deadline = asking.gate.Questions().at(0).deadline;
            asking.gate.ExpectFocus(now + 1);
            VERIFY_IS_TRUE(asking.gate.Submit(_script(), _front(L"deck", 2), now + 2, false).outcome == Outcome::LinkFollowed);
            VERIFY_ARE_EQUAL(size_t{ 1 }, asking.gate.Questions().size());
            VERIFY_ARE_EQUAL(deadline, asking.gate.Questions().at(0).deadline);
        }

        // focus-pane for a pane that is in front as it comes in.
        static Request _there(std::wstring caller = L"deck-server main.ts focus (pid 4)")
        {
            auto request = _front(std::move(caller));
            request.pane = 7;
            request.inFront = true;
            return request;
        }

        TEST_METHOD(ATabInFrontNeedsNoQuestion)
        {
            World world;
            const auto decision = world.gate.Submit(_script(), _there(), now, false);
            VERIFY_IS_TRUE(decision.verdict == Verdict::Allowed && decision.outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(decision.key.empty() && decision.program == 0);
            VERIFY_IS_TRUE(world.gate.Questions().empty() && world.gate.Programs().empty());
            world.gate.Finished(_script(), _there(), decision, true, L"ok", now, now);
            VERIFY_IS_TRUE(world.gate.Activity().front().decision.outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(world.gate.Activity().front().same.empty());
            VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Missed());
            // Nobody has to be there for it, and Windows doesn't have to know who it is.
            VERIFY_IS_TRUE(world.gate.Submit(_script(), _there(), now, true).outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(world.gate.Submit(_script(Host::Unknown), _there(), now, false).outcome == Outcome::AlreadyInFront);

            // It is about nothing else, and the next one is asked again.
            auto typing = _there();
            typing.kind = Kind::Type;
            typing.op = L"send-input";
            typing.text = L"dir";
            VERIFY_IS_TRUE(world.gate.Submit(_script(), typing, now, false).verdict == Verdict::Waiting);
            VERIFY_IS_TRUE(world.gate.Submit(_script(), _front(), now, false).verdict == Verdict::Waiting);

            // A pane that is gone isn't in front.
            auto gone = _there();
            gone.failsWith = "no-such-pane";
            VERIFY_IS_TRUE(world.gate.Submit(_script(), gone, now, false).outcome == Outcome::NotAsked);
        }

        TEST_METHOD(ABlockIsStrongerThanATabInFront)
        {
            World kind;
            kind.gate.SetKind(Kind::Front, Rule::Block);
            VERIFY_IS_TRUE(kind.gate.Submit(_script(), _there(), now, false).outcome == Outcome::RefusedBySetting);

            World program;
            program.gate.Submit(_script(), _front(), now, false);
            VERIFY_IS_TRUE(program.Answer(Answer::Block).done);
            VERIFY_IS_TRUE(program.gate.Submit(_script(), _there(), rested, false).outcome == Outcome::Blocked);
        }

        TEST_METHOD(WhoMayNotSeeIsNotToldWhatIsInFront)
        {
            for (const auto rule : { Rule::Ask, Rule::Block })
            {
                World world;
                world.gate.SetKind(Kind::See, rule);
                VERIFY_IS_TRUE(world.gate.Submit(_script(), _there(), now, false).verdict == Verdict::Waiting);
                // Nor by its question closing when it gets there.
                world.gate.NowInFront(7, 1, now + 1);
                VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions().size());
                VERIFY_IS_TRUE(world.told.empty());
            }

            // The program's own rule counts before the setting.
            World own;
            const auto id = own.gate.AddProgram(_own(), Kind::See, {}, {}, now);
            own.gate.SetKind(Kind::See, Rule::Ask);
            VERIFY_IS_TRUE(own.gate.Submit(_own(), _there(), now, false).outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(own.gate.SetProgramKind(id, Kind::See, Rule::Ask));
            own.gate.SetKind(Kind::See, Rule::Allow);
            VERIFY_IS_TRUE(own.gate.Submit(_own(), _there(), now, false).verdict == Verdict::Waiting);
        }

        TEST_METHOD(ATabInFrontCountsForNothing)
        {
            // Not for a program with a saved answer about something else.
            World saved;
            saved.gate.AddProgram(_own(), Kind::Type, {}, {}, now);
            const auto requests = saved.gate.Programs().at(0).requests;
            VERIFY_IS_TRUE(saved.gate.Submit(_own(), _there(), now + 1, false).outcome == Outcome::AlreadyInFront);
            VERIFY_ARE_EQUAL(requests, saved.gate.Programs().at(0).requests);

            // Not on the first card.
            World first;
            first.gate.OfferFirstStart({ { now - Day, L"deck-server main.ts focus", _script(), Kind::Front, {} }, { now - Day, L"deck-server main.ts focus", _script(), Kind::Front, {} } }, now);
            VERIFY_ARE_EQUAL(size_t{ 1 }, first.gate.FirstStart().size());
            const auto decision = first.gate.Submit(_script(), _there(), now, false);
            first.gate.Finished(_script(), _there(), decision, true, L"ok", now, now);
            VERIFY_ARE_EQUAL(now - Day, first.gate.FirstStart()[0].last);
            VERIFY_IS_TRUE(first.gate.FirstStart()[0].key == Keeps::NotKnown);

            // "Allow next time" stays for the time it is needed.
            World next;
            auto request = _there();
            request.inFront = false;
            const auto away = next.gate.Submit(_script(), request, now, true);
            next.gate.Finished(_script(), request, away, false, L"no-answer", now, now);
            VERIFY_IS_TRUE(next.gate.AllowNextTime(next.gate.Activity().front().id, true, now + Hour));
            VERIFY_IS_TRUE(next.gate.Submit(_script(), _there(), now, false).outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(next.gate.Submit(_script(), request, now, false).outcome == Outcome::AllowedNextTime);

            // But a link has led somewhere then, and lets nobody else in.
            World link;
            link.gate.ExpectFocus(now);
            VERIFY_IS_TRUE(link.gate.Submit(_script(), _there(), now, false).outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(link.gate.Submit(_script(), _front(), now, false).verdict == Verdict::Waiting);
        }

        TEST_METHOD(GoingToTheTabEndsItsQuestion)
        {
            World world;
            auto request = _there();
            request.inFront = false;
            VERIFY_IS_FALSE(world.gate.WaitsForFront());
            const auto asked = world.gate.Submit(_script(), request, now, false);
            VERIFY_IS_TRUE(world.gate.WaitsForFront());
            // Another pane, or a window of another program.
            world.gate.NowInFront(8, 2, now + 1);
            world.gate.NowInFront(0, 0, now + 1);
            VERIFY_IS_TRUE(world.told.empty());

            world.gate.NowInFront(7, 1, now + 2);
            VERIFY_ARE_EQUAL(size_t{ 1 }, world.told.size());
            VERIFY_ARE_EQUAL(asked.ask, world.told[0].ask);
            VERIFY_IS_TRUE(world.told[0].verdict == Verdict::Allowed && world.told[0].outcome == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(world.told[0].key.empty());
            // The card closes, and doesn't say that nobody answered.
            VERIFY_IS_TRUE(world.gate.Questions().empty() && !world.gate.Over());
            VERIFY_IS_FALSE(world.gate.WaitsForFront());

            // What else is in the question goes on.
            World both;
            both.gate.Submit(_script(), request, now, false);
            auto typing = request;
            typing.kind = Kind::Type;
            typing.op = L"send-input";
            typing.text = L"dir";
            const auto text = both.gate.Submit(_script(), typing, now, false);
            both.gate.NowInFront(7, 1, now + 1);
            VERIFY_ARE_EQUAL(size_t{ 1 }, both.told.size());
            VERIFY_ARE_EQUAL(size_t{ 1 }, both.gate.Questions().at(0).asks.size());
            VERIFY_ARE_EQUAL(text.ask, both.gate.Questions().at(0).asks.at(0).id);
            VERIFY_IS_FALSE(both.gate.WaitsForFront());

            // Whoever comes to the tab has come, whichever pane is active there,
            // and also if that is no terminal.
            for (const auto pane : { uint64_t{ 8 }, uint64_t{ 0 } })
            {
                World came;
                came.gate.Submit(_script(), request, now, false);
                came.gate.NowInFront(pane, 1, now + 1);
                VERIFY_ARE_EQUAL(size_t{ 1 }, came.told.size());
                VERIFY_IS_TRUE(came.told[0].outcome == Outcome::AlreadyInFront);
            }

            // Somebody at another pane of that tab would lose the keyboard to it, so
            // it is asked, and stays so until they go there or leave and come back.
            auto beside = request;
            beside.tabInFront = true;
            World stayed;
            VERIFY_IS_TRUE(stayed.gate.Submit(_script(), beside, now, false).verdict == Verdict::Waiting);
            stayed.gate.NowInFront(8, 1, now + 1);
            stayed.gate.NowInFront(8, 1, now + 2);
            VERIFY_IS_TRUE(stayed.told.empty());
            stayed.gate.NowInFront(7, 1, now + 3);
            VERIFY_ARE_EQUAL(size_t{ 1 }, stayed.told.size());

            World back;
            back.gate.Submit(_script(), beside, now, false);
            back.gate.NowInFront(0, 0, now + 1);
            VERIFY_IS_TRUE(back.told.empty());
            back.gate.NowInFront(8, 1, now + 2);
            VERIFY_ARE_EQUAL(size_t{ 1 }, back.told.size());
        }

        TEST_METHOD(WhatNobodyAnsweredIsKeptForAMoment)
        {
            World world;
            const auto asked = world.gate.Submit(_script(), _front(), now, false);
            VERIFY_IS_FALSE(world.gate.Over().has_value());
            const auto id = world.gate.Questions().at(0).id;
            const auto end = world.gate.Questions().at(0).deadline;
            world.gate.Tick(end);
            VERIFY_IS_TRUE(world.told.at(0).outcome == Outcome::NoAnswer);
            VERIFY_IS_TRUE(world.gate.Over().has_value());
            VERIFY_ARE_EQUAL(id, world.gate.Over()->id);
            VERIFY_IS_TRUE(world.gate.Over()->ended == Outcome::NoAnswer);
            VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Over()->asks.size());

            // It can't be answered any more, only allowed the next time.
            VERIFY_IS_FALSE(world.gate.Give(id, world.gate.Over()->revision, Answer::AllowOnce, end).done);
            world.gate.Finished(_script(), _front(), world.told.at(0), false, L"no-answer", now, end);
            VERIFY_ARE_EQUAL(asked.ask, world.gate.Activity().front().decision.ask);
            VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Missed());
            VERIFY_IS_TRUE(world.gate.AllowNextTime(world.gate.Activity().front().id, true, end + Hour));
            world.gate.MarkSeen();
            VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Missed());
            world.gate.CloseOver(id + 1);
            VERIFY_IS_TRUE(world.gate.Over().has_value());
            world.gate.CloseOver(id);
            VERIFY_IS_FALSE(world.gate.Over().has_value());
            VERIFY_IS_TRUE(world.gate.Submit(_script(), _front(), end, false).outcome == Outcome::AllowedNextTime);

            // The next question takes its place.
            World next;
            const auto first = next.gate.Submit(_script(), _front(), now, false);
            next.gate.HangUp(first.ask, now + 1);
            VERIFY_IS_TRUE(next.gate.Over() && next.gate.Over()->ended == Outcome::HungUp);
            next.gate.Submit(_script(), _front(), now + 2, false);
            VERIFY_IS_FALSE(next.gate.Over().has_value());

            // One that was answered isn't kept.
            next.Answer(Answer::RefuseOnce, rested + 2);
            VERIFY_IS_FALSE(next.gate.Over().has_value());
        }

        TEST_METHOD(OneRowForOneScript)
        {
            const auto wsl = _script();
            const auto shell = _script(Host::PowerShell);
            std::vector<Used> used;
            const auto add = [&](int times, Time last, const wchar_t* name, const Client& client, Kind kind, const wchar_t* action = L"") {
                for (auto i = 0; i < times; i++)
                {
                    used.push_back({ last - i * Second, name, client, kind, action });
                }
            };
            add(247, now - Day, L"deck-server host.ts focusTab", wsl, Kind::Front);
            add(25, now - 20 * Day, L"deck-server reuse.ts", wsl, Kind::Front);
            add(6, now - Hour, L"deck", wsl, Kind::Front);
            add(2, now - 6 * Day, L"shop startup session", wsl, Kind::Type);
            add(15, now - 2 * Day, L"restore.ps1", shell, Kind::Act, L"\"newTab\"");
            add(1, now - 4 * Day, L"Claude Code session 6f1a2b3c", shell, Kind::Act, L"\"newTab\"");
            // Neither another place nor half a word is the same script.
            add(3, now - 3 * Day, L"deck", shell, Kind::Front);
            add(3, now - 5 * Day, L"decker", wsl, Kind::Front);
            add(1, now - 7 * Day, L"Stream Deck", _own(), Kind::Front);

            World world;
            world.gate.OfferFirstStart(used, now);
            const auto& rows = world.gate.FirstStart();
            VERIFY_ARE_EQUAL(size_t{ 6 }, rows.size());
            // The one with a box first, though it did something only once.
            VERIFY_IS_TRUE(rows[0].canKeep);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck" }, rows[1].name);
            VERIFY_IS_TRUE(rows[1].client.host == Host::Wsl);
            VERIFY_ARE_EQUAL(size_t{ 3 }, rows[1].names.size());
            VERIFY_ARE_EQUAL(278ull, static_cast<unsigned long long>(rows[1].requests));
            VERIFY_ARE_EQUAL(now - Hour, rows[1].last);
            VERIFY_ARE_EQUAL(std::wstring{ L"restore.ps1" }, rows[2].name);
            VERIFY_ARE_EQUAL(std::wstring{ L"deck" }, rows[3].name);
            VERIFY_ARE_EQUAL(std::wstring{ L"decker" }, rows[4].name);
            VERIFY_ARE_EQUAL(std::wstring{ L"shop startup session" }, rows[5].name);

            // One row, and still every one of them is asked.
            for (const auto* caller : { L"deck", L"deck-server reuse.ts", L"deck-server host.ts focusTab" })
            {
                World each;
                each.gate.OfferFirstStart(used, now);
                VERIFY_IS_TRUE(each.gate.Submit(_script(), _front(caller), now, false).verdict == Verdict::Waiting);
            }
            // A block of one is not one of the others.
            world.gate.Submit(_script(), _front(L"deck"), now, false);
            world.Answer(Answer::Block);
            VERIFY_IS_TRUE(world.gate.Submit(_script(), _front(L"deck-server reuse.ts"), rested, false).verdict == Verdict::Waiting);

            // Nothing but scripts that came once: nothing to show.
            World once;
            once.gate.OfferFirstStart({ { now - Day, L"a", _script(), Kind::Front, {} } }, now);
            VERIFY_ARE_EQUAL(size_t{ 0 }, once.gate.FirstStart().size());
            VERIFY_IS_TRUE(once.gate.GetSettings().firstStartDone);
        }

        TEST_METHOD(ARowLearnsWhetherAKeyCanBeKept)
        {
            const std::vector<Used> used{
                { now - Day, L"deck", _script(), Kind::Front, {} },
                { now - Day, L"deck-server main.ts focus", _script(), Kind::Front, {} },
                { now - 2 * Day, L"restore.ps1", _script(Host::PowerShell), Kind::Front, {} },
                { now - 2 * Day, L"restore.ps1", _script(Host::PowerShell), Kind::Front, {} },
            };
            World world;
            world.gate.OfferFirstStart(used, now);
            VERIFY_ARE_EQUAL(size_t{ 2 }, world.gate.FirstStart().size());
            VERIFY_IS_TRUE(world.gate.FirstStart()[0].key == Keeps::NotKnown);

            auto keeps = _front();
            keeps.canKeepKey = true;
            world.gate.Submit(_script(), keeps, now, true);
            VERIFY_IS_TRUE(world.gate.FirstStart()[0].key == Keeps::Can);
            VERIFY_IS_TRUE(world.gate.FirstStart()[1].key == Keeps::NotKnown);
            const auto can = _front(L"restore.ps1");
            const auto decision = world.gate.Submit(_script(Host::PowerShell), can, now, false);
            VERIFY_IS_TRUE(world.gate.FirstStart()[1].key == Keeps::Cannot);

            // Used again: the newest is on top.
            world.gate.Finished(_script(Host::PowerShell), can, decision, true, L"ok", now, now);
            VERIFY_ARE_EQUAL(std::wstring{ L"restore.ps1" }, world.gate.FirstStart()[0].name);
            VERIFY_ARE_EQUAL(now, world.gate.FirstStart()[0].last);
        }

        TEST_METHOD(ATitleHasAPathANameAndAMark)
        {
            const auto is = [](const wchar_t* title, const TitleParts& wanted) {
                VERIFY_IS_TRUE(SplitTitle(title) == wanted, title);
            };
            is(L"default \x203A work \x203A errand \x00B7 Check ACME-142 \x203A \x2713" L"9", { L"default \x203A work \x203A errand", L"\x00B7", L"Check ACME-142", L"\x2713" L"9" });
            is(L"default \x203A work \x203A Dashboard \x203A \x00D7" L"2 \x2713" L"6", { L"default \x203A work", L"\x203A", L"Dashboard", L"\x00D7" L"2 \x2713" L"6" });
            is(L"default \x203A work", { L"default", L"\x203A", L"work", L"" });
            is(L"mullion", { L"", L"", L"mullion", L"" });
            is(L"mullion \x203A \x2713", { L"", L"", L"mullion", L"\x2713" });
            // No mark: a word, a number, and signs that belong to the name.
            is(L"a \x203A 9", { L"a", L"\x203A", L"9", L"" });
            is(L"a\x203A" L"b", { L"", L"", L"a\x203A" L"b", L"" });
            is(L"a > b - c", { L"", L"", L"a > b - c", L"" });
            is(L"", {});
            is(L" \x203A ", { L"", L"", L" \x203A ", L"" });
        }

        TEST_METHOD(EveryEndHasItsOwnWords)
        {
            const auto end = [](Outcome outcome, Kind kind = Kind::Front, Time at = 0, std::wstring_view result = L"ok") {
                return EndOf(outcome, kind, at, L"focus-pane", result, false);
            };
            VERIFY_IS_TRUE(end(Outcome::AllowedByYou) == End{ Ending::ByYou });
            VERIFY_IS_TRUE(end(Outcome::LinkFollowed) == End{ Ending::AfterLink });
            VERIFY_IS_TRUE(end(Outcome::AlreadyInFront) == End{ Ending::AlreadyInFront });
            VERIFY_IS_TRUE(OutcomeOf(L"allowed", L"inFront", 0, now) == Outcome::AlreadyInFront);
            VERIFY_IS_TRUE(end(Outcome::AllowedForNow, Kind::Type, now) == End{ Ending::Until });
            VERIFY_IS_TRUE(end(Outcome::AllowedForNow) == End{ Ending::InTab });
            VERIFY_IS_TRUE(end(Outcome::AllowedBySetting, Kind::See, 0, L"ok, 2 panes") == End{ Ending::Reading });
            VERIFY_IS_TRUE(end(Outcome::AllowedBySetting) == End{ Ending::BySetting });
            VERIFY_IS_TRUE(end(Outcome::AllowedByYou, Kind::Act, 0, L"changed") == (End{ Ending::NotDone, Obstacle::Changed }));
            VERIFY_IS_TRUE(end(Outcome::NoAnswer, Kind::Front, 0, L"no-answer") == End{ Ending::NoAnswer });
            VERIFY_IS_TRUE(end(Outcome::NotAsked, Kind::Front, 0, L"no-such-pane") == (End{ Ending::Impossible, Obstacle::NoTab }));
            VERIFY_IS_TRUE(end(Outcome::NotAsked) == End{ Ending::NotAsking });
            VERIFY_IS_TRUE(EndOf(Outcome::NotAsked, Kind::See, 0, L"ping", L"ok", false) == End{ Ending::Free });
            VERIFY_IS_TRUE(EndOf(Outcome::NotAsked, Kind::See, 0, L"list-panes", L"ok", true) == End{ Ending::Before });
            VERIFY_IS_TRUE(EndOf(Outcome::NotAsked, Kind::See, 0, L"list-panes", L"missing-reason", true) == End{ Ending::NoReason });

            // Allowed or refused, never something in between. What nobody answered
            // is refused.
            for (auto i = 0; i <= static_cast<int>(Outcome::NotAsked); ++i)
            {
                const auto outcome = static_cast<Outcome>(i);
                const auto refused = IsRefused(end(outcome).ending);
                const auto words = WordsOf(outcome, true);
                VERIFY_ARE_EQUAL(words.answer != L"allowed" && outcome != Outcome::NotAsked, refused);
                VERIFY_IS_TRUE(!IsUnanswered(outcome) || refused);
            }
            VERIFY_IS_TRUE(IsQuiet(Ending::Reading) && IsQuiet(Ending::BySetting) && IsQuiet(Ending::Free) && IsQuiet(Ending::Before));
            VERIFY_IS_FALSE(IsQuiet(Ending::ByYou) || IsQuiet(Ending::NoAnswer) || IsQuiet(Ending::NotDone));
        }
    };
}
