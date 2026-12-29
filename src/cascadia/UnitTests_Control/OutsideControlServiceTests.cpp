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
        TEST_METHOD(ABrokenFileAsksForEverythingAndStaysSo);
        TEST_METHOD(ADeletedFileUnblocksNobody);
        TEST_METHOD(AFileInUseIsNotWrittenOver);
        TEST_METHOD(ManyThreads);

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
                std::filesystem::remove_all(folder, ignored);
            }

            std::unique_ptr<Service> Make()
            {
                Service::World world;
                world.now = [this]() { return time.load(); };
                world.away = [this]() { return away.load(); };
                world.untilMidnight = []() { return Hour; };
                return std::make_unique<Service>(File(), [this](uint32_t what) { changes |= what; }, std::move(world));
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

        static Answered _answer(Service& service, Answer answer)
        {
            const auto [id, revision] = service.Look([](const Gate& gate) { return std::pair{ gate.Questions().at(0).id, gate.Questions().at(0).revision }; });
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
            fixture.time += RestTime;
            _answer(*service, Answer::AllowOnce);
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
        fixture.time += RestTime;
        _answer(*service, Answer::RefuseOnce);
        VERIFY_ARE_EQUAL(std::string{ "denied" }, Service::ReplyTo(*ticket).error);

        ticket = service->Submit(_deck(), _type());
        fixture.time += RestTime;
        _answer(*service, Answer::Block);
        VERIFY_ARE_EQUAL(std::string{ "This program is blocked in Mullion." }, Service::ReplyTo(*ticket).message);
        VERIFY_ARE_EQUAL(std::string{ "blocked" }, Service::ReplyTo(*service->Submit(_deck(), _type())).error);
    }

    void OutsideControlServiceTests::AnswersOutliveTheProcess()
    {
        Fixture fixture;
        {
            const auto service = fixture.Make();
            const auto ticket = service->Submit(_deck(), _type());
            fixture.time += RestTime;
            VERIFY_IS_TRUE(_answer(*service, Answer::Always).done);
            service->AllowAll(60);
        }
        const auto service = fixture.Make();
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->Result().outcome == Outcome::AlwaysAllowed);
        VERIFY_ARE_EQUAL(Time{ 0 }, service->Look([](const Gate& gate) { return gate.AllowAllUntil(); }));
        VERIFY_IS_TRUE(service->Forget(service->Look([](const Gate& gate) { return gate.Programs().at(0).id; })));
        VERIFY_IS_FALSE(fixture.Make()->Submit(_deck(), _type())->IsDecided());
    }

    void OutsideControlServiceTests::TwoMullionsShareAFile()
    {
        Fixture fixture;
        const auto one = fixture.Make();
        const auto two = fixture.Make();
        one->Submit(_deck(), _type());
        fixture.time += RestTime;
        _answer(*one, Answer::Block);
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
        fixture.time += RestTime;
        _answer(*service, Answer::Always);
        VERIFY_IS_TRUE(service->Submit(_deck(), _type())->IsDecided());
        fixture.Write("x");
        VERIFY_IS_FALSE(service->Submit(_deck(), _type())->IsDecided());
    }

    void OutsideControlServiceTests::ADeletedFileUnblocksNobody()
    {
        Fixture fixture;
        const auto service = fixture.Make();
        service->Submit(_deck(), _type());
        fixture.time += RestTime;
        _answer(*service, Answer::Block);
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
            fixture.time += RestTime;
            _answer(*service, Answer::Block);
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
}
