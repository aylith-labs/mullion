// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ApplicationState.h"
#include "CascadiaSettings.h"
#include "ApplicationState.g.cpp"
#include "WindowLayout.g.cpp"
#include "WindowGeometry.g.cpp"
#include "ActionAndArgs.h"
#include "JsonUtils.h"
#include "FileUtils.h"
#include "../../types/inc/utils.hpp"
#include "../inc/SavedDirectories.h"

#include <til/io.h>

#include <cmath>

static constexpr std::wstring_view stateFileName{ L"state.json" };
static constexpr std::wstring_view elevatedStateFileName{ L"elevated-state.json" };

static constexpr std::string_view TabLayoutKey{ "tabLayout" };
static constexpr std::string_view InitialPositionKey{ "initialPosition" };
static constexpr std::string_view InitialSizeKey{ "initialSize" };
static constexpr std::string_view LaunchModeKey{ "launchMode" };
static constexpr std::string_view TitleKey{ "title" };

static constexpr std::string_view LeftKey{ "left" };
static constexpr std::string_view TopKey{ "top" };
static constexpr std::string_view WidthKey{ "width" };
static constexpr std::string_view HeightKey{ "height" };
static constexpr std::string_view DpiKey{ "dpi" };

namespace Microsoft::Terminal::Settings::Model::JsonUtils
{
    using namespace winrt::Microsoft::Terminal::Settings::Model;

    template<>
    struct ConversionTrait<WindowLayout>
    {
        WindowLayout FromJson(const Json::Value& json)
        {
            auto layout = winrt::make_self<implementation::WindowLayout>();

            GetValueForKey(json, TabLayoutKey, layout->_TabLayout);
            GetValueForKey(json, InitialPositionKey, layout->_InitialPosition);
            GetValueForKey(json, LaunchModeKey, layout->_LaunchMode);
            GetValueForKey(json, InitialSizeKey, layout->_InitialSize);
            GetValueForKey(json, TitleKey, layout->_Title);

            return *layout;
        }

        bool CanConvert(const Json::Value& json)
        {
            return json.isObject();
        }

        Json::Value ToJson(const WindowLayout& val)
        {
            Json::Value json{ Json::objectValue };

            SetValueForKey(json, TabLayoutKey, val.TabLayout());
            SetValueForKey(json, InitialPositionKey, val.InitialPosition());
            SetValueForKey(json, LaunchModeKey, val.LaunchMode());
            SetValueForKey(json, InitialSizeKey, val.InitialSize());
            if (const auto title = val.Title(); !title.empty())
            {
                SetValueForKey(json, TitleKey, title);
            }

            return json;
        }

        std::string TypeDescription() const
        {
            return "WindowLayout";
        }
    };

    template<>
    struct ConversionTrait<WindowGeometry>
    {
        WindowGeometry FromJson(const Json::Value& json)
        {
            auto geometry = winrt::make_self<implementation::WindowGeometry>();

            GetValueForKey(json, LeftKey, geometry->_Left);
            GetValueForKey(json, TopKey, geometry->_Top);
            GetValueForKey(json, WidthKey, geometry->_Width);
            GetValueForKey(json, HeightKey, geometry->_Height);
            GetValueForKey(json, DpiKey, geometry->_Dpi);
            GetValueForKey(json, LaunchModeKey, geometry->_LaunchMode);

            return *geometry;
        }

        bool CanConvert(const Json::Value& json)
        {
            return json.isObject();
        }

        Json::Value ToJson(const WindowGeometry& val)
        {
            Json::Value json{ Json::objectValue };

            SetValueForKey(json, LeftKey, val.Left());
            SetValueForKey(json, TopKey, val.Top());
            SetValueForKey(json, WidthKey, val.Width());
            SetValueForKey(json, HeightKey, val.Height());
            SetValueForKey(json, DpiKey, val.Dpi());
            SetValueForKey(json, LaunchModeKey, val.LaunchMode());

            return json;
        }

        std::string TypeDescription() const
        {
            return "WindowGeometry";
        }
    };
}

