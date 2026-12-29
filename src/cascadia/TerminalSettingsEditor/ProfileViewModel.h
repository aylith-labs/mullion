// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "DeleteProfileEventArgs.g.h"
#include "BellSoundViewModel.g.h"
#include "ProfileViewModel.g.h"
#include "Utils.h"
#include "ViewModelHelpers.h"

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct BellSoundViewModel : BellSoundViewModelT<BellSoundViewModel>, ViewModelHelper<BellSoundViewModel>
    {
    public:
        BellSoundViewModel(const Model::IMediaResource& resource);

        hstring Path() const { return _resource.Path(); }
        bool FileExists() const { return _resource.Ok(); }
        hstring DisplayPath() const;
        hstring SubText() const;
        VIEW_MODEL_OBSERVABLE_PROPERTY(bool, ShowDirectory);

    private:
        Model::IMediaResource _resource;
    };

    struct ProfileViewModel : ProfileViewModelT<ProfileViewModel>, ViewModelHelper<ProfileViewModel>
    {
    public:
        // font face
        static void UpdateFontList() noexcept;
        static Windows::Foundation::Collections::IObservableVector<Editor::Font> CompleteFontList() noexcept { return _FontList; };
        static Windows::Foundation::Collections::IObservableVector<Editor::Font> MonospaceFontList() noexcept { return _MonospaceFontList; };

        ProfileViewModel(const Model::Profile& profile, const Model::CascadiaSettings& settings, const Model::WindowSettings& windowSettings, const Windows::UI::Core::CoreDispatcher& dispatcher);
        Control::IControlSettings TermSettings() const;
        Control::IControlSettings TermSettingsUnfocused() const;
        void DeleteProfile();

        void SetupAppearances(Windows::Foundation::Collections::IObservableVector<Editor::ColorSchemeViewModel> schemesList);

        // bell style bits
        hstring BellStylePreview() const;
        hstring BellStyleAccessibleName() const;
        bool IsBellStyleFlagSet(const uint32_t flag);
        void SetBellStyleAudible(winrt::Windows::Foundation::IReference<bool> on);
        void SetBellStyleWindow(winrt::Windows::Foundation::IReference<bool> on);
        void SetBellStyleTaskbar(winrt::Windows::Foundation::IReference<bool> on);
        void SetBellStyleNotification(winrt::Windows::Foundation::IReference<bool> on);

        // when a command finishes
        winrt::hstring WatchForText() const;
        void WatchForText(const winrt::hstring& text);
        winrt::hstring WatchForError() const;
        bool IsWatchForActionSet(const uint32_t flag);
        void SetWatchForActionTab(winrt::Windows::Foundation::IReference<bool> on);
        void SetWatchForActionTaskbar(winrt::Windows::Foundation::IReference<bool> on);
        void SetWatchForActionNotification(winrt::Windows::Foundation::IReference<bool> on);
        bool NotifiesOnCommandFinish() const;
        bool IsCommandFinishActionSet(const uint32_t flag);
        void SetCommandFinishActionTab(winrt::Windows::Foundation::IReference<bool> on);
        void SetCommandFinishActionTaskbar(winrt::Windows::Foundation::IReference<bool> on);
        void SetCommandFinishActionNotification(winrt::Windows::Foundation::IReference<bool> on);

        hstring BellSoundPreview();
        hstring BellSoundAccessibleName();
        void RequestAddBellSound(hstring path);
        void RequestDeleteBellSound(const Editor::BellSoundViewModel& vm);

        void SetAcrylicOpacityPercentageValue(double value)
        {
            Opacity(static_cast<float>(value) / 100.0f);
        };

        void LeftPadding(double value) noexcept;
        double LeftPadding() const noexcept;
        void TopPadding(double value) noexcept;
        double TopPadding() const noexcept;
        void RightPadding(double value) noexcept;
        double RightPadding() const noexcept;
        void BottomPadding(double value) noexcept;
        double BottomPadding() const noexcept;
        hstring PaddingAccessibleName() const;

        winrt::hstring EvaluatedIcon() const
        {
            return _profile.Icon().Resolved();
        }
        Windows::UI::Xaml::Controls::IconElement IconPreview() const;
        winrt::hstring LocalizedIcon() const;
        winrt::hstring IconAccessibleName() const;
        winrt::hstring IconPath() const { return _profile.Icon().Path(); }
        void IconPath(const winrt::hstring& path)
        {
            Icon(Model::MediaResourceHelper::FromString(path));
            _NotifyChanges(L"Icon", L"IconPath");
        }
        bool UsingNoIcon() const noexcept;

        constexpr bool TmuxControlEnabled() noexcept
        {
            return Feature_TmuxControl::IsEnabled();
        }

        // starting directory
        hstring CurrentStartingDirectoryPreview() const;
        bool UseParentProcessDirectory() const;
        void UseParentProcessDirectory(const bool useParent);

        // general profile knowledge
        winrt::guid OriginalProfileGuid() const noexcept;
        bool CanDeleteProfile() const;
        Editor::AppearanceViewModel DefaultAppearance() const;
        Editor::AppearanceViewModel UnfocusedAppearance() const;
        bool HasUnfocusedAppearance();
        bool EditableUnfocusedAppearance() const noexcept;
        bool ShowUnfocusedAppearance();
        hstring UnfocusedAppearanceCardValue();
        void CreateUnfocusedAppearance();
        void DeleteUnfocusedAppearance();

        bool ShowMarksAvailable() const noexcept;
        bool AutoMarkPromptsAvailable() const noexcept;
        bool RepositionCursorWithMouseAvailable() const noexcept;

        bool Orphaned() const;
        hstring AccessibleStateDescription() const;
        bool ShowHiddenBadge() const;

        // IInheritableViewModel
        bool HasSetting(const hstring& name);
        void ClearSetting(const hstring& name);
        Windows::Foundation::IInspectable SettingOverrideSource(const hstring& name);

        Windows::UI::Color TabColorPreview() const;
        Windows::UI::Color TabThemeColorPreview() const;
        hstring TabColorAccessibleName() const;

        til::typed_event<Editor::ProfileViewModel, Editor::DeleteProfileEventArgs> DeleteProfileRequested;

        VIEW_MODEL_OBSERVABLE_PROPERTY(ProfileSubPage, CurrentPage);

        // Put CurrentPage back to Base WITHOUT raising PropertyChanged.
        //
        // This exists because the navigator cards on Profiles_Base drive
        // navigation by assigning CurrentPage, and VIEW_MODEL_OBSERVABLE_PROPERTY
        // guards its setter on inequality. A view model outlives the page, so
        // once you had visited Terminal Emulation, CurrentPage stayed Terminal -
        // and the next click on that card assigned the value it already held,
        // raised nothing, and navigated nowhere. The card looked dead, and
        // looked identical to a click that was never delivered.
        //
        // Profiles_Base calls this as it is navigated to, so the card always
        // represents a real change. Silent on purpose: announcing Base here
        // would send MainPage straight back round to re-navigate to the page
        // that is already being shown.
        //
        // public: because VIEW_MODEL_OBSERVABLE_PROPERTY leaves the class in
        // private scope, and this is reached from Profiles_Base through
        // get_self - it is implementation-only and deliberately not in the .idl.
    public:
        void ClearCurrentPage() noexcept { _CurrentPage = ProfileSubPage::Base; }
        VIEW_MODEL_OBSERVABLE_PROPERTY(Windows::Foundation::Collections::IObservableVector<Editor::BellSoundViewModel>, CurrentBellSounds);

        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_profile, Guid);
        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_profile, ConnectionType);
        OBSERVABLE_PROJECTED_SETTING(_profile, Source);

