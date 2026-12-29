// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalApp/SplitChoice.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    class SplitChoiceTests
    {
        BEGIN_TEST_CLASS(SplitChoiceTests)
        END_TEST_CLASS()

        TEST_METHOD(SplitsWithoutASize);
        TEST_METHOD(AsksWhenThereIsASize);

        enum class Direction
        {
            Automatic,
            Right,
            Down
        };

        static std::optional<Direction> _choose(const Direction wanted, const float width, const float height, const std::optional<Direction> fits, int& asked)
        {
            return ::TerminalApp::SplitChoice::Choose(wanted, Direction::Automatic, Direction::Right, width, height, [&]() {
                ++asked;
                return fits;
            });
        }
    };

    // A saved split must come back, whatever the page would say about its room.
    void SplitChoiceTests::SplitsWithoutASize()
    {
        auto asked = 0;
        for (const auto& [width, height] : { std::pair{ 0.0f, 0.0f }, std::pair{ 0.0f, 600.0f }, std::pair{ 800.0f, 0.0f } })
        {
            VERIFY_IS_TRUE(_choose(Direction::Down, width, height, std::nullopt, asked) == Direction::Down);
            VERIFY_IS_TRUE(_choose(Direction::Right, width, height, std::nullopt, asked) == Direction::Right);
            VERIFY_IS_TRUE(_choose(Direction::Automatic, width, height, std::nullopt, asked) == Direction::Right);
        }
        VERIFY_ARE_EQUAL(0, asked);
    }

    void SplitChoiceTests::AsksWhenThereIsASize()
    {
        auto asked = 0;
        VERIFY_IS_TRUE(_choose(Direction::Automatic, 800, 600, Direction::Down, asked) == Direction::Down);
        VERIFY_IS_FALSE(_choose(Direction::Right, 20, 20, std::nullopt, asked).has_value());
        VERIFY_ARE_EQUAL(2, asked);
    }
}
