// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/KeeperRules.h"
#include "../inc/KeptScreen.h"
#include "../inc/LeaveOut.h"
#include "../inc/RunRecord.h"
#include "../inc/SettingsMessage.h"

using namespace WEX::TestExecution;
using namespace Mullion;

namespace ControlUnitTests
{
    class CrashRecoveryTests
    {
        BEGIN_TEST_CLASS(CrashRecoveryTests)
        END_TEST_CLASS()

        using Rows = std::vector<std::wstring_view>;

        TEST_METHOD(ScreenThatDidNotChangeIsNotRepeated)
        {
            const Rows saved{ L"one", L"two", L"", L"PS C:\\>" };
            VERIFY_ARE_EQUAL(size_t{ 4 }, KeptScreen::FindOverlap(saved, saved));
            VERIFY_ARE_EQUAL(size_t{ 3 }, KeptScreen::FindOverlap(saved, { L"two   ", L"", L"PS C:\\>" }));
            VERIFY_ARE_EQUAL(size_t{ 1 }, KeptScreen::FindOverlap(saved, { L"PS C:\\>" }));
        }

        TEST_METHOD(ScreenThatHasMovedOnContinuesTheText)
        {
            const Rows saved{ L"1", L"2", L"3", L"4" };
            VERIFY_ARE_EQUAL(size_t{ 2 }, KeptScreen::FindOverlap(saved, { L"3", L"4", L"5", L"6" }));
            // Nothing in common: all of it is new.
            VERIFY_ARE_EQUAL(size_t{ 0 }, KeptScreen::FindOverlap(saved, { L"7", L"8", L"9" }));
            VERIFY_ARE_EQUAL(size_t{ 0 }, KeptScreen::FindOverlap({}, { L"7" }));
            VERIFY_ARE_EQUAL(size_t{ 0 }, KeptScreen::FindOverlap(saved, {}));
        }

        TEST_METHOD(RowsMayHaveChangedSince)
        {
            // A program that draws at the bottom of the main screen.
            const Rows saved{ L"old", L"title", L"text", L"more text", L"working 10s", L"> " };
            VERIFY_ARE_EQUAL(size_t{ 5 }, KeptScreen::FindOverlap(saved, { L"title", L"text", L"more text", L"working 12s", L"> hello" }));
            // A cleared screen has nothing to do with the text above, even if one row is the same.
            VERIFY_ARE_EQUAL(size_t{ 0 }, KeptScreen::FindOverlap({ L"a", L"b", L"c", L"d" }, { L"x", L"b", L"y", L"z" }));
            // It had more rows than now.
            VERIFY_ARE_EQUAL(size_t{ 4 }, KeptScreen::FindOverlap({ L"0", L"a", L"b", L"c", L"d" }, { L"a", L"b" }));
        }

        TEST_METHOD(SettingsAndTerminalsUnderstandEachOther)
        {
            const SettingsProcess::Message sent{
                .kind = SettingsProcess::Kind::Show,
                .on = true,
                .index = -1,
                .window = 0x00000001'00020304,
                .page = L"linkRule",
                .argument = L"Tickets \x2014 {\"a\":\"b\n\"}",
            };
            const auto text = SettingsProcess::Serialize(sent);
            const auto received = SettingsProcess::Parse(text);
            VERIFY_IS_TRUE(received.has_value());
            VERIFY_IS_TRUE(received->kind == sent.kind);
            VERIFY_ARE_EQUAL(sent.on, received->on);
            VERIFY_ARE_EQUAL(sent.index, received->index);
            VERIFY_ARE_EQUAL(sent.window, received->window);
            VERIFY_ARE_EQUAL(sent.page, received->page);
            VERIFY_ARE_EQUAL(sent.argument, received->argument);

            // A newer build may have more to say, but not less.
            VERIFY_IS_TRUE(SettingsProcess::Parse(text + std::wstring(L"more\0", 5)).has_value());
            VERIFY_IS_FALSE(SettingsProcess::Parse(std::wstring_view{ text }.substr(0, text.size() - 1)).has_value());
            VERIFY_IS_FALSE(SettingsProcess::Parse({}).has_value());
            auto unknown = text;
            unknown.replace(0, 1, L"99");
            VERIFY_IS_FALSE(SettingsProcess::Parse(unknown).has_value());

            // It can't bring a field of its own.
            auto sly = sent;
            sly.page = std::wstring(L"a\0b", 3);
            VERIFY_ARE_EQUAL(std::wstring{ L"a" }, SettingsProcess::Parse(SettingsProcess::Serialize(sly))->page);
        }