// Settings that expose a reset button.
// Wired into both the property accessors and the reset dispatch automatically.
#define PROFILE_INHERITABLE_SETTINGS(X)         \
    X(_profile, Name)                           \
    X(_profile, Hidden)                         \
    X(_profile, Icon)                           \
    X(_profile, CloseOnExit)                    \
    X(_profile, TabTitle)                       \
    X(_profile, TabColor)                       \
    X(_profile, SuppressApplicationTitle)       \
    X(_profile, ScrollState)                    \
    X(_profile, Padding)                        \
    X(_profile, Commandline)                    \
    X(_profile, StartingDirectory)              \
    X(_profile, AntialiasingMode)               \
    X(_profile, CursorBlinking)                 \
    X(_profile.DefaultAppearance(), Opacity)    \
    X(_profile.DefaultAppearance(), UseAcrylic) \
    X(_profile, HistorySize)                    \
    X(_profile, SnapOnInput)                    \
    X(_profile, AltGrAliasing)                  \
    X(_profile, BellStyle)                      \
    X(_profile, BellSound)                      \
    X(_profile, Elevate)                        \
    X(_profile, ReloadEnvironmentVariables)     \
    X(_profile, RightClickContextMenu)          \
    X(_profile, ShowMarks)                      \
    X(_profile, ShellIntegration)               \
    X(_profile, KeepRunning)                    \
    X(_profile, AutoMarkPrompts)                \
    X(_profile, RepositionCursorWithMouse)      \
    X(_profile, ForceVTInput)                   \
    X(_profile, AllowKittyKeyboardMode)         \
    X(_profile, AllowVtChecksumReport)          \
    X(_profile, AllowVtCursorBlinking)          \
    X(_profile, AllowVtClipboardWrite)          \
    X(_profile, AllowOscNotifications)          \
    X(_profile, NotifyWhenFocused)              \
    X(_profile, ShowProgramStatus)              \
    X(_profile, NotifyOnCommandFinish)          \
    X(_profile, NotifyOnCommandFinishAfter)     \
    X(_profile, NotifyOnCommandFinishAction)    \
    X(_profile, WatchFor)                       \
    X(_profile, WatchForAction)                 \
    X(_profile, AnswerbackMessage)              \
    X(_profile, RainbowSuggestions)             \
    X(_profile, PathTranslationStyle)           \
    X(_profile, DragDropDelimiter)

        // Generate the projected property accessors from the list above.
