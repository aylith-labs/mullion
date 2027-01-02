// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Pictures and PDF pages, as premultiplied BGRA pixels.

#include <windows.h>

#include <shcore.h>
#include <shlwapi.h>
#include <wincodec.h>

#include <wil/resource.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cmath>
#include <string_view>

#include "Items.h"

using namespace Mullion::Reader;
using winrt::check_hresult;
using winrt::com_ptr;

namespace
{
    bool startsWith(const Input data, const std::string_view magic) noexcept
    {
        return data.size() >= magic.size() && memcmp(data.data(), magic.data(), magic.size()) == 0;
    }

    // Of the formats that a program may send to a terminal.
    const GUID* formatOf(const Input data, const uint32_t flags) noexcept
    {
        if ((flags & Flags::OnlyPng) || startsWith(data, "\x89PNG"))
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
        com_ptr<IWICMetadataQueryReader> reader;
        PROPVARIANT value;
        PropVariantInit(&value);
        const auto clear = wil::scope_exit([&]() noexcept { PropVariantClear(&value); });
        if (FAILED(frame->GetMetadataQueryReader(reader.put())) ||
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

    com_ptr<IWICBitmapFrameDecode> frameAt(IWICBitmapDecoder* const decoder, const UINT index)
    {
        com_ptr<IWICBitmapFrameDecode> frame;
        check_hresult(decoder->GetFrame(index, frame.put()));
        return frame;
    }

    // An icon file has the same picture in several sizes: the smallest that is large enough.
    com_ptr<IWICBitmapFrameDecode> bestIcon(IWICBitmapDecoder* const decoder, const UINT count, const uint32_t wanted)
    {
        com_ptr<IWICBitmapFrameDecode> best;
        UINT bestHeight = 0;
        for (UINT i = 0; i < std::min(count, 64u); ++i)
        {
            const auto frame = frameAt(decoder, i);
            UINT width = 0;
            UINT height = 0;
            check_hresult(frame->GetSize(&width, &height));
            const auto better = !best || (bestHeight < wanted || !wanted ? height > bestHeight : height >= wanted && height < bestHeight);
            if (better)
            {
                best = frame;
                bestHeight = height;
            }
        }
        return best;
    }

    void copyPixels(IWICBitmapSource* const source, const uint32_t width, const std::span<std::byte> to)
    {
        check_hresult(source->CopyPixels(nullptr, width * 4, static_cast<UINT>(to.size()), reinterpret_cast<BYTE*>(to.data())));
    }

    // What BitmapImage will play later. It reads the frames when it shows them, and by then
    // it is too late to find that one of them can't be read.
    void readEveryFrame(IWICBitmapDecoder* const decoder, const UINT count)
    {
        std::vector<std::byte> row;
        for (UINT i = 0; i < count; ++i)
        {
            const auto frame = frameAt(decoder, i);
            UINT width = 0;
            UINT height = 0;
            check_hresult(frame->GetSize(&width, &height));
            check_hresult(width && width <= MaxDimension ? S_OK : E_BOUNDS);
            // Wide enough for every format.
            row.resize(size_t{ width } * 16);
            for (UINT y = 0; y < height; ++y)
            {
                const WICRect rect{ 0, static_cast<INT>(y), static_cast<INT>(width), 1 };
                check_hresult(frame->CopyPixels(&rect, static_cast<UINT>(row.size()), static_cast<UINT>(row.size()), reinterpret_cast<BYTE*>(row.data())));
            }
        }
    }

    Result readPicture(const Request& request, IStream* const stream, const GUID* const format)
    {
        const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
        com_ptr<IWICBitmapDecoder> decoder;
        if (format)
        {
            check_hresult(factory->CreateDecoder(*format, nullptr, decoder.put()));
            check_hresult(decoder->Initialize(stream, WICDecodeMetadataCacheOnDemand));
        }
        else
        {
            check_hresult(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()));
        }
        GUID container{};
        check_hresult(decoder->GetContainerFormat(&container));
        UINT count = 0;
        check_hresult(decoder->GetFrameCount(&count));

        const auto frame = container == GUID_ContainerFormatIco ? bestIcon(decoder.get(), count, request.maxHeight) : frameAt(decoder.get(), 0);
        winrt::check_pointer(frame.get());
        UINT width = 0;
        UINT height = 0;
        check_hresult(frame->GetSize(&width, &height));
        Result result;
        if (width == 0 || height == 0)
        {
            result.reply.status = Status::Unreadable;
            return result;
        }
        if (width > INT32_MAX || height > INT32_MAX || (request.maxPixels && uint64_t{ width } * height > request.maxPixels))
        {
            result.reply.status = Status::TooLarge;
            return result;
        }

        const auto orientation = container == GUID_ContainerFormatJpeg ? orientationOf(frame.get()) : WICBitmapTransformRotate0;
        const auto sideways = orientation == WICBitmapTransformRotate90 || orientation == WICBitmapTransformRotate270;
        result.reply.fullWidth = sideways ? height : width;
        result.reply.fullHeight = sideways ? width : height;
        const auto size = Fit(result.reply.fullWidth, result.reply.fullHeight, request.maxWidth, request.maxHeight);
        result.reply.width = size.width;
        result.reply.height = size.height;
        result.reply.bytes = uint64_t{ size.width } * size.height * 4;
        // Only a GIF is played.
        result.reply.count = container == GUID_ContainerFormatGif ? count : 1;

        if ((request.flags & Flags::EveryFrame) && result.reply.count > 1)
        {
            readEveryFrame(decoder.get(), count);
        }

        com_ptr<IWICBitmapSource> source;
        check_hresult(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, frame.get(), source.put()));
        if (size.width != result.reply.fullWidth || size.height != result.reply.fullHeight)
        {
            com_ptr<IWICBitmapScaler> scaler;
            check_hresult(factory->CreateBitmapScaler(scaler.put()));
            check_hresult(scaler->Initialize(source.get(), sideways ? size.height : size.width, sideways ? size.width : size.height, WICBitmapInterpolationModeFant));
            source = scaler;
        }
        if (orientation != WICBitmapTransformRotate0)
        {
            // Turning asks for the pixels column by column, which takes forever
            // unless they are all there.
            com_ptr<IWICBitmap> bitmap;
            com_ptr<IWICBitmapFlipRotator> rotator;
            check_hresult(factory->CreateBitmapFromSource(source.get(), WICBitmapCacheOnLoad, bitmap.put()));
            check_hresult(factory->CreateBitmapFlipRotator(rotator.put()));
            check_hresult(rotator->Initialize(bitmap.get(), orientation));
            source = rotator;
        }
        if (request.flags & Flags::Straight)
        {
            com_ptr<IWICBitmapSource> straight;
            check_hresult(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, source.get(), straight.put()));
            source = straight;
        }
        result.write = [source, decoder, width = size.width](const std::span<std::byte> to) {
            copyPixels(source.get(), width, to);
        };
        return result;
    }
}

