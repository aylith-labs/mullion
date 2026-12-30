// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Where a link or a picture written in Markdown leads.

#pragma once

#include <winrt/Windows.Foundation.h>

namespace DocumentLinks
{
    // A text without an address of its own (base is empty) can still name full
    // addresses. Windows refuses an empty base even for those, so they go without one.
    // Throws for what is no address: a relative one with nothing to be relative to.
    inline winrt::Windows::Foundation::Uri Address(const winrt::hstring& base, const winrt::hstring& written)
    {
        return base.empty() ? winrt::Windows::Foundation::Uri{ written } : winrt::Windows::Foundation::Uri{ base, written };
    }
}
