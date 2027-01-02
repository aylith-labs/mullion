// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <cstdint>

namespace Microsoft::Console::Render::Atlas
{
    // A graphics driver that starts anew takes our device away once, and a new one is all it
    // takes. A shader that keeps the graphics card busy for too long loses each new device as
    // well, and every one of them stops the whole desktop for seconds. So after a few of them
    // in a short time, painting fails for as long as the Renderer tries it again. What happens
    // then is up to who owns it: a terminal goes on without shaders and without the card.
    class DeviceLosses
    {
    public:
        // Returns whether to go on with a new device.
        constexpr bool Lost(const uint64_t now) noexcept
        {
            if (_count == 0 || now - _since > Window)
            {
                _since = now;
                _count = 0;
            }
            if (++_count < Most)
            {
                return true;
            }
            _count = 0;
            _refused = Attempts;
            return false;
        }

        // Returns whether painting has to fail.
        constexpr bool Refuse() noexcept
        {
            if (_refused == 0)
            {
                return false;
            }
            --_refused;
            return true;
        }

        static constexpr uint64_t Window = 60'000;
        static constexpr int Most = 3;
        // As often as the Renderer tries it again, see maxRetriesForRenderEngine.
        static constexpr int Attempts = 5;

    private:
        uint64_t _since = 0;
        int _count = 0;
        int _refused = 0;
    };
}
