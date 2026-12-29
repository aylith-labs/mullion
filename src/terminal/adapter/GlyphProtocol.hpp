// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The glyph protocol: a program sends the outlines of its own icons, and prints them as characters
// that no font has: ESC _ 25a1 ; <verb> ; <keys> ; <outlines>, up to the string terminator.
// https://github.com/raphamorim/rio/blob/main/specs/glyph-protocol.md
//
// This reads the outlines as `vg`, which is the path data of SVG, and as `glyf`, which is a glyph
// of a TrueType font. It knows nothing about the terminal, so that it can be tested by itself.

#pragma once

#include "../../renderer/inc/CustomGlyph.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Microsoft::Console::VirtualTerminal
{
    class GlyphProtocol
    {
    public:
        using CustomGlyph = Render::CustomGlyph;
        using CustomGlyphs = Render::CustomGlyphs;

        static constexpr std::string_view Prefix{ "25a1;" };

        // Whether a font has this character.
        std::function<bool(char32_t)> InFont;

        // Takes a command without what is around it, and returns the answer in the same form.
        // `cut` says that it was longer than MaxLength, and that the rest is gone.
        std::string Execute(std::string_view command, bool cut);

        // What there is to draw. Another one after every change, and null if there is nothing.
        const std::shared_ptr<const CustomGlyphs>& Glyphs() const noexcept;
        void Reset() noexcept;

        static constexpr size_t MaxPayload = 32 * 1024;
        // As base64, and with room for the keys.
        static constexpr size_t MaxLength = MaxPayload / 3 * 4 + 4096;

    private:
        std::string _query(std::string_view keys) const;
        std::string _register(std::string_view keys, bool cut);
        std::string _clear(std::string_view keys);

        std::shared_ptr<const CustomGlyphs> _glyphs;
        uint32_t _lastId{ 0 };
    };
}
