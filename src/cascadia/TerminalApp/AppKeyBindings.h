// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "AppKeyBindings.g.h"
#include "ShortcutActionDispatch.h"
#include "../TerminalSettingsModel/KeySequence.h"

// fwdecl unittest classes
namespace TerminalAppLocalTests
{
    class SettingsTests;
}

namespace winrt::TerminalApp::implementation
{
    struct AppKeyBindings : AppKeyBindingsT<AppKeyBindings>
    {
        using Match = ::Microsoft::Terminal::Settings::Model::KeySequence::Match;

        AppKeyBindings() = default;

        // Takes the next key and says what it means, for callers that run the
        // command themselves.
        Match Press(const winrt::Microsoft::Terminal::Control::KeyChord& kc, winrt::Microsoft::Terminal::Settings::Model::Command& command);
        // What Press would say, without taking the key.
        Match Peek(const winrt::Microsoft::Terminal::Control::KeyChord& kc, winrt::Microsoft::Terminal::Settings::Model::Command& command) const;
        // The keys that Press just matched, with the ones before the last one.
        const winrt::Microsoft::Terminal::Control::KeyChord& PressedKeys() const noexcept { return _sequence.Keys(); }
        // How long to wait for the next key. Zero is forever.
        void KeySequenceTimeout(std::chrono::milliseconds timeout) noexcept { _timeout = timeout; }
        // The first keys of a longer shortcut were pressed (true), or keys that lead
        // nowhere (false). No keys: there is nothing to show anymore.
        til::event<winrt::delegate<winrt::hstring, bool>> KeySequenceChanged;

        bool TryKeyChord(const winrt::Microsoft::Terminal::Control::KeyChord& kc);
        bool IsKeyChordExplicitlyUnbound(const winrt::Microsoft::Terminal::Control::KeyChord& kc);
        bool TryKeyChordInPage(const winrt::Microsoft::Terminal::Control::KeyChord& kc);
        // In a page the keys of these are the page's.
        static bool IsAboutTerminalText(winrt::Microsoft::Terminal::Settings::Model::ShortcutAction action) noexcept;

        void SetDispatch(const winrt::TerminalApp::ShortcutActionDispatch& dispatch);
        void SetActionMap(const Microsoft::Terminal::Settings::Model::IActionMapView& actionMap);

    private:
        winrt::Microsoft::Terminal::Settings::Model::IActionMapView _actionMap{ nullptr };

        winrt::TerminalApp::ShortcutActionDispatch _dispatch{ nullptr };

        ::Microsoft::Terminal::Settings::Model::KeySequence _sequence;
        std::chrono::milliseconds _timeout{ 3000 };
        winrt::Windows::UI::Xaml::DispatcherTimer _timer{ nullptr };
        bool _shown{ false };

        void _show(Match match);
        void _hide();

        friend class TerminalAppLocalTests::SettingsTests;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(AppKeyBindings);
}