using namespace ::Microsoft::Terminal::Settings::Model;

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    winrt::hstring WindowLayout::ToJson(const Model::WindowLayout& layout)
    {
        JsonUtils::ConversionTrait<Model::WindowLayout> trait;
        auto json = trait.ToJson(layout);

        Json::StreamWriterBuilder wbuilder;
        const auto content = Json::writeString(wbuilder, json);
        return hstring{ til::u8u16(content) };
    }

    Model::WindowLayout WindowLayout::FromJson(const hstring& str)
    {
        auto data = til::u16u8(str);
        std::string errs;
        std::unique_ptr<Json::CharReader> reader{ Json::CharReaderBuilder{}.newCharReader() };

        Json::Value root;
        if (!reader->parse(data.data(), data.data() + data.size(), &root, &errs))
        {
            throw winrt::hresult_error(WEB_E_INVALID_JSON_STRING, winrt::to_hstring(errs));
        }
        JsonUtils::ConversionTrait<Model::WindowLayout> trait;
        return trait.FromJson(root);
    }

    ApplicationState::ApplicationState(const std::filesystem::path& stateRoot) noexcept :
        _sharedPath{ stateRoot / stateFileName },
        _elevatedPath{ stateRoot / elevatedStateFileName },
        _throttler{
            til::throttled_func_options{
                .delay = std::chrono::seconds{ 1 },
                .debounce = true,
                .trailing = true,
            },
            [this]() { _write(); }
        }
    {
        _read();
    }

    // The destructor ensures that the last write is flushed to disk before returning.
    ApplicationState::~ApplicationState()
    {
        Flush();
    }

    // For Reset, in what goes from the one process to the other.
    static constexpr const char* settingsStateResetKey{ "reset" };

    static std::string writeCompactJson(const Json::Value& value)
    {
        Json::StreamWriterBuilder wbuilder;
        wbuilder.settings_["indentation"] = "";
        return Json::writeString(wbuilder, value);
    }

    void ApplicationState::OnlyRead(const Model::SettingsStateHandler& handler)
    {
        *_settingsState.lock() = _toSettingsState();
        _settingsStateHandler = handler;
    }

    bool ApplicationState::OnlyReads() const noexcept
    {
        return _settingsStateHandler != nullptr;
    }

    void ApplicationState::Reload()
    {
        const auto known = _settingsState.lock();
        _read();
        *known = _toSettingsState();
    }

    void ApplicationState::MergeSettingsState(const hstring& json)
    {
        const auto text = winrt::to_string(json);
        Json::Value changes;
        std::string errs;
        const std::unique_ptr<Json::CharReader> reader{ Json::CharReaderBuilder{}.newCharReader() };
        THROW_HR_IF(WEB_E_INVALID_JSON_STRING, !reader->parse(text.data(), text.data() + text.size(), &changes, &errs) || !changes.isObject());

        if (changes.isMember(settingsStateResetKey))
        {
            const auto hash = SettingsHash();
            Reset();
            SettingsHash(hash);
        }
        _mergeSettingsState(changes);
        _throttler();
    }

    void ApplicationState::Flush()
    {
        // This will ensure that we not just cancel the last outstanding timer,
        // but instead force it to run as soon as possible and wait for it to complete.
        _throttler.flush();
    }

    // Method Description:
    // - See GH#11119. Removes all of the data in this ApplicationState object
    //   and resets it to the defaults. This will delete the state file! That's
    //   the sure-fire way to make sure the data doesn't come back. If we leave
    //   it untouched, then when we go to write the file back out, we'll first
    //   re-read its contents and try to overlay our new state. However,
    //   nullopts won't remove keys from the JSON, so we'll end up with the
    //   original state in the file.
    // Arguments:
    // - <none>
    // Return Value:
    // - <none>
    void ApplicationState::Reset() noexcept
    try
    {
        if (_settingsStateHandler)
        {
            const auto known = _settingsState.lock();
            *_state.lock() = {};
            *known = _toSettingsState();
            Json::Value changes{ Json::objectValue };
            changes[settingsStateResetKey] = true;
            if (_settingsStateHandler(winrt::to_hstring(writeCompactJson(changes))))
            {
                return;
            }
        }

        LOG_LAST_ERROR_IF(!DeleteFile(_sharedPath.c_str()));
        LOG_LAST_ERROR_IF(!DeleteFile(_elevatedPath.c_str()));
        *_state.lock() = {};
    }
    CATCH_LOG()

    // Deserializes the state.json and user-state (or elevated-state if
    // elevated) into this ApplicationState.
    // * ANY errors during app state will result in the creation of a new empty state.
    // * ANY errors during runtime will result in changes being partially ignored.
    void ApplicationState::_read() const noexcept
    try
    {
        std::string errs;
        std::unique_ptr<Json::CharReader> reader{ Json::CharReaderBuilder{}.newCharReader() };

        // First get shared state out of `state.json`.
        const auto sharedData = _readSharedContents();
        if (!sharedData.empty())
        {
            Json::Value root;
            if (!reader->parse(sharedData.data(), sharedData.data() + sharedData.size(), &root, &errs))
            {
                throw winrt::hresult_error(WEB_E_INVALID_JSON_STRING, winrt::to_hstring(errs));
            }

            // - If we're elevated, we want to only load the Shared properties
            //   from state.json. We'll then load the Local props from
            //   `elevated-state.json`
            // - If we're unelevated, then load _everything_ from state.json.
            if (::Microsoft::Console::Utils::IsRunningElevated())
            {
                // Only load shared properties if we're elevated
                FromJson(root, FileSource::Shared);

                // Then, try and get anything in elevated-state
                if (const auto localData{ _readLocalContents() }; !localData.empty())
                {
                    Json::Value root;
                    if (!reader->parse(localData.data(), localData.data() + localData.size(), &root, &errs))
                    {
                        throw winrt::hresult_error(WEB_E_INVALID_JSON_STRING, winrt::to_hstring(errs));
                    }
                    ::Microsoft::Terminal::SavedDirectories::DropUnchecked(root);
                    FromJson(root, FileSource::Local);
                }
            }
            else
            {
                // If we're unelevated, then load everything.
                ::Microsoft::Terminal::SavedDirectories::DropUnchecked(root);
                FromJson(root, FileSource::Shared | FileSource::Local);
            }
        }
    }
    CATCH_LOG()

    // Serialized this ApplicationState (in `context`) into the state.json at _path.
    // * Errors are only logged.
    // * _state->_writeScheduled is set to false, signaling our
    //   setters that _synchronize() needs to be called again.
    void ApplicationState::_write() const noexcept
    try
    {
        if (!_settingsStateHandler)
        {
            _writeEverything();
            return;
        }

        const auto known = _settingsState.lock();
        auto own = _toSettingsState();
        Json::Value changes{ Json::objectValue };
        for (const auto& name : own.getMemberNames())
        {
            if (!known->isMember(name) || (*known)[name] != own[name])
            {
                changes[name] = own[name];
            }
        }
        if (changes.empty())
        {
            return;
        }
        if (!_settingsStateHandler(winrt::to_hstring(writeCompactJson(changes))))
        {
            // The process with the terminals has just ended, and left the file as it is to be. Ours
            // is from before that.
            _read();
            _mergeSettingsState(changes);
            _writeEverything();
        }
        *known = std::move(own);
    }
    CATCH_LOG()

    void ApplicationState::_writeEverything() const
    {
        Json::StreamWriterBuilder wbuilder;

        // When we're elevated, we've got to be tricky. We don't want to write
        // our window state, allowed commandlines, and other Local properties
        // into the shared `state.json`. But, if we only serialize the Shared
        // properties to a json blob, then we'll omit windowState entirely,
        // _removing_ the window state of the unelevated instance. Oh no!
        //
        // So, to be tricky, we'll first _load_ the shared state to a json blob.
        // We'll then serialize our view of the shared properties on top of that
        // blob. Then we'll write that blob back to the file. This will
        // round-trip the Local properties for the unelevated instances
        // untouched in state.json
        //
        // After that's done, we'll write our Local properties into
        // elevated-state.json.
        if (::Microsoft::Console::Utils::IsRunningElevated())
        {
            std::string errs;
            std::unique_ptr<Json::CharReader> reader{ Json::CharReaderBuilder{}.newCharReader() };
            Json::Value root;

            // First load the contents of state.json into a json blob. This will
            // contain the Shared properties and the unelevated instance's Local
            // properties.
            const auto sharedData = _readSharedContents();
            if (!sharedData.empty())
            {
                if (!reader->parse(sharedData.data(), sharedData.data() + sharedData.size(), &root, &errs))
                {
                    throw winrt::hresult_error(WEB_E_INVALID_JSON_STRING, winrt::to_hstring(errs));
                }
            }
            // Layer our shared properties on top of the blob from state.json,
            // and write it back out.
            _writeSharedContents(Json::writeString(wbuilder, _toJsonWithBlob(root, FileSource::Shared)));

            // Finally, write our Local properties back to elevated-state.json
            _writeLocalContents(Json::writeString(wbuilder, ToJson(FileSource::Local)));
        }
        else
        {
            // We're unelevated, this is easy. Just write everything back out.
            _writeLocalContents(Json::writeString(wbuilder, ToJson(FileSource::Local | FileSource::Shared)));
        }
    }

    // Returns the application-global ApplicationState object.
    Microsoft::Terminal::Settings::Model::ApplicationState ApplicationState::SharedInstance()
    {
        static auto state = winrt::make_self<ApplicationState>(GetBaseSettingsPath());
        return *state;
    }

    // A value of the wrong kind counts as one that isn't there. Nothing may get out of
    // FromJson: it runs before there is a window, and the same file is read again at the
    // next start, so Mullion could not be opened any more until somebody deletes it.
    template<typename T>
    static std::optional<T> _readField(const Json::Value& root, std::string_view key) noexcept
    try
    {
        return JsonUtils::GetValueForKey<std::optional<T>>(root, key);
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return std::nullopt;
    }

