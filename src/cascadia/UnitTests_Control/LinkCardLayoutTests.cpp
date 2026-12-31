// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalControl/LinkCardLayout.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal::LinkCard;

namespace ControlUnitTests
{
    // Where the link card goes, how it resizes, what its one line gives up, and how
    // its rows of fields are edited.
    class LinkCardLayoutTests
    {
        BEGIN_TEST_CLASS(LinkCardLayoutTests)
        END_TEST_CLASS()

        TEST_METHOD(EveryKindHasASize);
        TEST_METHOD(NoLengthIsNegative);
        TEST_METHOD(AltGrIsTyping);
        TEST_METHOD(FindsTheLinkInItsRow);
        TEST_METHOD(TwoLinksWithOneAddress);
        TEST_METHOD(OnlyAChosenLimitShrinksIt);
        TEST_METHOD(OpensOnTheSideWithRoom);
        TEST_METHOD(StaysInsideThePane);
        TEST_METHOD(ALineStaysAtItsLink);
        TEST_METHOD(NoTallerThanItsText);
        TEST_METHOD(GripsKeepTheLinkSideStill);
        TEST_METHOD(ResizingHoldsTheOtherEdge);
        TEST_METHOD(ALineKeepsItsWiderWidth);
        TEST_METHOD(TheLineDropsPartsInOrder);
        TEST_METHOD(TheProjectShortensFirst);
        TEST_METHOD(FieldsLeaveWhole);
        TEST_METHOD(GroupsStandSideBySideWhenNothingWraps);
        TEST_METHOD(MovingWithinARow);
        TEST_METHOD(MovingBetweenRows);
        TEST_METHOD(OneFieldMakesNoSecondRow);
        TEST_METHOD(SteppingSkipsEmptyRows);
        TEST_METHOD(EmptyRowsAreNoChange);
        TEST_METHOD(AddingAndRemoving);
        TEST_METHOD(SaysHowLongAgo);
        TEST_METHOD(NamesKeepTheirCapital);
        TEST_METHOD(WritesSizes);
        TEST_METHOD(SplitsAnAddress);
        TEST_METHOD(FindsLostIcons);
    };

    static const Extent Pane{ 1200, 800 };

    static std::wstring Text(const RowEditor::Rows& rows)
    {
        std::wstring text;
        for (const auto& row : rows)
        {
            text += L"[";
            for (const auto& key : row)
            {
                text += key + L" ";
            }
            text += L"]";
        }
        return text;
    }

    void LinkCardLayoutTests::EveryKindHasASize()
    {
        for (const auto shape : { Shape::Item, Shape::Message, Shape::File, Shape::Image, Shape::Page })
        {
            VERIFY_ARE_EQUAL(760.0, DefaultSize(shape, true).width);
            VERIFY_IS_TRUE(DefaultSize(shape, false).width >= MinCardWidth);
            VERIFY_IS_TRUE(DefaultSize(shape, false).height >= MinCardHeight);
        }
        VERIFY_ARE_EQUAL(640.0, DefaultSize(Shape::Link, true).width);
        VERIFY_ARE_EQUAL(440.0, DefaultSize(Shape::Message, false).width);
        VERIFY_ARE_EQUAL(320.0, DefaultSize(Shape::Message, false).height);
        // A web page itself needs more room than what it says about itself.
        VERIFY_IS_TRUE(DefaultSize(Shape::Page, false, 0, 0, true).width > DefaultSize(Shape::Page, false).width);
        VERIFY_ARE_EQUAL(500.0, DefaultSize(Shape::Page, false, 500, 720, true).width);
        VERIFY_ARE_EQUAL(480.0, DefaultSize(Shape::Item, false, 0, 0, true).width);
    }