Result Mullion::Reader::ReadPicture(const Request& request, const Input input)
{
    const auto limited = (request.flags & (Flags::OnlyPng | Flags::OnlyCommon)) != 0;
    const auto format = limited ? formatOf(input, request.flags) : nullptr;
    if (input.empty() || (limited && !format))
    {
        return { .reply{ .status = Status::Unreadable } };
    }
    const auto factory = winrt::create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);
    com_ptr<IWICStream> stream;
    check_hresult(factory->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<std::byte*>(input.data())), static_cast<DWORD>(input.size())));
    return readPicture(request, stream.get(), format);
}

Result Mullion::Reader::ReadPdfPage(const Request& request, const Input input)
{
    namespace Streams = winrt::Windows::Storage::Streams;
    namespace Pdf = winrt::Windows::Data::Pdf;

    com_ptr<IStream> memory;
    memory.attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(input.data()), static_cast<UINT>(input.size())));
    winrt::check_pointer(memory.get());
    Streams::IRandomAccessStream stream{ nullptr };
    check_hresult(CreateRandomAccessStreamOverStream(memory.get(), BSOS_DEFAULT, winrt::guid_of<Streams::IRandomAccessStream>(), winrt::put_abi(stream)));

    const auto document = Pdf::PdfDocument::LoadFromStreamAsync(stream).get();
    const auto pages = document.PageCount();
    if (request.flags & Flags::CountOnly)
    {
        return { .reply{ .count = pages } };
    }

    const auto page = document.GetPage(request.page);
    const auto size = page.Size();
    if (!(size.Width > 0) || !(size.Height > 0) || size.Height / size.Width > 16)
    {
        throw winrt::hresult_error(E_FAIL, L"Page dimensions exceed the preview limit.");
    }
    // A little less than the limit, since the height is rounded up.
    const auto most = std::sqrt(0.99 * static_cast<double>(request.maxPixels ? request.maxPixels : 16000000) * size.Width / size.Height);
    Pdf::PdfPageRenderOptions options;
    options.DestinationWidth(std::clamp(static_cast<uint32_t>(std::min(most, 16384.0)), 1u, request.maxWidth ? request.maxWidth : MaxDimension));
    options.BitmapEncoderId(winrt::Windows::Graphics::Imaging::BitmapEncoder::BmpEncoderId());
    const Streams::InMemoryRandomAccessStream drawn;
    page.RenderToStreamAsync(drawn, options).get();
    drawn.Seek(0);

    com_ptr<IStream> bitmap;
    check_hresult(CreateStreamOverRandomAccessStream(winrt::get_unknown(drawn), __uuidof(IStream), bitmap.put_void()));
    auto asPicture = request;
    asPicture.flags = 0;
    auto result = readPicture(asPicture, bitmap.get(), &GUID_ContainerFormatBmp);
    result.reply.count = pages;
    return result;
}
