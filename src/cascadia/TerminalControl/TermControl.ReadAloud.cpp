// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads the selection, or what the last command printed, with a voice of Windows.

#include "pch.h"
#include "ControlCore.h"
#include "TermControl.h"

#include <LibraryResources.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>

#include "../inc/ReadAloud.h"

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::Media::Core;
using namespace winrt::Windows::Media::Playback;
using namespace winrt::Windows::Media::SpeechSynthesis;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct TermControl::Reading
    {
        SpeechSynthesizer voice;
        MediaPlayer player;
        std::vector<std::wstring> parts;
        size_t next = 0;
    };

    // Two panes that talk at once can't be understood, whichever window they're in.
    static std::mutex s_readerLock;
    static winrt::weak_ref<TermControl> s_reader;

    // Method Description:
    // - Starts reading aloud, or stops it.
    // Return Value:
    // - false if there was nothing to read.
    bool TermControl::ReadAloud()
    {
        if (_reading)
        {
            _stopReading();
            return true;
        }

        auto parts = ::ReadAloud::Prepare(_core->TextToReadAloud());
        if (parts.empty())
        {
            return false;
        }

        try
        {
            _reading = std::make_shared<Reading>();
            _reading->parts = std::move(parts);

            const auto settings = _core->Settings();
            if (const auto name = settings.ReadAloudVoice(); !name.empty())
            {
                // If the voice is gone, the one that Windows prefers does it.
                for (const auto& voice : SpeechSynthesizer::AllVoices())
                {
                    if (voice.DisplayName() == name)
                    {
                        _reading->voice.Voice(voice);
                        break;
                    }
                }
            }
            _reading->voice.Options().SpeakingRate(std::clamp(settings.ReadAloudSpeed(), 0.5, 6.0));

            auto& player = _reading->player;
            // This isn't music: no place in the volume flyout, and the media keys do something else.
            player.CommandManager().IsEnabled(false);
            player.AudioCategory(MediaPlayerAudioCategory::Speech);

            const auto next = [weakThis = get_weak(), weakReading = std::weak_ptr{ _reading }, dispatcher = Dispatcher()](const bool failed) {
                dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [=]() {
                    const auto self = weakThis.get();
                    const auto reading = weakReading.lock();
                    if (self && reading && self->_reading == reading)
                    {
                        if (failed)
                        {
                            self->_stopReading();
                        }
                        else
                        {
                            self->_readNextPart();
                        }
                    }
                });
            };
            player.MediaEnded([next](auto&&, auto&&) { next(false); });
            player.MediaFailed([next](auto&&, auto&&) { next(true); });
        }
        catch (...)
        {
            // Editions of Windows without media features have no player.
            LOG_CAUGHT_EXCEPTION();
            _reading.reset();
            return false;
        }

        winrt::com_ptr<TermControl> other;
        {
            const std::scoped_lock lock{ s_readerLock };
            other = s_reader.get();
            s_reader = get_weak();
        }
        if (other && other.get() != this)
        {
            other->Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [other]() {
                other->_stopReading();
            });
        }

        Automation::AutomationProperties::SetName(ReadAloudStop(), RS_(L"ReadAloudStopText/Text"));
        ReadAloudStop().Visibility(Visibility::Visible);
        _readNextPart();
        return true;
    }

    safe_void_coroutine TermControl::_readNextPart()
    {
        const auto weakThis = get_weak();
        const auto dispatcher = Dispatcher();
        const auto reading = _reading;
        if (!reading)
        {
            co_return;
        }
        if (reading->next >= reading->parts.size())
        {
            _stopReading();
            co_return;
        }

        const winrt::hstring text{ reading->parts[reading->next++] };
        SpeechSynthesisStream stream{ nullptr };
        try
        {
            stream = co_await reading->voice.SynthesizeTextToStreamAsync(text);
        }
        CATCH_LOG();
        co_await wil::resume_foreground(dispatcher);

        const auto self = weakThis.get();
        if (!self || self->_reading != reading)
        {
            // It was stopped while the voice was still preparing.
            co_return;
        }
        if (!stream)
        {
            self->_stopReading();
            co_return;
        }
        reading->player.Source(MediaSource::CreateFromStream(stream, stream.ContentType()));
        reading->player.Play();
    }

    void TermControl::_stopReading()
    {
        const auto reading = std::exchange(_reading, nullptr);
        if (!reading)
        {
            return;
        }
        ReadAloudStop().Visibility(Visibility::Collapsed);
        try
        {
            reading->player.Pause();
            reading->player.Source(nullptr);
            reading->player.Close();
            reading->voice.Close();
        }
        CATCH_LOG();
    }

    void TermControl::_ReadAloudClick(const IInspectable& /*sender*/, const IInspectable& /*args*/)
    {
        ContextMenu().Hide();
        SelectionContextMenu().Hide();
        ReadAloud();
    }
}