    void LinkCardLayoutTests::OnlyAChosenLimitShrinksIt()
    {
        VERIFY_ARE_EQUAL(760.0, DefaultSize(Shape::Item, true, 640, 720).width);
        VERIFY_ARE_EQUAL(500.0, DefaultSize(Shape::Item, true, 500, 720).width);
        VERIFY_ARE_EQUAL(480.0, DefaultSize(Shape::Item, false, 500, 300).width);
        VERIFY_ARE_EQUAL(300.0, DefaultSize(Shape::Item, false, 500, 300).height);
        VERIFY_ARE_EQUAL(480.0, DefaultSize(Shape::Item, false, 0, -1).width);
    }

    void LinkCardLayoutTests::OpensOnTheSideWithRoom()
    {
        const auto at = [](const double top) { return Box{ 100, top, 400, top + 20 }; };
        VERIFY_IS_TRUE(ChooseSide(at(40), 800, 360) == Side::Below);
        VERIFY_IS_TRUE(ChooseSide(at(700), 800, 360) == Side::Above);
        // Room for neither: the larger side.
        VERIFY_IS_TRUE(ChooseSide(at(120), 300, 360) == Side::Below);
        VERIFY_IS_TRUE(ChooseSide(at(200), 300, 360) == Side::Above);
        VERIFY_ARE_EQUAL(64.0, TopFor(Side::Below, at(40), 200));
        VERIFY_ARE_EQUAL(496.0, TopFor(Side::Above, at(700), 200));
    }

    void LinkCardLayoutTests::StaysInsideThePane()
    {
        for (const auto paneWidth : { 200.0, 360.0, 700.0, 1200.0 })
        {
            const auto width = WidthFor(760, true, paneWidth);
            VERIFY_IS_TRUE(width <= paneWidth - 2 * PanePadding);
            for (auto x = 0.0; x <= paneWidth; x += 50)
            {
                const auto anchor = Place({ x, 100, x + 40, 120 }, x, { paneWidth, 800 }, width, 360);
                VERIFY_IS_TRUE(anchor.left >= PanePadding);
                VERIFY_IS_TRUE(anchor.left + width <= paneWidth - PanePadding + 0.001);
            }
        }
        VERIFY_IS_FALSE(Place({ 100, 100, 400, 120 }, 200, Pane, 480, 360).growsLeft);
        VERIFY_ARE_EQUAL(188.0, Place({ 100, 100, 400, 120 }, 200, Pane, 480, 360).left);
        VERIFY_ARE_EQUAL(124.0, Place({ 100, 100, 400, 120 }, std::nullopt, Pane, 480, 360).left);
        VERIFY_IS_TRUE(Place({ 900, 100, 1100, 120 }, 1000, Pane, 480, 360).growsLeft);
    }

    void LinkCardLayoutTests::ALineStaysAtItsLink()
    {
        // A full card somebody made 1253 wide, and a line of 836 at a link on the right.
        const Box link{ 1355, 164, 1459, 180 };
        const auto wide = Place(link, 1395, { 2200, 1300 }, 1253, 679);
        VERIFY_IS_TRUE(wide.growsLeft);
        VERIFY_IS_TRUE(wide.left + 836 < link.left);
        VERIFY_ARE_EQUAL(1407.0, LineLeft(link, 1395, wide.left, 836) + 836);
        // With room for both forms nothing changes.
        VERIFY_ARE_EQUAL(188.0, LineLeft({ 100, 100, 400, 120 }, 200, 188, 700));

        for (const auto paneWidth : { 700.0, 1200.0, 2560.0 })
        {
            for (const auto full : { 480.0, 1253.0, 3000.0 })
            {
                for (const auto wanted : { 240.0, 500.0, 836.0 })
                {
                    const auto width = std::min(wanted, paneWidth - 2 * PanePadding);
                    const auto widest = std::max(width, std::min(full, paneWidth - 2 * PanePadding));
                    for (auto x = 20.0; x <= paneWidth - 20; x += 20)
                    {
                        const Box at{ x - 10, 100, x + 10, 120 };
                        const auto start = Place(at, x, { paneWidth, 800 }, widest, 360).left;
                        // The card is kept in the pane after that.
                        const auto left = Limit(LineLeft(at, x, start, width), PanePadding, paneWidth - PanePadding - width);
                        VERIFY_IS_TRUE(left <= x);
                        VERIFY_IS_TRUE(left + width >= x);
                    }
                }
            }
        }
    }

