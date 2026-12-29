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
    // The Activity page shows old requests with the words of a question that is
    // long over, from what the log kept of them.
    class OutsideControlRecordTests
    {
        BEGIN_TEST_CLASS(OutsideControlRecordTests)
        END_TEST_CLASS()

        TEST_METHOD(EveryOutcomeComesBack)
        {
            for (auto i = 0; i <= static_cast<int>(Outcome::NotAsked); ++i)
            {
                const auto outcome = static_cast<Outcome>(i);
                const auto words = WordsOf(outcome, true);
                const auto at = outcome == Outcome::AlwaysAllowed ? 500 : outcome == Outcome::AllowedForNow ? 2000 : 0;
                // The log doesn't tell these two apart, and neither does the page.
                const auto wanted = outcome == Outcome::TooLong ? Outcome::Busy : outcome;
                VERIFY_ARE_EQUAL(static_cast<int>(wanted), static_cast<int>(OutcomeOf(words.answer, words.by, at, 1000)));
            }
            VERIFY_ARE_EQUAL(static_cast<int>(Outcome::AllowedForNow), static_cast<int>(OutcomeOf(L"allowed", L"saved", 0, 1000)));
        }

        TEST_METHOD(TextComesBackAsSent)
        {
            const auto recorded = [](std::wstring_view text, std::string_view needle) {
                ControlPipe::Request request;
                request.op = ControlPipe::Op::SendInput;
                request.text = text;
                request.requireContains = std::wstring{ needle.begin(), needle.end() };
                return TextOf(ControlPipe::SummarizeCall(ControlPipe::DescribeRequest(request)));
            };
            for (const std::wstring text : { L"git status", L"say \"hi\" \\r\r", L"\x1b[A\t\x7f\n", L"C:\\x41\\new", L"" })
            {
                VERIFY_ARE_EQUAL(text, recorded(text, ""));
                VERIFY_ARE_EQUAL(text, recorded(text, "a \"needle\""));
            }
            const auto cut = recorded(std::wstring(5000, L'a'), "");
            VERIFY_IS_TRUE(cut.size() < 5000 && cut.ends_with(L'\x2026'));
            VERIFY_IS_TRUE(TextOf(L"run-action 1.0.3 \"closeTab\"").empty());
            VERIFY_IS_TRUE(TextOf(L"send-input").empty());
            VERIFY_ARE_EQUAL(std::wstring{ L"a\\xzz" }, TextOf(L"send-input 1 \"a\\xzz\""));
        }

        TEST_METHOD(MomentsComeBack)
        {
            VERIFY_ARE_EQUAL(int64_t{ 0 }, MomentOf(L"1970-01-01T00:00:00.000Z"));
            VERIFY_ARE_EQUAL(int64_t{ 1800000000123 }, MomentOf(L"2027-01-15T08:00:00.123Z"));
            VERIFY_ARE_EQUAL(int64_t{ 0 }, MomentOf(L"yesterday"));
            VERIFY_ARE_EQUAL(int64_t{ 0 }, MomentOf(L"2027-13-15T08:00:00.123Z"));
        }
    };
}
