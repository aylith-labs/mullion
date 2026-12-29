// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The files that keep a pane's text for restoring it. Up to 32,767 lines they are plain
// UTF-16 text with a BOM, as in Windows Terminal, and longer ones are gzip with UTF-8 in it.

#pragma once

#include <functional>
#include <memory>
#include <string_view>

struct z_stream_s;

namespace Microsoft::Terminal::HistoryFile
{
    class Writer
    {
    public:
        Writer(HANDLE file, bool compressed);
        ~Writer();
        Writer(const Writer&) = delete;
        Writer& operator=(const Writer&) = delete;

        void Write(std::wstring_view text);
        // Without it, a compressed file is not complete.
        void Finish();

    private:
        void _write(const void* data, size_t size) const;
        void _deflate(const void* data, size_t size, int flush);

        HANDLE _file;
        std::unique_ptr<z_stream_s> _stream;
    };

    // Calls back with one piece of the text after the other. If a compressed file ends early,
    // that is what there is of it. False if the file is neither of the two kinds.
    bool Read(HANDLE file, const std::function<void(std::wstring_view)>& callback);
}