    void LinkCardLayoutTests::NoTallerThanItsText()
    {
        VERIFY_ARE_EQUAL(300.0, HeightFor(360, 300, 600, false));
        VERIFY_ARE_EQUAL(360.0, HeightFor(360, 900, 600, false));
        VERIFY_ARE_EQUAL(200.0, HeightFor(360, 900, 200, false));
        // Short text is not stretched to the least height, but waiting for text is.
        VERIFY_ARE_EQUAL(120.0, HeightFor(360, 120, 600, false));
        VERIFY_ARE_EQUAL(360.0, HeightFor(360, 120, 600, true));
        VERIFY_ARE_EQUAL(MinCardHeight, HeightFor(100, 120, 600, true));
    }

    void LinkCardLayoutTests::GripsKeepTheLinkSideStill()
    {
        for (const auto side : { Side::Below, Side::Above })
        {
            const auto away = side == Side::Below ? 1 : -1;
            for (const auto growsLeft : { false, true })
            {
                const auto grips = GripsFor(false, side, growsLeft, false);
                VERIFY_ARE_EQUAL(size_t{ 5 }, grips.size());
                VERIFY_IS_TRUE(std::all_of(grips.begin(), grips.end(), [&](const auto& g) { return g.y != -away; }));
                VERIFY_IS_TRUE(grips.back() == Grip({ growsLeft ? -1 : 1, away, true }));
                VERIFY_ARE_EQUAL(size_t{ 8 }, GripsFor(false, side, growsLeft, true).size());
            }
        }
        const auto line = GripsFor(true, Side::Below, false, false);
        VERIFY_ARE_EQUAL(size_t{ 2 }, line.size());
        VERIFY_IS_TRUE(std::all_of(line.begin(), line.end(), [](const auto& g) { return g.y == 0; }));
    }

    void LinkCardLayoutTests::ResizingHoldsTheOtherEdge()
    {
        const Box card{ 200, 100, 680, 460 };
        const Extent least{ 320, 256 };
        auto r = Resize({ 1, 1 }, card, 50, 40, least, Pane, 600, false);
        VERIFY_ARE_EQUAL(200.0, r.left);
        VERIFY_ARE_EQUAL(530.0, r.size.width);
        VERIFY_ARE_EQUAL(400.0, r.size.height);
        r = Resize({ -1, 0 }, card, -50, 40, least, Pane, 600, false);
        VERIFY_ARE_EQUAL(150.0, r.left);
        VERIFY_ARE_EQUAL(530.0, r.size.width);
        VERIFY_ARE_EQUAL(360.0, r.size.height);
        // The right edge stays put when the left one meets a limit.
        r = Resize({ -1, 0 }, card, 900, 0, least, Pane, 600, false);
        VERIFY_ARE_EQUAL(360.0, r.left);
        VERIFY_ARE_EQUAL(320.0, r.size.width);
        r = Resize({ -1, -1 }, card, -900, -900, least, Pane, 600, true);
        VERIFY_ARE_EQUAL(PanePadding, r.left);
        VERIFY_ARE_EQUAL(PanePadding, r.top);
        VERIFY_ARE_EQUAL(452.0, r.size.height);
        r = Resize({ 1, 1 }, card, 9000, 9000, least, Pane, 600, false);
        VERIFY_ARE_EQUAL(992.0, r.size.width);
        VERIFY_ARE_EQUAL(600.0, r.size.height);
    }

    void LinkCardLayoutTests::ALineKeepsItsWiderWidth()
    {
        VERIFY_ARE_EQUAL(760.0, LineWidthToSave(760, 500, 480));
        VERIFY_ARE_EQUAL(900.0, LineWidthToSave(760, 900, 480));
        VERIFY_ARE_EQUAL(500.0, LineWidthToSave(760, 500, 700));
    }

