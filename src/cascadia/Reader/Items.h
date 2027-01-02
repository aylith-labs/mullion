// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What mullion-reader.exe can read. Each function looks at the item and says what there is,
// and then, if Mullion agrees with the size, writes it where it is told.

#pragma once

#include <functional>
#include <span>
#include <string>

#include "ReaderProtocol.h"

namespace Mullion::Reader
{
    struct Result
    {
        Reply reply;
        // Fills in exactly reply.bytes bytes. Throws if it can't.
        std::function<void(std::span<std::byte>)> write;
    };

    using Input = std::span<const std::byte>;

    Result ReadPicture(const Request& request, Input input);
    Result ReadPdfPage(const Request& request, Input input);
    Result ReadOffice(const std::wstring& extension, Input input);
    Result ReadPageHead(const std::wstring& contentType, Input input);
    Result TranslateGlsl(Input input);
    Result CompileHlsl(const std::wstring& target, Input input);

    Result FromBytes(std::vector<std::byte> bytes);

    // For the tests: an animation takes longer than anyone would wait.
    inline bool s_slow = false;
}
