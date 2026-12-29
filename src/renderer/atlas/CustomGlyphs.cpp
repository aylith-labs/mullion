// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "CustomGlyphs.h"

using namespace Microsoft::Console::Render;
using namespace Microsoft::Console::Render::Atlas;

using Layer = CustomGlyph::Layer;
using Paint = CustomGlyph::Paint;

static D2D1_MATRIX_3X2_F toD2D(const CustomGlyph::Matrix& m) noexcept
{
    return { m.a, m.b, m.c, m.d, m.e, m.f };
}

// The path of a layer, transformed. For a stroke this is the outline of what the pen covers.
static wil::com_ptr<ID2D1PathGeometry> createGeometry(ID2D1Factory* factory, const Layer& layer, const D2D1_MATRIX_3X2_F& transform)
{
    const auto isStroke = layer.kind == Layer::Kind::Stroke;
    // The pen is transformed together with the path, and not before.
    const auto matrix = isStroke ? D2D1::Matrix3x2F::Identity() : *D2D1::Matrix3x2F::ReinterpretBaseType(&transform);
    const auto point = [&](const CustomGlyph::Point& p) {
        return matrix.TransformPoint({ p.x, p.y });
    };

    wil::com_ptr<ID2D1PathGeometry> path;
    THROW_IF_FAILED(factory->CreatePathGeometry(path.addressof()));
    {
        wil::com_ptr<ID2D1GeometrySink> sink;
        THROW_IF_FAILED(path->Open(sink.addressof()));
        sink->SetFillMode(layer.evenOdd ? D2D1_FILL_MODE_ALTERNATE : D2D1_FILL_MODE_WINDING);

        auto open = false;
        const auto end = [&](const D2D1_FIGURE_END how) {
            if (std::exchange(open, false))
            {
                sink->EndFigure(how);
            }
        };
        for (const auto& [verb, points] : layer.path)
        {
            switch (verb)
            {
            case CustomGlyph::Verb::Move:
                end(D2D1_FIGURE_END_OPEN);
                sink->BeginFigure(point(points[0]), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
                break;
            case CustomGlyph::Verb::Line:
                sink->AddLine(point(points[0]));
                break;
            case CustomGlyph::Verb::Quadratic:
                sink->AddQuadraticBezier({ point(points[0]), point(points[1]) });
                break;
            case CustomGlyph::Verb::Cubic:
                sink->AddBezier({ point(points[0]), point(points[1]), point(points[2]) });
                break;
            case CustomGlyph::Verb::Close:
                end(D2D1_FIGURE_END_CLOSED);
                break;
            }
        }
        end(D2D1_FIGURE_END_OPEN);
        THROW_IF_FAILED(sink->Close());
    }
    if (!isStroke)
    {
        return path;
    }

    const auto cap = layer.cap == Layer::Cap::Butt   ? D2D1_CAP_STYLE_FLAT :
                     layer.cap == Layer::Cap::Square ? D2D1_CAP_STYLE_SQUARE :
                                                       D2D1_CAP_STYLE_ROUND;
    const auto join = layer.join == Layer::Join::Bevel ? D2D1_LINE_JOIN_BEVEL :
                      // Unlike plain "miter", this one is cut off entirely past the limit, as in SVG.
                      layer.join == Layer::Join::Miter ? D2D1_LINE_JOIN_MITER_OR_BEVEL :
                                                         D2D1_LINE_JOIN_ROUND;
    const D2D1_STROKE_STYLE_PROPERTIES properties{
        .startCap = cap,
        .endCap = cap,
        .dashCap = cap,
        .lineJoin = join,
        .miterLimit = layer.miterLimit,
        .dashStyle = D2D1_DASH_STYLE_SOLID,
    };
    wil::com_ptr<ID2D1StrokeStyle> style;
    THROW_IF_FAILED(factory->CreateStrokeStyle(&properties, nullptr, 0, style.addressof()));

    wil::com_ptr<ID2D1PathGeometry> outline;
    THROW_IF_FAILED(factory->CreatePathGeometry(outline.addressof()));
    wil::com_ptr<ID2D1GeometrySink> sink;
    THROW_IF_FAILED(outline->Open(sink.addressof()));
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    THROW_IF_FAILED(path->Widen(layer.strokeWidth, style.get(), &transform, 0.1f, sink.get()));
    THROW_IF_FAILED(sink->Close());
    return outline;
}

static wil::com_ptr<ID2D1Brush> createBrush(ID2D1DeviceContext* renderTarget, const Layer& layer, const D2D1_MATRIX_3X2_F& transform, const D2D1_RECT_F& rect, const D2D1_COLOR_F& foreground)
{
    const auto& paint = layer.paint;
    if (paint.kind == Paint::Kind::Solid)
    {
        const auto& c = paint.color;
        const auto color = c.foreground ? D2D1_COLOR_F{ foreground.r, foreground.g, foreground.b, c.alpha } : D2D1_COLOR_F{ c.r, c.g, c.b, c.alpha };
        wil::com_ptr<ID2D1SolidColorBrush> brush;
        THROW_IF_FAILED(renderTarget->CreateSolidColorBrush(&color, nullptr, brush.addressof()));
        return brush;
    }

    const auto width = static_cast<u32>(lrintf(rect.right - rect.left));
    const auto height = static_cast<u32>(lrintf(rect.bottom - rect.top));
    const auto m = *D2D1::Matrix3x2F::ReinterpretBaseType(&transform);
    const auto matrix = toD2D(paint.matrix);
    const auto full = *D2D1::Matrix3x2F::ReinterpretBaseType(&matrix) * m;
    const CustomGlyphGradient gradient{ paint, { full._11, full._12, full._21, full._22, full._31, full._32 }, { foreground.r, foreground.g, foreground.b } };

    // Where two colors meet, the edge would have steps with only one sample for each pixel.
    static constexpr std::array samples{ 0.25f, 0.75f };
    static constexpr auto scale = 255.0f / 4;

    Buffer<u32> pixels{ static_cast<size_t>(width) * height };
    auto pixel = pixels.begin();
    for (u32 y = 0; y < height; ++y)
    {
        for (u32 x = 0; x < width; ++x)
        {
            std::array<f32, 4> sum{};
            for (const auto dy : samples)
            {
                for (const auto dx : samples)
                {
                    const auto [r, g, b, a] = gradient.At(rect.left + static_cast<f32>(x) + dx, rect.top + static_cast<f32>(y) + dy);
                    sum[0] += b * a;
                    sum[1] += g * a;
                    sum[2] += r * a;
                    sum[3] += a;
                }
            }
            u32 value = 0;
            for (size_t i = 0; i < sum.size(); ++i)
            {
                value |= static_cast<u32>(std::clamp(sum[i] * scale + 0.5f, 0.0f, 255.0f)) << (i * 8);
            }
            *pixel++ = value;
        }
    }

    D2D1_BITMAP_PROPERTIES bitmapProperties{ .pixelFormat = { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED } };
    renderTarget->GetDpi(&bitmapProperties.dpiX, &bitmapProperties.dpiY);
    wil::com_ptr<ID2D1Bitmap> bitmap;
    THROW_IF_FAILED(renderTarget->CreateBitmap({ width, height }, pixels.data(), width * sizeof(u32), &bitmapProperties, bitmap.addressof()));

    const D2D1_BITMAP_BRUSH_PROPERTIES brushProperties{
        .extendModeX = D2D1_EXTEND_MODE_CLAMP,
        .extendModeY = D2D1_EXTEND_MODE_CLAMP,
        .interpolationMode = D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
    };
    const D2D1_BRUSH_PROPERTIES position{
        .opacity = 1,
        .transform = D2D1::Matrix3x2F::Translation(rect.left, rect.top),
    };
    wil::com_ptr<ID2D1BitmapBrush> brush;
    THROW_IF_FAILED(renderTarget->CreateBitmapBrush(bitmap.get(), &brushProperties, &position, brush.addressof()));
    return brush;
}

void Atlas::DrawCustomGlyph(ID2D1Factory* factory, ID2D1DeviceContext* renderTarget, const CustomGlyph& glyph, const D2D1_RECT_F& rect, const f32 baseline, const D2D1_COLOR_F& foreground)
{
    renderTarget->PushAxisAlignedClip(&rect, D2D1_ANTIALIAS_MODE_ALIASED);
    const auto popRect = wil::scope_exit([&]() noexcept {
        renderTarget->PopAxisAlignedClip();
    });

    auto clipped = 0;
    auto popClip = wil::scope_exit([&]() noexcept {
        if (clipped)
        {
            renderTarget->PopLayer();
        }
    });

    const auto place = toD2D(glyph.Place(rect.right - rect.left, rect.bottom - rect.top, baseline));
    const auto toRect = *D2D1::Matrix3x2F::ReinterpretBaseType(&place) * D2D1::Matrix3x2F::Translation(rect.left, rect.top);

    for (const auto& layer : glyph.layers)
    {
        const auto matrix = toD2D(layer.matrix);
        const auto transform = *D2D1::Matrix3x2F::ReinterpretBaseType(&matrix) * toRect;
        const auto geometry = createGeometry(factory, layer, transform);

        if (layer.kind == Layer::Kind::Clip)
        {
            const D2D1_LAYER_PARAMETERS parameters{
                .contentBounds = rect,
                .geometricMask = geometry.get(),
                .maskAntialiasMode = D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                .maskTransform = D2D1::Matrix3x2F::Identity(),
                .opacity = 1,
                .layerOptions = D2D1_LAYER_OPTIONS_NONE,
            };
            static_cast<ID2D1RenderTarget*>(renderTarget)->PushLayer(&parameters, nullptr);
            clipped = layer.clipped;
            continue;
        }

        const auto brush = createBrush(renderTarget, layer, transform, rect, foreground);
        renderTarget->FillGeometry(geometry.get(), brush.get());

        if (clipped && --clipped == 0)
        {
            renderTarget->PopLayer();
        }
    }
}
