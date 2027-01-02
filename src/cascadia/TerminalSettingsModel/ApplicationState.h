/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- ApplicationState.h

Abstract:
- If the CascadiaSettings class were AppData, then this class would be LocalAppData.
  Put anything in here that you wouldn't want to be stored next to user-editable settings.
- Modify ApplicationState.idl and MTSM_APPLICATION_STATE_FIELDS to add new fields.
--*/
#pragma once

#include "ApplicationState.g.h"
#include "WindowLayout.g.h"
#include "WindowGeometry.g.h"

#include <inc/cppwinrt_utils.h>
#include "JsonUtils.h"

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    // If a property is Shared, then it'll be stored in `state.json`, and used
    // in both elevated and unelevated instances of the Terminal. If a property
    // is marked Local, then it will have separate values for elevated and
    // unelevated instances.
    enum FileSource : int
    {
        Shared = 0x1,
        Local = 0x2
    };
    DEFINE_ENUM_FLAG_OPERATORS(FileSource);

// This macro generates all getters and setters for ApplicationState.
// It provides X with the following arguments:
//   (source, type, function name, JSON key, ...variadic construction arguments)
// Note: we're using the COMMA macro hack for the template arguments as used elsewhere.
#define MTSM_APPLICATION_STATE_FIELDS(X)                                                                                                                                  \
    X(FileSource::Shared, winrt::hstring, SettingsHash, "settingsHash")                                                                                                   \
    X(FileSource::Shared, std::unordered_set<winrt::guid>, GeneratedProfiles, "generatedProfiles")                                                                        \
    X(FileSource::Local, Windows::Foundation::Collections::IVector<Model::WindowLayout>, PersistedWindowLayouts, "persistedWindowLayouts")                                \
    X(FileSource::Local, Windows::Foundation::Collections::IVector<Model::WindowLayout>, RecentlyClosedWindows, "recentlyClosedWindows")                                  \
    X(FileSource::Shared, Windows::Foundation::Collections::IVector<hstring>, RecentCommands, "recentCommands")                                                           \
    X(FileSource::Shared, Windows::Foundation::Collections::IVector<winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage>, DismissedMessages, "dismissedMessages") \
    X(FileSource::Local, Windows::Foundation::Collections::IVector<hstring>, AllowedCommandlines, "allowedCommandlines")                                                  \
    X(FileSource::Local, std::unordered_set<hstring>, DismissedBadges, "dismissedBadges")                                                                                 \
    X(FileSource::Local, Windows::Foundation::Collections::IMap<hstring COMMA Model::WindowLayout>, PersistedWorkspaces, "persistedWorkspaces")                           \
    X(FileSource::Local, Windows::Foundation::Collections::IMap<hstring COMMA Model::WindowGeometry>, PersistedWindowGeometries, "persistedWindowGeometries")             \
    X(FileSource::Local, Windows::Foundation::Collections::IMap<hstring COMMA bool>, ExpandedSettingsGroups, "expandedSettingsGroups")                                    \
    X(FileSource::Local, Windows::Foundation::Collections::IMap<hstring COMMA Windows::Foundation::Size>, LinkCardSizes, "linkCardSizes")                                 \
    X(FileSource::Local, Windows::Foundation::Collections::IMap<hstring COMMA bool>, LinkCardOpenKinds, "linkCardOpen")                                                   \
    X(FileSource::Local, bool, SettingsShowDescriptions, "settingsShowDescriptions", false)                                                                               \
    X(FileSource::Local, bool, SettingsAutoSave, "settingsAutoSave", false)                                                                                               \
    X(FileSource::Local, bool, StreamerMode, "streamerMode", false)                                                                                                       \
    X(FileSource::Local, winrt::hstring, SettingsViewFilter, "settingsViewFilter")                                                                                        \
    X(FileSource::Local, Windows::Foundation::Collections::IVector<hstring>, SettingsSearchHistory, "settingsSearchHistory")                                              \
    X(FileSource::Local, int32_t, SettingsDialogWidth, "settingsDialogWidth", 0)                                                                                          \
    X(FileSource::Local, int32_t, SettingsDialogHeight, "settingsDialogHeight", 0)                                                                                        \
    X(FileSource::Shared, bool, SSHFolderGenerated, "sshFolderGenerated", false)

    struct WindowLayout : WindowLayoutT<WindowLayout>
    {
        static winrt::hstring ToJson(const Model::WindowLayout& layout);
        static Model::WindowLayout FromJson(const winrt::hstring& json);

        WINRT_PROPERTY(Windows::Foundation::Collections::IVector<Model::ActionAndArgs>, TabLayout, nullptr);
        WINRT_PROPERTY(winrt::Windows::Foundation::IReference<Model::LaunchPosition>, InitialPosition, nullptr);
        WINRT_PROPERTY(winrt::Windows::Foundation::IReference<winrt::Windows::Foundation::Size>, InitialSize, nullptr);
        WINRT_PROPERTY(winrt::Windows::Foundation::IReference<Model::LaunchMode>, LaunchMode, nullptr);
        WINRT_PROPERTY(winrt::hstring, Title);

        friend ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<Model::WindowLayout>;
    };

    // The remembered position, size and launch mode of a window. Unlike
    // WindowLayout::InitialSize (which is the XAML content size in DIPs, and
    // gets the tab row added back on with hardcoded constants), this is the
    // whole window rect in physical pixels, stored alongside the DPI it was
    // captured at so it can be rescaled onto a different monitor.
    struct WindowGeometry : WindowGeometryT<WindowGeometry>
    {
        WINRT_PROPERTY(int32_t, Left, 0);
        WINRT_PROPERTY(int32_t, Top, 0);
        WINRT_PROPERTY(int32_t, Width, 0);
        WINRT_PROPERTY(int32_t, Height, 0);
        // 96 is USER_DEFAULT_SCREEN_DPI; spelled out so this header doesn't
        // depend on winuser.h.
        WINRT_PROPERTY(uint32_t, Dpi, 96);
        WINRT_PROPERTY(Model::LaunchMode, LaunchMode, Model::LaunchMode::DefaultMode);

        friend ::Microsoft::Terminal::Settings::Model::JsonUtils::ConversionTrait<Model::WindowGeometry>;
    };

