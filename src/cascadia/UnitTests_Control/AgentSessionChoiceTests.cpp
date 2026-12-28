// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <AgentSessionChoice.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    // Two agents in one folder must never both come back in the same
    // conversation, so what matters is when the answer is "not known".
    class AgentSessionChoiceTests
    {
        BEGIN_TEST_CLASS(AgentSessionChoiceTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsTheIdFromTheCommandLine);
        TEST_METHOD(ANameOrAForkIsNotAnId);
        TEST_METHOD(TakesTheOnlyOne);
        TEST_METHOD(DoesNotGuessBetweenTwo);
        TEST_METHOD(LeavesWhatBelongsToAnother);
        TEST_METHOD(KnowsASubcommand);
    };

    static const std::wstring One{ L"11111111-2222-3333-4444-555555555555" };
    static const std::wstring Two{ L"aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee" };

    void AgentSessionChoiceTests::ReadsTheIdFromTheCommandLine()
    {
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::FromArguments({ L"claude", L"--resume", One }));
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::FromArguments({ L"claude", L"--verbose", L"-r", One, L"go on" }));
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::FromArguments({ L"claude", L"--resume=" + One }));
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::FromArguments({ L"claude", L"--session-id", One }));
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::FromArguments({ L"node", L"C:\\npm\\claude", L"--resume", One }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude" }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude", L"--resume" }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude", L"--continue" }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({}));
    }

    void AgentSessionChoiceTests::ANameOrAForkIsNotAnId()
    {
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude", L"--resume", L"release notes" }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude", L"--resume", One.substr(1) }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::FromArguments({ L"claude", L"--resume", One, L"--fork-session" }));
        VERIFY_ARE_EQUAL(Two, AgentSessionChoice::FromArguments({ L"claude", L"--resume", One, L"--fork-session", L"--session-id", Two }));
    }

    void AgentSessionChoiceTests::TakesTheOnlyOne()
    {
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::OnlyOne({ { 200, One } }, 100, {}));
        // Two was last written before this process started.
        VERIFY_ARE_EQUAL(One, AgentSessionChoice::OnlyOne({ { 200, One }, { 99, Two } }, 100, {}));
    }

    void AgentSessionChoiceTests::DoesNotGuessBetweenTwo()
    {
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::OnlyOne({ { 300, One }, { 200, Two } }, 100, {}));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::OnlyOne({ { 99, One } }, 100, {}));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::OnlyOne({}, 100, {}));
        // Without a start time nothing can be ruled out.
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::OnlyOne({ { 200, One } }, 0, {}));
    }

    void AgentSessionChoiceTests::LeavesWhatBelongsToAnother()
    {
        VERIFY_ARE_EQUAL(Two, AgentSessionChoice::OnlyOne({ { 300, One }, { 200, Two } }, 100, { One }));
        VERIFY_ARE_EQUAL(std::wstring{}, AgentSessionChoice::OnlyOne({ { 300, One } }, 100, { One }));
    }

    void AgentSessionChoiceTests::KnowsASubcommand()
    {
        VERIFY_IS_TRUE(AgentSessionChoice::IsSubcommand({ L"claude", L"doctor" }));
        VERIFY_IS_TRUE(AgentSessionChoice::IsSubcommand({ L"claude", L"setup-token" }));
        VERIFY_IS_FALSE(AgentSessionChoice::IsSubcommand({ L"claude" }));
        VERIFY_IS_FALSE(AgentSessionChoice::IsSubcommand({ L"claude", L"--continue" }));
        VERIFY_IS_FALSE(AgentSessionChoice::IsSubcommand({ L"claude", L"fix the tests" }));
    }
}
