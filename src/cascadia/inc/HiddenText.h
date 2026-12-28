// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What streamer mode does to text that is not in a pane: that of a link card and of
// the preview pane. A pane does the same with its cells, see Terminal::GetHiddenSpans.

#pragma once

#include "Secrets.h"

#include <til/regex.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace Secrets
{
    inline constexpr wchar_t Dot = L'\x2022';

    // Blanks the numbers that the preview pane puts before each line. A private key
    // with a number in every line of it doesn't look like one.
    inline std::wstring WithoutLineNumbers(const std::wstring_view text)
    {
        std::wstring out{ text };
        size_t at = 0;
        for (size_t line = 1; at < text.size(); ++line)
        {
            const auto number = std::to_wstring(line) + L"  ";
            if (!text.substr(at).starts_with(number))
            {
                return std::wstring{ text };
            }
            std::fill_n(out.begin() + at, number.size(), L' ');
            const auto end = text.find(L'\n', at);
            at = end == std::wstring_view::npos ? text.size() : end + 1;
        }
        return out;
    }

    // Whether `shown` is `real` with some of it hidden.
    inline bool IsHiddenFormOf(const std::wstring_view shown, const std::wstring_view real) noexcept
    {
        return std::equal(shown.begin(), shown.end(), real.begin(), real.end(), [](const auto s, const auto r) { return s == r || s == Dot; });
    }

    // What a selection says with nothing hidden. `selected` has the characters of `shown`,
    // and ends of lines between them that are in neither of the other two.
    inline std::wstring Reveal(const std::wstring_view selected, const std::wstring_view shown, const std::wstring_view real)
    {
        std::wstring out;
        size_t at = 0;
        for (const auto ch : selected)
        {
            out.push_back(at < shown.size() && at < real.size() && ch == shown[at] ? real[at++] : ch);
        }
        return at == shown.size() ? out : std::wstring{ real };
    }

    // Not to be used by two threads at once.
    class Finder
    {
    public:
        // `more` are the user's own patterns.
        explicit Finder(const std::vector<std::wstring>& more = {})
        {
            for (const auto pattern : Patterns)
            {
                _add(pattern);
            }
            for (const auto& pattern : more)
            {
                _add(pattern);
            }
        }

        // The same text, as long as it was, with a dot for each character of a secret.
        // `label` is what the text is the value of, when that is written elsewhere. A field
        // can have several values, with a comma between them.
        std::wstring Hide(const std::wstring_view text, const std::wstring_view label = {}) const
        {
            std::wstring out{ text };
            if (label.empty())
            {
                _hide(out, WithoutLineNumbers(text), 0);
                return out;
            }

            const auto before = std::wstring{ label } + L": ";
            for (size_t at = 0; at < text.size();)
            {
                _hide(out, before + std::wstring{ text.substr(at) }, before.size(), at);
                const auto comma = text.find(L", ", at);
                at = comma == std::wstring_view::npos ? text.size() : comma + 2;
            }
            return out;
        }

    private:
        // `all` is what `out` has from `at` on, after `before` characters that are not in it.
        void _hide(std::wstring& out, const std::wstring& all, const size_t before, const size_t at = 0) const
        {
            for (const auto& re : _patterns)
            {
                UErrorCode status = U_ZERO_ERROR;
#pragma warning(suppress : 26490) // Don't use reinterpret_cast (type.1).
                uregex_setText(re.get(), reinterpret_cast<const char16_t*>(all.data()), gsl::narrow_cast<int32_t>(all.size()), &status);
                const auto groups = uregex_groupCount(re.get(), &status);
                while (U_SUCCESS(status) && uregex_findNext(re.get(), &status))
                {
                    int32_t group = 0;
                    for (int32_t i = 1; i <= groups && group == 0; ++i)
                    {
                        group = uregex_start(re.get(), i, &status) >= 0 ? i : 0;
                    }
                    const auto start = std::max(gsl::narrow_cast<size_t>(uregex_start(re.get(), group, &status)), before);
                    const auto end = gsl::narrow_cast<size_t>(uregex_end(re.get(), group, &status));
                    for (auto i = start; i < end; ++i)
                    {
                        // The line numbers are blanks in this one.
                        if (!_isBlank(all[i]))
                        {
                            out[at + i - before] = Dot;
                        }
                    }
                }
                // It must not keep hold of a text that is about to go.
                status = U_ZERO_ERROR;
                uregex_setText(re.get(), u"", 0, &status);
            }
        }

        static constexpr bool _isBlank(const wchar_t ch) noexcept
        {
            return ch == L' ' || ch == L'\t' || ch == L'\r' || ch == L'\n' || ch == L'\xa0';
        }

        void _add(const std::wstring_view pattern)
        {
            UErrorCode status = U_ZERO_ERROR;
            auto re = til::ICU::CreateRegex(pattern, 0, &status);
            if (U_SUCCESS(status) && re)
            {
                _patterns.push_back(std::move(re));
            }
        }

        std::vector<til::ICU::unique_uregex> _patterns;
    };
}
