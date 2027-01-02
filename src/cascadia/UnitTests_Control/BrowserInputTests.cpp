// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <BrowserInput.h>

#include <filesystem>
#include <fstream>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal::BrowserInput;

namespace ControlUnitTests
{
    class BrowserInputTests
    {
        BEGIN_TEST_CLASS(BrowserInputTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsAddresses);
        TEST_METHOD(SearchesForTheRest);
        TEST_METHOD(KeepsFilesAndOtherSchemesOut);
        TEST_METHOD(BuildsASearch);
        TEST_METHOD(NamesATab);
        TEST_METHOD(CleansWhatAPageSays);
        TEST_METHOD(KnowsWhereAPageLeads);
        TEST_METHOD(KnowsItsKeys);
        TEST_METHOD(ActionsAboutTextExist);

    private:
        static void _goes(const Goes goes, const wchar_t* typed, const wchar_t* text)
        {
            const auto read = Read(typed);
            VERIFY_IS_TRUE(read.goes == goes, typed);
            VERIFY_ARE_EQUAL(std::wstring{ text }, read.text, typed);
        }
    };

    void BrowserInputTests::ReadsAddresses()
    {
        _goes(Goes::Page, L"example.com", L"https://example.com");
        _goes(Goes::Page, L"  example.com/a?b=c#d\r\n", L"https://example.com/a?b=c#d");
        _goes(Goes::Page, L"HTTP://Example.com", L"HTTP://Example.com");
        _goes(Goes::Page, L"https://example.com/a b", L"https://example.com/a%20b");
        _goes(Goes::Page, L"example.com:8443", L"https://example.com:8443");
        _goes(Goes::Page, L"docs/", L"http://docs/");

        // A machine nearby.
        _goes(Goes::Page, L"localhost", L"http://localhost");
        _goes(Goes::Page, L"localhost:3000", L"http://localhost:3000");
        _goes(Goes::Page, L"localhost:3000/app?x=1", L"http://localhost:3000/app?x=1");
        _goes(Goes::Page, L"app.localhost", L"http://app.localhost");
        _goes(Goes::Page, L"printer.local", L"http://printer.local");
        _goes(Goes::Page, L"mac-mini:8080", L"http://mac-mini:8080");
        _goes(Goes::Page, L"127.0.0.1:5173", L"http://127.0.0.1:5173");
        _goes(Goes::Page, L"192.168.1.1", L"http://192.168.1.1");
        _goes(Goes::Page, L"[::1]:3000", L"http://[::1]:3000");
        _goes(Goes::Page, L"[::1]", L"http://[::1]");
    }

    void BrowserInputTests::SearchesForTheRest()
    {
        _goes(Goes::Nowhere, L"", L"");
        _goes(Goes::Nowhere, L" \t\u200b ", L"");
        _goes(Goes::Nowhere, L"?", L"");
        _goes(Goes::Search, L"mullion", L"mullion");
        _goes(Goes::Search, L"how to split a pane", L"how to split a pane");
        _goes(Goes::Search, L"example.com is down", L"example.com is down");
        _goes(Goes::Search, L"?example.com", L"example.com");
        _goes(Goes::Search, L"3.14", L"3.14");
        _goes(Goes::Search, L"error: no such file", L"error: no such file");
        _goes(Goes::Search, L"someone@example.com", L"someone@example.com");
        // Two lines are one search.
        _goes(Goes::Search, L"first\nsecond", L"first second");
    }

