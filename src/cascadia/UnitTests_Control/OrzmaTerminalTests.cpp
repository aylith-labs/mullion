// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Where the pages of programs written for orzma lie, in the terminal that the app runs.

#include "pch.h"

#include <OrzmaPages.h>

#include "../TerminalCore/Terminal.hpp"
#include "../../renderer/inc/DummyRenderer.hpp"

using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;
using namespace ::Microsoft::Terminal::Orzma;
using Microsoft::Terminal::Core::Terminal;
namespace RP = ::Microsoft::Terminal::RichPlacement;

namespace ControlUnitTests
{
    class OrzmaTerminalTests
    {
        TEST_CLASS(OrzmaTerminalTests);
        TEST_METHOD(LiesOverTheText);
        TEST_METHOD(GoesToTheOtherScreen);
        TEST_METHOD(MakesRoomForWhatIsDrawnOverIt);
    };

    static std::shared_ptr<const RP::Content> pageOf(const std::wstring& instance)
    {
        auto content = std::make_shared<RP::Content>();
        content->id = instance;
        content->program = std::make_shared<Source>(Source{ std::make_shared<Registration>(), instance });
        return content;
    }

    void OrzmaTerminalTests::LiesOverTheText()
    {
        Terminal terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &terminal };
        const auto lock = terminal.LockForWriting();
        terminal.Create({ 40, 10 }, 100, renderer);

        const auto one = pageOf(L"one");
        terminal.MountPage(one, { 2, 5, 4, 20 });
        auto shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_ARE_EQUAL(2, shown[0].top);
        VERIFY_ARE_EQUAL(5, shown[0].left);
        VERIFY_IS_TRUE((RP::Window{ 0, 0, 4, 20 }) == *shown[0].part);

        // It goes with its line.
        terminal.Write(L"\x1b[10;1H\n\n\n");
        const auto serial = shown[0].serial;
        shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(-1, shown[0].top);
        VERIFY_IS_TRUE((RP::Window{ 1, 0, 3, 20 }) == *shown[0].part);

        // Another mount moves it, and it stays the same.
        terminal.MountPage(one, { 8, 30, 4, 20 });
        shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_ARE_EQUAL(serial, shown[0].serial);
        VERIFY_IS_TRUE((RP::Window{ 0, 0, 2, 10 }) == *shown[0].part);

        // Not outside of the screen.
        terminal.MountPage(one, { 10, 0, 1, 1 });
        VERIFY_ARE_EQUAL(8, terminal.VisiblePlacements()[0].top);

        // Erasing lines doesn't take it away.
        terminal.Write(L"\x1b[9;1H\x1b[J\x1b[2K");
        VERIFY_ARE_EQUAL(1u, terminal.VisiblePlacements().size());

        for (auto i = 0; i < 20; i++)
        {
            terminal.MountPage(pageOf(std::to_wstring(i)), { 0, 0, 1, 1 });
        }
        VERIFY_ARE_EQUAL(MaxPlacements, terminal.VisiblePlacements().size());
        terminal.UnmountPages({ L"one", L"3" });
        VERIFY_ARE_EQUAL(MaxPlacements - 2, terminal.VisiblePlacements().size());
        terminal.Write(L"\x1b" L"c");
        VERIFY_IS_FALSE(terminal.HasPlacements());
    }

    void OrzmaTerminalTests::GoesToTheOtherScreen()
    {
        Terminal terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &terminal };
        const auto lock = terminal.LockForWriting();
        terminal.Create({ 40, 10 }, 100, renderer);

        // It came over the socket, and was faster than the switch.
        terminal.MountPage(pageOf(L"one"), { 2, 5, 4, 20 });
        terminal.Write(L"\x1b[?1049h\x1b[2J");
        auto shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_IS_FALSE(shown[0].away);
        VERIFY_ARE_EQUAL(2, shown[0].top);
        VERIFY_IS_TRUE(shown[0].part.has_value());

        // Drawing that screen again changes nothing.
        terminal.Write(L"\x1b[2J\x1b[10;1H\n\n");
        VERIFY_ARE_EQUAL(2, terminal.VisiblePlacements()[0].top);

        terminal.Write(L"\x1b[?1049l");
        VERIFY_IS_FALSE(terminal.HasPlacements());
    }

    void OrzmaTerminalTests::MakesRoomForWhatIsDrawnOverIt()
    {
        Terminal terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &terminal };
        const auto lock = terminal.LockForWriting();
        terminal.Create({ 40, 10 }, 100, renderer);
        const auto covered = [&]() { return terminal.VisiblePlacements()[0].covered; };

        // What somebody printed before, colours and all.
        terminal.Write(L"\x1b[3;7H\x1b[44mblue\x1b[m");
        terminal.MountPage(pageOf(L"one"), { 2, 5, 4, 20 });
        VERIFY_IS_FALSE(covered());

        // The bar above it and the text that is there until the page is don't count.
        terminal.Write(L"\x1b[?1049h\x1b[2J\x1b[2;1H\x1b[44m          \x1b[3;1H     \x1b[m\x1b[3;26H\x1b[7mnext\x1b[m\x1b[4;8Hloading");
        VERIFY_IS_FALSE(covered());

        terminal.Write(L"\x1b[6;25H\x1b[44mh\x1b[m");
        VERIFY_IS_TRUE(covered());
        VERIFY_IS_TRUE(terminal.VisiblePlacements()[0].part.has_value());
        terminal.Write(L"\x1b[6;25H ");
        VERIFY_IS_FALSE(covered());
        terminal.Write(L"\x1b[3;6H\x1b[7mh\x1b[m");
        VERIFY_IS_TRUE(covered());
    }
}
