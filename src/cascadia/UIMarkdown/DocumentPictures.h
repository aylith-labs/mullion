// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which pictures of a document are loaded.

#pragma once

#include "../../types/inc/utils.hpp"
#include "../inc/WebAddress.h"
#include <til/string.h>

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

    // Only files on this machine and in WSL. Whoever wrote the document chose the
    // address, and it is drawn when somebody points at a link: a web address would tell
    // its owner so, and could be any machine on the reader's own network.
    inline bool MayLoad(const std::wstring_view uri)
    {
        constexpr std::wstring_view file{ L"file://" };
        if (!til::starts_with_insensitive_ascii(uri, file))
        {
            return false;
        }
        // Comes back unchanged when Windows makes no path of it.
        const auto path = ::Microsoft::Console::Utils::ResolveFileUriTarget(uri, {});
        return !path.empty() && !til::starts_with_insensitive_ascii(path, file) && !::Microsoft::Console::Utils::IsRemoteUncPath(path);
    }
}
