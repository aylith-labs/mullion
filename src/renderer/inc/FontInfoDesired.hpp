/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- FontInfo.hpp

Abstract:
- This serves as the structure defining font information.

- FontInfoDesired - derived from FontInfoBase.  It also contains
  a desired size { X, Y }, to be supplied to the GDI's LOGFONT
  structure.  Unlike FontInfo, both desired X and Y can be zero.

Author(s):
- Michael Niksa (MiNiksa) 17-Nov-2015
--*/

#pragma once

#include "FontInfoBase.hpp"
#include "CSSLengthPercentage.h"

// Fonts that are used instead of the main one for some of the text.
struct FontVariants
{
    struct Style
    {
        // Empty means the main font.
        std::wstring face;
        // 0 means what is usual for the style.
        unsigned int weight = 0;
    };

    struct Range
    {
        char32_t first = 0;
        char32_t last = 0;
        std::wstring face;
    };

    Style bold;
    Style italic;
    Style boldItalic;
    // The first range that a character is in counts.
    std::vector<Range> ranges;
};

struct FontInfoDesired : FontInfoBase
{
    const CSSLengthPercentage& GetCellWidth() const noexcept;
    const CSSLengthPercentage& GetCellHeight() const noexcept;
    float GetFontSizeInPt() const noexcept;
    bool GetEnableBuiltinGlyphs() const noexcept;
    bool GetEnableColorGlyphs() const noexcept;
    const FontVariants& GetVariants() const noexcept;

    void SetCellWidth(CSSLengthPercentage cellWidth) noexcept;
    void SetCellHeight(CSSLengthPercentage cellHeight) noexcept;
    void SetFontSizeInPt(float fontSizeInPt) noexcept;
    void SetEnableBuiltinGlyphs(bool builtinGlyphs) noexcept;
    void SetEnableColorGlyphs(bool colorGlyphs) noexcept;
    void SetVariants(FontVariants variants) noexcept;

    til::size GetPixelCellSize() const noexcept;
    void SetPixelCellSize(til::size size) noexcept;
    bool IsTrueTypeFont() const noexcept;
    bool IsDefaultRasterFont() const noexcept;

private:
    CSSLengthPercentage _cellWidth;
    CSSLengthPercentage _cellHeight;
    float _fontSizeInPt = 0;
    bool _builtinGlyphs = false;
    bool _colorGlyphs = true;
    FontVariants _variants;
};
