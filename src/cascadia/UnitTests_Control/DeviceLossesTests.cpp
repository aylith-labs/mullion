// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../../renderer/atlas/DeviceLosses.h"

using Microsoft::Console::Render::Atlas::DeviceLosses;

namespace ControlUnitTests
{
    class DeviceLossesTests
    {
        BEGIN_TEST_CLASS(DeviceLossesTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:0:10")
        END_TEST_CLASS()

        TEST_METHOD(OnceIsNothing)
        {
            DeviceLosses losses;
            VERIFY_IS_TRUE(losses.Lost(1000));
            VERIFY_IS_FALSE(losses.Refuse());
        }

        TEST_METHOD(NowAndThenIsNothing)
        {
            // A driver update, a remote session, the computer waking up: for a whole year.
            DeviceLosses losses;
            for (uint64_t day = 0; day < 365; ++day)
            {
                VERIFY_IS_TRUE(losses.Lost(day * 24 * 60 * 60 * 1000));
                VERIFY_IS_TRUE(losses.Lost(day * 24 * 60 * 60 * 1000 + 2000));
                VERIFY_IS_FALSE(losses.Refuse());
            }
        }

        TEST_METHOD(AShaderThatHangsIsGivenUp)
        {
            DeviceLosses losses;
            VERIFY_IS_TRUE(losses.Lost(10'000));
            VERIFY_IS_TRUE(losses.Lost(13'000));
            VERIFY_IS_FALSE(losses.Lost(16'000));
            // The attempt that lost it was the first of six.
            for (auto i = 0; i < 5; ++i)
            {
                VERIFY_IS_TRUE(losses.Refuse());
            }
            VERIFY_IS_FALSE(losses.Refuse());
            // And it starts again from there.
            VERIFY_IS_TRUE(losses.Lost(20'000));
        }
    };
}