        TEST_METHOD(SettingsOutliveACrashOnly)
        {
            VERIFY_IS_TRUE(SettingsProcess::WhenTerminalsEnd(true, true) == SettingsProcess::Then::Ask);
            VERIFY_IS_TRUE(SettingsProcess::WhenTerminalsEnd(false, true) == SettingsProcess::Then::Stay);
            // Nobody has seen them, and the next Mullion starts its own.
            VERIFY_IS_TRUE(SettingsProcess::WhenTerminalsEnd(true, false) == SettingsProcess::Then::Leave);
            VERIFY_IS_TRUE(SettingsProcess::WhenTerminalsEnd(false, false) == SettingsProcess::Then::Leave);

            VERIFY_IS_TRUE(SettingsProcess::KeepsReady(true, false, false));
            VERIFY_IS_TRUE(SettingsProcess::KeepsReady(true, true, true));
            VERIFY_IS_FALSE(SettingsProcess::KeepsReady(true, true, false));
            VERIFY_IS_FALSE(SettingsProcess::KeepsReady(false, false, true));
        }

        TEST_METHOD(EmptyRowsAreNoReasonToMatch)
        {
            VERIFY_ARE_EQUAL(size_t{ 0 }, KeptScreen::FindOverlap({ L"a", L"", L"", L"b" }, { L"", L"", L"c" }));
        }

        TEST_METHOD(SplitsTheOutputAtTheScreen)
        {
            std::string output{ "1mhalf a sequence, and a line\r\n" };
            output.append(KeptScreen::Begin).append("one\x1ftwo  \x1f\x1f").append(KeptScreen::EndOfRows);
            output.append("\x1b[H\x1b[Jone\r\ntwo").append(KeptScreen::End).append("three");

            const auto parts = KeptScreen::Split(output);
            VERIFY_IS_TRUE(parts.found);
            VERIFY_IS_TRUE(parts.rows == "one\x1ftwo  \x1f\x1f");
            VERIFY_IS_TRUE(parts.screen.starts_with("\x1b[H"));
            VERIFY_IS_TRUE(parts.screen.ends_with("three"));

            const auto rows = KeptScreen::SplitRows(L"one\x1ftwo  \x1f\x1f");
            VERIFY_ARE_EQUAL(size_t{ 2 }, rows.size());
            VERIFY_IS_TRUE(rows[1] == L"two");

            // A session that was handed over the normal way has none.
            VERIFY_IS_FALSE(KeptScreen::Split("text").found);
            VERIFY_IS_TRUE(KeptScreen::Split("text").screen == "text");
            // Only half of it arrived.
            VERIFY_IS_FALSE(KeptScreen::Split(output.substr(0, output.find("two\x1b"))).found);
        }

        TEST_METHOD(RecordSurvivesTheFile)
        {
            RunRecord::Run run{ .processId = 42, .started = 1000, .commit = "abc+dirty", .settings = true, .settingsApart = true, .crashBefore = 900 };
            auto read = RunRecord::Parse(RunRecord::Serialize(run));
            VERIFY_IS_TRUE(read.has_value());
            VERIFY_ARE_EQUAL(42u, read->processId);
            VERIFY_ARE_EQUAL(1000ll, read->started);
            VERIFY_IS_TRUE(read->commit == "abc+dirty");
            VERIFY_IS_TRUE(read->settings);
            VERIFY_IS_TRUE(read->settingsApart);
            VERIFY_ARE_EQUAL(900ll, read->crashBefore);
            VERIFY_IS_FALSE(read->exitCode.has_value());

            run.exitCode = 0xC0000005;
            run.ended = 1010;
            read = RunRecord::Parse(RunRecord::Serialize(run));
            VERIFY_ARE_EQUAL(0xC0000005u, *read->exitCode);
            VERIFY_ARE_EQUAL(1010ll, read->ended);

            VERIFY_IS_FALSE(RunRecord::Parse("").has_value());
            VERIFY_IS_FALSE(RunRecord::Parse("something else").has_value());
        }