#define COMMA ,

    struct ApplicationState : public ApplicationStateT<ApplicationState>
    {
        static Microsoft::Terminal::Settings::Model::ApplicationState SharedInstance();

        ApplicationState(const std::filesystem::path& stateRoot) noexcept;
        ~ApplicationState();

        // Methods
        void Flush();
        void Reset() noexcept;
        void OnlyRead(const Model::SettingsStateHandler& handler);
        void MergeSettingsState(const hstring& json);
        void Reload();
        bool OnlyReads() const noexcept;

        void FromJson(const Json::Value& root, FileSource parseSource) const noexcept;
        Json::Value ToJson(FileSource parseSource) const noexcept;

        void AppendPersistedWindowLayout(Model::WindowLayout layout);
        bool DismissBadge(const hstring& badgeId);
        bool BadgeDismissed(const hstring& badgeId) const;

        void SaveWorkspace(const hstring& name, const Model::WindowLayout& layout);
        bool RemoveWorkspace(const hstring& name);
        bool RenameWorkspace(const hstring& oldName, const hstring& newName);
        Model::WindowLayout TakeWorkspace(const hstring& name);
        Windows::Foundation::Collections::IMapView<hstring, Model::WindowLayout> AllPersistedWorkspaces();

        void AddRecentlyClosedWindow(const Model::WindowLayout& layout);
        bool RemoveRecentlyClosedWindow(const Model::WindowLayout& layout);

        void SaveWindowGeometry(const hstring& name, const Model::WindowGeometry& geometry);
        Model::WindowGeometry LookupWindowGeometry(const hstring& name);

        void SetSettingsGroupExpanded(const hstring& key, bool expanded);
        Windows::Foundation::IReference<bool> SettingsGroupExpanded(const hstring& key) const;

        void SaveLinkCardSize(const hstring& kind, const Windows::Foundation::Size& size);
        Windows::Foundation::IReference<Windows::Foundation::Size> LinkCardSize(const hstring& kind) const;
        void ResetLinkCardSize(const hstring& kind);

        void SaveLinkCardOpen(const hstring& kind, bool open, bool fullCard);
        Windows::Foundation::IReference<bool> LinkCardOpen(const hstring& kind, bool fullCard);

        // State getters/setters
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) \
    type name() const noexcept;                                  \
    void name(const type& value) noexcept;
        MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef MTSM_APPLICATION_STATE_GEN

    private:
        struct state_t
        {
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) std::optional<type> name{ __VA_ARGS__ };
            MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef MTSM_APPLICATION_STATE_GEN
        };
        til::shared_mutex<state_t> _state;
        std::filesystem::path _sharedPath;
        std::filesystem::path _elevatedPath;
        til::throttled_func<> _throttler;
        // Set once, before anything is written.
        Model::SettingsStateHandler _settingsStateHandler{ nullptr };
        mutable til::shared_mutex<Json::Value> _settingsState; // What the other process knows

        Json::Value _toSettingsState() const;
        void _mergeSettingsState(const Json::Value& changes) const;
        void _write() const noexcept;
        void _writeEverything() const;
        void _read() const noexcept;

        Json::Value _toJsonWithBlob(Json::Value& root, FileSource parseSource) const noexcept;

        std::string _readSharedContents() const;
        void _writeSharedContents(const std::string_view content) const;
        std::string _readLocalContents() const;
        void _writeLocalContents(const std::string_view content) const;
    };
#undef COMMA
}

namespace winrt::Microsoft::Terminal::Settings::Model::factory_implementation
{
    BASIC_FACTORY(WindowLayout)
    BASIC_FACTORY(WindowGeometry)
    BASIC_FACTORY(ApplicationState);
}
