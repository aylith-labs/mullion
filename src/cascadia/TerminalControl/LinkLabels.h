// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The letters put on each link by the labelLinks action. No WinRT in here, so
// the unit tests can include it on its own.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Microsoft::Terminal::LinkLabels
{
    // The keys under the fingers first, then outward.
    inline constexpr std::wstring_view DefaultLetters{ L"fjdkslaghrueiwoqptyvbncmxz" };

    // The user's letters, lower case and without repeats. Labels are typed by
    // key, not by character, so that they work in any keyboard layout, and only
    // A to Z and 0 to 9 have such keys. Fewer than two usable letters cannot
    // label more than one link, so that falls back to the default.
    inline std::wstring NormalizeLetters(const std::wstring_view letters)
    {
        std::wstring result;
        for (auto ch : letters)
        {
            if (ch >= L'A' && ch <= L'Z')
            {
                ch += L'a' - L'A';
            }
            const auto usable = (ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9');
            if (usable && result.find(ch) == std::wstring::npos)
            {
                result.push_back(ch);
            }
        }
        return result.size() < 2 ? std::wstring{ DefaultLetters } : result;
    }

    // `count` labels, shortest first, none of which is the beginning of another:
    // a label is complete the moment its last letter is typed.
    inline std::vector<std::wstring> Make(const size_t count, const std::wstring_view letters)
    {
        if (count == 0)
        {
            return {};
        }

        // Grow a tree breadth first until it has enough leaves. Expanding a node
        // replaces it with one child per letter, so the leaves stay prefix-free.
        std::vector<std::wstring> nodes{ L"" };
        size_t firstLeaf = 0;
        while (nodes.size() == 1 || nodes.size() - firstLeaf < count)
        {
            const auto parent = nodes[firstLeaf++];
            for (const auto ch : letters)
            {
                nodes.push_back(parent + ch);
            }
        }
        const auto begin = nodes.begin() + firstLeaf;
        return { begin, begin + count };
    }
}
