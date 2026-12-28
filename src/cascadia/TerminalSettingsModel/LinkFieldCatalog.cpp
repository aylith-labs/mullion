// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "LinkFieldCatalog.h"
#include "IntegrationRegistry.h"
#include "../inc/LinkFieldTables.h"

#include "LinkFieldCatalog.g.cpp"

using namespace winrt::Windows::Foundation::Collections;

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    static Model::LinkFieldKind FromTable(const ::Microsoft::Terminal::LinkFields::Kind& source)
    {
        auto fields = winrt::single_threaded_vector<Model::LinkFieldInfo>();
        for (const auto& field : source.fields)
        {
            const auto info = winrt::make_self<LinkFieldInfo>();
            info->Key(hstring{ field.key });
            info->Label(hstring{ field.label });
            info->Sample(hstring{ field.sample });
            info->OnFirstLine(field.firstLine);
            fields.Append(*info);
        }
        const auto group = winrt::make_self<LinkFieldGroup>();
        group->Key(hstring{ source.key });
        group->Label(hstring{ source.groupLabel });
        group->Fields(fields);

        const auto kind = winrt::make_self<LinkFieldKind>();
        kind->Key(hstring{ source.key });
        kind->Label(hstring{ source.label });
        kind->CardKind(hstring{ source.card });
        auto groups = winrt::single_threaded_vector<Model::LinkFieldGroup>();
        groups.Append(*group);
        kind->Groups(groups);
        return *kind;
    }

    IVector<Model::LinkFieldKind> LinkFieldCatalog::Kinds(const hstring& service)
    {
        auto kinds = winrt::single_threaded_vector<Model::LinkFieldKind>();
        if (service.empty())
        {
            for (const auto& kind : ::Microsoft::Terminal::LinkFields::Kinds)
            {
                kinds.Append(FromTable(kind));
            }
        }
        else if (const auto manifest = IntegrationRegistry::Find(service))
        {
            for (const auto& kind : manifest.LinkKinds())
            {
                kinds.Append(kind);
            }
        }
        return kinds;
    }

    Model::LinkFieldKind LinkFieldCatalog::Find(const hstring& service, const hstring& kind)
    {
        for (const auto& candidate : Kinds(service))
        {
            if (candidate.Key() == kind)
            {
                return candidate;
            }
        }
        return nullptr;
    }

    LinkFieldRows LinkFieldCatalog::Rows(const Model::GlobalAppSettings& settings, const hstring& service, const hstring& kind)
    {
        LinkFieldRowsMap map{ nullptr };
        if (settings)
        {
            if (service.empty())
            {
                map = settings.HyperlinkFieldRows();
            }
            else if (const auto integrations = settings.Integrations(); integrations && integrations.HasKey(service))
            {
                map = integrations.Lookup(service).Rows();
            }
        }
        LinkFieldRows rows{ nullptr };
        if (map && map.HasKey(kind))
        {
            rows = CopyLinkFieldRows(map.Lookup(kind));
        }
        return rows ? rows : winrt::single_threaded_vector<IVector<hstring>>();
    }

    void LinkFieldCatalog::SetRows(const Model::GlobalAppSettings& settings, const hstring& service, const hstring& kind, const LinkFieldRows& rows)
    {
        if (!settings || kind.empty())
        {
            return;
        }

        std::vector<std::vector<std::wstring>> plain;
        if (rows)
        {
            for (const auto& row : rows)
            {
                auto& keys = plain.emplace_back();
                if (row)
                {
                    for (const auto& key : row)
                    {
                        keys.emplace_back(key);
                    }
                }
            }
        }
        auto clean = winrt::single_threaded_vector<IVector<hstring>>();
        for (const auto& row : ::Microsoft::Terminal::LinkFields::CleanRows(plain))
        {
            auto keys = winrt::single_threaded_vector<hstring>();
            for (const auto& key : row)
            {
                keys.Append(hstring{ key });
            }
            clean.Append(keys);
        }

        // Both settings can be inherited or unset, and both then read back as a
        // value that is not this layer's own. So take a copy, change that, and
        // assign it back.
        const auto apply = [&](LinkFieldRowsMap map) {
            if (!map)
            {
                map = winrt::single_threaded_map<hstring, LinkFieldRows>();
            }
            if (clean.Size() > 0)
            {
                map.Insert(kind, clean);
            }
            else if (map.HasKey(kind))
            {
                map.Remove(kind);
            }
            return map;
        };

        if (service.empty())
        {
            const auto map = apply(CopyLinkFieldRows(settings.HyperlinkFieldRows()));
            if (map.Size() > 0)
            {
                settings.HyperlinkFieldRows(map);
            }
            else
            {
                settings.ClearHyperlinkFieldRows();
            }
            return;
        }

        auto integrations = settings.Integrations();
        if (!integrations)
        {
            integrations = winrt::single_threaded_map<hstring, Model::IntegrationSettings>();
        }
        settings.Integrations(integrations);
        Model::IntegrationSettings entry{ nullptr };
        if (integrations.HasKey(service))
        {
            entry = integrations.Lookup(service);
        }
        else if (clean.Size() == 0)
        {
            return;
        }
        else
        {
            entry = Model::IntegrationSettings{};
            integrations.Insert(service, entry);
        }
        entry.Rows(apply(CopyLinkFieldRows(entry.Rows())));

        // Rows tried and taken out again should not leave an entry that says nothing.
        const auto isEmpty = [](const auto& map) { return !map || map.Size() == 0; };
        if (!entry.Enabled() && isEmpty(entry.Values()) && isEmpty(entry.Fields()) && isEmpty(entry.Tabs()) && isEmpty(entry.Rows()))
        {
            integrations.Remove(service);
        }
    }
}
