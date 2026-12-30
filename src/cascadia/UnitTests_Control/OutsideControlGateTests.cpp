// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlGate.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // Who may do what over the control pipe (doc/control-pipe.md, "Asking
    // first"). Time, presence and identity are handed in, so every rule is
    // tried here without a pipe, a window or a wait.
    class OutsideControlGateTests
    {
        BEGIN_TEST_CLASS(OutsideControlGateTests)
        END_TEST_CLASS()

        TEST_METHOD(KeysAreRandomAndOnlyTheirHashIsKept);
        TEST_METHOD(ReadingIsAllowedAndTheRestAsks);
        TEST_METHOD(AllowOnceCoversOneRequest);
        TEST_METHOD(AlwaysIsForThatProgramAndKind);
        TEST_METHOD(AlwaysOnAnActionIsForThatAction);
        TEST_METHOD(AnActionThatTypesNeedsBoth);
        TEST_METHOD(AnotherFileOrPublisherAsks);
        TEST_METHOD(AChangedUnsignedFileAsks);
        TEST_METHOD(AHostGetsAKey);
        TEST_METHOD(AWrongOrTakenBackKeyAsks);
        TEST_METHOD(AKeyIsForOneProgramOnly);
        TEST_METHOD(AHostWithoutAKeyGetsAnHourInOneTab);
        TEST_METHOD(AnUnknownProgramIsNeverKept);
        TEST_METHOD(OnlyInThisTabEndsWithTheTab);
        TEST_METHOD(OneHourEnds);
        TEST_METHOD(BlockRefusesAndCannotBeWidened);
        TEST_METHOD(BlockingAHostTakesItsNameAndKey);
        TEST_METHOD(AllowAllEndsAndSkipsBlocked);
        TEST_METHOD(TheOrderOfTheRules);
        TEST_METHOD(ANeedleIsNotAWayToReadTheScreen);
        TEST_METHOD(RequestsOfOneProgramJoin);
        TEST_METHOD(AnAnswerCoversWhatWasShown);
        TEST_METHOD(OnlyAYesRests);
        TEST_METHOD(AJoiningRequestLeavesTheRestAlone);
        TEST_METHOD(WhatIsLeftRestsAgain);
        TEST_METHOD(AnotherProcessWithTheSameNameIsSeen);
        TEST_METHOD(AHiddenProgramAsksEachTime);
        TEST_METHOD(SomeAnswersNeedNoPane);
        TEST_METHOD(WhatWasCutCannotBeAllowed);
        TEST_METHOD(ABrokenFileUnblocksNobody);
        TEST_METHOD(LimitsOfWaiting);
        TEST_METHOD(TimeRunsOut);
        TEST_METHOD(HangingUpClosesTheQuestion);
        TEST_METHOD(EnterFollowsAnApprovedText);
        TEST_METHOD(AllowNextTimeCoversOneIdenticalRequest);
        TEST_METHOD(UndoTakesTheAnswerBack);
        TEST_METHOD(UndoBringsNothingBackThatWasTakenAway);
        TEST_METHOD(ACopyOfAnUnsignedProgramAsks);
        TEST_METHOD(TheTestQuestionSavesNothing);
        TEST_METHOD(FirstStartAllowsNothingByItself);
        TEST_METHOD(ABrokenFileAsksForEverything);
        TEST_METHOD(TheListHoldsNoKeys);
        TEST_METHOD(SettingsRowsForAProgram);
        TEST_METHOD(TooLongIsRefusedBeforeAnyRule);
        TEST_METHOD(WhatEndsProgramsIsAllowedOnce);
        TEST_METHOD(ComingToTheFrontNeedsBoth);
        TEST_METHOD(NothingUnseenIsAllowed);
        TEST_METHOD(OnlyWhatMovesRestsAgain);
        TEST_METHOD(APaneGoesByItsOwnNumber);
        TEST_METHOD(ProgramsKeepTheirNumbers);
        TEST_METHOD(UndoEndsWithAnyOtherChange);

    private:
        static constexpr Time now = 1'800'000'000'000;
        static constexpr Time rested = now + RestTime;

        struct World
        {
            std::vector<Decision> told;
            Gate gate{ [this](const Decision& decision) { told.push_back(decision); } };

            // Whatever is asked now comes up on a card.
            bool Show(Time at)
            {
                const auto& question = gate.Questions().at(0);
                return gate.Shown(question.id, question.revision, at);
            }

            // Shows it, waits as long as it has to rest, and answers.
            Answered Answer(OutsideGate::Answer answer, Time at = rested)
            {
                Show(at - RestTime);
                const auto& question = gate.Questions().at(0);
                return gate.Give(question.id, question.revision, answer, at);
            }
        };

        static Client _deck()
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

        static Client _unsigned()
        {
            Client client;
            client.host = Host::None;
            client.path = L"C:\\tools\\tab-switcher.exe";
            client.hash = std::string(64, 'a');
            client.pid = 11;
            client.started = 100;
            return client;
        }

        static Client _shell(uint32_t pid = 20)
        {
            Client client;
            client.host = Host::PowerShell;
            client.path = L"C:\\Program Files\\PowerShell\\7\\pwsh.exe";
            client.publisher = L"Microsoft Corporation";
            client.product = L"PowerShell";
            client.pid = pid;
            client.started = 100;
            return client;
        }

        static Request _type(std::wstring text = L"dir\r", uint64_t tab = 1, std::wstring caller = L"Claude Code, x")
        {
            Request request;
            request.kind = Kind::Type;
            request.op = L"send-input";
            request.target = L"1.0." + std::to_wstring(tab);
            request.text = std::move(text);
            request.tab = tab;
            request.session = L"session-" + std::to_wstring(tab);
            request.tabTitle = L"mullion";
            request.reason = L"because";
            request.caller = std::move(caller);
            return request;
        }

        static Request _of(Kind kind, std::wstring action = {})
        {
            auto request = _type();
            request.kind = kind;
            request.text.clear();
            request.op = kind == Kind::See ? L"capture-pane" : kind == Kind::Front ? L"focus-pane" : L"run-action";
            request.action = std::move(action);
            return request;
        }

        static Request _with(Request request, std::string key)
        {
            request.key = std::move(key);
            return request;
        }

        static Request _keeps(Request request)
        {
            request.canKeepKey = true;
            return request;
        }
    };

    void OutsideControlGateTests::KeysAreRandomAndOnlyTheirHashIsKept()
    {
        const auto a = MakeKey();
        const auto b = MakeKey();
        VERIFY_IS_TRUE(LooksLikeKey(a));
        VERIFY_ARE_NOT_EQUAL(a, b);
        VERIFY_IS_FALSE(LooksLikeKey(a + "a"));
        VERIFY_IS_FALSE(LooksLikeKey("mk_"));
        VERIFY_IS_FALSE(LooksLikeKey(""));
        VERIFY_IS_TRUE(SameHash(*HashKey(a), *HashKey(a)));
        VERIFY_IS_FALSE(SameHash(*HashKey(a), *HashKey(b)));
        VERIFY_ARE_EQUAL(std::string{ "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" }, ToHex(*HashKey("abc")));
        VERIFY_IS_TRUE(SameHash(*FromHex(ToHex(*HashKey(a))), *HashKey(a)));
        VERIFY_IS_FALSE(FromHex("ba").has_value());
        VERIFY_IS_FALSE(FromHex(std::string(64, 'g')).has_value());

        World world;
        world.gate.Submit(_shell(), _keeps(_type()), now, false);
        world.Answer(Answer::Always);
        const auto key = world.told.at(0).key;
        VERIFY_IS_TRUE(LooksLikeKey(key));
        const auto saved = world.gate.Export();
        VERIFY_ARE_EQUAL(size_t{ 1 }, saved.programs.size());
        VERIFY_IS_TRUE(SameHash(saved.programs[0].keyHash, *HashKey(key)));
    }

    void OutsideControlGateTests::ReadingIsAllowedAndTheRestAsks()
    {
        World world;
        const auto see = world.gate.Submit(_shell(), _of(Kind::See), now, false);
        VERIFY_IS_TRUE(see.verdict == Verdict::Allowed && see.outcome == Outcome::AllowedBySetting);
        for (const auto kind : { Kind::Type, Kind::Act, Kind::Front })
        {
            VERIFY_IS_TRUE(world.gate.Submit(_shell(), _of(kind, L"\"closePane\""), now, false).verdict == Verdict::Waiting);
        }

        world.gate.SetKind(Kind::See, Rule::Block);
        world.gate.SetKind(Kind::Front, Rule::Allow);
        const auto refused = world.gate.Submit(_deck(), _of(Kind::See), now, false);
        VERIFY_IS_TRUE(refused.verdict == Verdict::Refused && refused.outcome == Outcome::RefusedBySetting);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Front), now, false).verdict == Verdict::Allowed);
    }

    void OutsideControlGateTests::AllowOnceCoversOneRequest()
    {
        World world;
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).verdict == Verdict::Waiting);
        const auto answered = world.Answer(Answer::AllowOnce);
        VERIFY_IS_TRUE(answered.done);
        VERIFY_ARE_EQUAL(0ull, answered.undo);
        VERIFY_IS_TRUE(world.told.at(0).verdict == Verdict::Allowed && world.told[0].outcome == Outcome::AllowedByYou);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Questions().size());
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Programs().size());
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), rested, false).verdict == Verdict::Waiting);
        world.Answer(Answer::RefuseOnce, rested + RestTime);
        VERIFY_IS_TRUE(world.told.at(1).outcome == Outcome::RefusedByYou && world.told[1].verdict == Verdict::Refused);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), rested, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AlwaysIsForThatProgramAndKind()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        VERIFY_IS_TRUE(world.Answer(Answer::Always).done);
        VERIFY_IS_TRUE(world.told.at(0).key.empty());

        auto later = _deck();
        later.pid = 99;
        later.path = L"c:\\program files\\deck\\DECK.exe";
        const auto again = world.gate.Submit(later, _type(L"other", 2), now + Day, false);
        VERIFY_IS_TRUE(again.verdict == Verdict::Allowed && again.outcome == Outcome::AlwaysAllowed);
        VERIFY_ARE_EQUAL(rested, again.at);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"closePane\""), now + Day, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Front), now + Day, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), now + Day, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AlwaysOnAnActionIsForThatAction()
    {
        World world;
        world.gate.Submit(_deck(), _of(Kind::Act, L"\"newTab\""), now, false);
        VERIFY_IS_TRUE(world.Answer(Answer::Always).done);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"newTab\""), now + 1, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"nextTab\""), now + 1, false).verdict == Verdict::Waiting);
        // An action that types is typing, and newTab does not cover it.
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Type, L"\"newTab\""), now + 1, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AnActionThatTypesNeedsBoth()
    {
        const auto both = [](std::wstring action) {
            auto request = _of(Kind::Act, std::move(action));
            request.alsoTypes = true;
            request.text = L"rm x";
            return request;
        };
        World world;
        const auto id = world.gate.AddProgram(_deck(), Kind::Type, {}, {}, now);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), both(L"{a}"), now, false).verdict == Verdict::Waiting);
        world.gate.SetProgramKind(id, Kind::Type, Rule::Unset);
        world.gate.SetKind(Kind::Act, Rule::Allow);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"{a}"), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), both(L"{b}"), now, false).verdict == Verdict::Waiting);
        // Having said yes to exactly this, text and all, is enough.
        World exact;
        exact.gate.Submit(_deck(), both(L"{a}"), now, false);
        exact.Answer(Answer::Always);
        VERIFY_IS_TRUE(exact.gate.Submit(_deck(), both(L"{a}"), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(exact.gate.Submit(_deck(), both(L"{b}"), now, false).verdict == Verdict::Waiting);
        exact.gate.SetKind(Kind::Type, Rule::Block);
        VERIFY_IS_TRUE(exact.gate.Submit(_deck(), both(L"{a}"), now, false).outcome == Outcome::RefusedBySetting);
    }

    void OutsideControlGateTests::AnotherFileOrPublisherAsks()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        world.Answer(Answer::Always);

        auto moved = _deck();
        moved.path = L"C:\\Users\\x\\Deck.exe";
        auto resigned = _deck();
        resigned.publisher = L"Somebody Else";
        auto stripped = _deck();
        stripped.publisher.clear();
        stripped.hash = std::string(64, 'b');
        auto nameless = _deck();
        nameless.publisher.clear();
        for (const auto& client : { moved, resigned, stripped, nameless })
        {
            VERIFY_IS_TRUE(world.gate.Submit(client, _type(), now + 1, false).verdict == Verdict::Waiting);
        }
    }

    void OutsideControlGateTests::AChangedUnsignedFileAsks()
    {
        World world;
        world.gate.Submit(_unsigned(), _type(), now, false);
        VERIFY_ARE_EQUAL(std::wstring{ L"tab-switcher.exe" }, world.gate.Questions().at(0).name);
        world.Answer(Answer::Always);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now + 1, false).verdict == Verdict::Allowed);
        auto changed = _unsigned();
        changed.hash = std::string(64, 'b');
        VERIFY_IS_TRUE(world.gate.Submit(changed, _type(), now + 1, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AHostGetsAKey()
    {
        World world;
        const auto asked = world.gate.Submit(_shell(), _keeps(_type()), now, false);
        VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, world.gate.Questions().at(0).name);
        const auto answered = world.Answer(Answer::Always);
        VERIFY_IS_TRUE(answered.done && answered.keyGiven);
        VERIFY_ARE_EQUAL(asked.ask, world.told.at(0).ask);
        const auto key = world.told[0].key;

        VERIFY_IS_TRUE(world.gate.Submit(_shell(21), _with(_type(L"x", 2, L"Any name"), key), now + Day, false).verdict == Verdict::Allowed);
        // Only typing was asked about.
        world.gate.Submit(_shell(21), _with(_of(Kind::Front), key), now + Day, false);
        VERIFY_IS_TRUE(world.gate.Questions().at(0).keyed != 0);
        // A yes to that adds to the same key; no second one is made.
        const auto more = world.Answer(Answer::Always, now + Day + RestTime);
        VERIFY_IS_TRUE(more.done && !more.keyGiven);
        VERIFY_IS_TRUE(world.told.at(1).key.empty());
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Programs().size());
        VERIFY_IS_TRUE(world.gate.Submit(_shell(22), _with(_of(Kind::Front), key), now + 2 * Day, false).verdict == Verdict::Allowed);
        // Without the key, the name is worth nothing.
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), now + 2 * Day, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AWrongOrTakenBackKeyAsks()
    {
        World world;
        world.gate.Submit(_shell(), _keeps(_type()), now, false);
        const auto id = world.Answer(Answer::Always).program;
        const auto key = world.told.at(0).key;
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _with(_type(), MakeKey()), now + 1, false).verdict == Verdict::Waiting);
        // A program that sends a key can keep one, so it is offered a new one.
        VERIFY_IS_TRUE(world.gate.Questions().at(0).CanKeepKey());
        VERIFY_IS_TRUE(world.gate.Forget(id));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(30), _with(_type(), key), now + 1, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AKeyIsForOneProgramOnly()
    {
        // Two agents with one script and one name, asking at the same time.
        World world;
        const auto first = world.gate.Submit(_shell(1), _keeps(_type()), now, false);
        const auto second = world.gate.Submit(_shell(2), _keeps(_type(L"x", 2)), now, false);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions().size());
        VERIFY_IS_TRUE(world.gate.Questions()[0].SeveralProcesses());
        world.Answer(Answer::Always);
        for (const auto& decision : world.told)
        {
            VERIFY_IS_TRUE(decision.verdict == Verdict::Allowed);
            VERIFY_ARE_EQUAL(decision.ask == first.ask, !decision.key.empty());
        }
        VERIFY_ARE_NOT_EQUAL(first.ask, second.ask);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(2), _type(L"x", 2), rested, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AHostWithoutAKeyGetsAnHourInOneTab()
    {
        World world;
        world.gate.Submit(_shell(), _type(), now, false);
        const auto& question = world.gate.Questions().at(0);
        VERIFY_IS_FALSE(question.Offers(Answer::Always));
        VERIFY_IS_FALSE(question.Offers(Answer::AlwaysInThisTab));
        VERIFY_IS_TRUE(question.Offers(Answer::OneHour));
        VERIFY_IS_FALSE(world.Answer(Answer::Always).done);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions().size());
        VERIFY_IS_TRUE(world.Answer(Answer::OneHour).done);
        VERIFY_IS_TRUE(world.told.at(0).key.empty());

        const auto other = world.gate.Submit(_shell(77), _type(L"y", 1, L"deploy.ps1"), now + Hour / 2, false);
        VERIFY_IS_TRUE(other.verdict == Verdict::Allowed && other.outcome == Outcome::AllowedForNow);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"y", 2), now + Hour / 2, false).verdict == Verdict::Waiting);
        auto python = _shell();
        python.host = Host::Python;
        VERIFY_IS_TRUE(world.gate.Submit(python, _type(), now + Hour / 2, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _of(Kind::Front), now + Hour / 2, false).verdict == Verdict::Waiting);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Export().programs.size());
        VERIFY_IS_TRUE(world.gate.Submit(_shell(78), _type(), rested + Hour, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::AnUnknownProgramIsNeverKept()
    {
        Client unknown;
        unknown.pid = 5;
        World world;
        world.gate.Submit(unknown, _type(), now, false);
        const auto& question = world.gate.Questions().at(0);
        for (const auto answer : { Answer::Always, Answer::AlwaysInThisTab, Answer::OneHour })
        {
            VERIFY_IS_FALSE(question.Offers(answer));
            VERIFY_IS_FALSE(world.Answer(answer).done);
        }
        VERIFY_IS_TRUE(world.Answer(Answer::AllowOnce).done);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Programs().size());

        // Nor do two of them share a question: nothing says they are one.
        world.gate.Submit(unknown, _type(), now, false);
        unknown.pid = 6;
        world.gate.Submit(unknown, _type(), now, false);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.gate.Questions().size());
    }

    void OutsideControlGateTests::OnlyInThisTabEndsWithTheTab()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        VERIFY_IS_TRUE(world.Answer(Answer::AlwaysInThisTab).done);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now + Day, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(L"x", 2), now + Day, false).verdict == Verdict::Waiting);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Export().programs.size());
        world.gate.TabClosed(1, now);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Programs().size());
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now + Day, false).verdict == Verdict::Waiting);

        // Two answers in two tabs don't cover each other's kinds.
        World two;
        two.gate.Submit(_deck(), _type(L"x", 1), now, false);
        two.Answer(Answer::AlwaysInThisTab);
        auto front = _of(Kind::Front);
        front.tab = 2;
        two.gate.Submit(_deck(), front, now, false);
        two.Answer(Answer::AlwaysInThisTab);
        VERIFY_IS_TRUE(two.gate.Submit(_deck(), _type(L"x", 2), now, false).verdict == Verdict::Waiting);

        // A question about a tab that closes is over.
        two.gate.TabClosed(2, now);
        VERIFY_ARE_EQUAL(std::string{ "no-such-pane" }, two.told.back().error);
        VERIFY_ARE_EQUAL(size_t{ 0 }, two.gate.Questions().size());
    }

    void OutsideControlGateTests::OneHourEnds()
    {
        World world;
        world.gate.Submit(_shell(), _keeps(_type()), now, false);
        const auto answered = world.Answer(Answer::OneHour);
        VERIFY_IS_TRUE(answered.done && answered.keyGiven);
        VERIFY_ARE_EQUAL(rested + Hour, answered.until);
        const auto key = world.told.at(0).key;
        // Any tab, for this key.
        VERIFY_IS_TRUE(world.gate.Submit(_shell(9), _with(_type(L"x", 2), key), rested + Hour - 1, false).verdict == Verdict::Allowed);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Export().programs.size());
        VERIFY_IS_TRUE(world.gate.Submit(_shell(9), _with(_type(L"x", 2), key), rested + Hour, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::BlockRefusesAndCannotBeWidened()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        const auto id = world.Answer(Answer::Block).program;
        VERIFY_IS_TRUE(world.told.at(0).outcome == Outcome::Blocked && world.told[0].verdict == Verdict::Refused);
        for (const auto kind : { Kind::See, Kind::Type, Kind::Act, Kind::Front })
        {
            const auto refused = world.gate.Submit(_deck(), _of(kind), now + 1, false);
            VERIFY_IS_TRUE(refused.verdict == Verdict::Refused && refused.outcome == Outcome::Blocked);
        }
        VERIFY_IS_TRUE(world.gate.Forget(id));
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now + 1, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::BlockingAHostTakesItsNameAndKey()
    {
        World world;
        world.gate.Submit(_shell(), _keeps(_type()), now, false);
        world.Answer(Answer::Always);
        const auto key = world.told.at(0).key;
        world.gate.Submit(_shell(), _with(_of(Kind::Front), key), now, false);
        const auto undo = world.Answer(Answer::Block).undo;

        VERIFY_IS_TRUE(world.gate.Submit(_shell(5), _type(L"x", 1, L"CLAUDE CODE (y)"), rested, false).outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(5), _with(_type(L"x", 1, L"Other"), key), rested, false).verdict == Verdict::Waiting);
        // A signed program is not its name: blocking a script that calls
        // itself Stream Deck does nothing to Stream Deck.
        auto deck = _deck();
        deck.product = L"Claude Code";
        VERIFY_IS_TRUE(world.gate.Submit(deck, _type(), rested, false).verdict == Verdict::Waiting);

        VERIFY_IS_TRUE(world.gate.TakeBack(undo));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(5), _with(_type(), key), rested, false).verdict == Verdict::Allowed);
    }

    void OutsideControlGateTests::AllowAllEndsAndSkipsBlocked()
    {
        World world;
        world.gate.BlockProgram(_deck(), {}, now);
        world.gate.Submit(_shell(), _type(), now, false);
        world.gate.Submit(_unsigned(), _type(), now, false);
        VERIFY_IS_TRUE(world.Answer(Answer::EverythingOneHour).done);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.told.size());
        VERIFY_IS_TRUE(world.told[1].outcome == Outcome::AllAllowed && world.told[1].verdict == Verdict::Allowed);
        VERIFY_ARE_EQUAL(rested + Hour, world.gate.AllowAllUntil());
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _of(Kind::Act, L"\"x\""), rested + 1, true).outcome == Outcome::AllAllowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), rested + 1, false).outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), rested + Hour, false).verdict == Verdict::Waiting);

        world.gate.AllowAll(Hour, rested + Hour);
        world.gate.StopAllowAll();
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), rested + Hour, false).verdict == Verdict::Waiting);
        world.gate.AllowAll(13 * Hour, rested + Hour);
        VERIFY_ARE_EQUAL(Time{ 0 }, world.gate.AllowAllUntil());
    }

    void OutsideControlGateTests::TheOrderOfTheRules()
    {
        World world;
        // A saved answer works while nobody is there; a question does not.
        world.gate.AddProgram(_deck(), Kind::Type, {}, {}, now);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, true).verdict == Verdict::Allowed);
        const auto away = world.gate.Submit(_shell(), _type(), now, true);
        VERIFY_IS_TRUE(away.verdict == Verdict::Refused && away.outcome == Outcome::Away);

        // A saved answer comes before the setting, both ways.
        world.gate.SetKind(Kind::Type, Rule::Block);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).verdict == Verdict::Allowed);
        world.gate.SetKind(Kind::See, Rule::Allow);
        const auto id = world.gate.Programs().at(0).id;
        world.gate.SetProgramKind(id, Kind::See, Rule::Ask);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::See), now, false).verdict == Verdict::Waiting);
        world.gate.SetProgramKind(id, Kind::See, Rule::Block);
        VERIFY_IS_TRUE(world.told.back().outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::See), now, false).outcome == Outcome::Blocked);

        // Too much to show is refused rather than shown in part.
        World other;
        VERIFY_IS_TRUE(other.gate.Submit(_deck(), _type(std::wstring(MaxAskedText + 1, L'x')), now, false).outcome == Outcome::TooLong);
        VERIFY_IS_TRUE(other.gate.Submit(_deck(), _type(std::wstring(MaxAskedText, L'x')), now, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::ANeedleIsNotAWayToReadTheScreen()
    {
        World world;
        auto request = _type();
        request.failsWith = "needle-gone";
        const auto gone = world.gate.Submit(_shell(), request, now, false);
        VERIFY_IS_TRUE(gone.verdict == Verdict::Refused && gone.outcome == Outcome::NotAsked);
        VERIFY_ARE_EQUAL(std::string{ "needle-gone" }, gone.error);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Questions().size());

        // Not told to a program that may not read.
        world.gate.SetKind(Kind::See, Rule::Ask);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), request, now, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), request, now, true).outcome == Outcome::Away);
        request.failsWith = "no-such-pane";
        VERIFY_ARE_EQUAL(std::string{ "no-such-pane" }, world.gate.Submit(_shell(), request, now, false).error);
    }

    void OutsideControlGateTests::RequestsOfOneProgramJoin()
    {
        World world;
        world.gate.Submit(_shell(), _type(L"a"), now, false);
        world.gate.Submit(_deck(), _type(L"b"), now + 1, false);
        world.gate.Submit(_shell(), _type(L"c", 2), now + 2, false);
        world.gate.Submit(_shell(), _type(L"d", 1, L"Other name"), now + 3, false);
        const auto& questions = world.gate.Questions();
        VERIFY_ARE_EQUAL(size_t{ 3 }, questions.size());
        VERIFY_ARE_EQUAL(size_t{ 2 }, questions[0].asks.size());
        // Its time still runs from the first.
        VERIFY_ARE_EQUAL(now + 60 * Second, questions[0].deadline);
        VERIFY_ARE_EQUAL(2u, questions[0].revision);

        VERIFY_IS_TRUE(world.gate.LeaveOut(questions[0].id, questions[0].asks[0].id, now + 2 + RestTime));
        VERIFY_IS_TRUE(world.told.at(0).outcome == Outcome::RefusedByYou);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions()[0].asks.size());
        world.gate.Shown(world.gate.Questions()[0].id, 3, now + 1000);
        world.gate.Give(world.gate.Questions()[0].id, 3, Answer::AllowOnce, now + 3000);
        VERIFY_IS_TRUE(world.told.at(1).verdict == Verdict::Allowed);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.gate.Questions().size());
    }

    void OutsideControlGateTests::AnAnswerCoversWhatWasShown()
    {
        World world;
        const auto shown = world.gate.Submit(_shell(), _type(L"a"), now, false);
        world.gate.Submit(_shell(), _type(L"rm x"), now + 1, false);
        const auto id = world.gate.Questions().at(0).id;
        VERIFY_IS_TRUE(world.gate.Shown(id, 1, now + 1));
        const auto answered = world.gate.Give(id, 1, Answer::AllowOnce, now + 1 + RestTime);
        VERIFY_ARE_EQUAL(1u, answered.requests);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.told.size());
        VERIFY_ARE_EQUAL(shown.ask, world.told[0].ask);
        VERIFY_ARE_EQUAL(std::wstring{ L"rm x" }, world.gate.Questions().at(0).asks.at(0).request.text);
        // A revision that doesn't exist yet can't be answered.
        VERIFY_IS_FALSE(world.gate.Give(id, 99, Answer::AllowOnce, now + Second * 5).done);
        VERIFY_IS_FALSE(world.gate.Give(77, 1, Answer::AllowOnce, now + Second * 5).done);
    }

    void OutsideControlGateTests::OnlyAYesRests()
    {
        for (const auto answer : { Answer::AllowOnce, Answer::Always, Answer::AlwaysInThisTab, Answer::OneHour, Answer::EverythingOneHour })
        {
            World world;
            world.gate.Submit(_deck(), _type(), now, false);
            world.Show(now);
            VERIFY_ARE_EQUAL(rested, world.gate.Questions()[0].RestsUntil());
            VERIFY_IS_FALSE(world.gate.Give(world.gate.Questions()[0].id, 1, answer, rested - 1).done);
            VERIFY_ARE_EQUAL(size_t{ 0 }, world.told.size());
            VERIFY_IS_TRUE(world.gate.Give(world.gate.Questions()[0].id, 1, answer, rested).done);
        }
        for (const auto answer : { Answer::RefuseOnce, Answer::Block })
        {
            World world;
            world.gate.Submit(_deck(), _type(), now, false);
            // Not even shown yet.
            VERIFY_IS_TRUE(world.gate.Give(world.gate.Questions()[0].id, 1, answer, now).done);
            VERIFY_IS_TRUE(world.told.at(0).verdict == Verdict::Refused);
        }
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        world.gate.Submit(_deck(), _type(), now, false);
        const auto question = world.gate.Questions()[0];
        VERIFY_IS_TRUE(world.gate.LeaveOut(question.id, question.asks[1].id, now));
        // A no from a card that has changed since is still a no.
        VERIFY_IS_TRUE(world.gate.Give(question.id, question.revision, Answer::RefuseOnce, now).done);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.told.size());

        // And a block works when all it was about has just hung up.
        World gone;
        const auto first = gone.gate.Submit(_deck(), _type(), now, false);
        gone.gate.Submit(_deck(), _type(), now, false);
        gone.gate.HangUp(first.ask, now);
        VERIFY_IS_TRUE(gone.gate.Give(gone.gate.Questions()[0].id, 1, Answer::Block, now).done);
        VERIFY_ARE_EQUAL(size_t{ 0 }, gone.gate.Questions().size());
        VERIFY_IS_TRUE(gone.told.back().outcome == Outcome::Blocked);
    }

    void OutsideControlGateTests::AJoiningRequestLeavesTheRestAlone()
    {
        // One more every 600 ms would keep the buttons asleep for good.
        World world;
        const auto shown = world.gate.Submit(_deck(), _type(L"a"), now, false);
        world.Show(now);
        world.gate.Submit(_deck(), _type(L"b"), now + 600, false);
        world.Show(now + 600);
        VERIFY_ARE_EQUAL(rested, world.gate.Questions()[0].RestsUntil());
        const auto answered = world.gate.Give(world.gate.Questions()[0].id, 2, Answer::Always, rested);
        VERIFY_IS_TRUE(answered.done);
        VERIFY_ARE_EQUAL(1u, answered.requests);
        VERIFY_ARE_EQUAL(shown.ask, world.told.at(0).ask);
        // The one that has only just come up stays, whatever revision is named.
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.told.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"b" }, world.gate.Questions().at(0).asks.at(0).request.text);
    }

    void OutsideControlGateTests::WhatIsLeftRestsAgain()
    {
        World world;
        const auto harmless = world.gate.Submit(_shell(), _type(L"dir"), now, false);
        world.gate.Submit(_shell(), _type(L"rm x"), now + 1, false);
        const auto id = world.gate.Questions().at(0).id;
        // The first one hangs up as the click comes: the other one moves up to
        // where it was.
        const auto later = now + 10 * Second;
        world.Show(now + 1);
        world.gate.HangUp(harmless.ask, later);
        VERIFY_IS_FALSE(world.gate.Give(id, 2, Answer::AllowOnce, later).done);
        // The card is only drawn anew after that.
        VERIFY_IS_FALSE(world.gate.Give(id, 3, Answer::AllowOnce, later + Second).done);
        VERIFY_IS_FALSE(world.gate.Shown(id, 2, later));
        VERIFY_ARE_EQUAL(NotShown, world.gate.Questions()[0].RestsUntil());
        VERIFY_IS_TRUE(world.gate.Shown(id, 3, later));
        VERIFY_IS_FALSE(world.gate.Give(id, 3, Answer::AllowOnce, later + RestTime - 1).done);
        // The old card is not the new one, however long it was looked at.
        VERIFY_IS_FALSE(world.gate.Give(id, 2, Answer::AllowOnce, later + RestTime).done);
        VERIFY_IS_TRUE(world.gate.Give(id, 3, Answer::AllowOnce, later + RestTime).done);

        // The same when its tab closes, or somebody takes it out.
        World tabs;
        tabs.gate.Submit(_shell(), _type(L"dir", 1), now, false);
        tabs.gate.Submit(_shell(), _type(L"rm x", 2), now, false);
        tabs.Show(now);
        tabs.gate.TabClosed(1, later);
        VERIFY_IS_FALSE(tabs.gate.Give(tabs.gate.Questions()[0].id, 3, Answer::AllowOnce, later).done);
        VERIFY_IS_TRUE(tabs.Answer(Answer::AllowOnce, later + RestTime).done);
    }

    void OutsideControlGateTests::AnotherProcessWithTheSameNameIsSeen()
    {
        const auto keeps = [](Request request) {
            request.canKeepKey = true;
            return request;
        };
        World world;
        world.gate.Submit(_shell(20), keeps(_type(L"dir")), now, false);
        world.gate.Submit(_shell(99), keeps(_of(Kind::Act, L"{\"action\":\"quit\"}")), now, false);
        const auto question = world.gate.Questions().at(0);
        VERIFY_IS_TRUE(question.SeveralProcesses());
        VERIFY_IS_FALSE(question.IsFromAnother(question.asks[0]));
        VERIFY_IS_TRUE(question.IsFromAnother(question.asks[1]));

        // The key is for what its own program asked, not for what the other one
        // slipped in.
        VERIFY_IS_TRUE(world.Answer(Answer::Always).done);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Programs().size());
        const auto& program = world.gate.Programs()[0];
        VERIFY_IS_TRUE(program.kinds[Gate::Index(Kind::Type)] == Rule::Allow);
        VERIFY_ARE_EQUAL(size_t{ 0 }, program.grants.size());
        VERIFY_IS_FALSE(world.told.at(0).key.empty());
        VERIFY_IS_TRUE(world.told.at(1).key.empty());

        // Without a key the same: an hour in a tab is for the tab that the
        // program in the title asked for.
        World hour;
        hour.gate.Submit(_shell(20), _type(L"dir", 1), now, false);
        hour.gate.Submit(_shell(99), _type(L"dir", 2), now, false);
        VERIFY_IS_TRUE(hour.Answer(Answer::OneHour).done);
        VERIFY_ARE_EQUAL(size_t{ 1 }, hour.gate.Programs().at(0).grants.size());
        VERIFY_ARE_EQUAL(uint64_t{ 1 }, hour.gate.Programs()[0].grants[0].tab);
    }

    void OutsideControlGateTests::AHiddenProgramAsksEachTime()
    {
        World world;
        uint64_t id = 0;
        auto request = _type();
        request.key = world.gate.AddKey(L"deploy", now, id);
        request.canKeepKey = true;
        VERIFY_IS_TRUE(world.gate.SetProgramKind(id, Kind::Type, Rule::Allow));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), request, now, false).outcome == Outcome::AlwaysAllowed);

        // Not even with the key of one that is allowed.
        Client hidden;
        hidden.pid = 5;
        hidden.started = 5;
        VERIFY_IS_TRUE(world.gate.Submit(hidden, request, now, false).verdict == Verdict::Waiting);
        const auto question = world.gate.Questions().at(0);
        for (const auto answer : { Answer::Always, Answer::AlwaysInThisTab, Answer::OneHour })
        {
            VERIFY_IS_FALSE(question.Offers(answer));
            VERIFY_IS_FALSE(world.Answer(answer).done);
        }
        VERIFY_IS_TRUE(question.Offers(Answer::AllowOnce) && question.Offers(Answer::Block));
        VERIFY_IS_TRUE(world.Answer(Answer::AllowOnce).done);
        VERIFY_IS_TRUE(world.gate.Submit(hidden, request, rested, false).verdict == Verdict::Waiting);

        // What is blocked stays blocked.
        VERIFY_IS_TRUE(world.gate.SetProgramKind(id, Kind::Type, Rule::Block));
        VERIFY_IS_TRUE(world.gate.Submit(hidden, request, rested, false).outcome == Outcome::Blocked);
    }

    void OutsideControlGateTests::SomeAnswersNeedNoPane()
    {
        World world;
        auto request = _type();
        request.tab = 0;
        VERIFY_IS_FALSE(world.gate.Early(_deck(), request, now).has_value());
        auto large = request;
        large.text.assign(MaxAskedText + 1, L'x');
        VERIFY_IS_TRUE(world.gate.Early(_deck(), large, now)->outcome == Outcome::TooLong);
        large = request;
        large.needle.assign(MaxAskedText + 1, L'x');
        VERIFY_IS_TRUE(world.gate.Early(_deck(), large, now)->outcome == Outcome::TooLong);
        large = request;
        large.tooLong = true;
        VERIFY_IS_TRUE(world.gate.Early(_deck(), large, now)->outcome == Outcome::TooLong);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), large, now, false).outcome == Outcome::TooLong);
        // Nobody was asked.
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Questions().size());

        // A permission for one tab: which tab it is can only be said later.
        world.gate.SetKind(Kind::Type, Rule::Block);
        VERIFY_IS_TRUE(world.gate.Early(_deck(), request, now)->outcome == Outcome::RefusedBySetting);
        world.gate.SetKind(Kind::Type, Rule::Ask);
        world.gate.Submit(_deck(), _type(), now, false);
        world.Answer(Answer::AlwaysInThisTab);
        world.gate.SetKind(Kind::Type, Rule::Block);
        VERIFY_IS_FALSE(world.gate.Early(_deck(), request, now).has_value());
        request.tab = 2;
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), request, now, false).outcome == Outcome::RefusedBySetting);

        world.gate.SetKind(Kind::Act, Rule::Block);
        VERIFY_IS_TRUE(world.gate.Early(_deck(), _of(Kind::Act, L"x"), now)->outcome == Outcome::RefusedBySetting);
        world.gate.BlockProgram(_deck(), {}, now);
        const auto before = world.gate.Programs().back().requests;
        VERIFY_IS_TRUE(world.gate.Early(_deck(), request, now)->outcome == Outcome::Blocked);
        VERIFY_ARE_EQUAL(before + 1, world.gate.Programs().back().requests);
    }

    void OutsideControlGateTests::WhatWasCutCannotBeAllowed()
    {
        const auto refused = [](World& world, const Request& request) {
            const auto decision = world.gate.Submit(_deck(), request, now, true);
            VERIFY_IS_TRUE(decision.outcome == Outcome::Away);
            world.gate.Finished(_deck(), request, decision, false, L"no-answer", now, now);
            return world.gate.Activity().front();
        };
        World world;
        // Longer than the list keeps, with the part that matters at the end.
        auto entry = refused(world, _type(std::wstring(MaxListedText, L'x') + L"; rm x\r"));
        VERIFY_IS_TRUE(entry.cut);
        VERIFY_IS_FALSE(world.gate.AllowNextTime(entry.id, true, now + Hour));
        // A key was taken out of it, so the list shows something else.
        entry = refused(world, _type(L"echo mk_abcdefghijklmnopqrstuvwxyz234567"));
        VERIFY_IS_FALSE(world.gate.AllowNextTime(entry.id, true, now + Hour));
        entry = refused(world, _of(Kind::Act, L"{\"action\":\"renameTab\",\"title\":\"" + std::wstring(MaxListedText, L'x') + L"\"}"));
        VERIFY_IS_FALSE(world.gate.AllowNextTime(entry.id, true, now + Hour));
        // What it would end is part of what was seen. Something else runs there
        // by now.
        auto closing = _of(Kind::Act, L"\"closePane\"");
        closing.ends = L"npm run dev";
        entry = refused(world, closing);
        VERIFY_IS_TRUE(world.gate.AllowNextTime(entry.id, true, now + Hour));
        closing.ends = L"python train.py";
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), closing, now, false).verdict == Verdict::Waiting);
        closing.ends = L"npm run dev";
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), closing, now, false).outcome == Outcome::AllowedNextTime);
        // As long as it is all there, it can.
        entry = refused(world, _type(std::wstring(MaxListedText, L'x')));
        VERIFY_IS_FALSE(entry.cut);
        VERIFY_IS_TRUE(world.gate.AllowNextTime(entry.id, true, now + Hour));
    }

    void OutsideControlGateTests::ABrokenFileUnblocksNobody()
    {
        World world;
        world.gate.BlockProgram(_deck(), {}, now);
        world.gate.AddProgram(_unsigned(), Kind::Type, {}, {}, now);
        world.gate.LoadBroken();
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).verdict == Verdict::Waiting);
    }

    void OutsideControlGateTests::LimitsOfWaiting()
    {
        World world;
        for (auto i = 0; i < 8; i++)
        {
            VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).verdict == Verdict::Waiting);
        }
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).outcome == Outcome::Busy);
        for (auto i = 0; i < 12; i++)
        {
            VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"x", 1, L"n" + std::to_wstring(i)), now, false).verdict == Verdict::Waiting);
        }
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).outcome == Outcome::Busy);
        // Nothing that needs no answer is held up by it.
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _of(Kind::See), now, false).verdict == Verdict::Allowed);
    }

    void OutsideControlGateTests::TimeRunsOut()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        world.gate.Submit(_deck(), _type(), now + 50 * Second, false);
        VERIFY_ARE_EQUAL(10 * Second, world.gate.UntilNextTick(now + 50 * Second));
        world.gate.Tick(now + 60 * Second - 1);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.told.size());
        VERIFY_IS_FALSE(world.Answer(Answer::AllowOnce, now + 60 * Second).done);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.told.size());
        VERIFY_IS_TRUE(world.told[1].outcome == Outcome::NoAnswer && world.told[1].verdict == Verdict::Refused);
        VERIFY_ARE_EQUAL(Time{ -1 }, world.gate.UntilNextTick(now));

        world.gate.SetNoAnswerSeconds(45);
        VERIFY_ARE_EQUAL(60u, world.gate.GetSettings().noAnswerSeconds);
        world.gate.SetNoAnswerSeconds(300);
        world.gate.Submit(_deck(), _type(), now, false);
        VERIFY_ARE_EQUAL(300 * Second, world.gate.UntilNextTick(now));
    }

    void OutsideControlGateTests::HangingUpClosesTheQuestion()
    {
        World world;
        const auto first = world.gate.Submit(_deck(), _type(), now, false);
        const auto second = world.gate.Submit(_deck(), _type(), now, false);
        world.gate.HangUp(first.ask, now);
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.Questions().at(0).asks.size());
        world.gate.HangUp(second.ask, now);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Questions().size());
        world.gate.HangUp(second.ask, now);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.told.size());
    }

    void OutsideControlGateTests::EnterFollowsAnApprovedText()
    {
        const auto approve = [](World& world, const Client& client, const Request& request) {
            world.gate.Submit(client, request, now, false);
            world.Answer(Answer::AllowOnce);
            world.gate.Finished(client, request, world.told.back(), true, L"ok", now, rested);
        };
        World world;
        const auto text = _type(L"git status");
        approve(world, _shell(), text);
        // Another pane, another process with that name, another key, too late.
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"\r", 2), rested, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(99), _type(L"\r"), rested, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"\x03"), rested, false).verdict == Verdict::Waiting);
        const auto enter = world.gate.Submit(_shell(), _type(L"\r"), rested + 9 * Second, false);
        VERIFY_IS_TRUE(enter.verdict == Verdict::Allowed && enter.outcome == Outcome::EnterFollowed);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"\r"), rested + 9 * Second, false).verdict == Verdict::Waiting);

        World late;
        approve(late, _shell(), text);
        VERIFY_IS_TRUE(late.gate.Submit(_shell(), _type(L"\r"), rested + EnterTime, false).verdict == Verdict::Waiting);

        // A text that never got there covers nothing.
        World failed;
        failed.gate.Submit(_shell(), text, now, false);
        failed.Answer(Answer::AllowOnce);
        failed.gate.Finished(_shell(), text, failed.told.back(), false, L"needle-gone", now, rested);
        VERIFY_IS_TRUE(failed.gate.Submit(_shell(), _type(L"\r"), rested, false).verdict == Verdict::Waiting);

        // Its own program may start anew for each request.
        World own;
        approve(own, _deck(), text);
        auto again = _deck();
        again.pid = 1234;
        VERIFY_IS_TRUE(own.gate.Submit(again, _type(L"\r"), rested, false).verdict == Verdict::Allowed);
    }

    void OutsideControlGateTests::AllowNextTimeCoversOneIdenticalRequest()
    {
        World world;
        const auto refuse = [&]() {
            const auto decision = world.gate.Submit(_shell(), _type(), now, true);
            world.gate.Finished(_shell(), _type(), decision, false, L"no-answer", now, now);
            return world.gate.Activity().front().id;
        };
        const auto id = refuse();
        VERIFY_ARE_EQUAL(size_t{ 1 }, world.gate.RefusedWhileAway().size());
        const auto midnight = now + 5 * Hour;
        VERIFY_IS_TRUE(world.gate.AllowNextTime(id, true, midnight));
        VERIFY_IS_TRUE(world.gate.Activity().front().nextTime);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"other"), now, true).outcome == Outcome::Away);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"dir\r", 2), now, true).outcome == Outcome::Away);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, true).outcome == Outcome::Away);
        // The pane may have moved since.
        auto moved = _type();
        moved.target = L"2.0.9";
        VERIFY_IS_TRUE(world.gate.Submit(_shell(8), moved, now, true).outcome == Outcome::AllowedNextTime);
        VERIFY_IS_FALSE(world.gate.Activity().front().nextTime);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), now, true).outcome == Outcome::Away);

        VERIFY_IS_TRUE(world.gate.AllowNextTime(refuse(), true, midnight));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), midnight, true).outcome == Outcome::Away);
        const auto third = refuse();
        world.gate.AllowNextTime(third, true, midnight);
        world.gate.AllowNextTime(third, false, midnight);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(), now, true).outcome == Outcome::Away);
        world.gate.ForgetRefusedWhileAway();
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.RefusedWhileAway().size());
        VERIFY_IS_FALSE(world.gate.AllowNextTime(12345, true, midnight));
    }

    void OutsideControlGateTests::UndoTakesTheAnswerBack()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        const auto first = world.Answer(Answer::Always).undo;
        world.gate.Submit(_deck(), _of(Kind::Front), now, false);
        const auto second = world.Answer(Answer::Always).undo;
        VERIFY_IS_FALSE(world.gate.TakeBack(first));
        VERIFY_IS_TRUE(world.gate.TakeBack(second));
        VERIFY_IS_FALSE(world.gate.TakeBack(second));
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Front), now, false).verdict == Verdict::Waiting);

        World all;
        all.gate.Submit(_deck(), _type(), now, false);
        const auto undo = all.Answer(Answer::EverythingOneHour).undo;
        VERIFY_IS_TRUE(all.gate.TakeBack(undo));
        VERIFY_ARE_EQUAL(Time{ 0 }, all.gate.AllowAllUntil());
    }

    void OutsideControlGateTests::UndoBringsNothingBackThatWasTakenAway()
    {
        // A key that got a second answer, and was then taken back.
        World world;
        auto request = _type();
        request.canKeepKey = true;
        world.gate.Submit(_shell(), request, now, false);
        world.Answer(Answer::Always);
        request.key = world.told.back().key;
        VERIFY_IS_FALSE(request.key.empty());
        request.kind = Kind::Front;
        world.gate.Submit(_shell(), request, now, false);
        const auto answered = world.Answer(Answer::Always);
        VERIFY_ARE_NOT_EQUAL(uint64_t{ 0 }, answered.undo);
        VERIFY_IS_TRUE(world.gate.Forget(answered.program));
        VERIFY_IS_FALSE(world.gate.TakeBack(answered.undo));
        VERIFY_IS_TRUE(world.gate.Programs().empty());

        // Allowed by a card, and then blocked in Settings.
        World blocked;
        blocked.gate.Submit(_deck(), _type(), now, false);
        const auto allowed = blocked.Answer(Answer::Always).undo;
        blocked.gate.BlockProgram(_deck(), {}, now);
        VERIFY_IS_FALSE(blocked.gate.TakeBack(allowed));
        VERIFY_IS_TRUE(blocked.gate.Submit(_deck(), _type(), now, false).outcome == Outcome::Blocked);

        // One row of it.
        World row;
        row.gate.Submit(_deck(), _type(), now, false);
        const auto before = row.Answer(Answer::Always);
        VERIFY_IS_TRUE(row.gate.SetProgramKind(before.program, Kind::Type, Rule::Block));
        VERIFY_IS_FALSE(row.gate.TakeBack(before.undo));

        // Allowing everything was stopped, after an answer given during it.
        World all;
        all.gate.Submit(_deck(), _type(), now, false);
        const auto everything = all.Answer(Answer::EverythingOneHour).undo;
        all.gate.StopAllowAll();
        VERIFY_IS_FALSE(all.gate.TakeBack(everything));
        VERIFY_ARE_EQUAL(Time{ 0 }, all.gate.AllowAllUntil());
    }

    void OutsideControlGateTests::ACopyOfAnUnsignedProgramAsks()
    {
        // The same file in a folder of somebody else, who has put a library of
        // their own beside it.
        auto copy = _unsigned();
        copy.path = L"C:\\elsewhere\\tab-switcher.exe";
        World world;
        world.gate.Submit(_unsigned(), _type(), now, false);
        world.Answer(Answer::Always);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(copy, _type(), now, false).verdict == Verdict::Waiting);
        // It can be allowed on its own, and the first one still is.
        world.Answer(Answer::Always);
        VERIFY_IS_TRUE(world.gate.Submit(copy, _type(), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).verdict == Verdict::Allowed);

        // Copying it is no way out of being blocked.
        World blocked;
        blocked.gate.BlockProgram(_unsigned(), {}, now);
        VERIFY_IS_TRUE(blocked.gate.Submit(copy, _type(), now, false).outcome == Outcome::Blocked);
    }

    void OutsideControlGateTests::TheTestQuestionSavesNothing()
    {
        World world;
        world.gate.AllowAll(Hour, now);
        auto request = _type(L"echo hello\r");
        request.test = true;
        for (const auto answer : { Answer::Always, Answer::OneHour, Answer::EverythingOneHour, Answer::AllowOnce })
        {
            VERIFY_IS_TRUE(world.gate.Submit(_deck(), request, now, true).verdict == Verdict::Waiting);
            VERIFY_IS_TRUE(world.Answer(answer).done);
            VERIFY_IS_TRUE(world.told.back().verdict == Verdict::Allowed);
        }
        world.gate.Submit(_deck(), request, now, false);
        world.Answer(Answer::Block);
        VERIFY_IS_TRUE(world.told.back().verdict == Verdict::Refused);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Programs().size());
    }

    void OutsideControlGateTests::FirstStartAllowsNothingByItself()
    {
        std::vector<Used> used{
            { now - Day, L"Stream Deck", _deck(), Kind::Act, L"\"nextTab\"" },
            { now - 2 * Day, L"Stream Deck", _deck(), Kind::Act, L"\"newTab\"" },
            { now - Day, L"tab-switcher.exe", _unsigned(), Kind::Front, {} },
            { now - Day, L"Claude Code", _shell(), Kind::Type, {} },
            { now - 2 * Day, L"Claude Code", _shell(), Kind::Type, {} },
            { now - Day, L"only once", _shell(), Kind::Type, {} },
            { now - 40 * Day, L"old", _shell(), Kind::Type, {} },
            { now - Day, L"reader", _shell(), Kind::See, {} },
        };
        World world;
        world.gate.OfferFirstStart(used, now);
        VERIFY_ARE_EQUAL(size_t{ 3 }, world.gate.FirstStart().size());
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"nextTab\""), now, false).verdict == Verdict::Waiting);
        std::vector<uint64_t> all;
        for (const auto& candidate : world.gate.FirstStart())
        {
            all.push_back(candidate.id);
            VERIFY_ARE_EQUAL(candidate.client.host == Host::None, candidate.canKeep);
            VERIFY_ARE_EQUAL(!candidate.client.publisher.empty() && candidate.canKeep, candidate.ticked);
        }
        // Even if every box came back ticked, a host is not one that can be.
        world.gate.AnswerFirstStart(all, now);
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.gate.Programs().size());
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"newTab\""), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"quit\""), now, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _of(Kind::Front), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.GetSettings().firstStartDone);
        world.gate.OfferFirstStart(used, now);
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.FirstStart().size());

        World later;
        used.resize(1);
        used[0].when = now - 8 * Day;
        later.gate.OfferFirstStart(used, now);
        VERIFY_IS_FALSE(later.gate.FirstStart().at(0).ticked);

        World empty;
        empty.gate.OfferFirstStart({}, now);
        VERIFY_IS_TRUE(empty.gate.GetSettings().firstStartDone);
    }

    void OutsideControlGateTests::ABrokenFileAsksForEverything()
    {
        World world;
        world.gate.AddProgram(_deck(), Kind::Type, {}, {}, now);
        world.gate.LoadBroken();
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Programs().size());
        for (const auto kind : { Kind::See, Kind::Type, Kind::Act, Kind::Front })
        {
            VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(kind, L"\"x\""), now, false).verdict == Verdict::Waiting);
        }
    }

    void OutsideControlGateTests::TheListHoldsNoKeys()
    {
        World world;
        const auto key = MakeKey();
        const std::wstring wide{ key.begin(), key.end() };
        auto request = _with(_type(L"set MULLION_KEY=" + wide + L"\r"), key);
        request.reason = L"my key is " + wide;
        request.caller = L"x " + wide;
        request.needle = wide;
        Decision decision;
        decision.key = key;
        world.gate.Finished(_shell(), request, decision, true, L"ok", now, now + 5);
        const auto& entry = world.gate.Activity().front();
        VERIFY_IS_TRUE(entry.request.key.empty() && entry.decision.key.empty());
        for (const auto& text : { entry.request.text, entry.request.reason, entry.request.caller, entry.request.needle, entry.name })
        {
            VERIFY_IS_TRUE(text.find(wide.substr(3, 12)) == std::wstring::npos);
        }
        for (auto i = 0; i < 600; i++)
        {
            world.gate.Finished(_shell(), _type(), {}, true, L"ok", now, now);
        }
        VERIFY_ARE_EQUAL(MaxActivity, world.gate.Activity().size());
        VERIFY_ARE_EQUAL(MaxActivity, world.gate.Unseen());
        world.gate.MarkSeen();
        VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Unseen());
    }

    void OutsideControlGateTests::SettingsRowsForAProgram()
    {
        World world;
        VERIFY_ARE_EQUAL(0ull, world.gate.AddProgram(_shell(), std::nullopt, {}, {}, now));
        const auto id = world.gate.AddProgram(_deck(), std::nullopt, {}, {}, now);
        VERIFY_IS_TRUE(id != 0);
        VERIFY_ARE_EQUAL(id, world.gate.AddProgram(_deck(), std::nullopt, {}, {}, now));
        VERIFY_IS_TRUE(world.gate.SetProgramKind(id, Kind::Type, Rule::Allow));
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).verdict == Verdict::Allowed);

        // A name can be refused and never allowed.
        const auto name = world.gate.BlockProgram(_shell(), L"deploy.ps1, x", now);
        VERIFY_IS_FALSE(world.gate.SetProgramKind(name, Kind::Type, Rule::Allow));
        VERIFY_IS_TRUE(world.gate.SetProgramKind(name, Kind::See, Rule::Unset));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"x", 1, L"deploy.ps1"), now, false).outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), _type(L"x", 1, L"x"), now, false).verdict == Verdict::Waiting);

        uint64_t script = 0;
        const auto key = world.gate.AddKey(L"nightly", now, script);
        VERIFY_IS_TRUE(LooksLikeKey(key));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(4), _with(_type(L"x", 1, L"z"), key), now, false).verdict == Verdict::Waiting);
        VERIFY_IS_TRUE(world.gate.SetProgramKind(script, Kind::Type, Rule::Allow));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(4), _with(_type(L"x", 1, L"z"), key), now, false).verdict == Verdict::Allowed);
        // A key someone was told to refuse does.
        VERIFY_IS_TRUE(world.gate.SetProgramKind(script, Kind::Type, Rule::Block));
        VERIFY_IS_TRUE(world.gate.Submit(_shell(4), _with(_type(L"x", 1, L"z"), key), now, false).outcome == Outcome::Blocked);
    }

    void OutsideControlGateTests::TooLongIsRefusedBeforeAnyRule()
    {
        const std::wstring huge(MaxAskedText + 1, L'x');
        auto text = _type(huge);
        auto needle = _of(Kind::See);
        needle.needle = huge;
        // What was too long to read to the end says nothing about what it does.
        auto action = _of(Kind::Act, L"{\"action\":\"multipleActions\"}");
        action.tooLong = true;

        const std::pair<const wchar_t*, std::function<void(World&)>> rules[] = {
            { L"nothing", [](World&) {} },
            { L"allowed by a setting", [](World& world) {
                 for (const auto kind : { Kind::See, Kind::Type, Kind::Act, Kind::Front })
                 {
                     world.gate.SetKind(kind, Rule::Allow);
                 }
             } },
            { L"typing blocked, actions allowed", [](World& world) {
                 world.gate.SetKind(Kind::Act, Rule::Allow);
                 world.gate.SetKind(Kind::Type, Rule::Block);
             } },
            { L"an allowed program", [](World& world) {
                 const auto id = world.gate.AddProgram(_deck(), std::nullopt, {}, {}, now);
                 for (const auto kind : { Kind::See, Kind::Type, Kind::Act, Kind::Front })
                 {
                     world.gate.SetProgramKind(id, kind, Rule::Allow);
                 }
             } },
            { L"everything allowed", [](World& world) { world.gate.AllowAll(Hour, now); } },
            { L"a blocked program", [](World& world) { world.gate.BlockProgram(_deck(), {}, now); } },
        };
        for (const auto& [name, rule] : rules)
        {
            for (const auto& request : { text, needle, action })
            {
                World world;
                rule(world);
                const auto early = world.gate.Early(_deck(), request, now);
                VERIFY_IS_TRUE(early && early->verdict == Verdict::Refused && early->outcome == Outcome::TooLong, name);
                VERIFY_IS_TRUE(world.gate.Submit(_deck(), request, now, false).outcome == Outcome::TooLong, name);
                VERIFY_IS_TRUE(world.gate.Submit(_deck(), request, now, true).outcome == Outcome::TooLong, name);
                VERIFY_ARE_EQUAL(size_t{ 0 }, world.gate.Questions().size());
            }
        }
    }

    void OutsideControlGateTests::WhatEndsProgramsIsAllowedOnce()
    {
        auto closing = _of(Kind::Act, L"\"closePane\"");
        closing.closes = true;
        World world;
        world.gate.Submit(_deck(), closing, now, false);
        for (const auto answer : { Answer::Always, Answer::AlwaysInThisTab, Answer::OneHour })
        {
            VERIFY_IS_FALSE(world.gate.Questions()[0].Offers(answer));
            VERIFY_IS_FALSE(world.Answer(answer).done);
        }
        VERIFY_IS_TRUE(world.Answer(Answer::AllowOnce).done);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), closing, now, false).verdict == Verdict::Waiting);
        // Nothing with it can be kept either: the button is about all of it.
        world.gate.Submit(_deck(), _type(), now, false);
        VERIFY_IS_FALSE(world.gate.Questions()[0].Offers(Answer::Always));

        // One from before, or written into the file by hand.
        World old;
        old.gate.AddProgram(_deck(), Kind::Act, closing.action, L"Close pane", now);
        VERIFY_IS_TRUE(old.gate.Submit(_deck(), closing, now, false).verdict == Verdict::Waiting);
        // Who may do any action may do this one: that is a row of its own.
        const auto id = old.gate.Programs()[0].id;
        VERIFY_IS_TRUE(old.gate.SetProgramKind(id, Kind::Act, Rule::Allow));
        VERIFY_IS_TRUE(old.gate.Submit(_deck(), closing, now, false).verdict == Verdict::Allowed);

        // Next time: the same tabs and panes, even if the programs in others
        // are called the same.
        World next;
        closing.ends = L"claude";
        closing.closing = L"pane 1 100;tab 1;";
        const auto refused = next.gate.Submit(_deck(), closing, now, true);
        next.gate.Finished(_deck(), closing, refused, false, L"no-answer", now, now);
        VERIFY_IS_TRUE(next.gate.AllowNextTime(next.gate.Activity().front().id, true, now + Hour));
        auto other = closing;
        other.closing = L"pane 2 200;tab 2;";
        VERIFY_IS_TRUE(next.gate.Submit(_deck(), other, now, true).outcome == Outcome::Away);
        VERIFY_IS_TRUE(next.gate.Submit(_deck(), closing, now, true).outcome == Outcome::AllowedNextTime);
    }

    void OutsideControlGateTests::ComingToTheFrontNeedsBoth()
    {
        auto full = _of(Kind::Act, L"\"toggleFullscreen\"");
        full.alsoFront = true;
        World world;
        world.gate.SetKind(Kind::Act, Rule::Allow);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _of(Kind::Act, L"\"newTab\""), now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), full, now, false).verdict == Verdict::Waiting);
        world.gate.SetKind(Kind::Front, Rule::Block);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), full, now, false).outcome == Outcome::RefusedBySetting);
        VERIFY_IS_TRUE(world.gate.Early(_deck(), full, now)->outcome == Outcome::RefusedBySetting);
        world.gate.SetKind(Kind::Front, Rule::Allow);
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), full, now, false).verdict == Verdict::Allowed);

        // Yes to exactly this is a yes to that part of it. A block isn't undone
        // by it.
        World exact;
        exact.gate.Submit(_deck(), full, now, false);
        const auto id = exact.Answer(Answer::Always).program;
        VERIFY_IS_TRUE(exact.gate.Submit(_deck(), full, now, false).verdict == Verdict::Allowed);
        VERIFY_IS_TRUE(exact.gate.SetProgramKind(id, Kind::Front, Rule::Block));
        VERIFY_IS_TRUE(exact.gate.Submit(_deck(), full, now, false).outcome == Outcome::Blocked);

        // One that waits when it is blocked is refused.
        World waiting;
        const auto program = waiting.gate.AddProgram(_deck(), std::nullopt, {}, {}, now);
        waiting.gate.Submit(_deck(), full, now, false);
        VERIFY_IS_TRUE(waiting.gate.SetProgramKind(program, Kind::Front, Rule::Block));
        VERIFY_ARE_EQUAL(size_t{ 0 }, waiting.gate.Questions().size());
    }

    void OutsideControlGateTests::NothingUnseenIsAllowed()
    {
        World world;
        world.gate.Submit(_deck(), _type(), now, false);
        const auto id = world.gate.Questions()[0].id;
        VERIFY_ARE_EQUAL(NotShown, world.gate.Questions()[0].RestsUntil());
        // It waited behind another window for as long as you like.
        for (const auto answer : { Answer::AllowOnce, Answer::Always, Answer::EverythingOneHour })
        {
            VERIFY_IS_FALSE(world.gate.Give(id, 1, answer, now + 30 * Second).done);
        }
        // Nor does a card that shows something else count.
        VERIFY_IS_FALSE(world.gate.Shown(id, 2, now + 30 * Second));
        VERIFY_IS_FALSE(world.gate.Shown(id + 1, 1, now + 30 * Second));
        VERIFY_IS_FALSE(world.gate.Shown(id, 0, now + 30 * Second));
        world.gate.TakeChanges();
        VERIFY_IS_TRUE(world.gate.Shown(id, 1, now + 30 * Second));
        VERIFY_IS_TRUE((world.gate.TakeChanges() & ChangedQuestions) != 0);
        // Drawing it again starts nothing anew, and tells nobody.
        VERIFY_IS_FALSE(world.gate.Shown(id, 1, now + 30 * Second + 100));
        VERIFY_ARE_EQUAL(0u, world.gate.TakeChanges() & ChangedQuestions);
        VERIFY_ARE_EQUAL(now + 30 * Second + RestTime, world.gate.Questions()[0].RestsUntil());
        VERIFY_IS_FALSE(world.gate.Give(id, 1, Answer::AllowOnce, now + 30 * Second + RestTime - 1).done);
        VERIFY_IS_TRUE(world.gate.Give(id, 1, Answer::AllowOnce, now + 30 * Second + RestTime).done);
    }

    void OutsideControlGateTests::OnlyWhatMovesRestsAgain()
    {
        // A script that asks and hangs up again and again can't keep what it is
        // behind from being allowed.
        World world;
        const auto first = world.gate.Submit(_deck(), _type(L"a"), now, false);
        const auto second = world.gate.Submit(_deck(), _type(L"b"), now, false);
        world.gate.Submit(_deck(), _type(L"c"), now, false);
        const auto id = world.gate.Questions()[0].id;
        world.Show(now);
        world.gate.HangUp(second.ask, now + 600);
        const auto& asks = world.gate.Questions()[0].asks;
        VERIFY_ARE_EQUAL(rested, asks[0].RestsUntil());
        VERIFY_ARE_EQUAL(NotShown, asks[1].RestsUntil());
        const auto answered = world.gate.Give(id, world.gate.Questions()[0].revision, Answer::AllowOnce, rested);
        VERIFY_ARE_EQUAL(1u, answered.requests);
        VERIFY_ARE_EQUAL(first.ask, world.told.back().ask);
        VERIFY_ARE_EQUAL(std::wstring{ L"c" }, world.gate.Questions()[0].asks.at(0).request.text);
    }

    void OutsideControlGateTests::APaneGoesByItsOwnNumber()
    {
        // A program can start a pane with the session of another one.
        auto text = _type(L"git status");
        text.pane = 5;
        auto enter = _type(L"\r");
        enter.pane = 6;
        World world;
        world.gate.Submit(_shell(), text, now, false);
        world.Answer(Answer::AllowOnce);
        world.gate.Finished(_shell(), text, world.told.back(), true, L"ok", now, rested);
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), enter, rested, false).verdict == Verdict::Waiting);
        enter.pane = 5;
        VERIFY_IS_TRUE(world.gate.Submit(_shell(), enter, rested, false).outcome == Outcome::EnterFollowed);

        // Text that brings its own Enter has none to come.
        for (const auto ending : { L"dir\r", L"dir\n", L"dir\r\n", L"\r" })
        {
            text.text = ending;
            VERIFY_IS_FALSE(Gate::CoversEnter(text));
            World own;
            own.gate.Submit(_shell(), text, now, false);
            own.Answer(Answer::AllowOnce);
            own.gate.Finished(_shell(), text, own.told.back(), true, L"ok", now, rested);
            VERIFY_IS_TRUE(own.gate.Submit(_shell(), enter, rested, false).verdict == Verdict::Waiting);
        }
        VERIFY_IS_FALSE(Gate::CoversEnter(_of(Kind::Act, L"\"newTab\"")));

        World next;
        text.text = L"dir";
        const auto refused = next.gate.Submit(_shell(), text, now, true);
        next.gate.Finished(_shell(), text, refused, false, L"no-answer", now, now);
        VERIFY_IS_TRUE(next.gate.AllowNextTime(next.gate.Activity().front().id, true, now + Hour));
        text.pane = 6;
        VERIFY_IS_TRUE(next.gate.Submit(_shell(), text, now, true).outcome == Outcome::Away);
        text.pane = 5;
        VERIFY_IS_TRUE(next.gate.Submit(_shell(), text, now, true).outcome == Outcome::AllowedNextTime);
    }

    void OutsideControlGateTests::ProgramsKeepTheirNumbers()
    {
        World world;
        const auto deck = world.gate.AddProgram(_deck(), std::nullopt, {}, {}, now);
        // What another Mullion saved: it gave this number to something else.
        World other;
        const auto theirs = other.gate.AddProgram(_unsigned(), std::nullopt, {}, {}, now);
        other.gate.AddProgram(_deck(), Kind::Type, {}, {}, now);
        VERIFY_ARE_EQUAL(deck, theirs);
        world.gate.Load(other.gate.Export());
        VERIFY_ARE_EQUAL(size_t{ 2 }, world.gate.Programs().size());
        for (const auto& program : world.gate.Programs())
        {
            VERIFY_ARE_EQUAL(program.publisher == L"Example Corp", program.id == deck);
        }
        // The row on the settings page is still about the same program.
        VERIFY_IS_TRUE(world.gate.SetProgramKind(deck, Kind::Type, Rule::Block));
        VERIFY_IS_TRUE(world.gate.Submit(_deck(), _type(), now, false).outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(world.gate.Submit(_unsigned(), _type(), now, false).verdict == Verdict::Waiting);
        const auto after = world.gate.AddProgram([] { auto one = _deck(); one.path = L"C:\\new.exe"; return one; }(), std::nullopt, {}, {}, now);
        for (const auto& program : world.gate.Programs())
        {
            VERIFY_ARE_EQUAL(program.path == L"C:\\new.exe", program.id == after);
        }
    }

    void OutsideControlGateTests::UndoEndsWithAnyOtherChange()
    {
        // Each of these changes the programs after the answer.
        const std::pair<const wchar_t*, std::function<void(World&)>> changes[] = {
            { L"the tab of a permission closes", [](World& world) { world.gate.TabClosed(1, rested); } },
            { L"an hour is over", [](World& world) { world.gate.Tick(rested + 2 * Hour); } },
            { L"another Mullion saved something", [](World& world) { world.gate.Load(world.gate.Export()); } },
        };
        for (const auto& [name, change] : changes)
        {
            World world;
            world.gate.Submit(_deck(), _type(), now, false);
            world.Answer(Answer::AlwaysInThisTab);
            world.gate.Submit(_unsigned(), _type(L"x", 1), now, false);
            world.Answer(Answer::OneHour);
            world.gate.Submit(_shell(), _type(L"x", 2), now, false);
            const auto undo = world.Answer(Answer::Block).undo;
            VERIFY_ARE_NOT_EQUAL(uint64_t{ 0 }, undo);
            // The button is there as long as it works, and is told when to go.
            VERIFY_IS_TRUE(world.gate.CanTakeBack(undo), name);
            world.gate.TakeChanges();
            change(world);
            VERIFY_IS_FALSE(world.gate.CanTakeBack(undo), name);
            VERIFY_IS_TRUE((world.gate.TakeChanges() & ChangedUndo) != 0, name);
            VERIFY_IS_FALSE(world.gate.TakeBack(undo), name);
        }

        World world;
        VERIFY_IS_FALSE(world.gate.CanTakeBack(0));
        world.gate.Submit(_deck(), _type(), now, false);
        const auto first = world.Answer(Answer::Always).undo;
        VERIFY_ARE_EQUAL(0u, world.gate.TakeChanges() & ChangedUndo);
        // What saves nothing leaves the answer before it alone.
        world.gate.Submit(_unsigned(), _type(L"x", 1), now, false);
        world.Answer(Answer::RefuseOnce);
        VERIFY_IS_TRUE(world.gate.CanTakeBack(first));
        VERIFY_ARE_EQUAL(0u, world.gate.TakeChanges() & ChangedUndo);
        // The next one that saves something takes its place.
        world.gate.Submit(_unsigned(), _type(L"x", 1), now, false);
        const auto second = world.Answer(Answer::OneHour).undo;
        VERIFY_IS_FALSE(world.gate.CanTakeBack(first));
        VERIFY_IS_TRUE(world.gate.CanTakeBack(second));
        VERIFY_IS_TRUE((world.gate.TakeChanges() & ChangedUndo) != 0);
        VERIFY_IS_TRUE(world.gate.TakeBack(second));
        VERIFY_IS_FALSE(world.gate.CanTakeBack(second));
        VERIFY_IS_TRUE((world.gate.TakeChanges() & ChangedUndo) != 0);
        VERIFY_IS_FALSE(world.gate.CanTakeBack(0));
    }
}
