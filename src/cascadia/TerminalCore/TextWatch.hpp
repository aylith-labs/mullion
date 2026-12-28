/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- TextWatch.hpp

Abstract:
- Finds text the user wants to know about in what a terminal has printed since
  the last look. The text is read from the buffer, where it is what the user would
  see, and not from the program's output, where colors and cursor movements split it.
- A program may paint the same screen again and again. A match that was there
  before doesn't count as new, unless it's in a row that wasn't there before.
--*/

#pragma once

class TextBuffer;

namespace Microsoft::Terminal::Core
{
    class TextWatch
    {
    public:
        struct Match
        {
            // Which of the patterns it is.
            size_t Pattern{ 0 };
            // The row it starts in, counted from the first one the buffer ever had,
            // and how it goes on from there.
            uint64_t Row{ 0 };
            til::point Start;
            til::point End;
            std::wstring Text;
            std::wstring Line;
        };

        // Everything that is on the screen by now is not news.
        void SetPatterns(std::vector<std::wstring> patterns, const TextBuffer& buffer, til::CoordType viewportTop);
        bool Empty() const noexcept;
        std::vector<Match> FindNew(const TextBuffer& buffer, til::CoordType viewportTop);

        // A pattern that finds exactly this text.
        static std::wstring Escape(std::wstring_view text);

    private:
        using Key = std::pair<size_t, std::wstring>;

        std::vector<std::wstring> _patterns;
        // How often each text was in the viewport at the last look.
        std::map<Key, size_t> _known;
        const TextBuffer* _buffer{ nullptr };
        til::size _size;
        uint64_t _next{ 0 };
    };
}
