// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <icu.h>
#include <HiddenText.h>
#include <Secrets.h>

#pragma comment(lib, "icu.lib")

using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class SecretsTests
    {
        BEGIN_TEST_CLASS(SecretsTests)
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        // The text with a '*' for each character that would be hidden. The terminal does the same with cells.
        static std::wstring Hide(const std::wstring_view text)
        {
            std::wstring out{ text };
            for (const auto pattern : Secrets::Patterns)
            {
                UErrorCode status = U_ZERO_ERROR;
                const auto re = uregex_open(reinterpret_cast<const UChar*>(pattern.data()), static_cast<int32_t>(pattern.size()), 0, nullptr, &status);
                VERIFY_IS_TRUE(U_SUCCESS(status));
                uregex_setText(re, reinterpret_cast<const UChar*>(text.data()), static_cast<int32_t>(text.size()), &status);
                const auto groups = uregex_groupCount(re, &status);
                while (uregex_findNext(re, &status))
                {
                    auto group = 0;
                    for (auto i = 1; i <= groups && group == 0; ++i)
                    {
                        group = uregex_start(re, i, &status) >= 0 ? i : 0;
                    }
                    for (auto i = uregex_start(re, group, &status); i < uregex_end(re, group, &status); ++i)
                    {
                        out[i] = out[i] == L'\n' ? L'\n' : L'*';
                    }
                }
                uregex_close(re);
            }
            return out;
        }

        // Every secret here is made up.
        TEST_METHOD(HidesSecrets)
        {
            VERIFY_ARE_EQUAL(std::wstring{ L"got ************** ok" }, Hide(L"got ghp_abcdef1234 ok"));
            VERIFY_ARE_EQUAL(std::wstring{ L"******************** x" }, Hide(L"AKIAIOSFODNN7EXAMPLE x"));
            VERIFY_ARE_EQUAL(std::wstring{ L"***********************" }, Hide(L"sk-proj-abcdefghij12345"));
            VERIFY_ARE_EQUAL(std::wstring{ L"**********************************" }, Hide(L"eyJhbGciOiJIUzI1.eyJzdWIi.c2lnbmF0"));
            VERIFY_ARE_EQUAL(std::wstring{ L"DB_PASSWORD=*******" }, Hide(L"DB_PASSWORD=hunter2"));
            VERIFY_ARE_EQUAL(std::wstring{ L"\"api_key\": \"********\"," }, Hide(L"\"api_key\": \"a1b2c3d4\","));
            VERIFY_ARE_EQUAL(std::wstring{ L"AWS_SECRET_ACCESS_KEY=**********" }, Hide(L"AWS_SECRET_ACCESS_KEY=wJalrXUtnF"));
            VERIFY_ARE_EQUAL(std::wstring{ L"tool --password ******* --verbose" }, Hide(L"tool --password hunter2 --verbose"));
            VERIFY_ARE_EQUAL(std::wstring{ L"Server=a;Pwd=*******;" }, Hide(L"Server=a;Pwd=hunter2;"));
            VERIFY_ARE_EQUAL(std::wstring{ L"Authorization: Bearer **********" }, Hide(L"Authorization: Bearer abc.def-12"));
            VERIFY_ARE_EQUAL(std::wstring{ L"postgres://app:*******@db/main" }, Hide(L"postgres://app:hunter2@db/main"));
            VERIFY_ARE_EQUAL(std::wstring{ L"-----BEGIN PRIVATE KEY-----\n****************\n****\n-----END PRIVATE KEY-----" }, Hide(L"-----BEGIN PRIVATE KEY-----\nMIIEvQIBADANBgkq\nabc=\n-----END PRIVATE KEY-----"));
        }

        TEST_METHOD(LeavesOtherTextAlone)
        {
            for (const std::wstring text : {
                     L"Tokens: 1,200 in, 3.4k out",
                     L"token usage: 12%",
                     L"PWD=/home/me",
                     L"Password: ",
                     L"Enter the password for me",
                     L"npm_config_cache=/tmp",
                     L"pip install sk-learn",
                     L"https://example.com:8080/a@b",
                     L"git@example.com:me/repo.git",
                     L"the bearer of bad news",
                     L"-----BEGIN PUBLIC KEY-----\nMIIEvQIBADANBgkq\n-----END PUBLIC KEY-----",
                 })
            {
                VERIFY_ARE_EQUAL(text, Hide(text));
            }
        }

        // From here on: text outside of the terminal, in a link card or the preview pane.

        TEST_METHOD(CardsHideTheSame)
        {
            const Secrets::Finder finder;
            VERIFY_ARE_EQUAL(std::wstring{ L"" }, finder.Hide(L""));
            VERIFY_ARE_EQUAL(std::wstring{ L"see issue 12" }, finder.Hide(L"see issue 12"));
            VERIFY_ARE_EQUAL(std::wstring{ L"a=1&api_key=" } + std::wstring(8, Secrets::Dot), finder.Hide(L"a=1&api_key=a1b2c3d4"));
            VERIFY_ARE_EQUAL(L"postgres://app:" + std::wstring(7, Secrets::Dot) + L"@db/main", finder.Hide(L"postgres://app:hunter2@db/main"));
            // The ends of lines stay, or the text would not be as long as it was.
            const std::wstring key{ L"-----BEGIN PRIVATE KEY-----\nMIIEvQIBADANBgkq\nabc=\n-----END PRIVATE KEY-----" };
            VERIFY_ARE_EQUAL(L"-----BEGIN PRIVATE KEY-----\n" + std::wstring(16, Secrets::Dot) + L"\n" + std::wstring(4, Secrets::Dot) + L"\n-----END PRIVATE KEY-----", finder.Hide(key));
            // One after the other, with the same expressions.
            VERIFY_ARE_EQUAL(key.size(), finder.Hide(key).size());
        }

        TEST_METHOD(HidesTheValueOfATellingField)
        {
            const Secrets::Finder finder;
            const std::wstring dots(7, Secrets::Dot);
            VERIFY_ARE_EQUAL(std::wstring{ L"hunter2" }, finder.Hide(L"hunter2"));
            VERIFY_ARE_EQUAL(dots, finder.Hide(L"hunter2", L"Password"));
            VERIFY_ARE_EQUAL(dots + L", " + dots, finder.Hide(L"hunter2, hunter3", L"Password"));
            VERIFY_ARE_EQUAL(std::wstring{ L"hunter2" }, finder.Hide(L"hunter2", L"Branch"));
            VERIFY_ARE_EQUAL(std::wstring{ L"1,200" }, finder.Hide(L"1,200", L"Tokens"));
            // Nothing of the label gets into it, not even when the label itself is a secret.
            VERIFY_ARE_EQUAL(std::wstring{ L"open" }, finder.Hide(L"open", L"ghp_abcdef1234"));
        }

        TEST_METHOD(HidesWithThePatternsOfTheUser)
        {
            const Secrets::Finder finder{ { L"customer: (.+)", L"(" } };
            VERIFY_ARE_EQUAL(L"customer: " + std::wstring(4, Secrets::Dot), finder.Hide(L"customer: Acme"));
            VERIFY_ARE_EQUAL(std::wstring(4, Secrets::Dot), finder.Hide(L"Acme", L"customer"));
        }

        TEST_METHOD(HidesAPrivateKeyInNumberedLines)
        {
            const Secrets::Finder finder;
            VERIFY_ARE_EQUAL(L"1  -----BEGIN PRIVATE KEY-----\n2  " + std::wstring(16, Secrets::Dot) + L"\n3  -----END PRIVATE KEY-----",
                             finder.Hide(L"1  -----BEGIN PRIVATE KEY-----\n2  MIIEvQIBADANBgkq\n3  -----END PRIVATE KEY-----"));
            VERIFY_ARE_EQUAL(std::wstring{ L"1  one\n3  two" }, Secrets::WithoutLineNumbers(L"1  one\n3  two"));
            VERIFY_ARE_EQUAL(std::wstring{ L"   one\n   two\n" }, Secrets::WithoutLineNumbers(L"1  one\n2  two\n"));
        }

        TEST_METHOD(CopiesWhatIsHidden)
        {
            const std::wstring hidden{ L"key=\x2022\x2022\x2022" };
            VERIFY_IS_TRUE(Secrets::IsHiddenFormOf(hidden, L"key=abc"));
            VERIFY_IS_FALSE(Secrets::IsHiddenFormOf(hidden, L"key=abcd"));
            VERIFY_IS_FALSE(Secrets::IsHiddenFormOf(L"another", L"key=abc"));
            VERIFY_ARE_EQUAL(std::wstring{ L"key=abc" }, Secrets::Reveal(hidden, hidden, L"key=abc"));
            // XAML ends a paragraph with two characters that are in none of its texts.
            VERIFY_ARE_EQUAL(std::wstring{ L"one\r\nkey=abc" }, Secrets::Reveal(L"one\r\n" + hidden, L"one" + hidden, L"onekey=abc"));
            VERIFY_ARE_EQUAL(std::wstring{ L"key=abc" }, Secrets::Reveal(L"something else", hidden, L"key=abc"));
        }
    };
}
