// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "HiddenText.g.h"

namespace winrt::Microsoft::Terminal::UI::implementation
{
    struct HiddenText
    {
        HiddenText() = default;

        static bool On() noexcept;
        static void On(bool on) noexcept;
        static bool SetPatterns(const winrt::Windows::Foundation::Collections::IVector<winrt::hstring>& patterns);
        static winrt::hstring Of(const winrt::hstring& text);
        static void Apply(const winrt::Windows::UI::Xaml::DependencyObject& root);
        static void ApplyToNames(const winrt::Windows::UI::Xaml::DependencyObject& element);
        static void Label(const winrt::Windows::UI::Xaml::DependencyObject& element, const winrt::hstring& label);
        static winrt::hstring Real(const winrt::Windows::UI::Xaml::DependencyObject& text);

        // What is selected in there with nothing hidden, and empty if nothing is anyway.
        static std::wstring Selection(const winrt::Windows::UI::Xaml::DependencyObject& element);
        // Copies that. Returns false if there is nothing that XAML would not copy as well.
        static bool Copy(const winrt::Windows::UI::Xaml::DependencyObject& element);
    };
}

namespace winrt::Microsoft::Terminal::UI::factory_implementation
{
    struct HiddenText : HiddenTextT<HiddenText, implementation::HiddenText>
    {
    };
}
