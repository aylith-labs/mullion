// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "StreamerMode.g.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct StreamerMode
    {
        StreamerMode() = default;

        static bool On() noexcept;
        static void On(bool on);
        static winrt::event_token Changed(const Windows::Foundation::EventHandler<bool>& handler);
        static void Changed(const winrt::event_token& token) noexcept;
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    struct StreamerMode : StreamerModeT<StreamerMode, implementation::StreamerMode>
    {
    };
}