        TEST_METHOD(KnowsACrashFromAnEnd)
        {
            for (const auto code : { 0xC0000005u, 0xC0000409u, 0xC000027Bu, 0xC0000374u, 0xE06D7363u, 0x80000003u })
            {
                VERIFY_IS_TRUE(RunRecord::IsCrash(code));
            }
            for (const auto code : { 0u, 1u, 0xFFFFFFFFu, 0xC000013Au, 0xC0000142u, 0x40010004u })
            {
                VERIFY_IS_FALSE(RunRecord::IsCrash(code));
            }
        }

        // An event from a real crash, and the same without the names.
        TEST_METHOD(ReadsTheEventOfACrash)
        {
            std::wstring xml{
                L"<Event xmlns='http://schemas.microsoft.com/win/2004/08/events/event'><System><Provider Name='Application Error'/><EventID>1000</EventID></System><EventData>"
                L"<Data Name='AppName'>mullion.exe</Data><Data Name='AppVersion'>0.0.0.0</Data><Data Name='AppTimeStamp'>6b38f27f</Data>"
                L"<Data Name='ModuleName'>Microsoft.Terminal.Settings.Editor.dll</Data><Data Name='ModuleVersion'>0.0.0.0</Data><Data Name='ModuleTimeStamp'>00000000</Data>"
                L"<Data Name='ExceptionCode'>c0000005</Data><Data Name='FaultingOffset'>00000000000a4b10</Data><Data Name='ProcessId'>0x10f4</Data>"
                L"<Data Name='ProcessCreationTime'>0x1dd9ab7ff8d24f1</Data><Data Name='PackageFullName'/></EventData></Event>"
            };
            for (auto i = 0; i < 2; ++i)
            {
                const auto event = RunRecord::ParseCrashEvent(xml);
                VERIFY_IS_TRUE(event.has_value());
                VERIFY_IS_TRUE(event->program == L"mullion.exe");
                VERIFY_IS_TRUE(event->module == L"Microsoft.Terminal.Settings.Editor.dll");
                VERIFY_ARE_EQUAL(0xC0000005u, event->exception);
                VERIFY_ARE_EQUAL(0xA4B10ull, event->offset);
                VERIFY_ARE_EQUAL(0x10F4u, event->processId);

                for (size_t name = 0; (name = xml.find(L"<Data Name='")) != std::wstring::npos;)
                {
                    xml.erase(name + 5, xml.find(L'\'', name + 12) + 1 - (name + 5));
                }
            }
            VERIFY_IS_FALSE(RunRecord::ParseCrashEvent(L"").has_value());
            VERIFY_IS_FALSE(RunRecord::ParseCrashEvent(L"<EventData><Data>one</Data></EventData>").has_value());
        }

        TEST_METHOD(StartsAgainOnlyOnce)
        {
            RunRecord::Run run{ .processId = 1, .started = 1000, .commit = "a", .exitCode = 0xC0000005, .ended = 5000 };
            VERIFY_IS_TRUE(RunRecord::MayStartAgain(run));

            // The one that was started then crashes at once...
            auto next = RunRecord::Next(run, RunRecord::Judge(run, std::nullopt), 2, "a", 5001);
            VERIFY_ARE_EQUAL(5000ll, next.crashBefore);
            next.exitCode = 0xC0000005;
            next.ended = 5030;
            VERIFY_IS_FALSE(RunRecord::MayStartAgain(next));
            VERIFY_IS_TRUE(RunRecord::Judge(next, std::nullopt).twice);
            // ...or a while later.
            next.ended = 5060;
            VERIFY_IS_TRUE(RunRecord::MayStartAgain(next));

            // It was closed, and failed on the way out.
            next.leaving = true;
            VERIFY_IS_FALSE(RunRecord::MayStartAgain(next));
            VERIFY_IS_TRUE(RunRecord::Judge(next, std::nullopt).crashed);
            next.leaving = false;

            // It was closed, or ended by somebody.
            next.exitCode = 0;
            VERIFY_IS_FALSE(RunRecord::MayStartAgain(next));
            next.exitCode = 1;
            VERIFY_IS_FALSE(RunRecord::MayStartAgain(next));
            // After that, the crash before it doesn't count anymore.
            VERIFY_ARE_EQUAL(0ll, RunRecord::Next(next, RunRecord::Judge(next, std::nullopt), 3, "a", 5100).crashBefore);
        }

