// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "LinkFieldCatalog.g.h"
#include "IntegrationManifest.h"
#include "IntegrationSettings.h"

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    struct LinkFieldCatalog
    {
        LinkFieldCatalog() = default;

        static Windows::Foundation::Collections::IVector<Model::LinkFieldKind> Kinds(const hstring& service);
        static Model::LinkFieldKind Find(const hstring& service, const hstring& kind);
        static LinkFieldRows Rows(const Model::GlobalAppSettings& settings, const hstring& service, const hstring& kind);
        static void SetRows(const Model::GlobalAppSettings& settings, const hstring& service, const hstring& kind, const LinkFieldRows& rows);
    };
}

namespace winrt::Microsoft::Terminal::Settings::Model::factory_implementation
{
    struct LinkFieldCatalog : LinkFieldCatalogT<LinkFieldCatalog, implementation::LinkFieldCatalog>
    {
    };
}
