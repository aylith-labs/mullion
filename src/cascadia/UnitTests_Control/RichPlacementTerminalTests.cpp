// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The protocol's vectors again, through the parser, the text buffer and the terminal that
// the app runs. RichPlacementTests.cpp has them for the messages alone.

#include "pch.h"
#include "RichPlacementFixtures.h"

#include "../TerminalCore/Terminal.hpp"
#include "../../renderer/inc/DummyRenderer.hpp"
#include "../../terminal/adapter/termDispatch.hpp"
#include "../../terminal/parser/OutputStateMachineEngine.hpp"

using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;
using namespace ControlUnitTests::RichPlacementFixtures;
using namespace ::Microsoft::Console::VirtualTerminal;
using Microsoft::Terminal::Core::Terminal;

namespace
{
    class RealTerminal final : public Subject
    {
    public:
        explicit RealTerminal(const Setup& setup)
        {
            const auto lock = _terminal.LockForWriting();
            _terminal.Create({ setup.columns, setup.rows }, setup.scrollback, _renderer);
            _terminal.SetWriteInputCallback([this](const std::wstring_view answer) {
                // A cut message leaves a cursor report behind, which has its own answer.
                if (answer.starts_with(L"\x1bP6473z"))
                {
                    _replies.emplace_back(answer);
                }
            });
            _terminal.Placements().settings = setup.settings;
        }

        void Feed(const std::wstring_view output) override
        {
            const auto lock = _terminal.LockForWriting();
            _terminal.Write(output);
        }

        void Resize(const int rows, const int columns) override
        {
            const auto lock = _terminal.LockForWriting();
            VERIFY_SUCCEEDED(_terminal.UserResize({ columns, rows }));
        }

        std::vector<std::wstring> Replies() override
        {
            return std::exchange(_replies, {});
        }

        std::vector<RP::Shown> Visible() override
        {
            const auto lock = _terminal.LockForWriting();
            return _terminal.VisiblePlacements();
        }

        RP::Host& Host() override
        {
            // Held by nobody else here.
            const auto lock = _terminal.LockForWriting();
            return _terminal.Placements();
        }

        std::pair<int, int> Cursor() override
        {
            const auto lock = _terminal.LockForWriting();
            const auto position = _terminal.GetTextBuffer().GetCursor().GetPosition();
            return { position.y - _terminal.GetViewport().Top(), position.x };
        }

        std::wstring Text() override
        {
            const auto lock = _terminal.LockForWriting();
            const auto& buffer = _terminal.GetTextBuffer();
            std::wstring all;
            for (auto y = 0; y <= buffer.GetCursor().GetPosition().y; y++)
            {
                const auto text = buffer.GetRowByOffset(y).GetText();
                all += text.substr(0, text.find_last_not_of(L' ') + 1);
            }
            return all;
        }

    private:
        Terminal _terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer _renderer{ &_terminal };
        std::vector<std::wstring> _replies;
    };

    class Collector final : public TermDispatch
    {
    public:
        explicit Collector(Split& split) :
            _split{ split }
        {
        }

        void Print(const wchar_t c) override { *_split.text += c; }
        void PrintString(const std::wstring_view string) override { *_split.text += string; }
        void DoRichPlacementAction(const std::wstring_view string) override { _split.bodies.emplace_back(string); }

    private:
        Split& _split;
    };
}

namespace ControlUnitTests
{
    class RichPlacementTerminalTests
    {
        BEGIN_TEST_CLASS(RichPlacementTerminalTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:1:0")
        END_TEST_CLASS()

        TEST_METHOD(TheParserFindsTheMessages);
        TEST_METHOD(AnswersTheSessionFixtures);
        TEST_METHOD(FollowsTheGridFixtures);
        TEST_METHOD(ASplitMessageIsOne);
        TEST_METHOD(APageStaysWithItsLineInScrollback);
    };

    void RichPlacementTerminalTests::TheParserFindsTheMessages()
    {
        RunParse([](const auto bytes) {
            Split split{ .text = L"" };
            StateMachine machine{ std::make_unique<OutputStateMachineEngine>(std::make_unique<Collector>(split)) };
            machine.ProcessString(bytes);
            return split;
        });
    }

    void RichPlacementTerminalTests::AnswersTheSessionFixtures()
    {
        RunSession([](const auto& setup) { return std::make_unique<RealTerminal>(setup); });
    }

    void RichPlacementTerminalTests::FollowsTheGridFixtures()
    {
        RunGrid([](const auto& setup) { return std::make_unique<RealTerminal>(setup); });
    }

    // Output arrives in whatever pieces the pipe makes of it.
    void RichPlacementTerminalTests::ASplitMessageIsOne()
    {
        RealTerminal terminal{ {} };
        terminal.Feed(L"\x1b]6473");
        terminal.Feed(L";0;");
        terminal.Feed(L"q\x1b");
        VERIFY_IS_TRUE(terminal.Replies().empty());
        terminal.Feed(L"\\");
        VERIFY_ARE_EQUAL(1u, terminal.Replies().size());
    }

    // The buffer is a ring. A page has to go with its line when the ring turns, and to be
    // gone when the line is.
    void RichPlacementTerminalTests::APageStaysWithItsLineInScrollback()
    {
        RealTerminal terminal{ { .rows = 6, .columns = 20, .scrollback = 3 } };
        terminal.Feed(Bytes(Load()["gridSetup"]));
        for (auto i = 0; i < 50; i++)
        {
            terminal.Feed(L"line\r\n");
        }
        terminal.Feed(L"\x1b[6;1H\x1b]6473;0;p;i=0b5e1d7a9c3f48266e1d90b7a4c2f853;r=1;c=5\x1b\\");
        for (auto i = 0; i < 8; i++)
        {
            const auto shown = terminal.Visible();
            VERIFY_ARE_EQUAL(1u, shown.size());
            VERIFY_ARE_EQUAL(5 - i, shown.at(0).top);
            terminal.Feed(L"\n");
        }
        terminal.Feed(L"\n");
        VERIFY_ARE_EQUAL(0u, terminal.Visible().size());
    }
}
