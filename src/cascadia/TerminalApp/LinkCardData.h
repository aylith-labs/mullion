// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the cards of files and web pages have in common: the kinds whose fields are
// in inc/LinkFieldTables.h rather than in a manifest.

#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace winrt::TerminalApp::implementation::LinkCard
{
    using Values = std::map<std::wstring_view, std::wstring>;

    // "PNG picture", "Markdown", "ZIP file".
    std::wstring FileTypeName(std::wstring_view nameOrPath);
    // "412 KB", the way Explorer writes it.
    std::wstring SizeText(uint64_t bytes);
    // Date and time in the user's own format. The card itself says "2 h ago".
    std::wstring TimeText(const winrt::Windows::Foundation::DateTime& time);

    // Sets LinkKind, and AllFields to every field of that kind with a value.
    void FillFields(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview, std::wstring_view kind, const Values& values, const winrt::Microsoft::Terminal::Control::HyperlinkPreviewFile& file = nullptr);

    // Everything the card says about a file or folder on disk. Reads the entry in
    // the folder and, for pictures and videos, a few hundred bytes of the file.
    void FillFile(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview, const std::filesystem::path& path);

    // A file on another machine, of which only the name and perhaps the size are known.
    void FillRemoteFile(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview, const std::wstring& host, const std::wstring& path, std::optional<uint64_t> size);
}
