// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "WorkingIndicator.g.h"

namespace winrt::Microsoft::Terminal::UI::implementation
{
    struct WorkingIndicator : WorkingIndicatorT<WorkingIndicator>
    {
        WorkingIndicator();

        DEPENDENCY_PROPERTY(Microsoft::Terminal::UI::WorkingLook, Look);
        DEPENDENCY_PROPERTY(bool, IsActive);

    private:
        static void _InitializeProperties();
        static void _OnChanged(const Windows::UI::Xaml::DependencyObject& sender, const Windows::UI::Xaml::DependencyPropertyChangedEventArgs& e);

        void _Update();
        void _Stop();

        // Empty while nothing is shown.
        std::optional<Microsoft::Terminal::UI::WorkingLook> _shown;
        Windows::UI::Xaml::Media::Animation::Storyboard _movement{ nullptr };
    };
}

namespace winrt::Microsoft::Terminal::UI::factory_implementation
{
    BASIC_FACTORY(WorkingIndicator);
}