    void BrowserInputTests::KeepsFilesAndOtherSchemesOut()
    {
        _goes(Goes::File, L"C:\\docs\\a.pdf", L"C:\\docs\\a.pdf");
        _goes(Goes::File, L"c:/docs/my file.pdf", L"c:/docs/my file.pdf");
        _goes(Goes::File, L"\\\\wsl.localhost\\Ubuntu\\a.pdf", L"\\\\wsl.localhost\\Ubuntu\\a.pdf");
        _goes(Goes::File, L"/home/me/a.pdf", L"/home/me/a.pdf");
        _goes(Goes::File, L"~/a.pdf", L"~/a.pdf");
        _goes(Goes::File, L"file:///C:/a.html", L"file:///C:/a.html");
        _goes(Goes::File, L"FILE:///C:/a.html", L"FILE:///C:/a.html");

        _goes(Goes::Refused, L"javascript:alert(1)", L"javascript:alert(1)");
        _goes(Goes::Refused, L"edge://settings", L"edge://settings");
        _goes(Goes::Refused, L"view-source:https://example.com", L"view-source:https://example.com");
        _goes(Goes::Refused, L"mailto:someone@example.com", L"mailto:someone@example.com");
        _goes(Goes::Refused, L"https:", L"https:");
        _goes(Goes::Refused, L"https://", L"https://");
        _goes(Goes::Refused, L"https://exa mple.com", L"https://exa%20mple.com");
        // A scheme hidden behind a character nobody sees is that scheme.
        _goes(Goes::Refused, L"java\u200bscript:alert(1)", L"javascript:alert(1)");
        // A browser drops a tab inside an address. Here it ends a word, and words are
        // searched for.
        _goes(Goes::Search, L"fi\tle:///C:/a.html", L"fi le:///C:/a.html");
    }

