/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- IntegrationSettings.h

Abstract:
- The user's configuration of one integration (enabled, non-secret setting
  values, which display fields and tabs to show), persisted under
  "integrations" in settings.json.

--*/
#pragma once

#include "IntegrationSettings.g.h"
#include "JsonUtils.h"

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    // The comma in IMap<K, V> would split WINRT_PROPERTY's macro arguments.
    using IntegrationValueMap = Windows::Foundation::Collections::IMap<hstring, hstring>;
    // Per-key on/off overrides over a manifest's own defaults. A key that is not
    // in the map has never been decided and takes the manifest's default.
    using IntegrationOverrideMap = Windows::Foundation::Collections::IMap<hstring, bool>;
    // Rows of field keys, by kind of link. See LinkFieldCatalog.idl.
    using LinkFieldRows = Windows::Foundation::Collections::IVector<Windows::Foundation::Collections::IVector<hstring>>;
    using LinkFieldRowsMap = Windows::Foundation::Collections::IMap<hstring, LinkFieldRows>;

    // Independent copies, so a settings clone shares no list with its original.
    // Null stays null.
    LinkFieldRows CopyLinkFieldRows(const LinkFieldRows& rows);
    LinkFieldRowsMap CopyLinkFieldRows(const LinkFieldRowsMap& map);

    struct IntegrationSettings : IntegrationSettingsT<IntegrationSettings>
    {
    public:
        IntegrationSettings() noexcept = default;

        Model::IntegrationSettings Copy() const;

        Json::Value ToJson() const;
        static com_ptr<IntegrationSettings> FromJson(const Json::Value& json);

        WINRT_PROPERTY(bool, Enabled, false);
        WINRT_PROPERTY(IntegrationValueMap, Values);
        WINRT_PROPERTY(IntegrationOverrideMap, Fields);
        WINRT_PROPERTY(IntegrationOverrideMap, Tabs);
        WINRT_PROPERTY(LinkFieldRowsMap, Rows);
    };
}

namespace winrt::Microsoft::Terminal::Settings::Model::factory_implementation
{
    BASIC_FACTORY(IntegrationSettings);
}

namespace Microsoft::Terminal::Settings::Model::JsonUtils
{
    using namespace winrt::Microsoft::Terminal::Settings::Model;

    template<>
    struct ConversionTrait<IntegrationSettings>
    {
        IntegrationSettings FromJson(const Json::Value& json)
        {
            return *implementation::IntegrationSettings::FromJson(json);
        }

        bool CanConvert(const Json::Value& json) const
        {
            return json.isObject();
        }

        Json::Value ToJson(const IntegrationSettings& val)
        {
            return winrt::get_self<implementation::IntegrationSettings>(val)->ToJson();
        }

        std::string TypeDescription() const
        {
            return "IntegrationSettings";
        }
    };
}
