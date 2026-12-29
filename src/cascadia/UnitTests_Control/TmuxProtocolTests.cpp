// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalApp/TmuxProtocol.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Mullion;

namespace ControlUnitTests
{
    // What tmux says in control mode, and what it is told. See TmuxControl.cpp.
    class TmuxProtocolTests
    {
        BEGIN_TEST_CLASS(TmuxProtocolTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsLinesInAnyPieces);
        TEST_METHOD(ReadsIds);
        TEST_METHOD(ReadsLayouts);
        TEST_METHOD(RefusesBrokenLayouts);
        TEST_METHOD(ComparesLayouts);
        TEST_METHOD(DividesTheSpace);
        TEST_METHOD(FindsPanesInALayout);
        TEST_METHOD(QuotesText);
        TEST_METHOD(UnescapesText);
        TEST_METHOD(SendsKeys);
        TEST_METHOD(SendsLongTextInParts);
        TEST_METHOD(RestoresAPane);
        TEST_METHOD(RestoresAnAlternateScreen);
    };

    static std::vector<std::wstring> _lines(const std::wstring_view text, const size_t atOnce)
    {
        std::vector<std::wstring> lines;
        Tmux::LineReader reader;
        for (size_t i = 0; i < text.size(); i += atOnce)
        {
            reader.Feed(text.substr(i, atOnce), [&](std::wstring line) { lines.emplace_back(std::move(line)); });
        }
        return lines;
    }

