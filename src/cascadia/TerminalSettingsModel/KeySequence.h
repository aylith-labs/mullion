/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- KeySequence.h

Abstract:
- Follows the user through a shortcut made of several keys, such as "ctrl+k s":
  remembers what was pressed so far and says what the next key means. It holds no
  timer and shows nothing, which is up to its owner.

--*/

#pragma once

namespace Microsoft::Terminal::Settings::Model
{
    class KeySequence
    {
        using KeyChord = winrt::Microsoft::Terminal::Control::KeyChord;

    public:
        enum class Match
        {
            // The key has nothing to do with any shortcut.
            None,
            // The keys so far are the start of a shortcut.
            Waiting,
            // The keys are a shortcut.
            Action,
            // The keys before this one were the start of a shortcut, but with this
            // one they aren't. The key is used up.
            NotBound,
        };

        // What the last key amounted to together with the ones before it, which are
        // its Previous(). Null after a key that has nothing to do with any shortcut.
        const KeyChord& Keys() const noexcept
        {
            return _keys;
        }

        void Reset() noexcept
        {
            _keys = nullptr;
            _waiting = false;
        }

        Match Press(const KeyChord& pressed, const winrt::Microsoft::Terminal::Settings::Model::IActionMapView& actionMap, winrt::Microsoft::Terminal::Settings::Model::Command& command)
        {
            command = nullptr;
            if (_waiting && _isModifier(pressed.Vkey()))
            {
                // On the way to the next key.
                return Match::Waiting;
            }

            const auto previous = _waiting ? _keys : nullptr;
            Reset();

            auto keys = pressed;
            if (previous)
            {
                keys = KeyChord{ pressed.Modifiers(), pressed.Vkey(), pressed.ScanCode() };
                keys.Previous(previous);
            }

            // A shortcut that is also the start of a longer one wins. That the longer
            // one can't be reached is reported when it's made, and on loading settings.
            command = actionMap.GetActionByKeyChord(keys);
            if (command)
            {
                _keys = keys;
                return Match::Action;
            }
            if (actionMap.IsKeySequenceStart(keys))
            {
                _keys = keys;
                _waiting = true;
                return Match::Waiting;
            }
            if (previous)
            {
                // Escape is how to get out of it, which needs no comment.
                if (pressed.Vkey() != VK_ESCAPE)
                {
                    _keys = keys;
                }
                return Match::NotBound;
            }
            return Match::None;
        }

    private:
        static constexpr bool _isModifier(const int32_t vkey) noexcept
        {
            return (vkey >= VK_SHIFT && vkey <= VK_MENU) || (vkey >= VK_LSHIFT && vkey <= VK_RMENU) || vkey == VK_LWIN || vkey == VK_RWIN;
        }

        KeyChord _keys{ nullptr };
        bool _waiting{ false };
    };
}
