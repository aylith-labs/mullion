// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A picture on the clipboard, for programs that take one as a file. A browser copies
// only the picture, with no text and no file that a paste could stand for.

#pragma once

#include <wincodec.h>

namespace clipboard
{
    struct Image
    {
        std::string png; // A PNG file, when the clipboard has one.
        wil::com_ptr<IWICBitmap> bitmap; // The pixels otherwise.

        explicit operator bool() const noexcept
        {
            return !png.empty() || bitmap;
        }
    };

    // The clipboard has to be open. What this returns can be used after it was closed.
    Image readImage();

    // Writes the picture to a temporary file, and returns its path.
    std::filesystem::path saveImage(const Image& image);

    // A Windows path, as the programs in a pane know it.
    std::wstring pathForPane(const std::filesystem::path& path, winrt::Microsoft::Terminal::Control::PathTranslationStyle style);
}