        TEST_METHOD(SettingsAreToBlameForOneBuild)
        {
            RunRecord::Run run{ .processId = 1, .started = 1000, .commit = "a", .settings = true, .exitCode = 0xC0000005, .ended = 5000 };
            const auto verdict = RunRecord::Judge(run, std::nullopt);
            VERIFY_IS_TRUE(verdict.settingsToBlame);
            auto next = RunRecord::Next(run, verdict, 2, "a", 5001);
            VERIFY_IS_TRUE(next.settingsApart);
            VERIFY_IS_FALSE(next.settings);
            VERIFY_IS_FALSE(RunRecord::Next(run, verdict, 2, "b", 5001).settingsApart);

            // It stays that way after a normal end.
            next.exitCode = 0;
            VERIFY_IS_TRUE(RunRecord::Next(next, RunRecord::Judge(next, std::nullopt), 3, "a", 6000).settingsApart);

            // They weren't in front, and something else failed, or they did.
            run.settings = false;
            VERIFY_IS_FALSE(RunRecord::Judge(run, RunRecord::CrashEvent{ .module = L"ntdll.dll" }).settingsToBlame);
            VERIFY_IS_TRUE(RunRecord::Judge(run, RunRecord::CrashEvent{ .module = L"Microsoft.Terminal.Settings.Editor.dll" }).settingsToBlame);
            // Open when somebody closed the window.
            run.settings = true;
            run.exitCode = 0;
            VERIFY_IS_FALSE(RunRecord::Judge(run, std::nullopt).settingsToBlame);
        }

        TEST_METHOD(OneBadItemIsLeftOut)
        {
            std::vector<int> made;
            LeaveOut::Names names;
            for (const auto item : { 1, 2, 3, 2, 4 })
            {
                const auto make = [&]() {
                    if (item % 2 == 0)
                    {
                        throw std::runtime_error{ "no" };
                    }
                    made.push_back(item);
                };
                const auto name = [&]() {
                    if (item == 4)
                    {
                        // Its name can't be had either.
                        throw std::runtime_error{ "no" };
                    }
                    return std::to_wstring(item);
                };
                const auto failed = [&](std::wstring text) {
                    VERIFY_IS_TRUE(std::current_exception() != nullptr);
                    names.Add(std::move(text));
                };
                const auto worked = LeaveOut::Try(make, name, failed);
                VERIFY_ARE_EQUAL(item % 2 != 0, worked);
            }
            const std::vector<int> expected{ 1, 3 };
            VERIFY_IS_TRUE(made == expected);
            VERIFY_IS_TRUE(names.Take() == L"2, ?");
            VERIFY_IS_TRUE(names.Take().empty());

            for (const auto name : { L"a", L"b", L"c", L"d", L"e" })
            {
                names.Add(name);
            }
            VERIFY_IS_TRUE(names.Take() == L"a, b, c +2");
        }

        TEST_METHOD(WithoutTheKeeperTheEventDecides)
        {
            const RunRecord::Run run{ .processId = 1, .started = 1000, .commit = "a" };
            VERIFY_IS_FALSE(RunRecord::Judge(run, std::nullopt).crashed);
            VERIFY_IS_TRUE(RunRecord::Judge(run, RunRecord::CrashEvent{}).crashed);
        }

