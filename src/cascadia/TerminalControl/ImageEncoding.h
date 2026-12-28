// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Turns the images the terminal shows into what other programs take.

#pragma once

#include "../../buffer/out/GraphicsImage.hpp"

namespace Microsoft::Terminal::ImageEncoding
{
    // A PNG file, with the image's transparency.
    std::string ToPng(const GraphicsImage& image);

    // The contents of CF_DIB. Many programs ignore transparency in it, so the
    // image is put on white.
    std::string ToDib(const GraphicsImage& image);

    std::shared_ptr<const GraphicsImage> Resize(const std::shared_ptr<const GraphicsImage>& image, til::size size);

    // Readies an image for text recognition: small ones are doubled in size,
    // those larger than the limit reduced, and what's transparent becomes the
    // opposite of what's drawn on it.
    std::shared_ptr<const GraphicsImage> PrepareForReading(const std::shared_ptr<const GraphicsImage>& image, til::CoordType maxDimension);
}
