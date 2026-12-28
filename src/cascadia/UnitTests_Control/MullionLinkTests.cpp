// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <MullionLink.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    // A web page can hold any of these, so what is refused matters more than
    // what is taken.
    class MullionLinkTests
    {
        BEGIN_TEST_CLASS(MullionLinkTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsEachKind);
        TEST_METHOD(RefusesWhatItDoesNotKnow);
        TEST_METHOD(FolderIsOnThisComputer);
        TEST_METHOD(CommandShowsAsItIs);
    };

    void MullionLinkTests::ReadsEachKind()
    {
        auto link = MullionLink::Parse(L"mullion://open?folder=C%3A%2Fsrc%2Fmy%20app&profile=Ubuntu");
        VERIFY_IS_TRUE(link.has_value());
        VERIFY_IS_TRUE(link->Kind == MullionLink::Kind::Open);
        VERIFY_ARE_EQUAL(std::wstring{ L"C:\\src\\my app" }, link->Folder);
        VERIFY_ARE_EQUAL(std::wstring{ L"Ubuntu" }, link->Profile);

        link = MullionLink::Parse(L"mullion-test://open?profile=Ubuntu");
        VERIFY_IS_TRUE(link.has_value());

        link = MullionLink::Parse(L"MULLION://Open/");
        VERIFY_IS_TRUE(link.has_value());
        VERIFY_IS_TRUE(link->Folder.empty());

        link = MullionLink::Parse(L"mullion://run?command=git%20log%20--author%3DZo%C3%AB%20%26%26%20dir");
        VERIFY_IS_TRUE(link.has_value());
        VERIFY_IS_TRUE(link->Kind == MullionLink::Kind::Run);
        VERIFY_ARE_EQUAL(std::wstring{ L"git log --author=Zo\u00EB && dir" }, link->Command);

        link = MullionLink::Parse(L"mullion://workspace?name=work");
        VERIFY_IS_TRUE(link.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"work" }, link->Name);

        link = MullionLink::Parse(L"mullion://session?id=0A1B2C3D-0000-4000-8000-00000000000F");
        VERIFY_IS_TRUE(link.has_value());
        VERIFY_ARE_EQUAL(std::wstring{ L"0a1b2c3d-0000-4000-8000-00000000000f" }, link->Name);
    }

    void MullionLinkTests::RefusesWhatItDoesNotKnow()
    {
        for (const auto text : {
                 L"https://example.com",
                 L"mullion:open",
                 L"mullion://",
                 L"mullion://settings",
                 L"mullion://open?folder",
                 L"mullion://open?folder=",
                 L"mullion://open?command=calc",
                 L"mullion://open?folder=C:\\a&folder=C:\\b",
                 L"mullion://open?profile=%",
                 L"mullion://open?profile=%4",
                 L"mullion://open?profile=%zz",
                 L"mullion://open?profile=%FF",
                 L"mullion://run",
                 L"mullion://run?command=%20%20",
                 L"mullion://workspace",
                 L"mullion://session?id=1.0.0",
                 L"mullion://session?id=0a1b2c3d-0000-4000-8000-00000000000g",
             })
        {
            VERIFY_IS_FALSE(MullionLink::Parse(text).has_value(), text);
        }
    }

    void MullionLinkTests::FolderIsOnThisComputer()
    {
        for (const auto path : { L"C:\\src", L"d:/src", L"\\\\wsl.localhost\\Ubuntu\\home", L"//wsl$/Ubuntu/home", L"/home/me", L"/", L"~", L"~/src" })
        {
            VERIFY_IS_TRUE(MullionLink::Folder(path).has_value(), path);
        }
        for (const auto path : { L"\\\\server\\share", L"//server/share", L"/\\server\\share", L"\\\\?\\C:\\src", L"\\\\.\\pipe\\x", L"\\\\wsl.localhost.example.com\\share", L"\\\\wsl.localhost\\..\\server\\share", L"src", L"C:src", L"C:", L"C:\\src\\a.txt:stream", L"C:\\a\" -x" })
        {
            VERIFY_IS_FALSE(MullionLink::Folder(path).has_value(), path);
        }
    }

    void MullionLinkTests::CommandShowsAsItIs()
    {
        // A line break, a carriage return, a direction override, no width, a tag.
        for (const auto text : { L"a%0Ab", L"a%0Db", L"a%E2%80%AEb", L"a%E2%80%8Bb", L"a%F3%A0%81%81b", L"a%C2%85b", L"a\u202Eb" })
        {
            VERIFY_IS_FALSE(MullionLink::Parse(std::wstring{ L"mullion://run?command=" } + text).has_value(), text);
        }
        VERIFY_IS_TRUE(MullionLink::Parse(L"mullion://run?command=echo%20%F0%9F%8E%89").has_value());
        VERIFY_IS_FALSE(MullionLink::Parse(L"mullion://run?command=" + std::wstring(501, L'a')).has_value());
    }
}
