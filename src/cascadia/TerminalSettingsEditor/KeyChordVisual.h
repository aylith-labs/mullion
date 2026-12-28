// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "KeyChordVisual.g.h"
#include "Utils.h"

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct KeyChordVisual : KeyChordVisualT<KeyChordVisual>
    {
    public:
        KeyChordVisual();

        DEPENDENCY_PROPERTY(Control::KeyChord, KeyChord);
        DEPENDENCY_PROPERTY(Windows::Foundation::Collections::IVector<Editor::HighlightedTextRun>, MatchedRuns);

    private:
        static void _InitializeProperties();
        static void _OnKeyChordChanged(const Windows::UI::Xaml::DependencyObject& d, const Windows::UI::Xaml::DependencyPropertyChangedEventArgs& e);

        void _UpdateKeyVisuals();
        void _AddTextKey(const winrt::hstring& text, bool emphasised);
        void _AddGlyphKey();
        void _AddChord(std::wstring_view full, std::wstring_view chord, const Windows::Foundation::Collections::IVector<Editor::HighlightedTextRun>& runs);
    };
}

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(KeyChordVisual);
}
