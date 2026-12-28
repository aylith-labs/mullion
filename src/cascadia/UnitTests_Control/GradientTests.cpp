// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <Gradient.h>

using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class GradientTests
    {
        BEGIN_TEST_CLASS(GradientTests)
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_METHOD(ReadsPoints)
        {
            VERIFY_IS_TRUE(((Gradient::Point{ 0x7a, 0x3c, 0xff, 255, 20, 30, 60 }) == Gradient::Parse(L"#7a3cff 20% 30% 60%")));
            VERIFY_IS_TRUE(((Gradient::Point{ 0x7a, 0x3c, 0xff, 0x80, 20.5, -10, 60 }) == Gradient::Parse(L"  #7A3CFF80, 20.5, -10 ")));
            VERIFY_IS_TRUE(((Gradient::Point{ 0xff, 0, 0xaa, 255, 50, 50, 60 }) == Gradient::Parse(L"#f0a")));
            // Kept within what makes sense.
            VERIFY_IS_TRUE(((Gradient::Point{ 0, 0, 0, 255, 200, -100, 5 }) == Gradient::Parse(L"#000 900% -900% 0%")));
        }

        TEST_METHOD(RefusesTheRest)
        {
            for (const auto text : { L"", L"red", L"7a3cff", L"#12345", L"#gggggg", L"#fff left", L"#fff 1 2 3 4", L"#fff 1.2.3", L"#fff %" })
            {
                VERIFY_IS_FALSE(Gradient::Parse(text).has_value(), text);
            }
        }

        TEST_METHOD(WritesWhatItReads)
        {
            for (const std::wstring text : { L"#7a3cff 20% 30% 60%", L"#7a3cff80 -5% 0% 110%" })
            {
                VERIFY_ARE_EQUAL(text, Gradient::Format(*Gradient::Parse(text)));
            }
        }
    };
}
