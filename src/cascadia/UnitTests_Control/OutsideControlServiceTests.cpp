// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlService.h"

#include <thread>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // The rules with their file and their waiting: what the pipe's threads and
    // the windows use, with a clock and a person of its own.
    class OutsideControlServiceTests
    {
        BEGIN_TEST_CLASS(OutsideControlServiceTests)
        END_TEST_CLASS()

        TEST_METHOD(AnswersReachWhoeverWaits);
        TEST_METHOD(RepliesSayWhatHappened);
        TEST_METHOD(AnswersOutliveTheProcess);
        TEST_METHOD(TwoMullionsShareAFile);
        TEST_METHOD(TheSettingsAreAnotherProcess);
        TEST_METHOD(ABrokenFileAsksForEverythingAndStaysSo);
        TEST_METHOD(ADeletedFileUnblocksNobody);
        TEST_METHOD(AFileInUseIsNotWrittenOver);
        TEST_METHOD(ManyThreads);
        TEST_METHOD(ASaveThatFailsIsReportedAndTriedAgain);
        TEST_METHOD(WhatCouldNotBeSavedHoldsAnyway);
        TEST_METHOD(EarlyAnswersTakeNoTurn);
        TEST_METHOD(APathInTheLogIsNotTouchedOffThisPc);
        TEST_METHOD(ABlockedProgramKeepsNobodyBusy);
        TEST_METHOD(WhatEndsProgramsIsNotKeptFromTheList);

    private:
        struct Fixture
        {
            Fixture() :
                folder{ std::filesystem::temp_directory_path() / (L"outside-control-service-" + std::to_wstring(GetCurrentProcessId())) }
            {
                std::filesystem::remove_all(folder);
                std::filesystem::create_directories(folder);
            }
            ~Fixture()
            {
                std::error_code ignored;
                Lock(false);
                std::filesystem::remove_all(folder, ignored);
            }

            // Whether the file can be written, by anybody.
            void Lock(bool locked) const
            {
                SetFileAttributesW(File().c_str(), locked ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL);
            }

            std::unique_ptr<Service> Make(uint32_t retry = 60000)
            {
                Service::World world;
                world.retryMilliseconds = retry;
                world.tellMilliseconds = tell;
                world.now = [this]() { return time.load(); };
                world.away = [this]() { return away.load(); };
                world.untilMidnight = []() { return Hour; };
                return std::make_unique<Service>(File(), [this](uint32_t what) { changes |= what; told++; }, std::move(world));
            }

            std::string Read() const
            {
                std::string text;
                const auto file = CreateFileW(File().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
                text.resize(GetFileSize(file, nullptr));
                DWORD read = 0;
                ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr);
                CloseHandle(file);
                return text;
            }

            std::filesystem::path File() const { return folder / L"outside-control.json"; }

            void Write(std::string_view text) const
            {
                const auto file = CreateFileW(File().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                DWORD written = 0;
                WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
                CloseHandle(file);
            }

            std::filesystem::path folder;
            std::atomic<Time> time{ 1'800'000'000'000 };
            std::atomic<bool> away{ false };
            std::atomic<uint32_t> changes{ 0 };
            std::atomic<uint32_t> told{ 0 };
            uint32_t tell{ 1000 };
        };

        static Client _deck()
        {
            Client client;
            client.host = Host::None;
            client.path = L"C:\\Deck.exe";
            client.publisher = L"Example Corp";
            client.pid = 1;
            client.started = 1;
            return client;
        }

        static Request _type()
        {
            Request request;
            request.op = L"send-input";
            request.text = L"dir";
            request.tab = 1;
            request.session = L"s";
            request.caller = L"Deck";
            return request;
        }

        // Shows it, waits as long as it has to rest, and answers.
        static Answered _answer(Fixture& fixture, Service& service, Answer answer)
        {
            const auto [id, revision] = service.Look([](const Gate& gate) { return std::pair{ gate.Questions().at(0).id, gate.Questions().at(0).revision }; });
            service.Shown(id, revision);
            fixture.time += RestTime;
            return service.Give(id, revision, answer);
        }
    };

    void OutsideControlServiceTests::AnswersReachWhoeverWaits()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        const auto ticket = service->Submit(_deck(), _type());
        VERIFY_IS_FALSE(ticket->IsDecided());
        VERIFY_IS_TRUE((fixture.changes & ChangedQuestions) != 0);
        std::thread person{ [&]() {
            Sleep(20);
            _answer(fixture, *service, Answer::AllowOnce);
        } };
        VERIFY_ARE_EQUAL(static_cast<DWORD>(WAIT_OBJECT_0), WaitForSingleObject(ticket->Event(), 5000));
        person.join();
        VERIFY_IS_TRUE(ticket->Result().verdict == Verdict::Allowed);
        service->Completed(*ticket, true, L"ok");
        VERIFY_ARE_EQUAL(size_t{ 1 }, service->Look([](const Gate& gate) { return gate.Activity().size(); }));
        VERIFY_ARE_EQUAL(RestTime, service->Look([](const Gate& gate) { return gate.Activity().front().waited; }));

        const auto gone = service->Submit(_deck(), _type());
        service->HangUp(gone);
        VERIFY_IS_TRUE(gone->IsDecided() && gone->Result().outcome == Outcome::HungUp);
        service->HangUp(gone);

        // Somebody goes to the tab while it asks for it.
        auto front = _type();
        front.kind = Kind::Front;
        front.op = L"focus-pane";
        front.text.clear();
        front.pane = 7;
        const auto there = service->Submit(_deck(), front);
        VERIFY_IS_TRUE(!there->IsDecided() && service->WaitsForFront());
        service->NowInFront(7, 1);
        VERIFY_ARE_EQUAL(static_cast<DWORD>(WAIT_OBJECT_0), WaitForSingleObject(there->Event(), 0));
        VERIFY_IS_TRUE(there->Result().verdict == Verdict::Allowed && there->Result().outcome == Outcome::AlreadyInFront);
        VERIFY_IS_FALSE(service->WaitsForFront());
    }

    void OutsideControlServiceTests::RepliesSayWhatHappened()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        service->SetNoAnswerSeconds(30);
        auto ticket = service->Submit(_deck(), _type());
        VERIFY_ARE_EQUAL(30 * Second, service->Tick());
        fixture.time += 30 * Second;
        VERIFY_ARE_EQUAL(Time{ -1 }, service->Tick());
        VERIFY_ARE_EQUAL(std::string{ "no-answer" }, Service::ReplyTo(*ticket).error);
        VERIFY_ARE_EQUAL(std::string{ "Nobody answered within 30 seconds." }, Service::ReplyTo(*ticket).message);

        fixture.away = true;
        ticket = service->Submit(_deck(), _type());
        VERIFY_ARE_EQUAL(std::string{ "Nobody is at the PC." }, Service::ReplyTo(*ticket).message);
        fixture.away = false;

        ticket = service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::RefuseOnce);
        VERIFY_ARE_EQUAL(std::string{ "denied" }, Service::ReplyTo(*ticket).error);

        ticket = service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::Block);
        VERIFY_ARE_EQUAL(std::string{ "This program is blocked in Mullion." }, Service::ReplyTo(*ticket).message);
        VERIFY_ARE_EQUAL(std::string{ "blocked" }, Service::ReplyTo(*service->Submit(_deck(), _type())).error);
    }

    void OutsideControlServiceTests::AnswersOutliveTheProcess()
    {
        Fixture fixture;
        {
            const auto service = fixture.Make();
            const auto ticket = service->Submit(_deck(), _type());
            VERIFY_IS_TRUE(_answer(fixture, *service, Answer::Always).done);
            service->AllowAll(60);
        }
        const auto service = fixture.Make();
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->Result().outcome == Outcome::AlwaysAllowed);
        VERIFY_ARE_EQUAL(Time{ 0 }, service->Look([](const Gate& gate) { return gate.AllowAllUntil(); }));
        VERIFY_IS_TRUE(service->Forget(service->Look([](const Gate& gate) { return gate.Programs().at(0).id; })));
        VERIFY_IS_FALSE(fixture.Make()->Submit(_deck(), _type())->IsDecided());
    }

    void OutsideControlServiceTests::TheSettingsAreAnotherProcess()
    {
        Fixture fixture;
        const auto terminals = fixture.Make();
        const auto settings = fixture.Make();
        const auto ticket = terminals->Submit(_deck(), _type());
        VERIFY_IS_TRUE(_answer(fixture, *terminals, Answer::AlwaysInThisTab).done);
        terminals->Completed(*ticket, true, L"ok");
        terminals->AllowAll(60);

        // None of this is in the file.
        const auto shared = ReadShared(WriteShared(terminals->Share()));
        VERIFY_IS_TRUE(shared.has_value());
        settings->Show(*shared);
        const auto here = terminals->Look([](const Gate& gate) { return gate.Programs(); });
        const auto there = settings->Look([](const Gate& gate) { return gate.Programs(); });
        VERIFY_ARE_EQUAL(size_t{ 1 }, here.size());
        VERIFY_ARE_EQUAL(size_t{ 1 }, there.size());
        VERIFY_IS_TRUE(there[0].temporary && there[0].id == here[0].id && there[0].tie == here[0].tie && there[0].path == here[0].path);
        VERIFY_IS_TRUE(there[0].grants == here[0].grants && there[0].kinds == here[0].kinds && there[0].until == here[0].until);
        VERIFY_ARE_EQUAL(fixture.time.load() + Hour, settings->Look([](const Gate& gate) { return gate.AllowAllUntil(); }));
        VERIFY_ARE_EQUAL(size_t{ 1 }, settings->Look([](const Gate& gate) { return gate.Activity().size(); }));
        VERIFY_IS_TRUE(settings->Look([](const Gate& gate) { return gate.Activity().front().client.IsOwnProgram(); }));

        // What is pressed there has to end it here.
        const auto like = settings->Look([&](const Gate& gate) { return gate.TemporaryLike(there[0].id); });
        VERIFY_ARE_EQUAL(size_t{ 1 }, like.size());
        Wish forget;
        forget.what = Wish::What::Forget;
        forget.program = like[0];
        terminals->Fulfil(*ReadWish(WriteWish(forget)));
        Wish stop;
        stop.what = Wish::What::StopAllowAll;
        terminals->Fulfil(*ReadWish(WriteWish(stop)));
        VERIFY_IS_TRUE(terminals->Look([](const Gate& gate) { return gate.Programs().empty(); }));
        VERIFY_IS_FALSE(terminals->Submit(_deck(), _type())->IsDecided());

        // The rest is, and only has to be read. Nothing is told that isn't new, or the two would
        // never stop.
        settings->SetKind(Kind::Type, Rule::Block);
        terminals->Fulfil(*ReadWish("{}"));
        VERIFY_IS_TRUE(terminals->Look([](const Gate& gate) { return gate.GetSettings().kinds[Gate::Index(Kind::Type)] == Rule::Block; }));
        fixture.changes = 0;
        terminals->Fulfil(*ReadWish("{}"));
        VERIFY_ARE_EQUAL(0u, fixture.changes.load());

        VERIFY_IS_FALSE(ReadShared("{}").has_value());
        VERIFY_IS_FALSE(ReadShared("").has_value());
        VERIFY_IS_FALSE(ReadWish("[]").has_value());
        VERIFY_IS_FALSE(ReadWish("{\"what\":9}").has_value());
    }

    void OutsideControlServiceTests::TwoMullionsShareAFile()
    {
        Fixture fixture;
        const auto one = fixture.Make();
        const auto two = fixture.Make();
        one->Submit(_deck(), _type());
        _answer(fixture, *one, Answer::Block);
        // Blocked here, blocked there, at the next request.
        VERIFY_IS_TRUE(two->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);
        two->SetKind(Kind::See, Rule::Ask);
        VERIFY_IS_TRUE(one->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(one->Look([](const Gate& gate) { return gate.GetSettings().kinds[0]; }) == Rule::Ask);
        VERIFY_ARE_EQUAL(size_t{ 1 }, two->Look([](const Gate& gate) { return gate.Programs().size(); }));
    }

    void OutsideControlServiceTests::ABrokenFileAsksForEverythingAndStaysSo()
    {
        Fixture fixture;
        fixture.Write("{ \"version\": 1, \"may\": { \"type\": \"allow\" } }");
        auto see = _type();
        see.kind = Kind::See;
        {
            const auto service = fixture.Make();
            VERIFY_IS_FALSE(service->Submit(_deck(), _type())->IsDecided());
            VERIFY_IS_FALSE(service->Submit(_deck(), see)->IsDecided());
            VERIFY_IS_TRUE(std::filesystem::exists(service->BrokenFile()));
            VERIFY_IS_FALSE(service->WantsFirstStart());
        }
        VERIFY_IS_FALSE(fixture.Make()->Submit(_deck(), see)->IsDecided());

        // Broken while it runs, with an answer saved before.
        const auto service = fixture.Make();
        service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::Always);
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->IsDecided());
        fixture.Write("x");
        VERIFY_IS_FALSE(service->Submit(_deck(), _type())->IsDecided());
    }

    void OutsideControlServiceTests::ADeletedFileUnblocksNobody()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::Block);
        DeleteFileW(fixture.File().c_str());
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);
        VERIFY_IS_TRUE(std::filesystem::exists(fixture.File()));
    }

    void OutsideControlServiceTests::AFileInUseIsNotWrittenOver()
    {
        Fixture fixture;
        {
            const auto service = fixture.Make();
            service->Submit(_deck(), _type());
            _answer(fixture, *service, Answer::Block);
        }
        const auto held = CreateFileW(fixture.File().c_str(), GENERIC_READ, FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        const auto service = fixture.Make();
        auto see = _type();
        see.kind = Kind::See;
        VERIFY_IS_FALSE(service->Submit(_deck(), see)->IsDecided());
        service->SetKind(Kind::Type, Rule::Allow);
        CloseHandle(held);
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);
    }

    void OutsideControlServiceTests::ManyThreads()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        std::atomic<int> decided{ 0 };
        std::vector<std::thread> threads;
        for (uint32_t i = 0; i < 12; i++)
        {
            threads.emplace_back([&, i]() {
                for (auto round = 0; round < 40; round++)
                {
                    auto client = _deck();
                    client.path = L"C:\\" + std::to_wstring(i % 4) + L".exe";
                    const auto ticket = service->Submit(client, _type());
                    if (round % 3 == 0)
                    {
                        service->HangUp(ticket);
                    }
                    while (WaitForSingleObject(ticket->Event(), 1) != WAIT_OBJECT_0)
                    {
                        service->Tick();
                    }
                    service->Completed(*ticket, false, L"x");
                    decided++;
                }
            });
        }
        std::thread clock{ [&]() {
            while (decided < 12 * 40)
            {
                fixture.time += Second;
                service->Look([](const Gate& gate) { return gate.Questions().size(); });
                Sleep(0);
            }
        } };
        for (auto& thread : threads)
        {
            thread.join();
        }
        clock.join();
        VERIFY_ARE_EQUAL(12 * 40, decided.load());
        VERIFY_ARE_EQUAL(size_t{ 0 }, service->Look([](const Gate& gate) { return gate.Questions().size(); }));
    }

    void OutsideControlServiceTests::ASaveThatFailsIsReportedAndTriedAgain()
    {
        Fixture fixture;
        const auto service = fixture.Make(50);
        uint64_t id = 0;
        service->AddKey(L"deploy", id);
        VERIFY_ARE_EQUAL(0u, service->SaveError());

        fixture.Lock(true);
        fixture.changes = 0;
        VERIFY_IS_TRUE(service->Forget(id));
        VERIFY_ARE_NOT_EQUAL(0u, service->SaveError());
        VERIFY_IS_TRUE((fixture.changes & ChangedSettings) != 0);
        VERIFY_IS_TRUE(fixture.Read().find("deploy") != std::string::npos);

        // Nobody has to do anything for it to be saved after all.
        fixture.changes = 0;
        fixture.Lock(false);
        for (auto i = 0; i < 100 && service->SaveError() != 0; i++)
        {
            Sleep(50);
        }
        VERIFY_ARE_EQUAL(0u, service->SaveError());
        VERIFY_IS_TRUE((fixture.changes & ChangedSettings) != 0);
        VERIFY_IS_TRUE(fixture.Read().find("deploy") == std::string::npos);
    }

    void OutsideControlServiceTests::WhatCouldNotBeSavedHoldsAnyway()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        uint64_t id = 0;
        auto request = _type();
        request.key = service->AddKey(L"deploy", id);
        service->SetProgramKind(id, Kind::Type, Rule::Allow);
        Client shell;
        shell.host = Host::PowerShell;
        shell.path = L"C:\\pwsh.exe";
        shell.pid = 2;
        shell.started = 2;
        VERIFY_IS_TRUE(service->Submit(shell, request)->Result().outcome == Outcome::AlwaysAllowed);
        const auto withKey = fixture.Read();

        fixture.Lock(true);
        VERIFY_IS_TRUE(service->Forget(id));
        service->Submit(_deck(), _type());
        VERIFY_IS_TRUE(_answer(fixture, *service, Answer::Block).done);
        VERIFY_ARE_NOT_EQUAL(0u, service->SaveError());

        // Somebody writes the file with the key in it once more, which used to
        // bring the key back and lift the block.
        fixture.Lock(false);
        fixture.Write(withKey + " ");
        VERIFY_IS_FALSE(service->Submit(shell, request)->IsDecided());
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);

        service->Flush();
        VERIFY_ARE_EQUAL(0u, service->SaveError());
        const auto next = fixture.Make();
        VERIFY_IS_FALSE(next->Submit(shell, request)->IsDecided());
        VERIFY_IS_TRUE(next->Submit(_deck(), _type())->Result().outcome == Outcome::Blocked);
    }

    void OutsideControlServiceTests::EarlyAnswersTakeNoTurn()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        VERIFY_IS_NULL(service->SubmitEarly(_deck(), _type()).get());
        auto large = _type();
        large.text.assign(MaxAskedText + 1, L'x');
        const auto ticket = service->SubmitEarly(_deck(), large);
        VERIFY_IS_TRUE(ticket && ticket->IsDecided());
        VERIFY_ARE_EQUAL(std::string{ "denied" }, Service::ReplyTo(*ticket).error);
        service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::Block);
        VERIFY_ARE_EQUAL(std::string{ "blocked" }, Service::ReplyTo(*service->SubmitEarly(_deck(), _type())).error);
    }

    void OutsideControlServiceTests::APathInTheLogIsNotTouchedOffThisPc()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        // This PC by the name of its own share: it can be opened, and isn't.
        wchar_t system[MAX_PATH]{};
        GetSystemDirectoryW(system, ARRAYSIZE(system));
        const auto here = std::wstring{ system } + L"\\where.exe";
        const auto share = L"\\\\localhost\\" + here.substr(0, 1) + L"$" + here.substr(2);
        service->OfferFirstStart({ { fixture.time, here, L"a", {}, Kind::Type, {}, {} }, { fixture.time, share, L"b", {}, Kind::Type, {}, {} }, { fixture.time, share, L"b", {}, Kind::Type, {}, {} } });
        const auto candidates = service->Look([](const Gate& gate) { return gate.FirstStart(); });
        VERIFY_ARE_EQUAL(size_t{ 2 }, candidates.size());
        for (const auto& candidate : candidates)
        {
            const auto isHere = details::SameNoCase(candidate.client.path, here);
            VERIFY_ARE_EQUAL(isHere, candidate.canKeep);
            VERIFY_ARE_EQUAL(isHere, candidate.client.host == Host::None);
        }
    }

    void OutsideControlServiceTests::ABlockedProgramKeepsNobodyBusy()
    {
        Fixture fixture;
        fixture.tell = 300;
        const auto service = fixture.Make();
        service->Submit(_deck(), _type());
        _answer(fixture, *service, Answer::Block);
        Sleep(400);
        fixture.told = 0;
        const auto before = GetTickCount64();
        for (auto i = 0; i < 500; i++)
        {
            const auto ticket = service->SubmitEarly(_deck(), _type());
            VERIFY_IS_TRUE(ticket && ticket->Result().outcome == Outcome::Blocked);
            service->Completed(*ticket, false, L"denied");
        }
        const auto rounds = static_cast<uint32_t>((GetTickCount64() - before) / 300);
        VERIFY_IS_TRUE(fixture.told <= rounds + 2);
        // What was held back is told, and soon.
        fixture.changes = 0;
        service->Completed(*service->SubmitEarly(_deck(), _type()), false, L"denied");
        for (auto i = 0; i < 100 && fixture.changes == 0; i++)
        {
            Sleep(20);
        }
        VERIFY_ARE_EQUAL(static_cast<uint32_t>(ChangedActivity), fixture.changes.load());

        // A question never waits for that.
        service->Completed(*service->SubmitEarly(_deck(), _type()), false, L"denied");
        fixture.changes = 0;
        auto other = _deck();
        other.path = L"C:\\Other.exe";
        service->Submit(other, _type());
        VERIFY_IS_TRUE((fixture.changes & ChangedQuestions) != 0);
    }

    void OutsideControlServiceTests::WhatEndsProgramsIsNotKeptFromTheList()
    {
        Fixture fixture;
        fixture.away = true;
        const auto service = fixture.Make();
        auto request = _type();
        request.kind = Kind::Act;
        request.op = L"run-action";
        request.text.clear();
        request.action = L"\"closePane\"";
        request.closes = true;
        service->Completed(*service->Submit(_deck(), request), false, L"no-answer");
        const auto newest = [&]() { return service->Look([](const Gate& gate) { return gate.Activity().front().id; }); };
        VERIFY_ARE_EQUAL(uint64_t{ 0 }, service->AllowLike(newest()));
        request.action = L"\"newTab\"";
        request.closes = false;
        service->Completed(*service->Submit(_deck(), request), false, L"no-answer");
        VERIFY_ARE_NOT_EQUAL(uint64_t{ 0 }, service->AllowLike(newest()));
        VERIFY_ARE_EQUAL(size_t{ 1 }, service->Look([](const Gate& gate) { return gate.Programs().size(); }));
    }
}