    void LinkCardLayoutTests::TheLineDropsPartsInOrder()
    {
        VERIFY_IS_TRUE(LineLookFor(660).time);
        VERIFY_IS_FALSE(LineLookFor(659).time);
        VERIFY_IS_TRUE(LineLookFor(560).number);
        VERIFY_IS_FALSE(LineLookFor(559).number);
        VERIFY_IS_TRUE(LineLookFor(440).stateWord);
        VERIFY_IS_FALSE(LineLookFor(439).stateWord);
        VERIFY_IS_FALSE(FullLookFor(559).owner);
        VERIFY_IS_TRUE(FullLookFor(400).roomy);
        VERIFY_IS_FALSE(FullLookFor(399).roomy);
    }

    void LinkCardLayoutTests::TheProjectShortensFirst()
    {
        const std::vector<Part> parts{ { 300, 1 }, { 40 }, { 100, 2 } };
        VERIFY_ARE_EQUAL(300.0, FitLine(parts, 8, 456)[0]);
        VERIFY_ARE_EQUAL(100.0, FitLine(parts, 8, 456)[2]);
        VERIFY_ARE_EQUAL(300.0, FitLine(parts, 8, 400)[0]);
        VERIFY_ARE_EQUAL(44.0, FitLine(parts, 8, 400)[2]);
        const auto narrow = FitLine(parts, 8, 256);
        VERIFY_ARE_EQUAL(200.0, narrow[0]);
        VERIFY_ARE_EQUAL(40.0, narrow[1]);
        VERIFY_ARE_EQUAL(0.0, narrow[2]);
        VERIFY_IS_TRUE(FitLine({}, 8, 100).empty());
    }

    void LinkCardLayoutTests::FieldsLeaveWhole()
    {
        VERIFY_ARE_EQUAL(size_t{ 3 }, FitFields({ 100, 100, 100 }, 16, 20, 332));
        // Two fields would fit, but not with the "+1" that then has to follow.
        VERIFY_ARE_EQUAL(size_t{ 1 }, FitFields({ 100, 100, 100 }, 16, 20, 230));
        VERIFY_ARE_EQUAL(size_t{ 2 }, FitFields({ 100, 100, 100 }, 16, 20, 252));
        VERIFY_ARE_EQUAL(size_t{ 1 }, FitFields({ 400, 100 }, 16, 20, 200));
        VERIFY_ARE_EQUAL(size_t{ 0 }, FitFields({}, 16, 20, 200));
    }

    void LinkCardLayoutTests::GroupsStandSideBySideWhenNothingWraps()
    {
        VERIFY_ARE_EQUAL(2, GroupColumns({ 300, 200 }, 626, 24));
        // The widest one decides, wherever it is.
        VERIFY_ARE_EQUAL(1, GroupColumns({ 301, 200 }, 626, 24));
        VERIFY_ARE_EQUAL(1, GroupColumns({ 200, 301 }, 626, 24));
        VERIFY_ARE_EQUAL(2, GroupColumns({ 200, 200, 200 }, 626, 24));
        VERIFY_ARE_EQUAL(3, GroupColumns({ 180, 180, 180 }, 626, 24));
        // Short values still get room to breathe.
        VERIFY_ARE_EQUAL(1, GroupColumns({ 90, 90 }, 403, 24));
        VERIFY_ARE_EQUAL(1, GroupColumns({ 900 }, 200, 24));
        VERIFY_ARE_EQUAL(1, GroupColumns({}, 626, 24));
    }

    void LinkCardLayoutTests::MovingWithinARow()
    {
        RowEditor editor{ { { L"a", L"b", L"c" } } };
        editor.Move(0, -1);
        VERIFY_ARE_EQUAL(std::wstring{ L"[a b c ]" }, Text(editor.rows));
        editor.Move(0, 1);
        editor.Move(0, 1);
        VERIFY_ARE_EQUAL(std::wstring{ L"[b c a ]" }, Text(editor.rows));
        VERIFY_ARE_EQUAL(size_t{ 2 }, editor.column);
        editor.MoveTo(0, 0);
        VERIFY_ARE_EQUAL(std::wstring{ L"[a b c ]" }, Text(editor.rows));
        VERIFY_IS_FALSE(editor.Changed());
    }

