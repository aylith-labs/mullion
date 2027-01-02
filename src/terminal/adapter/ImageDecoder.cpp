// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"

#include "ImageDecoder.hpp"
#include "ITerminalApi.hpp"

#include <wincodec.h>

using namespace Microsoft::Console::VirtualTerminal;
using namespace Microsoft::Console::VirtualTerminal::ImageDecoder;

namespace
{
    // Reads the dimensions from the header chunk, which must come first in a PNG.
    bool readPngSize(const std::span<const uint8_t> data, til::size& size) noexcept
    {
        static constexpr uint8_t header[]{ 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };
        if (data.size() < 24 || memcmp(data.data(), &header[0], sizeof(header)) != 0)
        {
            return false;
        }
        const auto readU32 = [&](const size_t offset) {
            return (uint32_t{ til::at(data, offset) } << 24) | (uint32_t{ til::at(data, offset + 1) } << 16) | (uint32_t{ til::at(data, offset + 2) } << 8) | til::at(data, offset + 3);
        };
        const auto width = readU32(16);
        const auto height = readU32(20);
        if (width == 0 || height == 0 || width > MaxDimension || height > MaxDimension)
        {
            return false;
        }
        size = { gsl::narrow_cast<til::CoordType>(width), gsl::narrow_cast<til::CoordType>(height) };
        return true;
    }

    bool startsWith(const std::span<const uint8_t> data, const std::string_view magic) noexcept
    {
        return data.size() >= magic.size() && memcmp(data.data(), magic.data(), magic.size()) == 0;
    }

    const GUID* formatOf(const std::span<const uint8_t> data, const Formats formats) noexcept
    {
        if (formats == Formats::Png || startsWith(data, "\x89PNG"))
        {
            return &GUID_ContainerFormatPng;
        }
        if (startsWith(data, "\xff\xd8\xff"))
        {
            return &GUID_ContainerFormatJpeg;
        }
        if (startsWith(data, "GIF8"))
        {
            return &GUID_ContainerFormatGif;
        }
        if (startsWith(data, "BM"))
        {
            return &GUID_ContainerFormatBmp;
        }
        return nullptr;
    }

    // A photo says in its metadata which side of it is up.
    WICBitmapTransformOptions orientationOf(IWICBitmapFrameDecode* const frame)
    {
        wil::com_ptr<IWICMetadataQueryReader> reader;
        PROPVARIANT value;
        PropVariantInit(&value);
        const auto clear = wil::scope_exit([&]() noexcept { LOG_IF_FAILED(PropVariantClear(&value)); });
        if (FAILED(frame->GetMetadataQueryReader(reader.addressof())) ||
            FAILED(reader->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) ||
            value.vt != VT_UI2)
        {
            return WICBitmapTransformRotate0;
        }
        switch (value.uiVal)
        {
        case 2:
            return WICBitmapTransformFlipHorizontal;
        case 3:
            return WICBitmapTransformRotate180;
        case 4:
            return WICBitmapTransformFlipVertical;
        case 6:
            return WICBitmapTransformRotate90;
        case 8:
            return WICBitmapTransformRotate270;
        default:
            return WICBitmapTransformRotate0;
        }
    }

