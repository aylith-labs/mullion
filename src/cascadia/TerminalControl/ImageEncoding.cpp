// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ImageEncoding.h"

#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")

using namespace Microsoft::Terminal;

namespace
{
    // Below this, text in a screenshot is too small to be recognized well.
    constexpr til::CoordType SmallDimension = 1600;

    winrt::com_ptr<IWICImagingFactory> _createFactory()
    {
        return winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory, CLSCTX_INPROC_SERVER);
    }

    winrt::com_ptr<IWICBitmap> _createBitmap(IWICImagingFactory* factory, const GraphicsImage& image)
    {
        const auto width = gsl::narrow<UINT>(image.size.width);
        const auto height = gsl::narrow<UINT>(image.size.height);
        winrt::com_ptr<IWICBitmap> bitmap;
        THROW_IF_FAILED(factory->CreateBitmapFromMemory(width,
                                                        height,
                                                        GUID_WICPixelFormat32bppPBGRA,
                                                        gsl::narrow<UINT>(width * sizeof(uint32_t)),
                                                        gsl::narrow<UINT>(image.ByteSize()),
                                                        reinterpret_cast<BYTE*>(const_cast<uint32_t*>(image.pixels.data())),
                                                        bitmap.put()));
        return bitmap;
    }

    // Puts a premultiplied pixel on white or black.
    constexpr uint32_t _flatten(const uint32_t pixel, const uint32_t background) noexcept
    {
        const auto missing = 255 - (pixel >> 24);
        const auto channel = [&](const int shift) {
            return std::min(255u, ((pixel >> shift) & 0xff) + missing * background / 255) << shift;
        };
        return 0xff000000 | channel(16) | channel(8) | channel(0);
    }
}

std::string ImageEncoding::ToPng(const GraphicsImage& image)
{
    const auto factory = _createFactory();
    const auto bitmap = _createBitmap(factory.get(), image);

    // PNG files store pixels that aren't premultiplied.
    winrt::com_ptr<IWICBitmapSource> source;
    THROW_IF_FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, bitmap.get(), source.put()));

    winrt::com_ptr<IStream> stream;
    THROW_IF_FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()));

    winrt::com_ptr<IWICBitmapEncoder> encoder;
    THROW_IF_FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
    THROW_IF_FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));

    winrt::com_ptr<IWICBitmapFrameEncode> frame;
    THROW_IF_FAILED(encoder->CreateNewFrame(frame.put(), nullptr));
    THROW_IF_FAILED(frame->Initialize(nullptr));
    THROW_IF_FAILED(frame->SetSize(gsl::narrow<UINT>(image.size.width), gsl::narrow<UINT>(image.size.height)));
    auto format = GUID_WICPixelFormat32bppBGRA;
    THROW_IF_FAILED(frame->SetPixelFormat(&format));
    THROW_IF_FAILED(frame->WriteSource(source.get(), nullptr));
    THROW_IF_FAILED(frame->Commit());
    THROW_IF_FAILED(encoder->Commit());

    // The memory block may be larger than what was written to it.
    STATSTG stat{};
    THROW_IF_FAILED(stream->Stat(&stat, STATFLAG_NONAME));
    HGLOBAL global{};
    THROW_IF_FAILED(GetHGlobalFromStream(stream.get(), &global));
    const auto data = static_cast<const char*>(GlobalLock(global));
    THROW_LAST_ERROR_IF_NULL(data);
    const auto unlock = wil::scope_exit([&]() { GlobalUnlock(global); });
    return { data, gsl::narrow<size_t>(stat.cbSize.QuadPart) };
}

std::string ImageEncoding::ToDib(const GraphicsImage& image)
{
    const auto width = gsl::narrow<size_t>(image.size.width);
    const auto height = gsl::narrow<size_t>(image.size.height);

    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = image.size.width;
    header.biHeight = image.size.height; // positive: the bottom line comes first
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    header.biSizeImage = gsl::narrow<DWORD>(image.ByteSize());

    std::string dib;
    dib.resize(sizeof(header) + image.ByteSize());
    memcpy(dib.data(), &header, sizeof(header));

    std::vector<uint32_t> line(width);
    for (size_t y = 0; y < height; ++y)
    {
        const auto source = std::span{ image.pixels }.subspan((height - 1 - y) * width, width);
        std::ranges::transform(source, line.begin(), [](const uint32_t pixel) { return _flatten(pixel, 255); });
        memcpy(dib.data() + sizeof(header) + y * width * sizeof(uint32_t), line.data(), width * sizeof(uint32_t));
    }
    return dib;
}

std::shared_ptr<const GraphicsImage> ImageEncoding::Resize(const std::shared_ptr<const GraphicsImage>& image, const til::size size)
{
    if (image->size == size)
    {
        return image;
    }

    const auto factory = _createFactory();
    const auto bitmap = _createBitmap(factory.get(), *image);
    winrt::com_ptr<IWICBitmapScaler> scaler;
    THROW_IF_FAILED(factory->CreateBitmapScaler(scaler.put()));
    THROW_IF_FAILED(scaler->Initialize(bitmap.get(), gsl::narrow<UINT>(size.width), gsl::narrow<UINT>(size.height), WICBitmapInterpolationModeFant));

    auto resized = std::make_shared<GraphicsImage>();
    resized->size = size;
    resized->revision = GraphicsImage::NextRevision();
    resized->pixels.resize(gsl::narrow<size_t>(size.width) * size.height);
    THROW_IF_FAILED(scaler->CopyPixels(nullptr,
                                       gsl::narrow<UINT>(size.width * sizeof(uint32_t)),
                                       gsl::narrow<UINT>(resized->ByteSize()),
                                       reinterpret_cast<BYTE*>(resized->pixels.data())));
    return resized;
}

std::shared_ptr<const GraphicsImage> ImageEncoding::PrepareForReading(const std::shared_ptr<const GraphicsImage>& image, const til::CoordType maxDimension)
{
    const auto longest = std::max(image->size.width, image->size.height);
    auto size = image->size;
    if (longest > maxDimension)
    {
        size.width = std::max(1, gsl::narrow_cast<til::CoordType>(int64_t{ size.width } * maxDimension / longest));
        size.height = std::max(1, gsl::narrow_cast<til::CoordType>(int64_t{ size.height } * maxDimension / longest));
    }
    else if (longest <= SmallDimension && longest * 2 <= maxDimension)
    {
        size = { size.width * 2, size.height * 2 };
    }
    const auto resized = Resize(image, size);

    // How bright the visible pixels are, on average.
    uint64_t brightness = 0;
    uint64_t visible = 0;
    for (const auto pixel : resized->pixels)
    {
        brightness += ((pixel >> 16) & 0xff) * 2 + ((pixel >> 8) & 0xff) * 5 + (pixel & 0xff);
        visible += pixel >> 24;
    }
    if (visible == uint64_t{ 255 } * resized->pixels.size())
    {
        return resized;
    }

    const uint32_t background = brightness > visible * 4 ? 0 : 255;
    auto flat = std::make_shared<GraphicsImage>();
    flat->size = resized->size;
    flat->revision = GraphicsImage::NextRevision();
    flat->pixels.resize(resized->pixels.size());
    std::ranges::transform(resized->pixels, flat->pixels.begin(), [&](const uint32_t pixel) { return _flatten(pixel, background); });
    return flat;
}
