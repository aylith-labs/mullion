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

        if (_pictureCancel.is_signaled())
        {
            return false;
        }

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
        job.forTerminal = true;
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

    ControlCore::PictureStop::PictureStop(const ControlCore& core) :
        _core{ core }
    {
        const auto guard = _core._pictureStopsLock.lock_exclusive();
        if (_core._pictureStops++ == 0)
        {
            _core._pictureCancel.SetEvent();
        }
    }

    ControlCore::PictureStop::~PictureStop()
    {
        const auto guard = _core._pictureStopsLock.lock_exclusive();
        if (--_core._pictureStops == 0)
        {
            _core._pictureCancel.ResetEvent();
        }
    }

    // While a picture is read, the lock is free in the middle of a sequence. Whoever writes to
    // the terminal, resets it, or asks it something in sequences has to do it between two of them.
    // For everything else the lock alone is enough: after the picture, the sequence looks at the
    // buffer, the page and the settings anew.
    std::unique_lock<til::recursive_ticket_lock> ControlCore::_lockBetweenWrites() const
    {
        auto lock = _terminal->LockForWriting();
        if (!_readingPicture)
        {
            return lock;
        }
        std::optional<PictureStop> stop;
        for (auto tries = 0; _readingPicture; ++tries)
        {
            lock.unlock();
            if (tries == 30)
            {
                // Then without the picture.
                stop.emplace(*this);
            }
            Sleep(10);
            lock.lock();
        }
        return lock;
    }
}
