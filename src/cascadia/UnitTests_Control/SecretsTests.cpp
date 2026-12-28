// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <icu.h>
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
    };
}
