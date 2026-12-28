// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which pictures of a document are loaded.

#pragma once

#include "../../types/inc/utils.hpp"
#include <til/string.h>

namespace DocumentPictures
{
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
