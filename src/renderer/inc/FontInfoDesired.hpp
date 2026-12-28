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
#include "FontInfo.hpp"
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

class FontInfoDesired : public FontInfoBase
{
public:
    FontInfoDesired(const std::wstring_view& faceName,
                    const unsigned char family,
                    const unsigned int weight,
                    const float fontSize,
                    const unsigned int uiCodePage) noexcept;
    FontInfoDesired(const FontInfo& fiFont) noexcept;

    bool operator==(const FontInfoDesired& other) = delete;

    void SetCellSize(const CSSLengthPercentage& cellWidth, const CSSLengthPercentage& cellHeight) noexcept;
    void SetEnableBuiltinGlyphs(bool builtinGlyphs) noexcept;
    void SetEnableColorGlyphs(bool colorGlyphs) noexcept;
    void SetVariants(FontVariants variants) noexcept;

    const CSSLengthPercentage& GetCellWidth() const noexcept;
    const CSSLengthPercentage& GetCellHeight() const noexcept;
    bool GetEnableBuiltinGlyphs() const noexcept;
    bool GetEnableColorGlyphs() const noexcept;
    const FontVariants& GetVariants() const noexcept;
    float GetFontSize() const noexcept;
    til::size GetEngineSize() const noexcept;
    bool IsDefaultRasterFont() const noexcept;

private:
    til::size _coordSizeDesired;
    float _fontSize;
    CSSLengthPercentage _cellWidth;
    CSSLengthPercentage _cellHeight;
    bool _builtinGlyphs = false;
    bool _colorGlyphs = true;
    FontVariants _variants;
};
