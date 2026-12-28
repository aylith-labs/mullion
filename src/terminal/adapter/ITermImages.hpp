/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- ITermImages.hpp

Abstract:
- Shows images sent with iTerm2's inline images protocol (OSC 1337 File, and
  MultipartFile, FilePart and FileEnd), and answers the questions a program asks
  before it sends one. See https://iterm2.com/documentation-images.html
- A file that isn't marked to be shown is ignored. It is never written to disk.
--*/

#pragma once

#include "adaptDispatch.hpp"
#include "ImageDecoder.hpp"

namespace Microsoft::Console::VirtualTerminal
{
    class ITermImages
    {
    public:
        // A width or height that a program asks for.
        struct Length
        {
            enum class Unit
            {
                Auto,
                Cells,
                Pixels,
                Percent
            };
            Unit unit = Unit::Auto;
            double value = 0;

            static Length Parse(std::wstring_view text) noexcept;
            // Returns 0 for auto.
            double ToPixels(til::CoordType cell, til::CoordType page) const noexcept;
        };

        struct Options
        {
            bool shown = false;
            bool keepAspectRatio = true;
            bool moveCursor = true;
            Length width;
            Length height;

            static Options Parse(std::wstring_view text);
        };

        ITermImages(AdaptDispatch& dispatcher) noexcept;
        static bool Handles(std::wstring_view string) noexcept;
        void Command(std::wstring_view string);

        static GraphicsGeometry Fit(const Options& options, til::size image, til::size cell, til::size page, til::CoordType column, til::size& cells) noexcept;

    private:
        void _begin(const Options& options) noexcept;
        void _add(std::wstring_view text);
        void _end();

        AdaptDispatch& _dispatcher;
        // The file that is being received. Not set if there is none, or if it
        // turned out to be of no use.
        std::optional<Options> _options;
        ImageDecoder::Base64 _base64;
        std::vector<uint8_t> _data;
    };
}
