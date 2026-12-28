// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <ViMode.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    namespace
    {
        // Rows of text. "~" is the second half of the character before it, and a
        // row that ends in "\" goes on in the next one.
        struct FakeText
        {
            std::vector<std::wstring> Rows;
            int Columns{ 0 };
            std::vector<bool> Wrapped;

            FakeText(const int columns, std::vector<std::wstring> rows) :
                Rows{ std::move(rows) }, Columns{ columns }
            {
                for (auto& row : Rows)
                {
                    const auto wraps = row.ends_with(L'\\');
                    if (wraps)
                    {
                        row.pop_back();
                    }
                    Wrapped.push_back(wraps);
                    row.resize(columns, L' ');
                }
            }
            int Width() const { return Columns; }
            int LastRow() const { return static_cast<int>(Rows.size()) - 1; }
            bool Wraps(const int y) const { return Wrapped[y]; }
            std::wstring_view Glyph(const int x, const int y) const
            {
                const auto cell = std::wstring_view{ Rows[y] }.substr(x, 1);
                return cell == L"~" ? std::wstring_view{} : cell;
            }
        };

        // Presses keys, each a character, or a name between < and >.
        struct Session
        {
            const FakeText& Text;
            ViMode::Point At;
            ViMode::Screen Seen;
            ViMode::Keys Keys;
            int Column{ 0 };
            ViMode::Command LastFind;
            ViMode::Command Last;

            void Press(std::wstring_view keys)
            {
                ViMode::Motions motions{ Text, std::wstring_view{ L"/\\()\"'-.,:;<>~!@#$%^&*|+=[]{}?" } };
                while (!keys.empty())
                {
                    const auto size = keys.front() == L'<' ? keys.find(L'>') + 1 : 1;
                    Last = Keys.Press(keys.substr(0, size), false);
                    keys.remove_prefix(size);
                    if (!Last.Target.empty())
                    {
                        LastFind = Last;
                    }
                    if (Last.What == ViMode::Action::RepeatFind || Last.What == ViMode::Action::RepeatFindBackward)
                    {
                        At = motions.Repeat(LastFind, Last.What == ViMode::Action::RepeatFindBackward, Last.Count, At);
                    }
                    else if (Last.What != ViMode::Action::None)
                    {
                        At = motions.Move(Last, At, Column, Seen);
                    }
                }
            }
        };
    }

    class ViModeTests
    {
        BEGIN_TEST_CLASS(ViModeTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsKeys);
        TEST_METHOD(ChangesKeys);
        TEST_METHOD(MovesOverCells);
        TEST_METHOD(MovesOverWords);
        TEST_METHOD(MovesOverRows);
        TEST_METHOD(FindsCharacters);
    };

    void ViModeTests::ReadsKeys()
    {
        using ViMode::Action;
        ViMode::Keys keys;
        const auto press = [&](const std::wstring_view key, const bool selecting = false) { return keys.Press(key, selecting); };

        VERIFY_IS_TRUE(press(L"j").What == Action::Down);

        VERIFY_IS_TRUE(press(L"1").What == Action::None);
        VERIFY_IS_TRUE(press(L"0").What == Action::None);
        VERIFY_ARE_EQUAL(std::wstring{ L"10" }, keys.Pending());
        auto command = press(L"k");
        VERIFY_IS_TRUE(command.What == Action::Up);
        VERIFY_ARE_EQUAL(10, command.Count);
        VERIFY_ARE_EQUAL(std::wstring{}, keys.Pending());

        // Without a number before it, 0 is a motion.
        VERIFY_IS_TRUE(press(L"0").What == Action::LineStart);

        VERIFY_IS_TRUE(press(L"g").What == Action::None);
        VERIFY_ARE_EQUAL(std::wstring{ L"g" }, keys.Pending());
        VERIFY_IS_TRUE(press(L"g").What == Action::Top);
        VERIFY_IS_TRUE(press(L"g").What == Action::None);
        VERIFY_IS_TRUE(press(L"?").What == Action::None);
        VERIFY_ARE_EQUAL(std::wstring{}, keys.Pending());

        // Escape takes back what was typed, and only then leaves.
        press(L"3");
        VERIFY_IS_TRUE(press(L"<esc>").What == Action::None);
        VERIFY_IS_TRUE(press(L"<esc>").What == Action::Exit);
        press(L"f");
        VERIFY_IS_TRUE(press(L"<esc>").What == Action::None);
        VERIFY_IS_TRUE(press(L"<esc>").What == Action::Exit);

        // y copies what is selected. Without that it takes a second one.
        VERIFY_IS_TRUE(press(L"y", true).What == Action::Copy);
        VERIFY_IS_TRUE(press(L"y").What == Action::None);
        VERIFY_IS_TRUE(press(L"y").What == Action::CopyLine);

        press(L"2");
        press(L"f");
        command = press(L"5");
        VERIFY_IS_TRUE(command.What == Action::FindForward);
        VERIFY_ARE_EQUAL(std::wstring{ L"5" }, command.Target);
        VERIFY_ARE_EQUAL(2, command.Count);
    }

    void ViModeTests::ChangesKeys()
    {
        using ViMode::Action;
        ViMode::Keys keys;
        keys.Bind(L"H", Action::LineStart);
        keys.Bind(L"gl", Action::LineEnd);
        keys.Bind(L"q", Action::None);
        VERIFY_IS_TRUE(keys.Press(L"H", false).What == Action::LineStart);
        VERIFY_IS_TRUE(keys.Press(L"g", false).What == Action::None);
        VERIFY_IS_TRUE(keys.Press(L"l", false).What == Action::LineEnd);
        VERIFY_IS_TRUE(keys.Press(L"q", false).What == Action::None);

        VERIFY_IS_TRUE(keys.Uses(L"<ctrl+d>"));
        VERIFY_IS_FALSE(keys.Uses(L"<ctrl+c>"));

        const auto parsed = ViMode::ParseBinding(L"g<ctrl+e> halfPageDown");
        VERIFY_IS_TRUE(parsed.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"g<ctrl+e>" }, parsed->first);
        VERIFY_IS_TRUE(parsed->second == Action::HalfPageDown);
        VERIFY_ARE_EQUAL(std::wstring{ L" " }, ViMode::ParseBinding(L"<space> pageDown")->first);
        for (const auto text : { L"", L"H", L" lineStart", L"H fly", L"< lineStart", L"<> lineStart", L"a b lineStart" })
        {
            VERIFY_IS_FALSE(ViMode::ParseBinding(text).has_value());
        }

        VERIFY_IS_TRUE(ViMode::ActionFromName(L"halfPageDown") == Action::HalfPageDown);
        VERIFY_IS_TRUE(ViMode::ActionFromName(L"none") == Action::None);
        VERIFY_IS_FALSE(ViMode::ActionFromName(L"fly").has_value());

        // Every action but None can be named.
        VERIFY_ARE_EQUAL(static_cast<size_t>(Action::Exit), ViMode::ActionNames.size());
    }

    void ViModeTests::MovesOverCells()
    {
        const FakeText text{ 10, { L"ab\x4f60~\x597d~c", L"", L"xy" } };
        Session vi{ text, { 0, 0 }, { 0, 2 } };
        vi.Press(L"ll");
        VERIFY_ARE_EQUAL(2, vi.At.X);
        vi.Press(L"l");
        VERIFY_ARE_EQUAL(4, vi.At.X);
        vi.Press(L"h");
        VERIFY_ARE_EQUAL(2, vi.At.X);
        vi.Press(L"$");
        VERIFY_ARE_EQUAL(6, vi.At.X);
        vi.Press(L"99l");
        VERIFY_ARE_EQUAL(9, vi.At.X);
        vi.Press(L"99h");
        VERIFY_ARE_EQUAL(0, vi.At.X);

        // Down and up keep the column, and never stop inside a wide character.
        vi.At = { 3, 2 };
        vi.Column = 3;
        vi.Press(L"kk");
        VERIFY_ARE_EQUAL(2, vi.At.X);
        VERIFY_ARE_EQUAL(0, vi.At.Y);
        vi.Press(L"jj");
        VERIFY_ARE_EQUAL(3, vi.At.X);
        VERIFY_ARE_EQUAL(2, vi.At.Y);
        vi.Press(L"j");
        VERIFY_ARE_EQUAL(2, vi.At.Y);
    }

    void ViModeTests::MovesOverWords()
    {
        const FakeText text{ 16, { L"git log --all", L"", L"  src/main.cpp", L"a word that wrap\\", L"s here" } };
        Session vi{ text, { 0, 0 }, { 0, 4 } };
        const auto at = [&](const int x, const int y) {
            VERIFY_ARE_EQUAL(x, vi.At.X);
            VERIFY_ARE_EQUAL(y, vi.At.Y);
        };
        vi.Press(L"w");
        at(4, 0);
        vi.Press(L"w");
        at(8, 0);
        vi.Press(L"w");
        at(10, 0);
        vi.Press(L"w");
        at(2, 2);
        vi.Press(L"W");
        at(0, 3);
        vi.Press(L"b");
        at(11, 2);
        vi.Press(L"B");
        at(2, 2);
        vi.Press(L"e");
        at(4, 2);
        vi.Press(L"E");
        at(13, 2);
        vi.Press(L"4e");
        at(0, 4);
        vi.Press(L"b");
        at(12, 3);
        vi.Press(L"9w");
        at(2, 4);
        vi.Press(L"gg9b");
        at(0, 0);
    }

    void ViModeTests::MovesOverRows()
    {
        std::vector<std::wstring> rows;
        for (auto i = 0; i < 100; ++i)
        {
            rows.emplace_back(i % 10 == 9 ? L"" : L"  row " + std::to_wstring(i));
        }
        const FakeText text{ 20, std::move(rows) };
        Session vi{ text, { 0, 50 }, { 40, 59 } };
        const auto row = [&](const std::wstring_view keys, const int y) {
            vi.Press(keys);
            VERIFY_ARE_EQUAL(y, vi.At.Y, std::wstring{ keys }.c_str());
        };
        row(L"<ctrl+d>", 60);
        row(L"<ctrl+u>", 50);
        row(L"<ctrl+f>", 70);
        row(L"<pageup>", 50);
        row(L"H", 40);
        row(L"M", 49);
        row(L"L", 59);
        row(L"3L", 57);
        row(L"{", 49);
        row(L"{", 39);
        row(L"}", 49);
        row(L"2}", 69);
        row(L"12G", 11);
        VERIFY_ARE_EQUAL(2, vi.At.X);
        row(L"G", 99);
        row(L"5gg", 4);
        row(L"0", 4);
        VERIFY_ARE_EQUAL(0, vi.At.X);
        row(L"^", 4);
        VERIFY_ARE_EQUAL(2, vi.At.X);
        // At the end of one row, up and down go to the end of the others.
        row(L"$", 4);
        VERIFY_ARE_EQUAL(6, vi.At.X);
        row(L"10j", 14);
        VERIFY_ARE_EQUAL(19, vi.At.X);
    }

    void ViModeTests::FindsCharacters()
    {
        const FakeText text{ 20, { L"one, two, three, x" } };
        Session vi{ text, { 0, 0 }, { 0, 0 } };
        const auto column = [&](const std::wstring_view keys, const int x) {
            vi.Press(keys);
            VERIFY_ARE_EQUAL(x, vi.At.X, std::wstring{ keys }.c_str());
        };
        column(L"f,", 3);
        column(L";", 8);
        column(L",", 3);
        column(L"02f,", 8);
        column(L"0t,", 2);
        column(L";", 7);
        column(L";", 14);
        column(L"F,", 8);
        column(L"T,", 4);
        column(L"fz", 4);
        column(L"0fx", 17);
    }
}
