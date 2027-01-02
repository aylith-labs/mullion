/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- ImageDecoder.hpp

Abstract:
- Reads image files that a program sends to the terminal. They can come from
  anywhere, so only a few common formats are read, and nothing that is larger
  than a screen could ever show.
--*/

#pragma once

#include "../../buffer/out/GraphicsImage.hpp"

namespace Microsoft::Console::VirtualTerminal
{
    class ITerminalApi;
}

namespace Microsoft::Console::VirtualTerminal::ImageDecoder
{
    // The largest file, and the largest width and height.
    inline constexpr size_t MaxDataSize = GraphicsStore::Quota;
    inline constexpr int64_t MaxDimension = 10000;

    enum class Formats
    {
        Png,
        // PNG, JPEG, GIF and BMP. Of an animation it is the first picture.
        Common
    };

    // Fills in the size and the pixels. With dimensionsOnly the pixels stay empty,
    // which is all that ConPTY needs to know where the cursor goes.
    bool Decode(std::span<const uint8_t> data, Formats formats, bool dimensionsOnly, GraphicsImage& image);
    // The same, but the pixels are read in another process if the terminal has one for it.
    bool Decode(ITerminalApi& api, std::span<const uint8_t> data, Formats formats, bool dimensionsOnly, GraphicsImage& image);

    int Base64Value(wchar_t ch) noexcept;

    // Reads base64 that comes in parts, whether it was split before or after encoding.
    class Base64
    {
    public:
        // Skips what isn't base64, such as line breaks. Returns false if the data gets
        // too large.
        bool Decode(std::wstring_view text, std::vector<uint8_t>& data);

    private:
        uint32_t _accumulator = 0;
        int _bits = 0;
    };
}