    void LinkCardLayoutTests::MovingBetweenRows()
    {
        RowEditor editor{ { { L"a", L"b" }, { L"c" } } };
        editor.Select(0, 1);
        editor.Move(1, 0);
        VERIFY_ARE_EQUAL(std::wstring{ L"[a ][c b ]" }, Text(editor.rows));
        VERIFY_ARE_EQUAL(size_t{ 1 }, editor.row);
        editor.Move(1, 0);
        VERIFY_ARE_EQUAL(std::wstring{ L"[a ][c ][b ]" }, Text(editor.rows));
        VERIFY_ARE_EQUAL(size_t{ 2 }, editor.row);
        RowEditor up{ { { L"a", L"b" } } };
        up.Move(-1, 0);
        VERIFY_ARE_EQUAL(std::wstring{ L"[a ][b ]" }, Text(up.rows));
        VERIFY_ARE_EQUAL(size_t{ 0 }, up.row);
    }

    void LinkCardLayoutTests::OneFieldMakesNoSecondRow()
    {
        RowEditor editor{ { { L"a" } } };
        VERIFY_IS_FALSE(editor.CanMoveRow(1));
        VERIFY_IS_FALSE(editor.CanMoveRow(-1));
        editor.Move(1, 0);
        editor.Move(-1, 0);
        editor.MoveToNewRow();
        VERIFY_ARE_EQUAL(std::wstring{ L"[a ]" }, Text(editor.rows));
    }

    void LinkCardLayoutTests::SteppingSkipsEmptyRows()
    {
        RowEditor editor{ { { L"a", L"b" }, {}, { L"c" } } };
        editor.Select(0, 1);
        editor.Step(1, 0);
        VERIFY_ARE_EQUAL(size_t{ 2 }, editor.row);
        VERIFY_ARE_EQUAL(size_t{ 0 }, editor.column);
        editor.Step(1, 0);
        VERIFY_ARE_EQUAL(size_t{ 2 }, editor.row);
        editor.Step(-1, 0);
        VERIFY_ARE_EQUAL(size_t{ 0 }, editor.row);
        editor.Step(0, 1);
        editor.Step(0, 1);
        VERIFY_ARE_EQUAL(size_t{ 1 }, editor.column);
    }

    void LinkCardLayoutTests::EmptyRowsAreNoChange()
    {
        RowEditor editor;
        VERIFY_ARE_EQUAL(size_t{ 1 }, editor.rows.size());
        VERIFY_IS_FALSE(editor.HasSelection());
        VERIFY_IS_FALSE(editor.Changed());
        editor.AddRow();
        VERIFY_IS_FALSE(editor.Changed());
        editor.Insert(1, 0, L"a");
        VERIFY_IS_TRUE(editor.Changed());
        VERIFY_ARE_EQUAL(std::wstring{ L"[a ]" }, Text(RowEditor::Filled(editor.rows)));
    }

    void LinkCardLayoutTests::AddingAndRemoving()
    {
        RowEditor editor{ { { L"a", L"b" }, { L"c" } } };
        editor.Insert(0, 1, L"x");
        VERIFY_ARE_EQUAL(std::wstring{ L"[a x b ][c ]" }, Text(editor.rows));
        VERIFY_ARE_EQUAL(size_t{ 1 }, editor.column);
        editor.Replace(L"y");
        VERIFY_IS_TRUE(editor.RowOf(L"y") == std::optional<size_t>{ 0 });
        VERIFY_IS_FALSE(editor.RowOf(L"x").has_value());
        editor.Select(0, 2);
        editor.Remove();
        VERIFY_ARE_EQUAL(size_t{ 1 }, editor.column);
        editor.RemoveRow(0);
        VERIFY_ARE_EQUAL(std::wstring{ L"[c ]" }, Text(editor.rows));
        editor.Remove();
        editor.Remove();
        VERIFY_ARE_EQUAL(std::wstring{ L"[]" }, Text(editor.rows));
        editor.RemoveRow(0);
        editor.Step(1, 0);
        VERIFY_IS_FALSE(editor.HasSelection());
    }

