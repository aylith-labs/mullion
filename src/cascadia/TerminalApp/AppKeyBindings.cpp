// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "AppKeyBindings.h"
#include "ActivityCause.h"
#include "../TerminalSettingsModel/AllShortcutActions.h"

#include <BrowserInput.h>

#include "AppKeyBindings.g.cpp"

using namespace winrt::Microsoft::Terminal;
using namespace winrt::TerminalApp;
using namespace winrt::Microsoft::Terminal::Control;

namespace winrt::TerminalApp::implementation
{
    bool AppKeyBindings::TryKeyChord(const KeyChord& kc)
    {
        winrt::Microsoft::Terminal::Settings::Model::Command cmd{ nullptr };
        switch (Press(kc, cmd))
        {
        case Match::Action:
        {
            // The path a key binding pressed inside a terminal pane takes.
            const auto keys = PressedKeys();
            ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"keybinding",
                                                         .detail = std::wstring{ winrt::Microsoft::Terminal::Settings::Model::KeyChordSerialization::ToString(keys) } } };
            // An action may decline and leave the key to the terminal. The last key
            // of several means nothing without the ones before it.
            return _dispatch.DoAction(cmd.ActionAndArgs()) || keys.Previous();
        }
        case Match::Waiting:
        case Match::NotBound:
            return true;
        default:
            return false;
        }
    }

    // The page waits to hear whether it gets the key, and an action may close the page. So
    // that comes right after.
    bool AppKeyBindings::TryKeyChordInPage(const KeyChord& kc)
    {
        winrt::Microsoft::Terminal::Settings::Model::Command cmd{ nullptr };
        const auto expected = Peek(kc, cmd);
        const auto action = expected == Match::Action && cmd ? cmd.ActionAndArgs() : nullptr;
        if (expected == Match::None || (expected == Match::Action && (!action || IsAboutTerminalText(action.Action()))))
        {
            return false;
        }
        Press(kc, cmd);
        if (action)
        {
            winrt::Windows::System::DispatcherQueue::GetForCurrentThread().TryEnqueue([strong = get_strong(), action, keys = PressedKeys()]() {
                ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"keybinding",
                                                             .detail = std::wstring{ winrt::Microsoft::Terminal::Settings::Model::KeyChordSerialization::ToString(keys) } } };
                strong->_dispatch.DoAction(action);
            });
        }
        return true;
    }

    bool AppKeyBindings::IsAboutTerminalText(const winrt::Microsoft::Terminal::Settings::Model::ShortcutAction action) noexcept
    {
        using winrt::Microsoft::Terminal::Settings::Model::ShortcutAction;
        switch (action)
        {
#define ON_ALL_ACTIONS(id)   \
    case ShortcutAction::id: \
        return ::Microsoft::Terminal::BrowserInput::IsAboutTerminalText(#id);
            ALL_SHORTCUT_ACTIONS
            INTERNAL_SHORTCUT_ACTIONS
#undef ON_ALL_ACTIONS
        default:
            return false;
        }
    }

    AppKeyBindings::Match AppKeyBindings::Press(const KeyChord& kc, winrt::Microsoft::Terminal::Settings::Model::Command& command)
    {
        const auto match = _sequence.Press(kc, _actionMap, command);
        if (match == Match::Waiting || match == Match::NotBound)
        {
            _show(match);
        }
        else
        {
            _hide();
        }
        return match;
    }

    AppKeyBindings::Match AppKeyBindings::Peek(const KeyChord& kc, winrt::Microsoft::Terminal::Settings::Model::Command& command) const
    {
        auto sequence = _sequence;
        return sequence.Press(kc, _actionMap, command);
    }

    void AppKeyBindings::_show(const Match match)
    {
        if (!_timer)
        {
            _timer = winrt::Windows::UI::Xaml::DispatcherTimer{};
            _timer.Tick([weak = get_weak()](auto&&, auto&&) {
                if (const auto self = weak.get())
                {
                    self->_sequence.Reset();
                    self->_hide();
                }
            });
        }

        _timer.Stop();
        const auto waiting = match == Match::Waiting;
        const auto duration = waiting ? _timeout : std::chrono::milliseconds{ 1500 };
        if (duration.count() > 0)
        {
            _timer.Interval(duration);
            _timer.Start();
        }

        _shown = true;
        KeySequenceChanged.raise(winrt::Microsoft::Terminal::Settings::Model::KeyChordSerialization::ToString(_sequence.Keys()), waiting);
        if (!waiting)
        {
            // Only the notice is left of it.
            _sequence.Reset();
        }
    }

    void AppKeyBindings::_hide()
    {
        if (_shown)
        {
            _shown = false;
            _timer.Stop();
            KeySequenceChanged.raise(winrt::hstring{}, false);
        }
    }

    bool AppKeyBindings::IsKeyChordExplicitlyUnbound(const KeyChord& kc)
    {
        return _actionMap.IsKeyChordExplicitlyUnbound(kc);
    }

    void AppKeyBindings::SetDispatch(const winrt::TerminalApp::ShortcutActionDispatch& dispatch)
    {
        _dispatch = dispatch;
    }

    void AppKeyBindings::SetActionMap(const winrt::Microsoft::Terminal::Settings::Model::IActionMapView& actionMap)
    {
        _actionMap = actionMap;
        _sequence.Reset();
        _hide();
    }
}
