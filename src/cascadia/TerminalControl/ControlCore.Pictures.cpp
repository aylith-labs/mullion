// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The pictures that programs send to the terminal. Another program reads them, see
// Reader/ReaderProtocol.h: they can come from anywhere, and every shell is in here.

#include "pch.h"
#include "ControlCore.h"

#include "../Reader/Reader.h"
#include "../../buffer/out/GraphicsImage.hpp"
#include "../../terminal/adapter/ImageDecoder.hpp"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    namespace ImageDecoder = ::Microsoft::Console::VirtualTerminal::ImageDecoder;

    bool ControlCore::_readPicture(const std::span<const uint8_t> data, const bool onlyPng, GraphicsImage& image)
    {
        namespace Reader = ::Mullion::Reader;

        // The same as for a MIDI note: the UI thread might want the lock, and would wait for
        // as long as the picture takes.
        _readingPicture = true;
        const auto read = wil::scope_exit([&]() noexcept { _readingPicture = false; });
        const auto suspension = _terminal->SuspendLock();

        Reader::Job job{ .op = Reader::Op::Picture };
        job.flags = onlyPng ? Reader::Flags::OnlyPng : Reader::Flags::OnlyCommon;
        job.bytes = std::as_bytes(data);
        job.maxPixels = ImageDecoder::MaxDimension * ImageDecoder::MaxDimension;
        job.cancel = _pictureCancel.get();
        job.place = [&](const Reader::Reply& reply) -> std::byte* {
            if (reply.width > ImageDecoder::MaxDimension || reply.height > ImageDecoder::MaxDimension)
            {
                return nullptr;
            }
            image.size = { gsl::narrow_cast<til::CoordType>(reply.width), gsl::narrow_cast<til::CoordType>(reply.height) };
            image.pixels.resize(size_t{ reply.width } * reply.height);
            return reinterpret_cast<std::byte*>(image.pixels.data());
        };
        return Reader::Shared().Run(job).outcome == Reader::Outcome::Ok;
    }

    // Anything but the connection that writes to the terminal has to do it between two
    // sequences. While a picture is read, the lock is free in the middle of one.
    std::unique_lock<til::recursive_ticket_lock> ControlCore::_lockBetweenWrites() const
    {
        auto lock = _terminal->LockForWriting();
        if (!_readingPicture)
        {
            return lock;
        }
        for (auto tries = 0; _readingPicture; ++tries)
        {
            lock.unlock();
            if (tries == 30)
            {
                // Then without the picture.
                _pictureCancel.SetEvent();
            }
            Sleep(10);
            lock.lock();
        }
        _pictureCancel.ResetEvent();
        return lock;
    }
}
