// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Mark mode with vi keys, the part that has to do with the keyboard, the
// clipboard and searching. The rest is in TerminalViMode.cpp.

#include "pch.h"
#include "ControlCore.h"

#include "EventArgs.h"

using namespace ::Microsoft::Terminal::Core;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // The name of a key that types nothing, or that has one anyway.
    static std::wstring_view _nameOfKey(const WORD vkey) noexcept
    {
        switch (vkey)
        {
        case VK_ESCAPE:
            return L"esc";
        case VK_RETURN:
            return L"enter";
        case VK_TAB:
            return L"tab";
        case VK_BACK:
            return L"backspace";
        case VK_DELETE:
            return L"delete";
        case VK_INSERT:
            return L"insert";
        case VK_LEFT:
            return L"left";
        case VK_RIGHT:
            return L"right";
        case VK_UP:
            return L"up";
        case VK_DOWN:
            return L"down";
        case VK_HOME:
            return L"home";
        case VK_END:
            return L"end";
        case VK_PRIOR:
            return L"pageup";
        case VK_NEXT:
            return L"pagedown";
        default:
            return {};
        }
    }

    // Method Description:
    // - What a key types in the current keyboard layout. A dead key counts as the
    //   character that is printed on it. The keyboard's own state stays as it is.
    static std::wstring _textOfKey(const WORD vkey, const WORD scanCode, const bool shift, const bool altGr, const bool capsLock)
    {
        std::array<BYTE, 256> state{};
        constexpr BYTE up = 0;
        constexpr BYTE down = 0x80;
        constexpr BYTE toggled = 0x01;
        til::at(state, VK_SHIFT) = shift ? down : up;
        til::at(state, VK_CONTROL) = altGr ? down : up;
        til::at(state, VK_MENU) = altGr ? down : up;
        til::at(state, VK_CAPITAL) = capsLock ? toggled : up;

        std::array<wchar_t, 16> buffer{};
        const auto length = ToUnicodeEx(vkey, scanCode, state.data(), buffer.data(), gsl::narrow_cast<int>(buffer.size()), 0b100, GetKeyboardLayout(0));
        const std::wstring text{ buffer.data(), gsl::narrow_cast<size_t>(length < 0 ? 1 : length) };
        return text.empty() || text.front() < L' ' || text.front() == L'\x7f' ? std::wstring{} : text;
    }

    void ControlCore::_updateViModeUnderLock()
    {
        ViMode::Keys keys;
        if (const auto fromSettings = _settings.ViModeKeys())
        {
            for (const auto& text : fromSettings)
            {
                if (const auto binding = ViMode::ParseBinding(text))
                {
                    keys.Bind(binding->first, binding->second);
                }
            }
        }
        _terminal->SetViMode(_settings.ViMode(), keys);
    }

    bool ControlCore::InViMode() const
    {
        const auto lock = _terminal->LockForReading();
        return _terminal->InViMode();
    }

    std::optional<::Terminal::ViInfo> ControlCore::ViInfo() const
    {
        const auto lock = _terminal->LockForReading();
        return _terminal->GetViInfo();
    }

    // Method Description:
    // - Handles a key in vi mode.
    // Return Value:
    // - false if vi mode is off, or if this is a shortcut that it doesn't have. Such
    //   a key does what it always does.
    bool ControlCore::TryViModeKey(const WORD vkey, const WORD scanCode, const ControlKeyStates mods)
    {
        auto lock = _terminal->LockForWriting();
        if (!_terminal->InViMode() || !_shouldTryUpdateSelection(vkey) || mods.IsWinPressed())
        {
            return false;
        }

        const auto altGr = mods.IsAltGrPressed();
        const auto ctrl = mods.IsCtrlPressed() && !altGr;
        const auto alt = mods.IsAltPressed() && !altGr;
        const auto shift = mods.IsShiftPressed();
        const auto capsLock = WI_IsFlagSet(mods.Value(), CAPSLOCK_ON);
        const auto named = _nameOfKey(vkey);

        std::wstring key;
        if (named.empty() && !ctrl && !alt)
        {
            key = _textOfKey(vkey, scanCode, shift, altGr, capsLock);
            // With a Greek or Cyrillic layout, say, the keys are where they are on a Latin one.
            if (!key.empty() && key.front() > L'\x7f' && vkey >= L'A' && vkey <= L'Z' && !_terminal->ViWaitsForCharacter() && !_terminal->ViUsesKey(key))
            {
                key = std::wstring(1, gsl::narrow_cast<wchar_t>(shift != capsLock ? vkey : vkey - L'A' + L'a'));
            }
            if (key.empty())
            {
                return false;
            }
        }
        else
        {
            auto name = named.empty() ? _textOfKey(vkey, scanCode, false, false, false) : std::wstring{ named };
            if (name.empty())
            {
                return false;
            }
            if (vkey >= L'A' && vkey <= L'Z')
            {
                name = std::wstring(1, gsl::narrow_cast<wchar_t>(vkey - L'A' + L'a'));
            }
            const auto prefix = std::wstring{ L"<" } + (ctrl ? L"ctrl+" : L"") + (alt ? L"alt+" : L"");
            key = prefix + (shift ? L"shift+" : L"") + name + L">";
            // Shift with an arrow key and the like: nothing special, unless it is set.
            if (shift && !ctrl && !alt && !_terminal->ViUsesKey(key))
            {
                key = prefix + name + L">";
            }
            if (!_terminal->ViUsesKey(key))
            {
                return false;
            }
        }

        const auto command = _terminal->ViPress(key);
        switch (command.What)
        {
        case ViMode::Action::Exit:
            _terminal->ClearSelection();
            break;
        case ViMode::Action::Copy:
            // With nothing selected there is nothing to replace the clipboard with.
            if (const auto info = _terminal->GetViInfo(); info && info->Selecting != ::Terminal::ViSelecting::Nothing)
            {
                CopySelectionToClipboard(false, false, _settings.CopyFormatting());
            }
            _terminal->ClearSelection();
            break;
        case ViMode::Action::OpenLink:
            if (const auto uri = _terminal->GetHyperlinkAtBufferPosition(_terminal->ViCursor()); !uri.empty())
            {
                lock.unlock();
                OpenHyperlink.raise(*this, winrt::make<OpenHyperlinkEventArgs>(winrt::hstring{ uri }));
            }
            return true;
        case ViMode::Action::Search:
        case ViMode::Action::SearchBackward:
            lock.unlock();
            ViSearchRequested.raise(command.What == ViMode::Action::Search);
            return true;
        case ViMode::Action::NextMatch:
        case ViMode::Action::PreviousMatch:
            _viFindNext(command.What == ViMode::Action::PreviousMatch, std::max(1, command.Count));
            break;
        default:
            break;
        }
        _updateSelectionUI();
        return true;
    }

    // Method Description:
    // - Goes to the next match of this text, and remembers it for the keys that
    //   repeat the search.
    // Return Value:
    // - false if there is no match.
    bool ControlCore::ViSearch(const SearchRequest& request)
    {
        const auto lock = _terminal->LockForWriting();
        _viSearch = {
            .Text = std::wstring{ request.Text },
            .GoForward = request.GoForward,
            .CaseSensitive = request.CaseSensitive,
            .RegularExpression = request.RegularExpression,
        };
        const auto found = _viFindNext(false, 1);
        _updateSelectionUI();
        return found;
    }

    bool ControlCore::_viFindNext(const bool otherWay, const int32_t count)
    {
        if (!_terminal->InViMode() || _viSearch.Text.empty())
        {
            return false;
        }

        SearchFlag flags{};
        WI_SetFlagIf(flags, SearchFlag::CaseInsensitive, !_viSearch.CaseSensitive);
        WI_SetFlagIf(flags, SearchFlag::RegularExpression, _viSearch.RegularExpression);
        ::Search searcher;
        searcher.Reset(*_terminal, _viSearch.Text, flags, false);

        std::vector<til::point> matches;
        for (const auto& result : searcher.Results())
        {
            matches.push_back(result.start);
        }
        if (matches.empty())
        {
            return false;
        }
        std::sort(matches.begin(), matches.end());

        // From the last match it goes on with the first one, and the other way round.
        const auto forward = _viSearch.GoForward != otherWay;
        auto position = _terminal->ViCursor();
        for (auto i = 0; i < std::min(count, 1000); ++i)
        {
            if (forward)
            {
                const auto it = std::upper_bound(matches.begin(), matches.end(), position);
                position = it == matches.end() ? matches.front() : *it;
            }
            else
            {
                const auto it = std::lower_bound(matches.begin(), matches.end(), position);
                position = it == matches.begin() ? matches.back() : *std::prev(it);
            }
        }
        _terminal->ViGoTo(position);
        return true;
    }
}
