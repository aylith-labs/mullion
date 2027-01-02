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

        static constexpr size_t Shader = 7;
        static constexpr size_t Another = 9;

        // A new device right after each loss, and then the next loss.
        static void LoseAt(DeviceLosses& losses, const size_t shaders, std::initializer_list<uint64_t> times)
        {
            uint64_t made = 1;
            for (const auto time : times)
            {
                losses.Lost(shaders, made, time);
                made = time + 1;
            }
        }

        TEST_METHOD(NowAndThenIsNothing)
        {
            // A driver update, a remote session, the computer waking up: for a whole year.
            DeviceLosses losses;
            uint64_t made = 1;
            for (uint64_t day = 1; day < 365; ++day)
            {
                const auto time = day * 24 * 60 * 60 * 1000;
                losses.Lost(Shader, made, time);
                losses.Lost(Shader, time + 1, time + 3000);
                made = time + 3001;
                VERIFY_IS_FALSE(losses.LeaveOut(Shader));
            }
        }

        TEST_METHOD(AShaderThatHangsIsLeftOut)
        {
            DeviceLosses losses;
            LoseAt(losses, Shader, { 10'000, 13'000 });
            VERIFY_IS_FALSE(losses.LeaveOut(Shader));
            losses.Lost(Shader, 13'001, 16'000);
            VERIFY_IS_TRUE(losses.LeaveOut(Shader));
            VERIFY_IS_FALSE(losses.LeaveOut(Another));
            // For good, until somebody wants it back.
            losses.Lost(Shader, 16'001, 10'000'000);
            VERIFY_IS_TRUE(losses.LeaveOut(Shader));
            losses.Forget();
            VERIFY_IS_FALSE(losses.LeaveOut(Shader));
        }

        TEST_METHOD(ADriverThatStartsAnewIsNoShader)
        {
            // While it does, every new device is gone at once.
            DeviceLosses losses;
            LoseAt(losses, Shader, { 10'000, 10'100, 10'300, 10'700, 10'900 });
            VERIFY_IS_FALSE(losses.LeaveOut(Shader));
        }

        TEST_METHOD(WithoutAShaderNothingCounts)
        {
            DeviceLosses losses;
            LoseAt(losses, 0, { 10'000, 13'000, 16'000, 19'000 });
            VERIFY_IS_FALSE(losses.LeaveOut(0));
            VERIFY_IS_FALSE(losses.LeaveOut(Shader));
        }

        TEST_METHOD(ManyPanesAreOneLoss)
        {
            // Ten panes with the same shader had a device each, from before the card was reset.
            // The ones in the background notice it much later.
            DeviceLosses losses;
            for (uint64_t pane = 0; pane < 10; ++pane)
            {
                losses.Lost(Shader, 100 + pane, 10'000 + pane * 2'000);
            }
            VERIFY_IS_FALSE(losses.LeaveOut(Shader));
        }

        TEST_METHOD(PanesAreCountedTogether)
        {
            // Each of them alone has lost only one.
            DeviceLosses losses;
            losses.Lost(Shader, 100, 10'000);
            losses.Lost(Shader, 10'100, 13'000);
            losses.Lost(Shader, 13'100, 16'000);
            VERIFY_IS_TRUE(losses.LeaveOut(Shader));
        }
    };
}