    void TmuxProtocolTests::ReadsLinesInAnyPieces()
    {
        const std::vector<std::wstring> expected{ L"%begin 1 2 0", L"", L"caf\x00e9 \x4e2d", L"%end 1 2 0", L"%exit", L"\x1b" };
        for (const auto atOnce : { size_t{ 1 }, size_t{ 2 }, size_t{ 3 }, size_t{ 7 }, size_t{ 1000 } })
        {
            const auto lines = _lines(L"%begin 1 2 0\r\n\r\ncaf\x00e9 \x4e2d\n%end 1 2 0\r\n%exit\r\n\x1b", atOnce);
            VERIFY_ARE_EQUAL(expected.size(), lines.size());
            for (size_t i = 0; i < expected.size(); ++i)
            {
                VERIFY_ARE_EQUAL(expected[i], lines[i]);
            }
        }

        // The end can come in the middle of a line, when the connection is lost.
        const auto cut = _lines(L"%outp\x1b", 100);
        VERIFY_ARE_EQUAL(size_t{ 2 }, cut.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"\x1b" }, cut[1]);
    }

    void TmuxProtocolTests::ReadsIds()
    {
        VERIFY_ARE_EQUAL(int64_t{ 12 }, Tmux::Id(L'%', L"%12").value_or(-1));
        VERIFY_ARE_EQUAL(int64_t{ 0 }, Tmux::Id(L'@', L"@0").value_or(-1));
        for (const auto text : { L"", L"%", L"@12", L"%x", L"%-1", L"%99999999999" })
        {
            VERIFY_IS_FALSE(Tmux::Id(L'%', text).has_value(), text);
        }

        std::wstring_view line{ L"@1 name with spaces" };
        VERIFY_ARE_EQUAL(std::wstring{ L"@1" }, std::wstring{ Tmux::NextWord(line) });
        VERIFY_ARE_EQUAL(std::wstring{ L"name with spaces" }, std::wstring{ line });
    }

    void TmuxProtocolTests::ReadsLayouts()
    {
        const auto one = Tmux::ParseLayout(L"cafd,120x29,0,0,7");
        VERIFY_IS_TRUE(one.has_value());
        VERIFY_IS_TRUE(one->kind == Tmux::Layout::Kind::Pane);
        VERIFY_ARE_EQUAL(int64_t{ 7 }, one->pane);
        VERIFY_ARE_EQUAL(120, one->width);
        VERIFY_ARE_EQUAL(29, one->height);

        const auto nested = Tmux::ParseLayout(L"773d,120x29,0,0{60x29,0,0,0,29x29,61,0[29x14,61,0,1,29x14,61,15,3],29x29,91,0,2}");
        VERIFY_IS_TRUE(nested.has_value());
        VERIFY_IS_TRUE(nested->kind == Tmux::Layout::Kind::Columns);
        VERIFY_ARE_EQUAL(size_t{ 3 }, nested->children.size());
        VERIFY_IS_TRUE(nested->children[1].kind == Tmux::Layout::Kind::Rows);
        VERIFY_ARE_EQUAL(int64_t{ 3 }, nested->children[1].children[1].pane);
        VERIFY_ARE_EQUAL(int64_t{ 2 }, nested->children[2].pane);

        std::vector<int64_t> panes;
        nested->ForEachPane([&](const auto& leaf) { panes.push_back(leaf.pane); });
        VERIFY_ARE_EQUAL(size_t{ 4 }, panes.size());
        VERIFY_ARE_EQUAL(int64_t{ 1 }, panes[1]);
        VERIFY_IS_TRUE(nested->Contains(3));
        VERIFY_IS_FALSE(nested->Contains(4));
    }

    void TmuxProtocolTests::RefusesBrokenLayouts()
    {
        for (const auto text : { L"", L"cafd", L"cafd,", L"cafd,120", L"cafd,120x29,0", L"cafd,120x29,0,0", L"cafd,120x29,0,0{", L"cafd,120x29,0,0{60x29,0,0,0", L"cafd,120x29,0,0{60x29,0,0,0]", L"cafd,120x29,0,0,1,2" })
        {
            VERIFY_IS_FALSE(Tmux::ParseLayout(text).has_value(), text);
        }

        std::wstring deep{ L"cafd," };
        for (auto i = 0; i < 1000; ++i)
        {
            deep += L"9x9,0,0{";
        }
        VERIFY_IS_FALSE(Tmux::ParseLayout(deep).has_value());
    }

    void TmuxProtocolTests::ComparesLayouts()
    {
        const auto two = *Tmux::ParseLayout(L"a,120x29,0,0{60x29,0,0,0,59x29,61,0,1}");
        VERIFY_IS_TRUE(two.SameShape(*Tmux::ParseLayout(L"b,80x20,0,0{20x20,0,0,0,59x20,21,0,1}")));
        VERIFY_IS_FALSE(two.SameShape(*Tmux::ParseLayout(L"c,120x29,0,0{60x29,0,0,1,59x29,61,0,0}")));
        VERIFY_IS_FALSE(two.SameShape(*Tmux::ParseLayout(L"d,120x29,0,0[120x14,0,0,0,120x14,0,15,1]")));
        VERIFY_IS_FALSE(two.SameShape(*Tmux::ParseLayout(L"e,120x29,0,0,0")));
    }

    void TmuxProtocolTests::DividesTheSpace()
    {
        const auto three = *Tmux::ParseLayout(L"04d9,119x29,0,0{59x29,0,0,0,29x29,60,0,1,29x29,90,0,2}");
        VERIFY_ARE_EQUAL(0.5f, three.Share(0, 1, 3));
        VERIFY_ARE_EQUAL(0.75f, three.Share(0, 2, 3));
        VERIFY_ARE_EQUAL(0.5f, three.Share(1, 2, 3));

        // 1000 wide with cells of 8: 125 of them, and one of these is what the last pane doesn't use.
        VERIFY_ARE_EQUAL(124, Tmux::CellsIn(1000, 8));
        VERIFY_ARE_EQUAL(2, Tmux::CellsIn(5, 8));
        VERIFY_ARE_EQUAL(2, Tmux::CellsIn(1000, 0));
    }

    void TmuxProtocolTests::FindsPanesInALayout()
    {
        const auto nested = *Tmux::ParseLayout(L"773d,120x29,0,0{60x29,0,0,0,29x29,61,0[29x14,61,0,1,29x14,61,15,3],29x29,91,0,2}");
        VERIFY_ARE_EQUAL(4, nested.Panes());
        VERIFY_ARE_EQUAL(int64_t{ 0 }, nested.FirstPane());
        VERIFY_ARE_EQUAL(int64_t{ 1 }, nested.children[1].FirstPane());

        const auto [parent, index] = nested.ParentOf(3);
        VERIFY_IS_TRUE(parent == &nested.children[1]);
        VERIFY_ARE_EQUAL(size_t{ 1 }, index);
        VERIFY_IS_TRUE(nested.ParentOf(2).first == &nested);
        VERIFY_IS_TRUE(nested.ParentOf(9).first == nullptr);
    }

    void TmuxProtocolTests::QuotesText()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"'a $HOME #{pane_id}'" }, Tmux::Quote(L"a $HOME #{pane_id}"));
        VERIFY_ARE_EQUAL(std::wstring{ L"'it'\\''s'" }, Tmux::Quote(L"it's"));
        // A line end would end the command.
        VERIFY_ARE_EQUAL(std::wstring{ L"'ab'" }, Tmux::Quote(L"a\nb"));
    }

    void TmuxProtocolTests::UnescapesText()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"\x1b[31mred\x1b[m\r\n" }, Tmux::Unescape(L"\\033[31mred\\033[m\\015\\012"));
        VERIFY_ARE_EQUAL(std::wstring{ L"C:\\new" }, Tmux::Unescape(L"C:\\134new"));
        VERIFY_ARE_EQUAL(std::wstring{ L"C:\\new" }, Tmux::Unescape(L"C:\\\\new"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\\033" }, Tmux::Unescape(L"\\\\033"));
        VERIFY_ARE_EQUAL(std::wstring{ L"caf\x00e9 \xd83d\xde00" }, Tmux::Unescape(L"caf\x00e9 \xd83d\xde00"));
        VERIFY_ARE_EQUAL(std::wstring{ L"\\0" }, Tmux::Unescape(L"\\0"));
        VERIFY_ARE_EQUAL(std::wstring{}, Tmux::Unescape(L""));
    }

    void TmuxProtocolTests::SendsKeys()
    {
        VERIFY_ARE_EQUAL(size_t{ 0 }, Tmux::SendKeys(1, L"").size());

        const auto commands = Tmux::SendKeys(3, L"a\r\x00e9\xd83d\xde00");
        VERIFY_ARE_EQUAL(size_t{ 1 }, commands.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"send-keys -t %3 0x61 0xd 0xe9 0x1f600\n" }, commands[0]);
    }

    void TmuxProtocolTests::SendsLongTextInParts()
    {
        const auto commands = Tmux::SendKeys(3, std::wstring(1001, L'x'));
        VERIFY_ARE_EQUAL(size_t{ 3 }, commands.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"send-keys -t %3 0x78\n" }, commands[2]);
    }

    void TmuxProtocolTests::RestoresAPane()
    {
        const auto plain = Tmux::PaneState::Parse(L"pane=%4 x=5 y=2 rows=24 alt=0 top=0 bottom=23 cursor=1 wrap=1 paste=");
        VERIFY_IS_TRUE(plain.has_value());
        VERIFY_ARE_EQUAL(int64_t{ 4 }, plain->pane);
        // Without a history, tmux answers with the first line of the screen.
        VERIFY_ARE_EQUAL(std::wstring{ L"a\r\n\x1b[1mb\x1b[m\x1b[3;6H" }, plain->Restore({ L"a" }, {}, { L"a", L"\\033[1mb" }));

        const auto scrolled = Tmux::PaneState::Parse(L"pane=%4 history=1 x=5 y=2 rows=24 bottom=23 cursor=1 wrap=1");
        VERIFY_ARE_EQUAL(std::wstring{ L"old\x1b[m\r\na\x1b[m\x1b[3;6H" }, scrolled->Restore({ L"old" }, { L"" }, { L"a" }));

        const auto busy = Tmux::PaneState::Parse(L"pane=%4 x=0 y=6 rows=24 top=4 bottom=20 cursor=0 wrap=0 origin=1 cursorkeys=1 move=1 sgr=1 paste=1");
        VERIFY_IS_TRUE(busy.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"\x1b[m\x1b[5;21r\x1b[?1h\x1b[?7l\x1b[?1003h\x1b[?1006h\x1b[?2004h\x1b[?6h\x1b[?25l\x1b[3;1H" }, busy->Restore({}, {}, {}));

        VERIFY_IS_FALSE(Tmux::PaneState::Parse(L"x=5 y=2").has_value());
        VERIFY_IS_FALSE(Tmux::PaneState::Parse(L"").has_value());
    }

    void TmuxProtocolTests::RestoresAnAlternateScreen()
    {
        const auto state = Tmux::PaneState::Parse(L"pane=%4 x=1 y=1 rows=24 alt=1 savedx=9 savedy=3 bottom=23 cursor=1 wrap=1");
        VERIFY_IS_TRUE(state.has_value());
        VERIFY_IS_TRUE(state->alternate);
        VERIFY_ARE_EQUAL(std::wstring{ L"shell\x1b[m\x1b[4;10H\x1b[?1049h\x1b[Hfull\x1b[m\x1b[2;2H" }, state->Restore({}, { L"shell" }, { L"full" }));
    }
}