    void LinkCardLayoutTests::NoLengthIsNegative()
    {
        VERIFY_ARE_EQUAL(12.5, Length(12.5));
        VERIFY_ARE_EQUAL(0.0, Length(0));
        // The picture of a web page in a pane one letter wide.
        VERIFY_ARE_EQUAL(0.0, Length(std::round((15.0 - 28) * 17 / 40)));
        VERIFY_ARE_EQUAL(0.0, Length(std::numeric_limits<double>::quiet_NaN()));

        // Whatever the pane, a card in it has a size that can be set.
        for (auto pane = 2 * PanePadding + 1; pane < 60; ++pane)
        {
            for (const auto line : { false, true })
            {
                const auto width = WidthFor(480, line, pane);
                VERIFY_IS_TRUE(width > 0 && width <= pane);
                for (const auto part : FitLine({ { 90, 0 }, { 200, 1 }, { 300, 2 } }, 8, width - 120))
                {
                    VERIFY_IS_TRUE(part >= 0);
                }
            }
            VERIFY_IS_TRUE(HeightFor(300, 200, pane - 2 * PanePadding, false) > 0);
        }
    }

    void LinkCardLayoutTests::AltGrIsTyping()
    {
        VERIFY_IS_FALSE(IsShortcut(false, false));
        VERIFY_IS_TRUE(IsShortcut(true, false));
        VERIFY_IS_TRUE(IsShortcut(false, true));
        VERIFY_IS_FALSE(IsShortcut(true, true));

        for (const auto typed : { L'a', L' ', L'@', L'\u00e9', L'\u0491' })
        {
            VERIFY_IS_TRUE(IsTyped(typed));
        }
        // Ctrl+C, Backspace, Enter, Esc and Ctrl+Backspace.
        for (const auto key : { L'\x03', L'\b', L'\r', L'\x1b', L'\x7f' })
        {
            VERIFY_IS_FALSE(IsTyped(key));
        }
    }

    void LinkCardLayoutTests::FindsTheLinkInItsRow()
    {
        const std::string row{ "ab.LLLL.LL" };
        const auto at = [&](const int32_t column) {
            return LinkColumns(column, static_cast<int32_t>(row.size()), [&](const int32_t c) { return row.at(c) == 'L'; });
        };
        VERIFY_IS_TRUE(std::pair(3, 6) == at(3));
        VERIFY_IS_TRUE(std::pair(3, 6) == at(5));
        // Up to the last column, and not a column further.
        VERIFY_IS_TRUE(std::pair(8, 9) == at(8));
        VERIFY_IS_TRUE(std::pair(0, 0) == LinkColumns(0, 1, [](int32_t) { return true; }));
        // The text moved on since: the cell itself is all there is.
        VERIFY_IS_TRUE(std::pair(1, 1) == at(1));
    }

    void LinkCardLayoutTests::TwoLinksWithOneAddress()
    {
        const std::vector<std::string> rows{ "..LL.LLL", "LLL...LL", "LLLLLLLL" };
        auto asked = 0;
        const auto same = [&](const Cell from, const Cell to) {
            return IsSameLink(from, to, 8, [&](const Cell& cell) {
                ++asked;
                return rows.at(cell.row).at(cell.column) == 'L';
            });
        };
        VERIFY_IS_TRUE(same({ 2, 0 }, { 3, 0 }));
        VERIFY_IS_FALSE(same({ 2, 0 }, { 5, 0 }));
        // Over the end of a row, in either direction.
        VERIFY_IS_TRUE(same({ 5, 0 }, { 2, 1 }));
        VERIFY_IS_TRUE(same({ 2, 1 }, { 5, 0 }));
        VERIFY_IS_TRUE(same({ 6, 1 }, { 7, 2 }));
        VERIFY_IS_FALSE(same({ 5, 0 }, { 6, 1 }));
        // Too far apart to be one link, and no pane at all: nothing is looked at.
        asked = 0;
        VERIFY_IS_FALSE(same({ 0, 0 }, { 0, 9 }));
        VERIFY_IS_FALSE(IsSameLink({ 0, 0 }, { 1, 0 }, 0, [&](const Cell&) { ++asked; return true; }));
        VERIFY_ARE_EQUAL(0, asked);
    }