// Need the COMMA macro hack for IMap template arguments in the macros
#define COMMA ,

    // Method Description:
    // - Loads data from the given json blob. Will only read the data that's in
    //   the specified parseSource - so if we're reading the Local state file,
    //   we won't destroy previously parsed Shared data.
    // - READ: there's no layering for app state.
    void ApplicationState::FromJson(const Json::Value& root, FileSource parseSource) const noexcept
    {
        // A state.json that parses to something other than an object is unusable, and
        // looking a key up in it throws (GH#21137).
        if (!root.isObject())
        {
            return;
        }

        auto state = _state.lock();
        // GetValueForKey() comes in two variants:
        // * take a std::optional<T> reference
        // * return std::optional<T> by value
        // At the time of writing the former version skips missing fields in the json,
        // but we want to explicitly clear state fields that were removed from state.json.
        //
        // GH#11222: We only load properties that are of the same type (Local or
        // Shared) which we requested. If we didn't want to load this type of
        // property, just skip it.
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) \
    if (WI_IsFlagSet(parseSource, source))                       \
        state->name = _readField<type>(root, key);

        MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef MTSM_APPLICATION_STATE_GEN
    }

    Json::Value ApplicationState::ToJson(FileSource parseSource) const noexcept
    {
        Json::Value root{ Json::objectValue };
        return _toJsonWithBlob(root, parseSource);
    }

    Json::Value ApplicationState::_toJsonWithBlob(Json::Value& root, FileSource parseSource) const noexcept
    {
        {
            const auto state = _state.lock_shared();

            // GH#11222: We only write properties that are of the same type (Local
            // or Shared) which we requested. If we didn't want to serialize this
            // type of property, just skip it.
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) \
    if (WI_IsFlagSet(parseSource, source))                       \
        JsonUtils::SetValueForKey(root, key, state->name);

            MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef MTSM_APPLICATION_STATE_GEN
        }
        // The layouts are Local. Elevated, the ones in the blob are the other instance's,
        // and stay unchecked until it reads them.
        if (WI_IsFlagSet(parseSource, FileSource::Local))
        {
            ::Microsoft::Terminal::SavedDirectories::Mark(root);
        }
        return root;
    }

    // What the Settings change here on their own, and nobody else does.
    static constexpr std::array settingsStateKeys{
        std::string_view{ "dismissedBadges" },
        std::string_view{ "expandedSettingsGroups" },
        std::string_view{ "settingsShowDescriptions" },
        std::string_view{ "settingsAutoSave" },
        std::string_view{ "settingsViewFilter" },
        std::string_view{ "settingsSearchHistory" },
    };
    // Where their window was: one of all the windows that are kept there.
    static constexpr std::string_view settingsGeometriesKey{ "persistedWindowGeometries" };
    static constexpr std::wstring_view settingsWindowName{ L"(settings)" };

    Json::Value ApplicationState::_toSettingsState() const
    {
        const auto all = ToJson(FileSource::Shared | FileSource::Local);
        Json::Value own{ Json::objectValue };
        for (const auto key : settingsStateKeys)
        {
            if (const auto value = all.find(key.data(), key.data() + key.size()); value && !value->isNull())
            {
                own[std::string{ key }] = *value;
            }
        }
        const auto& geometries = all[std::string{ settingsGeometriesKey }];
        const auto name = winrt::to_string(settingsWindowName);
        if (geometries.isObject() && geometries.isMember(name))
        {
            own[std::string{ settingsGeometriesKey }][name] = geometries[name];
        }
        return own;
    }

    void ApplicationState::_mergeSettingsState(const Json::Value& changes) const
    {
        Json::Value root{ Json::objectValue };
        for (const auto key : settingsStateKeys)
        {
            const std::string name{ key };
            if (changes.isMember(name))
            {
                root[name] = changes[name];
            }
        }

        const auto state = _state.lock();
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) \
    if (root.isMember(key))                                      \
        state->name = JsonUtils::GetValueForKey<std::optional<type>>(root, key);

        MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef MTSM_APPLICATION_STATE_GEN

        const std::string geometries{ settingsGeometriesKey };
        if (changes.isMember(geometries))
        {
            using Geometries = Windows::Foundation::Collections::IMap<hstring, Model::WindowGeometry>;
            const auto theirs = JsonUtils::GetValueForKey<std::optional<Geometries>>(changes, geometries);
            const hstring name{ settingsWindowName };
            if (theirs && *theirs && theirs->HasKey(name))
            {
                if (!state->PersistedWindowGeometries || !*state->PersistedWindowGeometries)
                {
                    state->PersistedWindowGeometries = winrt::single_threaded_map<hstring, Model::WindowGeometry>();
                }
                state->PersistedWindowGeometries->Insert(name, theirs->Lookup(name));
            }
        }
    }

