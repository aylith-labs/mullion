// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "InteractionViewModel.g.h"
#include "ViewModelHelpers.h"
#include "Utils.h"

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct InteractionViewModel : InteractionViewModelT<InteractionViewModel>, ViewModelHelper<InteractionViewModel>
    {
    public:
        InteractionViewModel(Model::GlobalAppSettings globalSettings, Model::WindowSettings windowSettings);

        // DON'T YOU DARE ADD A `WINRT_CALLBACK(PropertyChanged` TO A CLASS DERIVED FROM ViewModelHelper. Do this instead:
        using ViewModelHelper<InteractionViewModel>::PropertyChanged;

        GETSET_BINDABLE_ENUM_SETTING(TabSwitcherMode, Model::TabSwitcherMode, _WindowSettings.TabSwitcherMode);
        GETSET_BINDABLE_ENUM_SETTING(CopyFormat, winrt::Microsoft::Terminal::Control::CopyFormat, _WindowSettings.CopyFormatting);
        GETSET_BINDABLE_ENUM_SETTING(ConfirmOnClose, Model::ConfirmOnClose, _GlobalSettings.ConfirmOnClose);

        // public: because GETSET_BINDABLE_ENUM_SETTING ends in private:, and
        // both of these are reached from the projection - x:Bind in
        // Interaction.xaml. Declaring them straight after the macro puts them in
        // whatever scope it left behind, which is how this failed to compile
        // with "cannot access private member" from a generated header.
    public:
        bool ConfirmOnCloseThresholdEnabled();
        void ConfirmOnCloseChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Controls::SelectionChangedEventArgs& args);
        GETSET_BINDABLE_ENUM_SETTING(SettingsUIHost, Model::SettingsUIHost, _WindowSettings.SettingsUIHost);

        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, CopyOnSelect);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, TrimBlockSelection);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, TrimPaste);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, PasteImagesAsFiles);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, SnapToGridOnResize);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ShowResizeOverlay);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, FocusFollowMouse);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, PaneResizeStep);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, KeySequenceTimeout);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ScrollToZoom);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ImageClickToEnlarge);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ImageContextMenu);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ImageDragOut);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ScrollToChangeOpacity);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, SearchWebDefaultQueryUrl);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, WordDelimiters);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ViMode);
        winrt::hstring ViModeKeysText() const;
        void ViModeKeysText(const winrt::hstring& text);
        winrt::hstring ViModeKeysError() const;
        bool StreamerMode() const;
        void StreamerMode(bool on);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, StreamerModeShowKeys);
        winrt::hstring StreamerModeHideText() const;
        void StreamerModeHideText(const winrt::hstring& text);
        winrt::hstring StreamerModeHideError() const;
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> ReadAloudVoiceList();
        int32_t CurrentReadAloudVoice();
        void CurrentReadAloudVoice(int32_t index);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, ReadAloudSpeed);
        safe_void_coroutine ListenToVoice(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, WarnAboutLargePaste);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_WindowSettings, WarnAboutMultiLinePaste);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_GlobalSettings, EnableColorSelection);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_GlobalSettings, MullionLinks);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_GlobalSettings, ConfirmOnCloseTabThreshold);

        bool EnableTabDragDrop() const;
        void EnableTabDragDrop(bool value);
        bool CanEnableTabDragDrop() const noexcept;
        winrt::hstring TabDragDropDescription() const;

    private:
        Model::GlobalAppSettings _GlobalSettings;
        Model::WindowSettings _WindowSettings;
        // The names that the entries of the list stand for.
        std::vector<winrt::hstring> _voices;
        Windows::Foundation::Collections::IObservableVector<Windows::Foundation::IInspectable> _voiceList{ nullptr };
        Windows::Media::Playback::MediaPlayer _voicePlayer{ nullptr };
    };
};

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(InteractionViewModel);
}
