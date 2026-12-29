// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The fields of the kinds of link that no integration owns: web pages, pictures
// and videos, and other files. An integration declares its own in "linkKinds" in
// its manifest. The settings model offers these to the field editor and the app
// fills them in, so both read this one table. No WinRT in here.

#pragma once

#include <algorithm>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Microsoft::Terminal::LinkFields
{
    struct Field
    {
        std::wstring_view key;
        std::wstring_view label;
        std::wstring_view sample;
        // The card's first line always shows it, so a row cannot.
        bool firstLine = false;
    };

    struct Kind
    {
        std::wstring_view key;
        std::wstring_view label;
        // Which remembered size the card uses.
        std::wstring_view card;
        std::wstring_view groupLabel;
        std::span<const Field> fields;
    };

    inline constexpr Field WebPageFields[]{
        { L"title", L"Title", L"How window tabs learned to keep their width", true },
        { L"site", L"Site", L"Example Journal", true },
        { L"address", L"Address", L"https://example.com/journal/window-tabs" },
        { L"description", L"Description", L"A short history of the tab strip." },
        { L"type", L"Type", L"Web page" },
    };
    inline constexpr Field MediaFields[]{
        { L"name", L"Name", L"hills.png", true },
        { L"dimensions", L"Dimensions", L"1280 \u00d7 800", true },
        { L"changed", L"Changed", L"5 min ago", true },
        { L"type", L"Type", L"PNG picture" },
        { L"size", L"Size", L"412 KB" },
        { L"created", L"Created", L"2 d ago" },
        { L"folder", L"Folder", L"C:\\Temp\\preview-demo" },
    };
    inline constexpr Field FileFields[]{
        { L"name", L"Name", L"release-notes.md", true },
        { L"size", L"Size", L"3.1 KB", true },
        { L"changed", L"Changed", L"2 h ago", true },
        { L"type", L"Type", L"Markdown" },
        { L"created", L"Created", L"2 d ago" },
        { L"folder", L"Folder", L"~/mullion/doc" },
    };
    inline constexpr Kind Kinds[]{
        { L"media", L"Pictures and videos", L"image", L"File", MediaFields },
        { L"file", L"Documents and other files", L"file", L"File", FileFields },
        { L"webPage", L"Web pages", L"page", L"Page", WebPageFields },
    };

    constexpr const Kind* FindKind(const std::wstring_view key) noexcept
    {
        for (const auto& kind : Kinds)
        {
            if (kind.key == key)
            {
                return &kind;
            }
        }
        return nullptr;
    }

    // What gets saved: no empty key, no key twice, no row left with nothing in
    // it. An unknown key is kept, because a newer manifest may know it.
    inline std::vector<std::vector<std::wstring>> CleanRows(const std::vector<std::vector<std::wstring>>& rows)
    {
        std::vector<std::vector<std::wstring>> result;
        std::vector<std::wstring> seen;
        for (const auto& row : rows)
        {
            std::vector<std::wstring> keys;
            for (const auto& key : row)
            {
                if (!key.empty() && std::find(seen.begin(), seen.end(), key) == seen.end())
                {
                    seen.push_back(key);
                    keys.push_back(key);
                }
            }
            if (!keys.empty())
            {
                result.push_back(std::move(keys));
            }
        }
        return result;
    }
}