#undef COMMA

    void ApplicationState::AppendPersistedWindowLayout(Model::WindowLayout layout)
    {
        {
            const auto state = _state.lock();
            if (!state->PersistedWindowLayouts || !*state->PersistedWindowLayouts)
            {
                state->PersistedWindowLayouts = winrt::single_threaded_vector<Model::WindowLayout>();
            }
            state->PersistedWindowLayouts->Append(std::move(layout));
        }

        _throttler();
    }

    bool ApplicationState::DismissBadge(const hstring& badgeId)
    {
        bool inserted{ false };
        {
            const auto state = _state.lock();
            if (!state->DismissedBadges)
            {
                state->DismissedBadges = std::unordered_set<hstring>{};
            }
            inserted = state->DismissedBadges->insert(badgeId).second;
        }
        _throttler();
        return inserted;
    }

    bool ApplicationState::BadgeDismissed(const hstring& badgeId) const
    {
        const auto state = _state.lock_shared();
        if (state->DismissedBadges)
        {
            return state->DismissedBadges->contains(badgeId);
        }
        return false;
    }

    // Which settings groups the user has opened or closed in the Settings UI.
    // Only groups they have actually touched appear here, which is why this
    // returns an IReference rather than a bool: "never seen" has to stay
    // distinguishable from "deliberately collapsed", so that the IsExpanded the
    // markup asks for still wins until the user has said otherwise.
    void ApplicationState::SetSettingsGroupExpanded(const hstring& key, bool expanded)
    {
        {
            const auto state = _state.lock();
            if (!state->ExpandedSettingsGroups || !*state->ExpandedSettingsGroups)
            {
                state->ExpandedSettingsGroups = winrt::single_threaded_map<hstring, bool>();
            }
            (*state->ExpandedSettingsGroups).Insert(key, expanded);
        }
        _throttler();
    }

    Windows::Foundation::IReference<bool> ApplicationState::SettingsGroupExpanded(const hstring& key) const
    {
        const auto state = _state.lock_shared();
        if (state->ExpandedSettingsGroups && *state->ExpandedSettingsGroups)
        {
            const auto map = *state->ExpandedSettingsGroups;
            if (map.HasKey(key))
            {
                return Windows::Foundation::IReference<bool>{ map.Lookup(key) };
            }
        }
        return nullptr;
    }

    void ApplicationState::SaveLinkCardSize(const hstring& kind, const Windows::Foundation::Size& size)
    {
        // A size nobody could have dragged to is a mistake upstream, and one that
        // is written would come back on every card from then on.
        if (kind.empty() || !(size.Width > 0) || !(size.Height >= 0) || !std::isfinite(size.Width) || !std::isfinite(size.Height))
        {
            return;
        }
        {
            const auto state = _state.lock();
            if (!state->LinkCardSizes || !*state->LinkCardSizes)
            {
                state->LinkCardSizes = winrt::single_threaded_map<hstring, Windows::Foundation::Size>();
            }
            (*state->LinkCardSizes).Insert(kind, size);
        }
        _throttler();
    }

    Windows::Foundation::IReference<Windows::Foundation::Size> ApplicationState::LinkCardSize(const hstring& kind) const
    {
        const auto state = _state.lock_shared();
        if (state->LinkCardSizes && *state->LinkCardSizes)
        {
            const auto map = *state->LinkCardSizes;
            if (map.HasKey(kind))
            {
                return Windows::Foundation::IReference<Windows::Foundation::Size>{ map.Lookup(kind) };
            }
        }
        return nullptr;
    }

    void ApplicationState::ResetLinkCardSize(const hstring& kind)
    {
        {
            const auto state = _state.lock();
            if (!state->LinkCardSizes || !*state->LinkCardSizes)
            {
                return;
            }
            const auto map = *state->LinkCardSizes;
            if (kind.empty())
            {
                map.Clear();
            }
            else if (map.HasKey(kind))
            {
                map.Remove(kind);
            }
        }
        _throttler();
    }

    // Kept beside the kinds: what the setting was when they were saved.
    static constexpr std::wstring_view LinkCardOpenSetting{ L"setting" };

    void ApplicationState::SaveLinkCardOpen(const hstring& kind, const bool open, const bool fullCard)
    {
        if (kind.empty() || kind == LinkCardOpenSetting)
        {
            return;
        }
        {
            const auto state = _state.lock();
            if (!state->LinkCardOpenKinds || !*state->LinkCardOpenKinds)
            {
                state->LinkCardOpenKinds = winrt::single_threaded_map<hstring, bool>();
            }
            const auto map = *state->LinkCardOpenKinds;
            const hstring setting{ LinkCardOpenSetting };
            if (map.HasKey(setting) && map.Lookup(setting) != fullCard)
            {
                map.Clear();
            }
            map.Insert(setting, fullCard);
            map.Insert(kind, open);
        }
        _throttler();
    }

    Windows::Foundation::IReference<bool> ApplicationState::LinkCardOpen(const hstring& kind, const bool fullCard)
    {
        {
            const auto state = _state.lock();
            if (!state->LinkCardOpenKinds || !*state->LinkCardOpenKinds)
            {
                return nullptr;
            }
            const auto map = *state->LinkCardOpenKinds;
            const hstring setting{ LinkCardOpenSetting };
            if (map.HasKey(setting) && map.Lookup(setting) == fullCard)
            {
                return map.HasKey(kind) ? Windows::Foundation::IReference<bool>{ map.Lookup(kind) } : nullptr;
            }
            // Or it would all be back once the setting is.
            map.Clear();
        }
        _throttler();
        return nullptr;
    }

    void ApplicationState::SaveWorkspace(const hstring& name, const Model::WindowLayout& layout)
    {
        {
            const auto state = _state.lock();
            if (!state->PersistedWorkspaces || !*state->PersistedWorkspaces)
            {
                state->PersistedWorkspaces = winrt::single_threaded_map<hstring, Model::WindowLayout>();
            }
            (*state->PersistedWorkspaces).Insert(name, layout);
        }
        _throttler();
    }

    bool ApplicationState::RemoveWorkspace(const hstring& name)
    {
        bool removed{ false };
        {
            const auto state = _state.lock();
            if (state->PersistedWorkspaces && *state->PersistedWorkspaces)
            {
                auto map = *state->PersistedWorkspaces;
                if (map.HasKey(name))
                {
                    map.Remove(name);
                    removed = true;
                }
            }
        }
        if (removed)
        {
            _throttler();
        }
        return removed;
    }

    // Method Description:
    // - Rename a persisted workspace entry from oldName to newName. If there
    //   was no entry for oldName, this is a no-op. If an entry for newName
    //   already exists, it will be overwritten with the layout from oldName.
    // - If newName is empty, the entry under oldName is simply removed (the
    //   old name no longer points at a valid window, so the persisted layout
    //   would otherwise be left stranded).
    // Return Value:
    // - true if the persisted state was modified, false otherwise.
    bool ApplicationState::RenameWorkspace(const hstring& oldName, const hstring& newName)
    {
        if (oldName == newName || oldName.empty())
        {
            return false;
        }

        bool changed{ false };
        {
            const auto state = _state.lock();
            if (state->PersistedWorkspaces && *state->PersistedWorkspaces)
            {
                auto map = *state->PersistedWorkspaces;
                if (map.HasKey(oldName))
                {
                    if (!newName.empty())
                    {
                        const auto layout = map.Lookup(oldName);
                        map.Insert(newName, layout);
                    }
                    map.Remove(oldName);
                    changed = true;
                }
            }
        }
        if (changed)
        {
            _throttler();
        }
        return changed;
    }

    // Method Description:
    // - Atomically remove and return a persisted workspace entry. This is the
    //   intended API for the startup path that restores a named workspace,
    //   because it guarantees only one caller can claim a given workspace.
    // Return Value:
    // - The layout that was stored under `name`, or nullptr if there was none.
    Model::WindowLayout ApplicationState::TakeWorkspace(const hstring& name)
    {
        Model::WindowLayout result{ nullptr };
        {
            const auto state = _state.lock();
            if (state->PersistedWorkspaces && *state->PersistedWorkspaces)
            {
                auto map = *state->PersistedWorkspaces;
                if (map.HasKey(name))
                {
                    result = map.Lookup(name);
                    map.Remove(name);
                }
            }
        }
        if (result)
        {
            _throttler();
        }
        return result;
    }

    // Method Description:
    // - Remember a window that is closing while others stay open, so it can be
    //   opened again. Newest first. The list is short because every entry also
    //   keeps the saved scrollback of its panes on disk.
    void ApplicationState::AddRecentlyClosedWindow(const Model::WindowLayout& layout)
    {
        static constexpr uint32_t maxRecentlyClosedWindows = 10;

        if (!layout)
        {
            return;
        }

        {
            const auto state = _state.lock();
            if (!state->RecentlyClosedWindows || !*state->RecentlyClosedWindows)
            {
                state->RecentlyClosedWindows = winrt::single_threaded_vector<Model::WindowLayout>();
            }
            const auto windows = *state->RecentlyClosedWindows;
            windows.InsertAt(0, layout);
            while (windows.Size() > maxRecentlyClosedWindows)
            {
                windows.RemoveAtEnd();
            }
        }
        _throttler();
    }

    // Method Description:
    // - Drop one entry of RecentlyClosedWindows. Whoever is about to open that
    //   window calls this first, and only the caller that gets `true` may open
    //   it, so one closed window never comes back twice.
    // Return Value:
    // - true if `layout` was in the list.
    bool ApplicationState::RemoveRecentlyClosedWindow(const Model::WindowLayout& layout)
    {
        auto removed = false;
        {
            const auto state = _state.lock();
            if (state->RecentlyClosedWindows && *state->RecentlyClosedWindows)
            {
                const auto windows = *state->RecentlyClosedWindows;
                uint32_t index{};
                if (windows.IndexOf(layout, index))
                {
                    windows.RemoveAt(index);
                    removed = true;
                }
            }
        }
        if (removed)
        {
            _throttler();
        }
        return removed;
    }

    // Method Description:
    // - Remember the geometry of the window called `name`, so the next window
    //   opened under that name can be placed there. Unnamed windows all share
    //   the empty-string key, so the last unnamed window to close wins.
    // - Unlike TakeWorkspace, looking a geometry up does not consume it: the
    //   same remembered rect is reused every time until it is overwritten.
    void ApplicationState::SaveWindowGeometry(const hstring& name, const Model::WindowGeometry& geometry)
    {
        {
            const auto state = _state.lock();
            if (!state->PersistedWindowGeometries || !*state->PersistedWindowGeometries)
            {
                state->PersistedWindowGeometries = winrt::single_threaded_map<hstring, Model::WindowGeometry>();
            }
            (*state->PersistedWindowGeometries).Insert(name, geometry);
        }
        _throttler();
    }

    // Return Value:
    // - The geometry remembered for `name`, or nullptr if we've never seen it.
    Model::WindowGeometry ApplicationState::LookupWindowGeometry(const hstring& name)
    {
        const auto state = _state.lock_shared();
        if (state->PersistedWindowGeometries && *state->PersistedWindowGeometries)
        {
            const auto map = *state->PersistedWindowGeometries;
            if (map.HasKey(name))
            {
                return map.Lookup(name);
            }
        }
        return nullptr;
    }

    Windows::Foundation::Collections::IMapView<hstring, Model::WindowLayout> ApplicationState::AllPersistedWorkspaces()
    {
        const auto state = _state.lock_shared();
        if (state->PersistedWorkspaces && *state->PersistedWorkspaces)
        {
            return (*state->PersistedWorkspaces).GetView();
        }
        return nullptr;
    }

    // Generate all getter/setters
