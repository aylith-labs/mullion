// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Draws the glyphs that programs send with the glyph protocol.

#pragma once

#include "common.h"

namespace Microsoft::Console::Render::Atlas
{
    // A row stores a glyph as the character it is. One that spreads into the blank cell after it is
    // stored as a character this much further on, where there are none that can be registered.
    inline constexpr char32_t CustomGlyphWideOffset = 0x400;
    // In UTF-16 that is one more in the first half of its surrogate pair.
    inline constexpr u16 CustomGlyphWideSurrogate = CustomGlyphWideOffset >> 10;
    static_assert(CustomGlyphs::Last - CustomGlyphs::First < CustomGlyphWideOffset);

    constexpr bool IsCustomGlyph(const char32_t ch) noexcept
    {
        return ch >= CustomGlyphs::First && ch <= CustomGlyphs::Last + CustomGlyphWideOffset;
    }

    constexpr bool IsWideCustomGlyph(const char32_t ch) noexcept
    {
        return ch > CustomGlyphs::Last;
    }

    inline const CustomGlyph* FindCustomGlyph(const RenderingPayload& p, const char32_t ch) noexcept
    {
        return p.customGlyphs ? p.customGlyphs->Find(IsWideCustomGlyph(ch) ? ch - CustomGlyphWideOffset : ch) : nullptr;
    }

    // The rectangle is that of the cell, or of both, and the baseline is counted from its top.
    void DrawCustomGlyph(ID2D1Factory* factory, ID2D1DeviceContext* renderTarget, const CustomGlyph& glyph, const D2D1_RECT_F& rect, f32 baseline, const D2D1_COLOR_F& foreground);
}