        TEST_METHOD(WindowsComeBackWhileTheirProgramsRun)
        {
            RunRecord::Run run{ .processId = 1, .started = 1000, .commit = "a" };
            // Nobody was there to keep them, like after a power cut.
            VERIFY_IS_FALSE(RunRecord::Judge(run, RunRecord::CrashEvent{}).leftPrograms);
            run.exitCode = 0xC0000005;
            VERIFY_IS_TRUE(RunRecord::Judge(run, std::nullopt).leftPrograms);
            // Killed, which is no crash.
            run.exitCode = 1;
            VERIFY_IS_TRUE(RunRecord::Judge(run, std::nullopt).leftPrograms);
            VERIFY_IS_FALSE(RunRecord::Judge(run, std::nullopt).crashed);
            run.leaving = true;
            VERIFY_IS_FALSE(RunRecord::Judge(run, std::nullopt).leftPrograms);
            run.leaving = false;
            run.exitCode = 0;
            VERIFY_IS_FALSE(RunRecord::Judge(run, std::nullopt).leftPrograms);
        }

        TEST_METHOD(ProgramsOutliveACrashAndNothingElse)
        {
            using KeeperRules::After;
            using KeeperRules::Exit;
            using KeeperRules::OwnerEnded;
            using KeeperRules::State;

            for (const auto stays : { false, true })
            {
                VERIFY_IS_TRUE(OwnerEnded(State::Held, stays, true, Exit::Crashed) == After::TakeOver);
                VERIFY_IS_TRUE(OwnerEnded(State::Claimed, stays, true, Exit::Crashed) == After::Free);
                // What stays was handed over before a clean end, so this is a tab that was closed.
                VERIFY_IS_TRUE(OwnerEnded(State::Held, stays, true, Exit::Cleanly) == After::End);
                VERIFY_IS_TRUE(OwnerEnded(State::Held, stays, false, Exit::Crashed) == After::End);

                const auto expected = stays ? After::Free : After::End;
                VERIFY_IS_TRUE(OwnerEnded(State::Claimed, stays, true, Exit::Cleanly) == expected);
                VERIFY_IS_TRUE(OwnerEnded(State::Claimed, stays, true, Exit::Leaving) == expected);
            }
            // It crashed while it was closing, and may not have got to the handover.
            VERIFY_IS_TRUE(OwnerEnded(State::Held, true, true, Exit::Leaving) == After::TakeOver);
            VERIFY_IS_TRUE(OwnerEnded(State::Held, false, true, Exit::Leaving) == After::End);
        }

        TEST_METHOD(NothingWaitsForAWindowForever)
        {
            using KeeperRules::EndsAt;
            using KeeperRules::MayTake;
            using KeeperRules::State;

            VERIFY_IS_TRUE(EndsAt(State::Free, false, 100) == 100 + KeeperRules::SecondsWithoutWindow);
            VERIFY_IS_FALSE(EndsAt(State::Free, true, 100).has_value());
            VERIFY_IS_FALSE(EndsAt(State::Held, false, 100).has_value());
            VERIFY_IS_FALSE(EndsAt(State::Claimed, false, 100).has_value());

            VERIFY_IS_TRUE(MayTake(State::Free, 0, 7));
            VERIFY_IS_TRUE(MayTake(State::Claimed, 7, 7));
            VERIFY_IS_FALSE(MayTake(State::Claimed, 8, 7));
            VERIFY_IS_FALSE(MayTake(State::Held, 7, 7));
        }

        TEST_METHOD(SaysWhatWasEnded)
        {
            RunRecord::Run run{ .processId = 1, .started = 1000, .commit = "a", .exitCode = 0xC0000005, .ended = 2000 };
            for (const auto name : { L"vim", L"a=b\nc", L"h\u00fctte", L"four" })
            {
                run.AddEnded(name);
            }
            const auto read = RunRecord::Parse(RunRecord::Serialize(run));
            VERIFY_IS_TRUE(read.has_value());
            VERIFY_ARE_EQUAL(4u, read->programsEndedCount);
            const std::vector<std::string> expected{ "vim", "a=b c", "h\xc3\xbctte" };
            VERIFY_IS_TRUE(read->programsEnded == expected);
            // The next run has nothing to do with it.
            VERIFY_ARE_EQUAL(0u, RunRecord::Next(read, RunRecord::Judge(*read, std::nullopt), 2, "a", 3000).programsEndedCount);
        }
    };
}