#define PROFILE_GEN_PROJECTED(target, name) OBSERVABLE_PROJECTED_SETTING(target, name);
        PROFILE_INHERITABLE_SETTINGS(PROFILE_GEN_PROJECTED)
#undef PROFILE_GEN_PROJECTED

        WINRT_PROPERTY(bool, IsBaseLayer, false);
        WINRT_PROPERTY(bool, FocusDeleteButton, false);
        GETSET_BINDABLE_ENUM_SETTING(AntiAliasingMode, Microsoft::Terminal::Control::TextAntialiasingMode, AntialiasingMode);
        GETSET_BINDABLE_ENUM_SETTING(CloseOnExitMode, Microsoft::Terminal::Settings::Model::CloseOnExitMode, CloseOnExit);
        GETSET_BINDABLE_ENUM_SETTING(NotifyOnCommandFinish, Microsoft::Terminal::Settings::Model::CommandFinishNotification, NotifyOnCommandFinish);
        GETSET_BINDABLE_ENUM_SETTING(ScrollState, Microsoft::Terminal::Control::ScrollbarState, ScrollState);
        GETSET_BINDABLE_ENUM_SETTING(PathTranslationStyle, Microsoft::Terminal::Control::PathTranslationStyle, PathTranslationStyle);

    private:
        Model::Profile _profile;
        winrt::guid _originalProfileGuid{};
        winrt::hstring _lastBgImagePath;
        winrt::hstring _lastStartingDirectoryPath;
        Editor::AppearanceViewModel _defaultAppearanceViewModel;
        Windows::UI::Core::CoreDispatcher _dispatcher;

        winrt::Windows::UI::Xaml::Thickness _parsedPadding;

        void _InitializeCurrentBellSounds();
        void _PrepareModelForBellSoundModification();
        void _MarkDuplicateBellSoundDirectories();
        static Windows::Foundation::Collections::IObservableVector<Editor::Font> _MonospaceFontList;
        static Windows::Foundation::Collections::IObservableVector<Editor::Font> _FontList;

        Model::CascadiaSettings _appSettings;
        Model::WindowSettings _windowSettings{ nullptr };
        Editor::AppearanceViewModel _unfocusedAppearanceViewModel;
    };

    struct DeleteProfileEventArgs :
        public DeleteProfileEventArgsT<DeleteProfileEventArgs>
    {
    public:
        DeleteProfileEventArgs(guid profileGuid) :
            _ProfileGuid(profileGuid) {}

        guid ProfileGuid() const noexcept { return _ProfileGuid; }

    private:
        guid _ProfileGuid{};
    };
};