    void BrowserInputTests::BuildsASearch()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com/search?q=a%20b" }, SearchAddress(L"a b", L"https://example.com/search?q=%s", L"a%20b"));
        // A setting without a place for the words, or that is no web address, finds nothing.
        VERIFY_ARE_EQUAL(std::wstring{}, SearchAddress(L"a", L"https://example.com/search", L"a"));
        VERIFY_ARE_EQUAL(std::wstring{}, SearchAddress(L"a", L"file:///C:/%s", L"a"));
        VERIFY_ARE_EQUAL(std::wstring{}, SearchAddress(L"", L"https://example.com/search?q=%s", L""));
    }

    void BrowserInputTests::NamesATab()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"example.com" }, NameOf(L"https://www.example.com/a/b?c"));
        VERIFY_ARE_EQUAL(std::wstring{ L"localhost:3000" }, NameOf(L"http://localhost:3000/"));
        VERIFY_ARE_EQUAL(std::wstring{ L"example.com" }, NameOf(L"https://me:secret@example.com/"));
        VERIFY_ARE_EQUAL(std::wstring{}, NameOf(L""));
        VERIFY_ARE_EQUAL(std::wstring{}, NameOf(L"about:blank"));
    }

    void BrowserInputTests::CleansWhatAPageSays()
    {
        VERIFY_ARE_EQUAL(std::wstring{ L"A title" }, Clean(L"  A \r\n\t title  "));
        // An escape sequence, a bell and a C1 control.
        VERIFY_ARE_EQUAL(std::wstring{ L"]0;ownedx" }, Clean(L"\x1b]0;owned\x07\x9dx"));
        // Text that reads the other way round.
        VERIFY_ARE_EQUAL(std::wstring{ L"gpj.exe" }, Clean(L"\u202egpj\u202c.exe\u2066"));
        VERIFY_ARE_EQUAL(std::wstring(200, L'a'), Clean(std::wstring(5000, L'a')));
        // Never half a character.
        VERIFY_ARE_EQUAL(std::wstring(3, L'a'), Clean(L"aaa\xd83d\xde00", 4));
    }

    void BrowserInputTests::KnowsWhereAPageLeads()
    {
        VERIFY_IS_TRUE(LeadsTo(L"https://example.com") == Leads::OnTheWeb);
        VERIFY_IS_TRUE(LeadsTo(L"HTTP://example.com") == Leads::OnTheWeb);
        VERIFY_IS_TRUE(LeadsTo(L"about:blank") == Leads::InThePage);
        VERIFY_IS_TRUE(LeadsTo(L"blob:https://example.com/1") == Leads::InThePage);
        VERIFY_IS_TRUE(LeadsTo(L"mailto:someone@example.com") == Leads::ToAProgram);
        VERIFY_IS_TRUE(LeadsTo(L"file:///C:/a.html") == Leads::Nowhere);
        VERIFY_IS_TRUE(LeadsTo(L"File:///C:/a.html") == Leads::Nowhere);
        VERIFY_IS_TRUE(LeadsTo(L"edge://settings") == Leads::Nowhere);
        VERIFY_IS_TRUE(LeadsTo(L"view-source:https://example.com") == Leads::Nowhere);
        VERIFY_IS_TRUE(LeadsTo(L"nothing") == Leads::Nowhere);
        VERIFY_IS_TRUE(LeadsTo(L"") == Leads::Nowhere);
    }

    void BrowserInputTests::KnowsItsKeys()
    {
        constexpr auto F3 = 0x72, F6 = 0x75;
        VERIFY_IS_TRUE(KeyOf(F6, false, false, false, false) == Key::LeavePage);
        VERIFY_IS_TRUE(KeyOf(F6, true, false, false, false) == Key::None);
        VERIFY_IS_TRUE(KeyOf('L', true, false, false, false) == Key::Address);
        VERIFY_IS_TRUE(KeyOf('L', true, false, true, false) == Key::None);
        VERIFY_IS_TRUE(KeyOf('D', false, true, false, false) == Key::Address);
        VERIFY_IS_TRUE(KeyOf('F', true, false, false, false) == Key::Find);
        VERIFY_IS_TRUE(KeyOf('F', true, true, false, false) == Key::None);
        VERIFY_IS_TRUE(KeyOf(F3, false, false, false, false) == Key::FindNext);
        VERIFY_IS_TRUE(KeyOf(F3, false, false, true, false) == Key::FindPrevious);
        VERIFY_IS_TRUE(KeyOf('G', true, false, true, false) == Key::FindPrevious);
        VERIFY_IS_TRUE(KeyOf(0x25, false, true, false, false) == Key::Back);
        VERIFY_IS_TRUE(KeyOf(0x27, false, true, false, false) == Key::Forward);
        VERIFY_IS_TRUE(KeyOf(0x25, false, true, true, false) == Key::None);
        VERIFY_IS_TRUE(KeyOf('L', true, false, false, true) == Key::None);
        VERIFY_IS_TRUE(KeyOf('A', false, false, false, false) == Key::None);
    }

    // A name that was changed there would hand Ctrl+C to the terminal without a word.
    void BrowserInputTests::ActionsAboutTextExist()
    {
        const auto folder = std::filesystem::path{ __FILE__ }.parent_path().parent_path();
        const auto read = [&](const std::filesystem::path& file) {
            std::ifstream in{ folder / file, std::ios::binary };
            VERIFY_IS_TRUE(in.is_open(), file.c_str());
            return std::string{ std::istreambuf_iterator<char>{ in }, {} };
        };
        const auto actions = read(L"TerminalSettingsModel/AllShortcutActions.h");
        const auto source = read(L"inc/BrowserInput.h");

        auto at = source.find("names{", source.find("IsAboutTerminalText"));
        const auto end = source.find('}', at);
        auto count = 0;
        while ((at = source.find('"', at)) < end)
        {
            const auto close = source.find('"', at + 1);
            const auto name = source.substr(at + 1, close - at - 1);
            VERIFY_IS_TRUE(actions.find("ON_ALL_ACTIONS(" + name + ")") != std::string::npos, std::wstring{ name.begin(), name.end() }.c_str());
            VERIFY_IS_TRUE(IsAboutTerminalText(name));
            at = close + 1;
            ++count;
        }
        VERIFY_ARE_EQUAL(36, count);
        VERIFY_IS_FALSE(IsAboutTerminalText("MoveFocus"));
        VERIFY_IS_FALSE(IsAboutTerminalText("ClosePane"));
        VERIFY_IS_FALSE(IsAboutTerminalText("Find"));
    }
}
