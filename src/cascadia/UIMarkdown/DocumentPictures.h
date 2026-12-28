// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which picture files of a document are loaded.

#pragma once

#include "../../types/inc/utils.hpp"
#include <til/string.h>
#include <filesystem>

namespace DocumentPictures
{
    // The path of a picture file that may be loaded, which is one on this machine or in WSL,
    // or nothing. Whoever wrote the document chose the address, and it is drawn when
    // somebody points at a link, so a file on a share would connect to that server.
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
