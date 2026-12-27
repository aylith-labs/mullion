// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// A number in a red circle, for the taskbar button and the notification area icon.

#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace CountBadge
{
    // - size: the width and height of the icon in pixels.
    // - base: an icon to put the badge on, in its lower right corner. Without
    //   one the badge fills the whole icon.
    // Returns an empty icon when Windows is out of resources. The caller then
    // shows what it showed before.
    inline wil::unique_hicon Create(const uint32_t count, const int size, const HICON base = nullptr)
    {
        if (count == 0 || size <= 0)
        {
            return {};
        }

        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = size;
        info.bmiHeader.biHeight = -size; // top-down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        void* colorBits = nullptr;
        void* textBits = nullptr;
        const wil::unique_hbitmap color{ CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &colorBits, nullptr, 0) };
        const wil::unique_hbitmap text{ CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &textBits, nullptr, 0) };
        const wil::unique_hdc dc{ CreateCompatibleDC(nullptr) };
        if (!color || !text || !dc)
        {
            return {};
        }
        const auto pixelCount = gsl::narrow_cast<size_t>(size) * size;
        std::fill_n(static_cast<uint32_t*>(colorBits), pixelCount, 0u);
        std::fill_n(static_cast<uint32_t*>(textBits), pixelCount, 0u);

        if (base)
        {
            const auto previous = wil::SelectObject(dc.get(), color.get());
            DrawIconEx(dc.get(), 0, 0, base, size, size, 0, nullptr, DI_NORMAL);
        }

        // On top of another icon the badge leaves enough of it to recognize.
        const auto diameter = base ? std::max(size * 5 / 8, 10) : size;
        const RECT badge{ size - diameter, size - diameter, size, size };
        {
            // White on black, so that each pixel says how much of it the text covers.
            const auto previousBitmap = wil::SelectObject(dc.get(), text.get());
            LOGFONTW font{};
            font.lfHeight = -(count > 9 ? diameter * 5 / 8 : diameter * 3 / 4);
            font.lfWeight = FW_BOLD;
            font.lfQuality = ANTIALIASED_QUALITY;
            wcscpy_s(font.lfFaceName, L"Segoe UI");
            const wil::unique_hfont face{ CreateFontIndirectW(&font) };
            const auto previousFont = wil::SelectObject(dc.get(), face.get());
            SetTextColor(dc.get(), RGB(255, 255, 255));
            SetBkMode(dc.get(), TRANSPARENT);
            const auto label = count > 9 ? std::wstring{ L"9+" } : std::to_wstring(count);
            auto rect = badge;
            DrawTextW(dc.get(), label.c_str(), gsl::narrow_cast<int>(label.size()), &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP | DT_NOPREFIX);
        }
        GdiFlush();

        static constexpr float red = 196.f, green = 43.f, blue = 28.f; // the red of Windows' own badges
        const auto radius = static_cast<float>(diameter) / 2.f;
        const auto center = static_cast<float>(size) - radius;
        for (auto y = badge.top; y < badge.bottom; ++y)
        {
            for (auto x = badge.left; x < badge.right; ++x)
            {
                const auto distance = std::hypot(static_cast<float>(x) + .5f - center, static_cast<float>(y) + .5f - center);
                const auto cover = std::clamp(radius - distance + .5f, 0.f, 1.f);
                if (cover <= 0.f)
                {
                    continue;
                }
                const auto index = gsl::narrow_cast<size_t>(y) * size + x;
                auto& pixel = static_cast<uint32_t*>(colorBits)[index];
                const auto ink = static_cast<float>(static_cast<uint32_t*>(textBits)[index] & 0xFF) / 255.f;

                // An icon's colors are not multiplied with its alpha.
                const auto under = static_cast<float>(pixel >> 24) / 255.f * (1.f - cover);
                const auto alpha = cover + under;
                const auto mix = [&](const float badgeColor, const int shift) {
                    const auto top = badgeColor + (255.f - badgeColor) * ink;
                    const auto bottom = static_cast<float>((pixel >> shift) & 0xFF);
                    return static_cast<uint32_t>(std::lround((top * cover + bottom * under) / alpha)) << shift;
                };
                pixel = static_cast<uint32_t>(std::lround(alpha * 255.f)) << 24 | mix(red, 16) | mix(green, 8) | mix(blue, 0);
            }
        }

        // With 32-bit colors the alpha channel decides what shows, and an all-zero mask stays out of its way.
        const std::vector<BYTE> maskBits(gsl::narrow_cast<size_t>((size + 15) / 16 * 2) * size, BYTE{ 0 });
        const wil::unique_hbitmap mask{ CreateBitmap(size, size, 1, 1, maskBits.data()) };
        if (!mask)
        {
            return {};
        }
        ICONINFO iconInfo{};
        iconInfo.fIcon = TRUE;
        iconInfo.hbmMask = mask.get();
        iconInfo.hbmColor = color.get();
        return wil::unique_hicon{ CreateIconIndirect(&iconInfo) };
    }
}
