// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <ShefrdMove.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    // Tabs are closed on the strength of these scripts and of how their output
    // is read, so what matters is that nothing from a title or a path can run,
    // and that half an answer never reads as a whole one.
    class ShefrdMoveTests
    {
        BEGIN_TEST_CLASS(ShefrdMoveTests)
        END_TEST_CLASS()

        TEST_METHOD(QuotesForAShell);
        TEST_METHOD(SplitsTheLargestPane);
        TEST_METHOD(NewSpaceIsMadeOnce);
        TEST_METHOD(ExistingSpaceIsNeverClosed);
        TEST_METHOD(ReadsPanesPastProfileNoise);
        TEST_METHOD(AnErrorIsNotDone);
        TEST_METHOD(IdleShellIsNotStarted);
        TEST_METHOD(LabelDropsStatusMark);
    };

    void ShefrdMoveTests::QuotesForAShell()
    {
        VERIFY_ARE_EQUAL(std::string{ "'a b'" }, ShefrdMove::Quote("a b"));
        VERIFY_ARE_EQUAL(std::string{ "'it'\\''s $(x) `y`'" }, ShefrdMove::Quote("it's $(x) `y`"));
        VERIFY_ARE_EQUAL(std::string{ "'ab'" }, ShefrdMove::Quote("a\nb"));
    }

    void ShefrdMoveTests::SplitsTheLargestPane()
    {
        VERIFY_ARE_EQUAL(size_t{ 0 }, ShefrdMove::Splits(0).size());
        VERIFY_ARE_EQUAL(size_t{ 0 }, ShefrdMove::Splits(1).size());

        // Four panes are a two by two grid, not three slivers beside one.
        const auto four = ShefrdMove::Splits(4);
        VERIFY_ARE_EQUAL(size_t{ 3 }, four.size());
        VERIFY_IS_TRUE((four[0] == std::pair<size_t, bool>{ 0, true }));

        std::vector<double> areas{ 1.0 };
        for (const auto& [from, right] : ShefrdMove::Splits(16))
        {
            VERIFY_IS_TRUE(from < areas.size());
            areas[from] /= 2;
            areas.push_back(areas[from]);
        }
        for (const auto area : areas)
        {
            VERIFY_ARE_EQUAL(1.0 / 16, area);
        }
    }

    void ShefrdMoveTests::NewSpaceIsMadeOnce()
    {
        const auto script = ShefrdMove::PrepareScript("", "Mine", { { "one", { { "C:\\a" } } }, { "two", { { "" }, { "/b" } } } });
        const auto create = script.find("workspace create");
        VERIFY_ARE_NOT_EQUAL(std::string::npos, create);
        VERIFY_ARE_EQUAL(std::string::npos, script.find("workspace create", create + 1));
        VERIFY_ARE_NOT_EQUAL(std::string::npos, script.find("'C:\\a'"));
        VERIFY_ARE_NOT_EQUAL(std::string::npos, script.find("--pane \"$p1\""));
        VERIFY_ARE_NOT_EQUAL(std::string::npos, script.find("@pane 2 $p2"));
    }

    void ShefrdMoveTests::ExistingSpaceIsNeverClosed()
    {
        const auto script = ShefrdMove::PrepareScript("w3", "ignored", { { "one", { { "" } } } });
        VERIFY_ARE_EQUAL(std::string::npos, script.find("workspace create"));
        // The undo step closes a space only when this is set.
        VERIFY_ARE_EQUAL(std::string::npos, script.find("mine=1"));
    }

    void ShefrdMoveTests::ReadsPanesPastProfileNoise()
    {
        const auto reply = ShefrdMove::ParseReply("welcome back\r\n@pane 0 w1:p1\r\n@pane 1 w1:p2\n@space w1\n@ok 1\n@fail 0\n@done\n");
        VERIFY_IS_TRUE(reply.Done);
        VERIFY_ARE_EQUAL(size_t{ 2 }, reply.Panes.size());
        VERIFY_ARE_EQUAL(std::string{ "w1:p2" }, reply.Panes[1]);
        VERIFY_ARE_EQUAL(std::string{ "w1" }, reply.SpaceId);
        VERIFY_ARE_EQUAL(size_t{ 1 }, reply.Started.at(0));
        VERIFY_ARE_EQUAL(size_t{ 0 }, reply.Failed.at(0));
    }

    void ShefrdMoveTests::AnErrorIsNotDone()
    {
        const auto reply = ShefrdMove::ParseReply("@error no such space\n");
        VERIFY_IS_FALSE(reply.Done);
        VERIFY_ARE_EQUAL(std::string{ "no such space" }, reply.Error);
        VERIFY_IS_FALSE(ShefrdMove::ParseReply("").Done);
        VERIFY_IS_TRUE(ShefrdMove::ParseReply("@missing\n").Missing);
    }

    void ShefrdMoveTests::IdleShellIsNotStarted()
    {
        const auto script = ShefrdMove::LaunchScript({ "w1:p1", "w1:p2" }, { { 0, "", "", 0 }, { 1, "claude", "--resume x", 0 }, { 7, "claude", "", 0 } });
        VERIFY_ARE_EQUAL(std::string::npos, script.find("start 0"));
        VERIFY_ARE_NOT_EQUAL(std::string::npos, script.find("start 1 'w1:p2' 0 'claude' '--resume x'"));
        VERIFY_ARE_EQUAL(std::string::npos, script.find("start 7"));
    }

    void ShefrdMoveTests::LabelDropsStatusMark()
    {
        VERIFY_ARE_EQUAL(std::string{ "Fix it" }, ShefrdMove::Label("\xE2\x9C\xB3 Fix it"));
        VERIFY_ARE_EQUAL(std::string{ "Fix it" }, ShefrdMove::Label("\xE2\xA0\x82 Fix it"));
        VERIFY_ARE_EQUAL(std::string{ "Mullion" }, ShefrdMove::Label(""));
        // Cut between characters, never inside one.
        VERIFY_ARE_EQUAL(std::string{ "abc" }, ShefrdMove::Label("abc\xD0\x96", 4));
    }
}
