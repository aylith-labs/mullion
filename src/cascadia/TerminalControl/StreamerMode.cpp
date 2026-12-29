// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "StreamerMode.h"
#include "StreamerMode.g.cpp"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    static std::atomic<bool> s_on{ false };

    // Never destroyed: windows may still let go of it while the process ends.
    static winrt::event<Windows::Foundation::EventHandler<bool>>& _changed()
    {
        static auto& event = *new winrt::event<Windows::Foundation::EventHandler<bool>>();
        return event;
    }

    bool StreamerMode::On() noexcept
    {
        return s_on.load(std::memory_order_relaxed);
    }

    void StreamerMode::On(const bool on)
    {
        if (s_on.exchange(on) != on)
        {
            // Before anybody draws text anew.
            UI::HiddenText::On(on);
            _changed()(nullptr, on);
        }
    }

    void StreamerMode::HidePatterns(const Windows::Foundation::Collections::IVector<winrt::hstring>& patterns)
    {
        if (UI::HiddenText::SetPatterns(patterns) && On())
        {
            _changed()(nullptr, true);
        }
    }

    winrt::event_token StreamerMode::Changed(const Windows::Foundation::EventHandler<bool>& handler)
    {
        return _changed().add(handler);
    }

    void StreamerMode::Changed(const winrt::event_token& token) noexcept
    {
        _changed().remove(token);
    }
}