    void LinkCardLayoutTests::SaysHowLongAgo()
    {
        constexpr int64_t now = 1'800'000'000;
        const auto ago = [&](const int64_t seconds) { return Ago(now - seconds, now); };
        VERIFY_ARE_EQUAL(std::wstring{ L"just now" }, ago(-100));
        VERIFY_ARE_EQUAL(std::wstring{ L"just now" }, ago(59));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 min ago" }, ago(60));
        VERIFY_ARE_EQUAL(std::wstring{ L"2 h ago" }, ago(2 * 3600 + 5));
        VERIFY_ARE_EQUAL(std::wstring{ L"yesterday" }, ago(86400));
        VERIFY_ARE_EQUAL(std::wstring{ L"3 d ago" }, ago(3 * 86400));
        VERIFY_ARE_EQUAL(std::wstring{ L"29 d ago" }, ago(29 * 86400));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 mo ago" }, ago(31 * 86400));
        VERIFY_ARE_EQUAL(std::wstring{ L"2 y ago" }, ago(800 * 86400));
        VERIFY_ARE_EQUAL(std::wstring{ L"Yesterday" }, StartUpper(ago(86400)));
        VERIFY_ARE_EQUAL(std::wstring{ L"2 h ago" }, StartUpper(ago(7200)));
    }

