// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which pictures of a document are loaded.

#pragma once

#include "../../types/inc/utils.hpp"
#include "../inc/WebAddress.h"
#include <til/string.h>
#include <filesystem>

namespace DocumentPictures
{
    // More than any picture people put in a comment. A small file can hold one that
    // takes gigabytes to show.
    inline constexpr uint32_t MaxServiceBytes = 10 * 1024 * 1024;
    inline constexpr uint64_t MaxServicePixels = 16'000'000;

    // Whether a picture in text that came from a service is kept by that service.
    // Then whoever wrote the text does not learn that somebody reads it, and the address
    // is not a machine on the reader's own network. `service` is the integration's id.
    inline bool KeptByService(const std::wstring_view service, const std::wstring_view uri)
    {
        const auto address = ::Microsoft::Terminal::WebLinks::Parse(uri);
        if (!address || !address->secure || address->userInfo || address->port != 443)
        {
            return false;
        }
        if (service == L"github")
        {
            // Where GitHub puts what is dropped into an issue, now and in the past, and
            // the files of public repositories.
            return address->host.ends_with(L".githubusercontent.com") ||
                   (address->host == L"github.com" && address->path.starts_with(L"/user-attachments/assets/") && address->path.find_first_of(L"%.\\") == address->path.npos);
        }
        return false;
    }

    // The path of a picture that may be loaded, which is a file on this machine or in WSL,
    // or nothing. Whoever wrote the document chose the address, and it is drawn when
    // somebody points at a link: a web address would tell its owner so, and could be any
    // machine on the reader's own network.
    //
    // Load this path and not the address. Others may read an odd address in another way
    // than it was read here.
    inline std::wstring LocalFile(const std::wstring_view uri)
    {
        namespace Utils = ::Microsoft::Console::Utils;
        if (!til::starts_with_insensitive_ascii(uri, L"file://"))
        {
            return {};
        }
        const auto here = [](const std::wstring_view path) {
            const auto drive = path.size() > 3 && til::tolower_ascii(path[0]) >= L'a' && til::tolower_ascii(path[0]) <= L'z' && path[1] == L':' && path[2] == L'\\';
            const auto server = path.starts_with(LR"(\\)") ? path.substr(2, path.find(L'\\', 2) - 2) : std::wstring_view{};
            const auto wsl = !server.empty() && Utils::ClassifyFileHost(server) == Utils::FileHostKind::Wsl;
            return (drive || wsl) && !Utils::IsRemoteUncPath(path);
        };
        // Comes back unchanged when Windows makes no path of it.
        const auto target = Utils::ResolveFileUriTarget(uri, {});
        if (!here(target))
        {
            return {};
        }
        // As Windows opens it, so that there is no ".." and no empty part left to read.
        std::error_code error;
        auto path = std::filesystem::absolute(target, error).wstring();
        return !error && here(path) && !Utils::LeadsToRemotePath(path) ? std::move(path) : std::wstring{};
    }
}
