// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Streamer mode in a pane: hides secrets, and shows the keys that are pressed.

#include "pch.h"
#include "ControlCore.h"
#include "StreamerMode.h"
#include "TermControl.h"

#include <til/unicode.h>

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::Core;
using namespace std::chrono_literals;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    static constexpr auto KeysTick = 30ms;
    static constexpr auto KeysStay = 2s;
    // How long a character may take to come back from the program.
    static constexpr auto KeysEcho = 700ms;
    static constexpr size_t KeysMaxItems = 6;
    static constexpr size_t KeysMaxTyped = 32;

    void TermControl::_followStreamerMode()
    {
        _core->HideSecrets(StreamerMode::On());
        StreamerMode::HidePatterns(_core->Settings().StreamerModeHide());
        _streamerModeChanged = Control::StreamerMode::Changed(winrt::auto_revoke, [weakThis = get_weak(), dispatcher = Dispatcher()](auto&&, auto&&) {
            // Any window may have changed it.
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::High, [weakThis]() {
                if (const auto self = weakThis.get(); self && !self->_IsClosing())
                {
                    self->_core->HideSecrets(StreamerMode::On());
                    if (!StreamerMode::On())
                    {
                        self->_hidePressedKeys();
                    }
                }
            });
        });
    }

    bool TermControl::_showsPressedKeys() const
    {
        return StreamerMode::On() && _core->Settings().ShowPressedKeys();
    }

    static std::wstring _keyName(const WORD vkey, const WORD scanCode, const ControlKeyStates modifiers)
    {
        switch (vkey)
        {
        case VK_LEFT:
            return L"\x2190";
        case VK_UP:
            return L"\x2191";
        case VK_RIGHT:
            return L"\x2192";
        case VK_DOWN:
            return L"\x2193";
        default:
            break;
        }

        // What the key types, for all those that type something.
        if (const auto ch = MapVirtualKeyW(vkey, MAPVK_VK_TO_CHAR) & 0x7fffffff; ch > L' ' && ch != 0x7f)
        {
            return std::wstring(1, gsl::narrow_cast<wchar_t>(ch));
        }

        const auto extended = WI_IsFlagSet(modifiers.Value(), ENHANCED_KEY);
        wchar_t name[32]{};
        const auto length = GetKeyNameTextW((scanCode & 0xff) << 16 | (extended ? 1 << 24 : 0), &name[0], ARRAYSIZE(name));
        return { &name[0], gsl::narrow_cast<size_t>(std::max(length, 0)) };
    }

    // Method Description:
    // - Shows a key that types nothing by itself. Those that do are left to
    //   _showCharacter, because they may be part of a password.
    void TermControl::_showKey(const WORD vkey, const WORD scanCode, const ControlKeyStates modifiers)
    {
        switch (vkey)
        {
        case VK_SHIFT:
        case VK_CONTROL:
        case VK_MENU:
        case VK_LSHIFT:
        case VK_RSHIFT:
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_LMENU:
        case VK_RMENU:
        case VK_CAPITAL:
        case VK_NUMLOCK:
        case VK_SCROLL:
        case VK_PROCESSKEY:
        case VK_PACKET:
            return;
        default:
            break;
        }

        const auto ctrl = modifiers.IsCtrlPressed();
        const auto alt = modifiers.IsAltPressed();
        const auto types = vkey == VK_SPACE || (MapVirtualKeyW(vkey, MAPVK_VK_TO_CHAR) & 0x7fffffff) > L' ';
        if (types && (modifiers.IsAltGrPressed() || (!ctrl && !alt)))
        {
            return;
        }

        const auto name = _keyName(vkey, scanCode, modifiers);
        if (name.empty())
        {
            return;
        }

        std::wstring text;
        if (ctrl)
        {
            text.append(L"Ctrl+");
        }
        if (alt)
        {
            text.append(L"Alt+");
        }
        if (modifiers.IsShiftPressed())
        {
            text.append(L"Shift+");
        }
        text.append(name);

        // What was typed before it comes before it.
        _takeEcho();
        auto& items = _pressedKeys.items;
        if (!items.empty() && !items.back().typed && items.back().text == text)
        {
            items.back().times++;
        }
        else
        {
            items.push_back({ std::move(text), 1, false });
        }
        _drawPressedKeys();
    }

    // Method Description:
    // - Remembers a character until the program shows it. A program that asks
    //   for a password doesn't, and then neither does this.
    void TermControl::_showCharacter(const wchar_t ch, const ControlKeyStates modifiers)
    {
        if (ch < L' ' || ch == L'\x7f' || til::is_surrogate(ch) || (!modifiers.IsAltGrPressed() && (modifiers.IsCtrlPressed() || modifiers.IsAltPressed())))
        {
            return;
        }

        auto& keys = _pressedKeys;
        if (keys.pending.empty())
        {
            keys.from = _core->CursorInBuffer();
            keys.since = std::chrono::steady_clock::now();
        }
        keys.pending.push_back(ch);
        _startPressedKeysTimer();
    }

    void TermControl::_takeEcho()
    {
        auto& keys = _pressedKeys;
        if (keys.pending.empty())
        {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        const auto echo = _core->FindEcho(keys.from, keys.pending);
        if (echo.count == 0)
        {
            if (now - keys.since > KeysEcho)
            {
                keys.pending.clear();
            }
            return;
        }

        auto& items = keys.items;
        if (items.empty() || !items.back().typed)
        {
            items.push_back({ {}, 1, true });
        }
        auto& text = items.back().text;
        if (echo.secret)
        {
            // It is only now that this turns out to be one.
            text = L"\x2022\x2022\x2022";
        }
        else
        {
            text.append(keys.pending, 0, echo.count);
            if (text.size() > KeysMaxTyped)
            {
                text.erase(0, text.size() - KeysMaxTyped);
            }
        }
        keys.pending.erase(0, echo.count);
        keys.from = echo.end;
        keys.since = now;
        _drawPressedKeys();
    }

    void TermControl::_drawPressedKeys()
    {
        auto& keys = _pressedKeys;
        while (keys.items.size() > KeysMaxItems)
        {
            keys.items.erase(keys.items.begin());
        }

        std::wstring text;
        for (const auto& item : keys.items)
        {
            if (!text.empty())
            {
                text.append(L"   ");
            }
            text.append(item.text);
            if (item.times > 1)
            {
                fmt::format_to(std::back_inserter(text), FMT_COMPILE(L" \x00d7{}"), item.times);
            }
        }
        PressedKeysText().Text(text);
        PressedKeys().Visibility(Visibility::Visible);
        keys.shown = std::chrono::steady_clock::now();
        _startPressedKeysTimer();
    }

    void TermControl::_startPressedKeysTimer()
    {
        auto& keys = _pressedKeys;
        if (!keys.timer)
        {
            keys.timer.emplace();
            keys.timer->Interval(KeysTick);
            keys.timer->Tick([weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get())
                {
                    self->_takeEcho();
                    auto& keys = self->_pressedKeys;
                    if (keys.pending.empty() && std::chrono::steady_clock::now() - keys.shown > KeysStay)
                    {
                        self->_hidePressedKeys();
                    }
                }
            });
        }
        keys.timer->Start();
    }

    void TermControl::_hidePressedKeys()
    {
        auto& keys = _pressedKeys;
        if (keys.timer)
        {
            keys.timer->Stop();
        }
        keys.items.clear();
        keys.pending.clear();
        PressedKeys().Visibility(Visibility::Collapsed);
    }
}
