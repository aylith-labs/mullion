// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The socket that programs written for orzma connect to: ORZMA_SOCK and ORZMA_TOKEN in the
// environment of a pane. What the lines mean is in inc/OrzmaProtocol.h.

#pragma once

#include <OrzmaProtocol.h>

namespace Microsoft::Terminal::Orzma
{
    // What a new pane gets, or nothing when there is no socket.
    struct Address
    {
        std::wstring path;
        std::wstring token;
    };
    std::optional<Address> AddressFor(const winrt::guid& session);

    // The pane with this session is there, and programs with its token can connect to it for as
    // long as it is.
    void Connect(const winrt::guid& session, std::weak_ptr<IPane> pane);
}
