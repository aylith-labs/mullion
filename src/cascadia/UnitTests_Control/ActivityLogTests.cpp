// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

// Both through WinRTUtils\inc on the include path, the way every module
// reaches them, so ActivityLog.h is only ever seen under one spelling.
#include <ActivityLogFormat.h>
#include <ActivityLogReader.h>
#include "../TerminalApp/ActivityCause.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace AL = ::Microsoft::Terminal::ActivityLog;
namespace AC = ::TerminalApp::ActivityCause;

namespace ControlUnitTests
{
    // activity.jsonl is read by things outside this repo, so the line shape is
    // a contract: the original fields keep their names, types and order, and
    // the pane/tab/window lifecycle fields only ever come after them. And the
    // cause stack is what decides what a close row says caused it.
    class ActivityLogTests
    {
        BEGIN_TEST_CLASS(ActivityLogTests)
        END_TEST_CLASS()

        TEST_METHOD(OriginalShapeIsUnchanged);
        TEST_METHOD(LifecycleFieldsComeAfterTheOriginalOnes);
        TEST_METHOD(ZeroIsWrittenWhenItIsAnAnswer);
        TEST_METHOD(EscapesWhatJsonNeedsEscaped);
        TEST_METHOD(ReaderReadsTheNewFieldsBack);
        TEST_METHOD(ReaderStillReadsAnOldLine);
        TEST_METHOD(HowARequestWasDecidedComesLast);
        TEST_METHOD(WhoStartedItIsAnObjectOfItsOwn);
        TEST_METHOD(CauseIsUnknownWithNothingInScope);
        TEST_METHOD(InnermostScopeWinsPerField);
        TEST_METHOD(AnActionAloneReadsAsAction);
        TEST_METHOD(MovingIsInheritedFromAnyOuterScope);
        TEST_METHOD(ScopesUnwind);
        TEST_METHOD(ACapturedCauseOutlivesItsScope);
    };

