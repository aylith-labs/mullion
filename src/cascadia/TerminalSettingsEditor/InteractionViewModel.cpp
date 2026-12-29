// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "InteractionViewModel.h"
#include "InteractionViewModel.g.cpp"
#include "EnumEntry.h"
#include "../inc/ViMode.h"

#include <LibraryResources.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.Storage.Streams.h>

// Last: it brings in icu.h, whose macros the headers above don't expect.
#include <til/regex.h>

#include "../../types/inc/utils.hpp"

using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    InteractionViewModel::InteractionViewModel(Model::GlobalAppSettings globalSettings, Model::WindowSettings windowSettings) :
        _GlobalSettings{ globalSettings },
        _WindowSettings{ windowSettings }
    {
        INITIALIZE_BINDABLE_ENUM_SETTING(TabSwitcherMode, TabSwitcherMode, TabSwitcherMode, L"Globals_TabSwitcherMode", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(CopyFormat, CopyFormat, winrt::Microsoft::Terminal::Control::CopyFormat, L"Globals_CopyFormat", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(ConfirmOnClose, ConfirmOnClose, Model::ConfirmOnClose, L"Globals_ConfirmOnClose", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(SettingsUIHost, SettingsUIHost, Model::SettingsUIHost, L"Globals_SettingsUIHost", L"Content");
    }

    // The threshold only means anything for the option that reads it.
    bool InteractionViewModel::ConfirmOnCloseThresholdEnabled()
    {
        return _GlobalSettings.ConfirmOnClose() == Model::ConfirmOnClose::MoreThanTabs;
    }

    // The threshold box's IsEnabled depends on the dropdown beside it, and
    // nothing else would tell it that the choice moved:
    // GETSET_BINDABLE_ENUM_SETTING's setter writes straight through to the
    // settings without raising PropertyChanged. Same reason as
    // GlobalAppearanceViewModel::TabPositionChanged.
    //
    // Notifying only the derived property, never the one the binding just wrote
    // - that way round is what sends the Settings UI into a loop.
    void InteractionViewModel::ConfirmOnCloseChanged(const winrt::Windows::Foundation::IInspectable& /* sender */, const winrt::Windows::UI::Xaml::Controls::SelectionChangedEventArgs& /* args */)
    {
        _NotifyChanges(L"ConfirmOnCloseThresholdEnabled");
    }

    // A setting that is a list is shown as a text with one line for each.
    static winrt::hstring _joinLines(const IVector<winrt::hstring>& lines)
    {
        std::wstring text;
        if (lines)
        {
            for (const auto& line : lines)
            {
                if (!text.empty())
                {
                    text.push_back(L'\r');
                }
                text.append(line);
            }
        }
        return winrt::hstring{ text };
    }

    static std::vector<winrt::hstring> _splitLines(const winrt::hstring& text)
    {
        std::vector<winrt::hstring> lines;
        for (const auto line : til::split_iterator{ std::wstring_view{ text }, L'\r' })
        {
            if (const auto trimmed = til::trim(til::trim(line, L'\n'), L' '); !trimmed.empty())
            {
                lines.emplace_back(trimmed);
            }
        }
        return lines;
    }

    bool InteractionViewModel::StreamerMode() const
    {
        return winrt::Microsoft::Terminal::Control::StreamerMode::On();
    }

    void InteractionViewModel::StreamerMode(const bool on)
    {
        winrt::Microsoft::Terminal::Control::StreamerMode::On(on);
    }

    winrt::hstring InteractionViewModel::StreamerModeHideText() const
    {
        return _joinLines(_WindowSettings.StreamerModeHide());
    }

    void InteractionViewModel::StreamerModeHideText(const winrt::hstring& text)
    {
        if (text == StreamerModeHideText())
        {
            return;
        }

        auto patterns = _splitLines(text);
        if (patterns.empty())
        {
            _WindowSettings.ClearStreamerModeHide();
        }
        else
        {
            _WindowSettings.StreamerModeHide(winrt::single_threaded_vector(std::move(patterns)));
        }
        _NotifyChanges(L"StreamerModeHideText", L"StreamerModeHideError");
    }

    winrt::hstring InteractionViewModel::StreamerModeHideError() const
    {
        if (const auto patterns = _WindowSettings.StreamerModeHide())
        {
            for (const auto& pattern : patterns)
            {
                UErrorCode status = U_ZERO_ERROR;
                const auto re = til::ICU::CreateRegex(pattern, 0, &status);
                if (!re || status > U_ZERO_ERROR)
                {
                    return winrt::hstring{ RS_fmt(L"Globals_StreamerModeHideInvalid", pattern) };
                }
            }
        }
        return {};
    }

    winrt::hstring InteractionViewModel::ViModeKeysText() const
    {
        return _joinLines(_WindowSettings.ViModeKeys());
    }

    void InteractionViewModel::ViModeKeysText(const winrt::hstring& text)
    {
        if (text == ViModeKeysText())
        {
            return;
        }

        auto keys = _splitLines(text);
        if (keys.empty())
        {
            _WindowSettings.ClearViModeKeys();
        }
        else
        {
            _WindowSettings.ViModeKeys(winrt::single_threaded_vector(std::move(keys)));
        }
        _NotifyChanges(L"ViModeKeysText", L"ViModeKeysError");
    }

    winrt::hstring InteractionViewModel::ViModeKeysError() const
    {
        if (const auto keys = _WindowSettings.ViModeKeys())
        {
            for (const auto& line : keys)
            {
                if (!::ViMode::ParseBinding(line))
                {
                    return winrt::hstring{ RS_fmt(L"Globals_ViModeKeysInvalid", line) };
                }
            }
        }
        return {};
    }

    IObservableVector<winrt::Windows::Foundation::IInspectable> InteractionViewModel::ReadAloudVoiceList()
    {
        if (!_voiceList)
        {
            _voices.assign(1, winrt::hstring{});
            std::vector<winrt::Windows::Foundation::IInspectable> list{ box_value(RS_(L"Globals_ReadAloudVoiceDefault")) };
            try
            {
                for (const auto& voice : winrt::Windows::Media::SpeechSynthesis::SpeechSynthesizer::AllVoices())
                {
                    const auto name = voice.DisplayName();
                    const winrt::Windows::Globalization::Language language{ voice.Language() };
                    _voices.emplace_back(name);
                    list.emplace_back(box_value(winrt::hstring{ fmt::format(FMT_COMPILE(L"{} \x2013 {}"), name, language.DisplayName()) }));
                }
            }
            CATCH_LOG();

            // A voice that isn't on this PC is still what settings.json says.
            if (const auto name = _WindowSettings.ReadAloudVoice(); std::find(_voices.begin(), _voices.end(), name) == _voices.end())
            {
                _voices.emplace_back(name);
                list.emplace_back(box_value(name));
            }
            _voiceList = single_threaded_observable_vector(std::move(list));
        }
        return _voiceList;
    }

    int32_t InteractionViewModel::CurrentReadAloudVoice()
    {
        ReadAloudVoiceList();
        const auto it = std::find(_voices.begin(), _voices.end(), _WindowSettings.ReadAloudVoice());
        return it == _voices.end() ? 0 : gsl::narrow_cast<int32_t>(it - _voices.begin());
    }

    void InteractionViewModel::CurrentReadAloudVoice(const int32_t index)
    {
        if (index >= 0 && index < gsl::narrow_cast<int32_t>(_voices.size()) && _voices[index] != _WindowSettings.ReadAloudVoice())
        {
            _WindowSettings.ReadAloudVoice(_voices[index]);
            _NotifyChanges(L"CurrentReadAloudVoice");
        }
    }

    // Has the voice say its own name, which it can in any language.
    safe_void_coroutine InteractionViewModel::ListenToVoice(const winrt::Windows::Foundation::IInspectable& /*sender*/, const winrt::Windows::UI::Xaml::RoutedEventArgs& /*args*/)
    {
        namespace SpeechSynthesis = winrt::Windows::Media::SpeechSynthesis;
        namespace Playback = winrt::Windows::Media::Playback;

        const auto strong = get_strong();
        const auto chosen = _WindowSettings.ReadAloudVoice();
        SpeechSynthesis::SpeechSynthesizer synthesizer;
        for (const auto& voice : SpeechSynthesis::SpeechSynthesizer::AllVoices())
        {
            if (voice.DisplayName() == chosen)
            {
                synthesizer.Voice(voice);
                break;
            }
        }
        synthesizer.Options().SpeakingRate(std::clamp(_WindowSettings.ReadAloudSpeed(), 0.5, 6.0));

        // This comes back to the thread it started on.
        const auto stream = co_await synthesizer.SynthesizeTextToStreamAsync(synthesizer.Voice().DisplayName());
        if (!_voicePlayer)
        {
            _voicePlayer = Playback::MediaPlayer{};
            _voicePlayer.CommandManager().IsEnabled(false);
        }
        _voicePlayer.Source(winrt::Windows::Media::Core::MediaSource::CreateFromStream(stream, stream.ContentType()));
        _voicePlayer.Play();
    }

    bool InteractionViewModel::EnableTabDragDrop() const
    {
        return CanEnableTabDragDrop() && _GlobalSettings.EnableTabDragDrop();
    }

    void InteractionViewModel::EnableTabDragDrop(bool value)
    {
        _GlobalSettings.EnableTabDragDrop(value);
    }

    bool InteractionViewModel::CanEnableTabDragDrop() const noexcept
    {
        return ::Microsoft::Console::Utils::CanUwpDragDrop();
    }

    winrt::hstring InteractionViewModel::TabDragDropDescription() const
    {
        if (!::Microsoft::Console::Utils::CanUwpDragDrop())
        {
            return RS_(L"Globals_EnableTabDragDrop_Unavailable");
        }
        return RS_(L"Globals_EnableTabDragDrop_Description");
    }
}