    bool decodeWithWic(const std::span<const uint8_t> data, const GUID& format, const bool dimensionsOnly, GraphicsImage& image)
    {
        // WIC requires COM. If the thread is already initialized in a different
        // apartment, that's fine too, since the factory is free threaded.
        const auto hrInit = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        auto uninitialize = wil::scope_exit([&]() noexcept {
            if (SUCCEEDED(hrInit))
            {
                CoUninitialize();
            }
        });

        const auto factory = wil::CoCreateInstanceNoThrow<IWICImagingFactory>(CLSID_WICImagingFactory);
        if (!factory)
        {
            return false;
        }
        wil::com_ptr<IWICStream> stream;
        if (FAILED(factory->CreateStream(stream.addressof())) ||
            FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data.data()), gsl::narrow_cast<DWORD>(data.size()))))
        {
            return false;
        }
        wil::com_ptr<IWICBitmapDecoder> decoder;
        if (FAILED(factory->CreateDecoder(format, nullptr, decoder.addressof())) ||
            FAILED(decoder->Initialize(stream.get(), WICDecodeMetadataCacheOnDemand)))
        {
            return false;
        }
        wil::com_ptr<IWICBitmapFrameDecode> frame;
        UINT width = 0;
        UINT height = 0;
        if (FAILED(decoder->GetFrame(0, frame.addressof())) || FAILED(frame->GetSize(&width, &height)))
        {
            return false;
        }
        if (width == 0 || height == 0 || width > MaxDimension || height > MaxDimension)
        {
            return false;
        }

        const auto orientation = format == GUID_ContainerFormatJpeg ? orientationOf(frame.get()) : WICBitmapTransformRotate0;
        const auto sideways = orientation == WICBitmapTransformRotate90 || orientation == WICBitmapTransformRotate270;
        const auto finalWidth = sideways ? height : width;
        const auto finalHeight = sideways ? width : height;
        image.size = { gsl::narrow_cast<til::CoordType>(finalWidth), gsl::narrow_cast<til::CoordType>(finalHeight) };
        if (dimensionsOnly)
        {
            return true;
        }

        wil::com_ptr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(converter.addressof())) ||
            FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        {
            return false;
        }
        wil::com_ptr<IWICBitmapSource> source{ converter };
        if (orientation != WICBitmapTransformRotate0)
        {
            // Turning asks for the pixels column by column, which takes forever
            // unless they are all there.
            wil::com_ptr<IWICBitmap> bitmap;
            wil::com_ptr<IWICBitmapFlipRotator> rotator;
            if (FAILED(factory->CreateBitmapFromSource(converter.get(), WICBitmapCacheOnLoad, bitmap.addressof())) ||
                FAILED(factory->CreateBitmapFlipRotator(rotator.addressof())) ||
                FAILED(rotator->Initialize(bitmap.get(), orientation)))
            {
                return false;
            }
            source = rotator;
        }
        image.pixels.resize(static_cast<size_t>(finalWidth) * finalHeight);
#pragma warning(suppress : 26490) // Don't use reinterpret_cast (type.1).
        return SUCCEEDED(source->CopyPixels(nullptr, finalWidth * 4, gsl::narrow_cast<UINT>(image.pixels.size() * 4), reinterpret_cast<BYTE*>(image.pixels.data())));
    }
}

bool ImageDecoder::Decode(const std::span<const uint8_t> data, const Formats formats, const bool dimensionsOnly, GraphicsImage& image)
{
    const auto format = formatOf(data, formats);
    if (!format || data.size() > MaxDataSize)
    {
        return false;
    }
    if (dimensionsOnly && *format == GUID_ContainerFormatPng)
    {
        return readPngSize(data, image.size);
    }
    return decodeWithWic(data, *format, dimensionsOnly, image);
}

bool ImageDecoder::Decode(ITerminalApi& api, const std::span<const uint8_t> data, const Formats formats, const bool dimensionsOnly, GraphicsImage& image)
{
    if (!dimensionsOnly)
    {
        if (!formatOf(data, formats) || data.size() > MaxDataSize)
        {
            return false;
        }
        if (const auto read = api.ReadPicture(data, formats == Formats::Png, image))
        {
            return *read && image.size.width <= MaxDimension && image.size.height <= MaxDimension;
        }
    }
    return Decode(data, formats, dimensionsOnly, image);
}

int ImageDecoder::Base64Value(const wchar_t ch) noexcept
{
    if (ch >= L'A' && ch <= L'Z')
    {
        return ch - L'A';
    }
    if (ch >= L'a' && ch <= L'z')
    {
        return ch - L'a' + 26;
    }
    if (ch >= L'0' && ch <= L'9')
    {
        return ch - L'0' + 52;
    }
    if (ch == L'+')
    {
        return 62;
    }
    if (ch == L'/')
    {
        return 63;
    }
    return -1;
}

bool ImageDecoder::Base64::Decode(const std::wstring_view text, std::vector<uint8_t>& data)
{
    if (text.size() / 4 * 3 > MaxDataSize - std::min(data.size(), MaxDataSize))
    {
        return false;
    }
    for (const auto ch : text)
    {
        if (ch == L'=')
        {
            // The end of something that was encoded by itself.
            _bits = 0;
            continue;
        }
        const auto value = Base64Value(ch);
        if (value < 0)
        {
            continue;
        }
        _accumulator = (_accumulator << 6) | gsl::narrow_cast<uint32_t>(value);
        _bits += 6;
        if (_bits >= 8)
        {
            _bits -= 8;
            data.push_back(gsl::narrow_cast<uint8_t>((_accumulator >> _bits) & 0xff));
        }
    }
    return true;
}