    void LinkCardLayoutTests::NamesKeepTheirCapital()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"pull requests" }, InSentence(L"Pull requests", L"GitHub"));
        VERIFY_ARE_EQUAL(std::wstring{ L"commits" }, InSentence(L"Commits", L"GitHub"));
        VERIFY_ARE_EQUAL(std::wstring{ L"Jira tickets" }, InSentence(L"Jira tickets", L"Jira"));
        VERIFY_ARE_EQUAL(std::wstring{ L"Stith" }, InSentence(L"Stith", L"Stith"));
        // Only the whole word is the name.
        VERIFY_ARE_EQUAL(std::wstring{ L"slacker notes" }, InSentence(L"Slacker notes", L"Slack"));
        // A name, whoever's it is.
        VERIFY_ARE_EQUAL(std::wstring{ L"GitHub checks" }, InSentence(L"GitHub checks", L""));
        VERIFY_ARE_EQUAL(std::wstring{ L"PDF files" }, InSentence(L"PDF files", L""));
        // A capital in a later word says nothing about the first.
        VERIFY_ARE_EQUAL(std::wstring{ L"tickets in Jira" }, InSentence(L"Tickets in Jira", L"Jira"));
        VERIFY_ARE_EQUAL(std::wstring{ L"web pages" }, InSentence(L"web pages", L""));
        VERIFY_ARE_EQUAL(std::wstring{}, InSentence(L"", L"Jira"));
    }

    void LinkCardLayoutTests::WritesSizes()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"1 byte" }, FileSize(1));
        VERIFY_ARE_EQUAL(std::wstring{ L"1023 bytes" }, FileSize(1023));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 KB" }, FileSize(1024));
        VERIFY_ARE_EQUAL(std::wstring{ L"3.1 KB" }, FileSize(3174));
        VERIFY_ARE_EQUAL(std::wstring{ L"412 KB" }, FileSize(412 * 1024));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 MB" }, FileSize(1024 * 1024 - 1));
        VERIFY_ARE_EQUAL(std::wstring{ L"1.8 MB" }, FileSize(1887437));
        VERIFY_ARE_EQUAL(std::wstring{ L"1280 \u00d7 800" }, Dimensions(1280, 800));
        VERIFY_ARE_EQUAL(std::wstring{}, Dimensions(0, 800));
        VERIFY_ARE_EQUAL(std::wstring{ L"700 wide" }, SizeText({ 699.6, 40 }, true));
        VERIFY_ARE_EQUAL(std::wstring{ L"480 \u00d7 360" }, SizeText({ 480, 360 }, false));
    }

    void LinkCardLayoutTests::SplitsAnAddress()
    {
        auto a = SplitAddress(L"https://example.com/journal?x=1");
        VERIFY_ARE_EQUAL(std::wstring{ L"https://" }, a.scheme);
        VERIFY_ARE_EQUAL(std::wstring{ L"example.com" }, a.host);
        VERIFY_ARE_EQUAL(std::wstring{ L"/journal?x=1" }, a.rest);
        a = SplitAddress(L"https://example.com");
        VERIFY_ARE_EQUAL(std::wstring{ L"example.com" }, a.host);
        VERIFY_ARE_EQUAL(std::wstring{}, a.rest);
        // The name before the @ must not be the part that stands out.
        a = SplitAddress(L"https://example.com@example.net/a@b");
        VERIFY_ARE_EQUAL(std::wstring{ L"example.net" }, a.host);
        VERIFY_ARE_EQUAL(std::wstring{ L"/a@b" }, a.rest);
        a = SplitAddress(L"ACME-142");
        VERIFY_ARE_EQUAL(std::wstring{ L"ACME-142" }, a.rest);

        VERIFY_ARE_EQUAL(std::wstring{ L"example.net" }, HostEnd(L"example.net", 11));
        VERIFY_ARE_EQUAL(std::wstring{ L"\u2026example.net" }, HostEnd(L"docs.example.com.example.net", 11));
        VERIFY_ARE_EQUAL(std::wstring{ L"\u2026example.net" }, HostEnd(L"docs.example.com.example.net", 12));

        VERIFY_IS_TRUE(IsHostName(L"Learn.Example.com", L"learn.example.com"));
        VERIFY_IS_TRUE(IsHostName(L"example.com", L"www.example.com"));
        VERIFY_IS_FALSE(IsHostName(L"Example", L"example.com"));
        VERIFY_IS_FALSE(IsHostName(L"", L"example.com"));
    }

    void LinkCardLayoutTests::FindsLostIcons()
    {
        // Half of the pixels in one colour, the rest see-through.
        const auto icon = [](const uint8_t red, const uint8_t green, const uint8_t blue) {
            std::vector<uint8_t> pixels;
            for (auto i = 0; i < 8; ++i)
            {
                pixels.insert(pixels.end(), { blue, green, red, static_cast<uint8_t>(i % 2 ? 255 : 0) });
            }
            return pixels;
        };
        const auto lostOnDark = [](const std::vector<uint8_t>& pixels) { return IsLostOn(pixels, 0x2c, 0x2c, 0x2c); };
        const auto lostOnLight = [](const std::vector<uint8_t>& pixels) { return IsLostOn(pixels, 0xff, 0xff, 0xff); };

        VERIFY_IS_TRUE(lostOnDark(icon(0x24, 0x29, 0x2f)));
        VERIFY_IS_TRUE(lostOnDark(icon(0, 0, 0)));
        VERIFY_IS_FALSE(lostOnDark(icon(255, 255, 255)));
        VERIFY_IS_FALSE(lostOnDark(icon(0xff, 0x45, 0)));
        VERIFY_IS_TRUE(lostOnLight(icon(255, 255, 255)));
        VERIFY_IS_FALSE(lostOnLight(icon(0x24, 0x29, 0x2f)));

        // A white letter on black can be read.
        auto mixed = icon(0, 0, 0);
        const auto white = icon(255, 255, 255);
        mixed.insert(mixed.end(), white.begin(), white.end());
        VERIFY_IS_FALSE(lostOnDark(mixed));
        // Not a picture, or nothing to be seen.
        VERIFY_IS_FALSE(lostOnDark({}));
        VERIFY_IS_FALSE(lostOnDark({ 0, 0, 0, 0 }));
    }
}
