// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <ReadAloud.h>

using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class ReadAloudTests
    {
        BEGIN_TEST_CLASS(ReadAloudTests)
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        static std::wstring All(const std::wstring_view text, const size_t limit = 600)
        {
            std::wstring out;
            for (const auto& part : ReadAloud::Prepare(text, limit))
            {
                if (!out.empty())
                {
                    out.push_back(L'|');
                }
                out.append(part);
            }
            return out;
        }

        TEST_METHOD(PausesWhereALineEnds)
        {
            VERIFY_ARE_EQUAL(std::wstring{ L"Build succeeded.\n0 errors" }, All(L"Build succeeded\r\n0 errors\r\n"));
            VERIFY_ARE_EQUAL(std::wstring{ L"Done!\nNext:\nTests" }, All(L"Done!\nNext:\nTests"));
            VERIFY_ARE_EQUAL(std::wstring{ L"A sentence that goes on in the next line." }, All(L"A sentence that goes\non in the next line."));
            VERIFY_ARE_EQUAL(std::wstring{ L"One.\ntwo" }, All(L"One\n\ntwo"));
        }

        TEST_METHOD(LeavesOutWhatIsDrawn)
        {
            VERIFY_ARE_EQUAL(std::wstring{ L"Name Size.\na.txt 12" }, All(L"\x250c\x2500\x2500\x2510\nName     Size\n--------  ----\n\x2502 a.txt \x2502 12 \x2502\n"));
            VERIFY_ARE_EQUAL(std::wstring{ L"main" }, All(L"\xe0a0 main \xe0b0"));
            VERIFY_ARE_EQUAL(std::wstring{ L"a -> b... c--d" }, All(L"a -> b... c--d"));
            VERIFY_ARE_EQUAL(size_t{ 0 }, ReadAloud::Prepare(L"").size());
            VERIFY_ARE_EQUAL(size_t{ 0 }, ReadAloud::Prepare(L"\n  \n|  |\n====\n").size());
        }

        TEST_METHOD(SplitsLongText)
        {
            VERIFY_ARE_EQUAL(std::wstring{ L"Aaaa bbbb.|Cccc dddd.|Eeee" }, All(L"Aaaa bbbb\nCccc dddd\nEeee", 12));

            // A line of its own that is too long is cut between words, or anywhere if it has to be.
            for (const auto& part : ReadAloud::Prepare(L"aaa bbb ccc ddd eee fff ggg hhh iii jjj kkk", 10))
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(part.size(), size_t{ 20 });
                VERIFY_ARE_NOT_EQUAL(L' ', part.front());
            }
            const std::wstring endless(1000, L'x');
            size_t length = 0;
            for (const auto& part : ReadAloud::Prepare(endless, 10))
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(part.size(), size_t{ 20 });
                length += part.size();
            }
            VERIFY_ARE_EQUAL(endless.size(), length);
        }
    };
}
