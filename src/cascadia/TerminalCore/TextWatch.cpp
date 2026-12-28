// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TextWatch.hpp"

#include "../../buffer/out/search.h"

using namespace Microsoft::Terminal::Core;

// Enough of a line to recognize it by, in a notification.
static constexpr size_t MaxLineLength{ 200 };

void TextWatch::SetPatterns(std::vector<std::wstring> patterns, const TextBuffer& buffer, const til::CoordType viewportTop)
{
    _patterns = std::move(patterns);
    _buffer = nullptr;
    FindNew(buffer, viewportTop);
}

bool TextWatch::Empty() const noexcept
{
    return _patterns.empty();
}

std::vector<TextWatch::Match> TextWatch::FindNew(const TextBuffer& buffer, const til::CoordType viewportTop)
{
    std::vector<Match> matches;
    if (_patterns.empty())
    {
        return matches;
    }

    const auto dropped = buffer.RowsDropped();
    const auto size = buffer.GetSize().Dimensions();
    const auto end = buffer.GetLastNonSpaceCharacter().y + 1;

    // Another buffer, or the same one after its lines were wrapped anew: there is
    // no telling what is new in it.
    const auto fresh = _buffer != &buffer || _size != size;
    const auto next = _next > dropped ? gsl::narrow_cast<til::CoordType>(std::min<uint64_t>(_next - dropped, end)) : 0;
    const auto firstNew = fresh ? end : next;
    const auto begin = std::clamp(std::min(firstNew, viewportTop), 0, end);

    std::map<Key, size_t> known;
    std::map<Key, size_t> again;
    for (size_t pattern = 0; pattern < _patterns.size(); ++pattern)
    {
        const auto spans = buffer.SearchText(_patterns[pattern], SearchFlag::CaseInsensitive | SearchFlag::RegularExpression, begin, end);
        if (!spans)
        {
            // Not a valid expression.
            continue;
        }
        for (const auto& span : *spans)
        {
            if (span.start == span.end)
            {
                continue;
            }

            Key key{ pattern, buffer.GetPlainText(span.start, span.end) };
            auto isNew = span.start.y >= firstNew;
            if (!isNew)
            {
                const auto before = _known.find(key);
                isNew = ++again[key] > (before == _known.end() ? 0 : before->second);
            }
            if (span.start.y >= viewportTop)
            {
                ++known[key];
            }
            if (isNew && !fresh)
            {
                std::wstring line{ til::trim(buffer.GetRowByOffset(span.start.y).GetText(), L' ') };
                if (line.size() > MaxLineLength)
                {
                    line.resize(MaxLineLength);
                }
                matches.push_back({
                    .Pattern = pattern,
                    .Row = dropped + span.start.y,
                    .Start = span.start,
                    .End = span.end,
                    .Text = std::move(key.second),
                    .Line = std::move(line),
                });
            }
        }
    }

    _known = std::move(known);
    _buffer = &buffer;
    _size = size;
    _next = dropped + end;
    std::sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) { return a.Start < b.Start; });
    return matches;
}

std::wstring TextWatch::Escape(const std::wstring_view text)
{
    std::wstring result;
    result.reserve(text.size() * 2);
    for (const auto ch : text)
    {
        // A backslash in front of any other punctuation is that punctuation. In
        // front of a letter it would mean something.
        if (ch < 0x80 && !iswalnum(ch) && ch != L' ' && ch != L'_')
        {
            result.push_back(L'\\');
        }
        result.push_back(ch);
    }
    return result;
}
