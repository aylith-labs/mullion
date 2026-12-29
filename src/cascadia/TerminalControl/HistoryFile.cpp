// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "HistoryFile.h"

#include <array>

#include <til/unicode.h>

#define ZLIB_CONST
#include <zlib.h>

using namespace Microsoft::Terminal;

namespace
{
    constexpr size_t chunkSize = 64 * 1024;
    // 15 is the biggest window there is, and 16 more stand for gzip instead of zlib.
    constexpr int gzipWindowBits = 15 + 16;

    size_t readChunk(const HANDLE file, void* const buffer, const size_t size)
    {
        DWORD read = 0;
        THROW_IF_WIN32_BOOL_FALSE(ReadFile(file, buffer, gsl::narrow_cast<DWORD>(size), &read, nullptr));
        return read;
    }

    void readCompressed(const HANDLE file, const std::string_view start, const std::function<void(std::wstring_view)>& callback)
    {
        z_stream stream{};
        THROW_HR_IF(E_OUTOFMEMORY, inflateInit2(&stream, gzipWindowBits) != Z_OK);
        const auto end = wil::scope_exit([&]() noexcept { inflateEnd(&stream); });

        std::string in(chunkSize, '\0');
        std::string out(chunkSize, '\0');
        std::wstring text;
        til::u8state state;

        std::copy(start.begin(), start.end(), in.begin());
        auto available = start.size();

        for (auto result = Z_OK; available != 0 && result != Z_STREAM_END;)
        {
            stream.next_in = reinterpret_cast<Bytef*>(in.data());
            stream.avail_in = gsl::narrow_cast<uInt>(available);
            // There can be more output waiting even though all of the input is gone.
            do
            {
                stream.next_out = reinterpret_cast<Bytef*>(out.data());
                stream.avail_out = gsl::narrow_cast<uInt>(out.size());
                result = inflate(&stream, Z_NO_FLUSH);
                if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR)
                {
                    LOG_HR_MSG(HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT), "inflate: %d", result);
                    return;
                }

                const std::string_view decoded{ out.data(), out.size() - stream.avail_out };
                if (!decoded.empty())
                {
                    THROW_IF_FAILED(til::u8u16(decoded, text, state));
                    callback(text);
                }
            } while (stream.avail_out == 0 && result != Z_STREAM_END);

            available = readChunk(file, in.data(), in.size());
        }
    }
}

HistoryFile::Writer::Writer(const HANDLE file, const bool compressed) :
    _file{ file }
{
    if (compressed)
    {
        auto stream = std::make_unique<z_stream>();
        // The fastest level. The others make text not much smaller, but take several times as long.
        THROW_HR_IF(E_OUTOFMEMORY, deflateInit2(stream.get(), Z_BEST_SPEED, Z_DEFLATED, gzipWindowBits, 9, Z_DEFAULT_STRATEGY) != Z_OK);
        _stream = std::move(stream);
    }
    else
    {
        static constexpr auto bom = L'\uFEFF';
        _write(&bom, sizeof(bom));
    }
}

HistoryFile::Writer::~Writer()
{
    if (_stream)
    {
        deflateEnd(_stream.get());
    }
}

void HistoryFile::Writer::Write(const std::wstring_view text)
{
    if (_stream)
    {
        const auto utf8 = til::u16u8(text);
        _deflate(utf8.data(), utf8.size(), Z_NO_FLUSH);
    }
    else
    {
        _write(text.data(), text.size() * sizeof(wchar_t));
    }
}

void HistoryFile::Writer::Finish()
{
    if (_stream)
    {
        _deflate(nullptr, 0, Z_FINISH);
    }
}

void HistoryFile::Writer::_write(const void* const data, const size_t size) const
{
    const auto bytes = gsl::narrow<DWORD>(size);
    DWORD written = 0;
    THROW_IF_WIN32_BOOL_FALSE(WriteFile(_file, data, bytes, &written, nullptr));
    THROW_WIN32_IF_MSG(ERROR_WRITE_FAULT, written != bytes, "failed to write");
}

void HistoryFile::Writer::_deflate(const void* const data, const size_t size, const int flush)
{
    std::array<Bytef, chunkSize / 4> out;
    _stream->next_in = static_cast<const Bytef*>(data);
    _stream->avail_in = gsl::narrow<uInt>(size);
    do
    {
        _stream->next_out = out.data();
        _stream->avail_out = gsl::narrow_cast<uInt>(out.size());
        THROW_HR_IF(E_UNEXPECTED, deflate(_stream.get(), flush) == Z_STREAM_ERROR);
        if (const auto written = out.size() - _stream->avail_out)
        {
            _write(out.data(), written);
        }
    } while (_stream->avail_out == 0);
}

bool HistoryFile::Read(const HANDLE file, const std::function<void(std::wstring_view)>& callback)
{
    std::array<char, 2> start{};
    if (readChunk(file, start.data(), start.size()) != start.size())
    {
        return false;
    }

    if (start == std::array{ '\x1f', '\x8b' })
    {
        readCompressed(file, { start.data(), start.size() }, callback);
        return true;
    }

    if (start != std::array{ '\xff', '\xfe' })
    {
        return false;
    }

    std::wstring text(chunkSize / sizeof(wchar_t), L'\0');
    while (const auto read = readChunk(file, text.data(), chunkSize))
    {
        callback({ text.data(), read / sizeof(wchar_t) });
    }
    return true;
}
