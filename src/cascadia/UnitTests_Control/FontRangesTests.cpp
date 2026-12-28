// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <FontRanges.h>

using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal;

namespace ControlUnitTests
{
    class FontRangesTests
    {
        BEGIN_TEST_CLASS(FontRangesTests)
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_METHOD(ReadsRanges)
        {
            const auto one = FontRanges::Parse(L"U+E000-U+F8FF=Symbols Nerd Font Mono");
            VERIFY_IS_TRUE(one.has_value());
            VERIFY_ARE_EQUAL(size_t{ 1 }, one->ranges.size());
            VERIFY_ARE_EQUAL(0xE000u, static_cast<uint32_t>(one->ranges[0].first));
            VERIFY_ARE_EQUAL(0xF8FFu, static_cast<uint32_t>(one->ranges[0].second));
            VERIFY_ARE_EQUAL(std::wstring{ L"Symbols Nerd Font Mono" }, one->font);

            const auto several = FontRanges::Parse(L"  u+2600 , U+4e00-9FFF, U+1F300 - U+10FFFF  =  Noto Sans ");
            VERIFY_IS_TRUE(several.has_value());
            VERIFY_ARE_EQUAL(size_t{ 3 }, several->ranges.size());
            VERIFY_ARE_EQUAL(0x2600u, static_cast<uint32_t>(several->ranges[0].first));
            VERIFY_ARE_EQUAL(0x2600u, static_cast<uint32_t>(several->ranges[0].second));
            VERIFY_ARE_EQUAL(0x9FFFu, static_cast<uint32_t>(several->ranges[1].second));
            VERIFY_ARE_EQUAL(0x10FFFFu, static_cast<uint32_t>(several->ranges[2].second));
            VERIFY_ARE_EQUAL(std::wstring{ L"Noto Sans" }, several->font);
        }

        TEST_METHOD(RefusesWhatItCannotRead)
        {
            for (const auto line : {
                     L"",
                     L"=",
                     L"U+E000",
                     L"U+E000=",
                     L"U+E000=   ",
                     L"=Consolas",
                     L"E000=Consolas",
                     L"U+=Consolas",
                     L"U+E000-=Consolas",
                     L"U+F8FF-U+E000=Consolas",
                     L"U+110000=Consolas",
                     L"U+0000041=Consolas",
                     L"U+E0G0=Consolas",
                     L"U+E000,=Consolas",
                     L"U+E000-U+E001-U+E002=Consolas",
                 })
            {
                VERIFY_IS_FALSE(FontRanges::Parse(line).has_value(), line);
            }
        }
    };
}
