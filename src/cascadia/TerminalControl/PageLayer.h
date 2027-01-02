// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the core tells whoever draws the live pages and files over the output. Apart from
// InlinePages.h, so that the core needs no WebView2.

#pragma once

#include <RichPlacement.h>

namespace Microsoft::Terminal::WebViews
{
    struct PageFrame
    {
        std::vector<::Microsoft::Terminal::RichPlacement::Shown> pages;
        // Of one character, in pixels of the screen.
        til::size cell;
        // How many of those make one of XAML's.
        float scale = 1;

        bool operator==(const PageFrame&) const = default;
    };

    struct IPageLayer
    {
        virtual ~IPageLayer() = default;
        // From the render thread, right before it presents the text that the pages lie over.
        virtual void Present(const PageFrame& frame) noexcept = 0;
    };
}