#define MTSM_APPLICATION_STATE_GEN(source, type, name, key, ...) \
    type ApplicationState::name() const noexcept                 \
    {                                                            \
        const auto state = _state.lock_shared();                 \
        const auto& value = state->name;                         \
        return value ? *value : type{ __VA_ARGS__ };             \
    }                                                            \
                                                                 \
    void ApplicationState::name(const type& value) noexcept      \
    {                                                            \
        {                                                        \
            const auto state = _state.lock();                    \
            state->name.emplace(value);                          \
        }                                                        \
                                                                 \
        _throttler();                                            \
    }
#define COMMA ,
    MTSM_APPLICATION_STATE_FIELDS(MTSM_APPLICATION_STATE_GEN)
#undef COMMA
#undef MTSM_APPLICATION_STATE_GEN

    // Method Description:
    // - Read the contents of our "shared" state - state that should be shared
    //   for elevated and unelevated instances. This is things like the list of
    //   generated profiles, the command palette commandlines.
    std::string ApplicationState::_readSharedContents() const
    {
        return til::io::read_file_as_utf8_string_if_exists(_sharedPath);
    }

    // Method Description:
    // - Read the contents of our "local" state - state that should be kept in
    //   separate files for elevated and unelevated instances. This is things
    //   like the persisted window state, and the approved commandlines (though,
    //   those don't matter when unelevated).
    // - When elevated, this will DELETE `elevated-state.json` if it has bad
    //   permissions, so we don't potentially read malicious data.
    std::string ApplicationState::_readLocalContents() const
    {
        return ::Microsoft::Console::Utils::IsRunningElevated() ?
                   til::io::read_file_as_utf8_string_if_exists(_elevatedPath, true) :
                   til::io::read_file_as_utf8_string_if_exists(_sharedPath, false);
    }

    // Method Description:
    // - Write the contents of our "shared" state - state that should be shared
    //   for elevated and unelevated instances. This will atomically write to
    //   `state.json`
    void ApplicationState::_writeSharedContents(const std::string_view content) const
    {
        til::io::write_utf8_string_to_file_atomic(_sharedPath, content);
    }

    // Method Description:
    // - Write the contents of our "local" state - state that should be kept in
    //   separate files for elevated and unelevated instances. When elevated,
    //   this will write to `elevated-state.json`, and when unelevated, this
    //   will atomically write to `user-state.json`
    void ApplicationState::_writeLocalContents(const std::string_view content) const
    {
        if (::Microsoft::Console::Utils::IsRunningElevated())
        {
            // DON'T use til::io::write_utf8_string_to_file_atomic, which will write to a temporary file
            // then rename that file to the final filename. That actually lets us
            // overwrite the elevate file's contents even when unelevated, because
            // we're effectively deleting the original file, then renaming a
            // different file in its place.
            //
            // We're not worried about someone else doing that though, if they do
            // that with the wrong permissions, then we'll just ignore the file and
            // start over.
            til::io::write_utf8_string_to_file(_elevatedPath, content, true);
        }
        else
        {
            til::io::write_utf8_string_to_file_atomic(_sharedPath, content);
        }
    }

}