    void ActivityLogTests::OriginalShapeIsUnchanged()
    {
        // A profileLaunch exactly as ConptyConnection builds it. Nothing new
        // may appear in it: every lifecycle field is empty or absent.
        const AL::Entry entry{
            .kind = AL::Kind::ProfileLaunch,
            .exe = L"C:\\Windows\\System32\\wsl.exe",
            .commandLine = L"wsl.exe -d Ubuntu -- /bin/bash -lc \"exec herdr\"",
            .cwd = L"C:\\Users\\demo",
            .pid = 4242,
            .parentPid = 7,
            .sessionId = L"{76aab1df-8395-4c03-96a8-ad05bd5e1188}",
            .reason = L"profile launch",
        };
        const auto line = AL::FormatLine(entry, "2026-11-30T08:56:27.064Z", 99);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"2026-11-30T08:56:27.064Z","kind":"profileLaunch","exe":"C:\\Windows\\System32\\wsl.exe",)x"
                                      R"x("commandLine":"wsl.exe -d Ubuntu -- /bin/bash -lc \"exec herdr\"","cwd":"C:\\Users\\demo",)x"
                                      R"x("pid":4242,"parentPid":7,"sessionId":"{76aab1df-8395-4c03-96a8-ad05bd5e1188}",)x"
                                      R"x("reason":"profile launch","loggerPid":99})x"
                                      "\n" },
                         line);
    }

    void ActivityLogTests::LifecycleFieldsComeAfterTheOriginalOnes()
    {
        AL::Entry entry;
        entry.kind = AL::Kind::PaneClose;
        entry.sessionId = L"{76aab1df-8395-4c03-96a8-ad05bd5e1188}";
        entry.caller = L"stith host-terminal.ts (pid 12)";
        entry.reason = L"close the stale pane";
        entry.cause = L"controlPipe";
        entry.action = L"closePane";
        entry.detail = L"run-action on pane 0.3";
        entry.windowId = 1;
        entry.paneId = 3;
        entry.connectionState = L"connected";
        entry.content = L"terminal";

        const auto line = AL::FormatLine(entry, "T", 5);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"paneClose","sessionId":"{76aab1df-8395-4c03-96a8-ad05bd5e1188}",)x"
                                      R"x("reason":"close the stale pane","caller":"stith host-terminal.ts (pid 12)",)x"
                                      R"x("cause":"controlPipe","action":"closePane","detail":"run-action on pane 0.3",)x"
                                      R"x("windowId":1,"paneId":3,"connectionState":"connected","content":"terminal","loggerPid":5})x"
                                      "\n" },
                         line);
    }

    void ActivityLogTests::ZeroIsWrittenWhenItIsAnAnswer()
    {
        // An exit code of 0 and tab index 0 are facts; a pid of 0 is "not
        // known" and stays out, as it always has.
        AL::Entry entry;
        entry.kind = AL::Kind::ProcessExit;
        entry.pid = 0;
        entry.exitCode = 0u;
        entry.tabIndex = 0u;
        const auto line = AL::FormatLine(entry, "T", 1);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"processExit","exitCode":0,"tabIndex":0,"loggerPid":1})x"
                                      "\n" },
                         line);

        // And a large one is a plain unsigned number, not a negative.
        entry.exitCode = 0xC000013Au;
        entry.tabIndex.reset();
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"processExit","exitCode":3221225786,"loggerPid":1})x"
                                      "\n" },
                         AL::FormatLine(entry, "T", 1));
    }

    void ActivityLogTests::EscapesWhatJsonNeedsEscaped()
    {
        AL::Entry entry;
        entry.kind = AL::Kind::TabClose;
        entry.title = L"a\tb\x01" L"c\\\"d";
        const auto line = AL::FormatLine(entry, "T", 1);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"tabClose","title":"a\tb\u0001c\\\"d","loggerPid":1})x"
                                      "\n" },
                         line);
    }

    void ActivityLogTests::ReaderReadsTheNewFieldsBack()
    {
        AL::Entry entry;
        entry.kind = AL::Kind::PaneClose;
        entry.sessionId = L"{76aab1df-8395-4c03-96a8-ad05bd5e1188}";
        entry.cause = L"closeOnExit";
        entry.detail = L"closeOnExit graceful, connection closed";
        entry.title = L"herdr";
        entry.exitCode = 0u;
        auto line = AL::FormatLine(entry, "2026-11-30T08:56:34.000Z", 1);
        line.pop_back(); // the reader is handed lines without their newline

        AL::ReadEntry read;
        VERIFY_IS_TRUE(AL::ParseLine(line, read));
        VERIFY_ARE_EQUAL(std::wstring{ L"paneClose" }, read.kind);
        VERIFY_ARE_EQUAL(std::wstring{ L"{76aab1df-8395-4c03-96a8-ad05bd5e1188}" }, read.sessionId);
        VERIFY_ARE_EQUAL(std::wstring{ L"closeOnExit" }, read.cause);
        VERIFY_ARE_EQUAL(std::wstring{ L"closeOnExit graceful, connection closed" }, read.detail);
        VERIFY_ARE_EQUAL(std::wstring{ L"herdr" }, read.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"0" }, read.exitCode);
        // The filter box finds a row by its session and its cause.
        VERIFY_IS_TRUE(read.searchText.find(L"76aab1df") != std::wstring::npos);
        VERIFY_IS_TRUE(read.searchText.find(L"closeonexit") != std::wstring::npos);
    }

    void ActivityLogTests::ReaderStillReadsAnOldLine()
    {
        // A line written before any of this existed.
        AL::ReadEntry read;
        VERIFY_IS_TRUE(AL::ParseLine(R"x({"ts":"2026-11-01T00:00:00.000Z","kind":"helper","exe":"C:\\Windows\\System32\\wscript.exe","reason":"promotion helper","loggerPid":3})x", read));
        VERIFY_ARE_EQUAL(std::wstring{ L"helper" }, read.kind);
        VERIFY_ARE_EQUAL(std::wstring{ L"wscript.exe" }, read.exeName);
        VERIFY_IS_TRUE(read.cause.empty());
        VERIFY_IS_TRUE(read.exitCode.empty());
    }

    void ActivityLogTests::HowARequestWasDecidedComesLast()
    {
        AL::Entry entry;
        entry.kind = AL::Kind::ControlPipe;
        entry.op = L"send-input";
        entry.target = L"1.0.3";
        entry.result = L"ok";
        entry.answer = L"allowed";
        entry.answeredBy = L"person";
        entry.answerAfterMs = 4200;
        auto line = AL::FormatLine(entry, "T", 5);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"controlPipe","op":"send-input","target":"1.0.3","result":"ok",)x"
                                      R"x("answer":"allowed","answeredBy":"person","answerAfterMs":4200,"loggerPid":5})x"
                                      "\n" },
                         line);

        entry.answeredBy = L"saved";
        entry.answerAfterMs = 0;
        entry.answerSince = 1800000000000;
        entry.looksLike = L"pwsh.exe running deploy.ps1, started by Code.exe";
        line = AL::FormatLine(entry, "T", 5);
        line.pop_back();
        AL::ReadEntry read;
        VERIFY_IS_TRUE(AL::ParseLine(line, read));
        VERIFY_ARE_EQUAL(std::wstring{ L"allowed" }, read.answer);
        VERIFY_ARE_EQUAL(std::wstring{ L"saved" }, read.answeredBy);
        VERIFY_IS_TRUE(read.answerAfterMs.empty());
        VERIFY_ARE_EQUAL(std::wstring{ L"1800000000000" }, read.answerSince);
        VERIFY_ARE_EQUAL(std::wstring{ L"pwsh.exe running deploy.ps1, started by Code.exe" }, read.looksLike);
        // Half of what is searched for is the name of the script.
        VERIFY_IS_TRUE(read.searchText.find(L"deploy.ps1") != std::wstring::npos);
    }

    void ActivityLogTests::WhoStartedItIsAnObjectOfItsOwn()
    {
        AL::Entry entry;
        entry.kind = AL::Kind::ControlPipe;
        entry.op = L"focus-pane";
        entry.caller = L"deck-server main.ts (pid 4)";
        entry.looksLike = L"powershell.exe";
        entry.origin.name = L"nobody says by whom";
        VERIFY_IS_TRUE(AL::FormatLine(entry, "T", 5).find("origin") == std::string::npos);

        entry.origin = { L"agent", L"Claude Code", L"Check \"it\"", L"", L"~/projects/shop", L"{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8}", L"stith://focus/6f1a2b3c" };
        auto line = AL::FormatLine(entry, "T", 5);
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"T","kind":"controlPipe","op":"focus-pane","caller":"deck-server main.ts (pid 4)","looksLike":"powershell.exe",)x"
                                      R"x("origin":{"by":"agent","app":"Claude Code","name":"Check \"it\"","folder":"~/projects/shop","session":"{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8}","url":"stith://focus/6f1a2b3c"},"loggerPid":5})x"
                                      "\n" },
                         line);
        line.pop_back();
        AL::ReadEntry read;
        VERIFY_IS_TRUE(AL::ParseLine(line, read));
        VERIFY_ARE_EQUAL(std::wstring{ L"agent" }, read.origin.by);
        VERIFY_ARE_EQUAL(std::wstring{ L"Claude Code" }, read.origin.app);
        VERIFY_ARE_EQUAL(std::wstring{ L"Check \"it\"" }, read.origin.name);
        VERIFY_IS_TRUE(read.origin.where.empty());
        VERIFY_ARE_EQUAL(std::wstring{ L"~/projects/shop" }, read.origin.folder);
        VERIFY_ARE_EQUAL(std::wstring{ L"{6f1a2b3c-4d5e-6f70-8192-a3b4c5d6e7f8}" }, read.origin.session);
        VERIFY_ARE_EQUAL(std::wstring{ L"stith://focus/6f1a2b3c" }, read.origin.url);
        VERIFY_IS_TRUE(read.searchText.find(L"claude code") != std::wstring::npos);

        // A row without one, read into the same entry, and one that isn't an object.
        VERIFY_IS_TRUE(AL::ParseLine(R"({"ts":"T","kind":"controlPipe"})", read));
        VERIFY_IS_TRUE(read.origin.by.empty() && read.origin.name.empty());
        VERIFY_IS_TRUE(AL::ParseLine(R"({"ts":"T","kind":"controlPipe","origin":"agent"})", read));
        VERIFY_IS_TRUE(read.origin.by.empty());

        // What a request caused says it too.
        AC::Scope pipe{ { .cause = L"controlPipe", .caller = L"client", .reason = L"tidy up", .origin = entry.origin } };
        AC::Scope dispatch{ { .actionId = 42 } };
        VERIFY_ARE_EQUAL(std::wstring{ L"agent" }, AC::Current().origin.by);
        VERIFY_ARE_EQUAL(std::wstring{ L"~/projects/shop" }, AC::Current().origin.folder);
    }

    void ActivityLogTests::CauseIsUnknownWithNothingInScope()
    {
        VERIFY_IS_FALSE(AC::Any());
        const auto cause = AC::Current();
        // Never empty: "nothing caused this" is the one certainly wrong answer.
        VERIFY_ARE_EQUAL(std::wstring{ L"unknown" }, cause.cause);
        VERIFY_IS_TRUE(cause.action.empty());
        VERIFY_ARE_EQUAL(-1, cause.actionId);
        VERIFY_IS_FALSE(cause.moving);
    }

    void ActivityLogTests::InnermostScopeWinsPerField()
    {
        // A control-pipe run-action of closeOtherTabs, through the tab-close
        // path: the pipe names the cause and the client, dispatch names the
        // action, and nothing inner overrides either.
        AC::Scope pipe{ { .cause = L"controlPipe", .detail = L"run-action on pane 0.0", .caller = L"client", .reason = L"tidy up" } };
        AC::Scope dispatch{ { .actionId = 42 } };
        {
            const auto cause = AC::Current();
            VERIFY_ARE_EQUAL(std::wstring{ L"controlPipe" }, cause.cause);
            VERIFY_ARE_EQUAL(42, cause.actionId);
            VERIFY_ARE_EQUAL(std::wstring{ L"run-action on pane 0.0" }, cause.detail);
            VERIFY_ARE_EQUAL(std::wstring{ L"client" }, cause.caller);
            VERIFY_ARE_EQUAL(std::wstring{ L"tidy up" }, cause.reason);
        }
        {
            // An inner cause (a replacement tab opened inside a close) wins
            // over the outer one, field by field.
            AC::Scope inner{ { .cause = L"lastTabReplaced", .detail = L"closeWindowOnLastTab is off" } };
            const auto cause = AC::Current();
            VERIFY_ARE_EQUAL(std::wstring{ L"lastTabReplaced" }, cause.cause);
            VERIFY_ARE_EQUAL(std::wstring{ L"closeWindowOnLastTab is off" }, cause.detail);
            VERIFY_ARE_EQUAL(std::wstring{ L"client" }, cause.caller);
        }
        {
            // A named action and an action id are one field: the innermost
            // spelling wins and the other is not mixed in.
            AC::Scope named{ { .action = L"closeTab" } };
            const auto cause = AC::Current();
            VERIFY_ARE_EQUAL(std::wstring{ L"closeTab" }, cause.action);
            VERIFY_ARE_EQUAL(-1, cause.actionId);
        }
    }

    void ActivityLogTests::AnActionAloneReadsAsAction()
    {
        // Dispatched by something that set no cause of its own.
        AC::Scope dispatch{ { .actionId = 7 } };
        VERIFY_ARE_EQUAL(std::wstring{ L"action" }, AC::Current().cause);
    }

    void ActivityLogTests::MovingIsInheritedFromAnyOuterScope()
    {
        AC::Scope move{ { .detail = L"to window new", .moving = true } };
        AC::Scope dispatch{ { .actionId = 3 } };
        VERIFY_IS_TRUE(AC::Current().moving);
    }

    void ActivityLogTests::ScopesUnwind()
    {
        {
            AC::Scope a{ { .cause = L"keybinding" } };
            {
                AC::Scope b{ { .cause = L"closeOnExit" } };
                VERIFY_ARE_EQUAL(std::wstring{ L"closeOnExit" }, AC::Current().cause);
            }
            VERIFY_ARE_EQUAL(std::wstring{ L"keybinding" }, AC::Current().cause);
        }
        VERIFY_IS_FALSE(AC::Any());
        VERIFY_ARE_EQUAL(std::wstring{ L"unknown" }, AC::Current().cause);
    }

    void ActivityLogTests::ACapturedCauseOutlivesItsScope()
    {
        // The coroutine pattern: take Current() before a co_await, let the
        // caller's scope end, then put it back around the final close.
        AC::Cause captured;
        {
            AC::Scope button{ { .cause = L"closeButton" } };
            captured = AC::Current();
        }
        VERIFY_IS_FALSE(AC::Any());
        {
            AC::Scope restored{ captured };
            VERIFY_ARE_EQUAL(std::wstring{ L"closeButton" }, AC::Current().cause);
        }
        VERIFY_IS_FALSE(AC::Any());
    }
}
