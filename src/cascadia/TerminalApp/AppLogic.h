// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "AppLogic.g.h"

#include "Jumplist.h"
#include "LanguageProfileNotifier.h"
#include "AppCommandlineArgs.h"
#include "TerminalWindow.h"
#include "ContentManager.h"

#include <inc/cppwinrt_utils.h>
#include <ThrottledFunc.h>

#ifdef UNIT_TESTING
// fwdecl unittest classes
namespace TerminalAppLocalTests
{
    class CommandlineTest;
};
#endif

namespace winrt::TerminalApp::implementation
{
    struct AppLogic : AppLogicT<AppLogic>
    {
    public:
        static AppLogic* Current() noexcept;
        static const Microsoft::Terminal::Settings::Model::CascadiaSettings CurrentAppSettings();

        AppLogic();

        void Create();
        bool IsRunningElevated() const noexcept;
        bool CanDragDrop() const noexcept;
        void ReloadSettings();
        void ReloadSettingsThrottled();
        void FlushActivityLog();
        void StartRun();
        void LeaveRun();
        void EndRun();
        bool RestoresWindows() const noexcept;
        int64_t LastRunEnded() const noexcept;
        void SettingsOnly(const Microsoft::Terminal::Settings::Model::SettingsStateHandler& handler);
        void SettingsCrashed(uint32_t processId, uint32_t exitCode);
        void NotifyRootInitialized();

        Microsoft::Terminal::Settings::Model::CascadiaSettings Settings() const noexcept;

        Windows::Foundation::Collections::IMapView<Microsoft::Terminal::Control::KeyChord, Microsoft::Terminal::Settings::Model::Command> GlobalHotkeys();

        TerminalApp::TerminalWindow CreateNewWindow(const winrt::hstring& windowName);

        winrt::TerminalApp::ContentManager ContentManager();

        til::typed_event<winrt::Windows::Foundation::IInspectable, winrt::TerminalApp::SettingsLoadEventArgs> SettingsChanged;

        // A deploy has staged a build for the Dev slot, or taken one away.
        // App-global because the marker is app-global; every window shows the
        // same offer. See SlotPromotion.h.
        til::typed_event<> PendingPromotionChanged;
        til::typed_event<> LayoutChanged;
        til::typed_event<> OutsideTestRequested;
        til::typed_event<winrt::Windows::Foundation::IInspectable, winrt::TerminalApp::SettingsRequest> SettingsRequested;

    private:
        bool _isElevated{ false };
        bool _canDragDrop{ false };
        std::atomic<bool> _notifyRootInitializedCalled{ false };

        Microsoft::Terminal::Settings::Model::CascadiaSettings _settings{ nullptr };

        winrt::hstring _settingsLoadExceptionText;
        HRESULT _settingsLoadedResult = S_OK;
        bool _loadedInitialSettings = false;

        std::shared_ptr<ThrottledFunc<>> _reloadSettings;
        std::shared_ptr<ThrottledFunc<>> _notifyPendingPromotion;

        std::vector<Microsoft::Terminal::Settings::Model::SettingsLoadWarnings> _warnings{};

        // These fields invoke _reloadSettings and must be destroyed before _reloadSettings.
        // (C++ destroys members in reverse-declaration-order.)
        winrt::com_ptr<LanguageProfileNotifier> _languageProfileNotifier;
        wil::unique_folder_change_reader_nothrow _reader;
        // Must be destroyed before _notifyPendingPromotion, which it invokes.
        wil::unique_folder_change_reader_nothrow _slotReader;

        TerminalApp::ContentManager _contentManager{ winrt::make<implementation::ContentManager>() };

        void _ApplyLanguageSettingChange() noexcept;
        void _ApplyActivityLogSettingChange() noexcept;

        [[nodiscard]] HRESULT _TryLoadSettings() noexcept;
        void _ProcessLazySettingsChanges();
        void _RegisterSettingsChange();
        void _RegisterSlotPromotionChange();

        void _setupFolderPathEnvVar();

#ifdef UNIT_TESTING
        friend class TerminalAppLocalTests::CommandlineTest;
#endif
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(AppLogic);
}
