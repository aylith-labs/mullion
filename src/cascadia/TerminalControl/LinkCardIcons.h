// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The link card's icons, drawn in a 20 x 20 box: one path that is stroked and one that
// is filled, either of which can be empty. An icon font has no pull request in it.

#pragma once

#include <array>

namespace Microsoft::Terminal::LinkCard
{
    enum class Glyph
    {
        Rows,
        Open,
        Copy,
        Check,
        Pane,
        Move,
        Link,
        Folder,
        Pin,
        More,
        Down,
        Up,
        Person,
        Warn,
        Lock,
        Globe,
        Retry,
        Close,
        Plus,
        PullRequest,
        Merged,
        Issue,
        Ticket,
        Settings,
        Size,
        Number,
        Terminal,
        Follow,
        View,
    };

    struct GlyphPaths
    {
        const wchar_t* stroke;
        const wchar_t* fill;
    };

    inline constexpr std::array GlyphData{
        // Rows
        GlyphPaths{ L"M 4.5 4 h 11 a 1 1 0 0 1 1 1 v 2 a 1 1 0 0 1 -1 1 h -11 a 1 1 0 0 1 -1 -1 v -2 a 1 1 0 0 1 1 -1 z M 4 12 h 5 M 12 12 h 4 M 4 15.5 h 8", L"" },
        // Open
        GlyphPaths{ L"M 11.5 4 H 16 v 4.5 M 16 4 l -7 7 M 8 4.5 H 5.5 A 1.5 1.5 0 0 0 4 6 v 8.5 A 1.5 1.5 0 0 0 5.5 16 H 14 a 1.5 1.5 0 0 0 1.5 -1.5 V 12", L"" },
        // Copy
        GlyphPaths{ L"M 8.5 3.5 h 6 a 1.5 1.5 0 0 1 1.5 1.5 v 7.5 a 1.5 1.5 0 0 1 -1.5 1.5 h -6 a 1.5 1.5 0 0 1 -1.5 -1.5 v -7.5 a 1.5 1.5 0 0 1 1.5 -1.5 z M 13 16.5 H 6.5 A 2.5 2.5 0 0 1 4 14 V 7", L"" },
        // Check
        GlyphPaths{ L"M 4.5 10.5 l 3.5 3.5 7.5 -8", L"" },
        // Pane
        GlyphPaths{ L"M 4.5 4 h 11 a 1.5 1.5 0 0 1 1.5 1.5 v 9 a 1.5 1.5 0 0 1 -1.5 1.5 h -11 a 1.5 1.5 0 0 1 -1.5 -1.5 v -9 a 1.5 1.5 0 0 1 1.5 -1.5 z M 11.5 4 v 12", L"" },
        // Move
        GlyphPaths{ L"M 10 3 v 14 M 3 10 h 14 M 8 5 l 2 -2 2 2 M 8 15 l 2 2 2 -2 M 5 8 l -2 2 2 2 M 15 8 l 2 2 -2 2", L"" },
        // Link
        GlyphPaths{ L"M 8 6.5 H 6.5 a 3.5 3.5 0 0 0 0 7 H 8 M 12 6.5 h 1.5 a 3.5 3.5 0 0 1 0 7 H 12 M 7.5 10 h 5", L"" },
        // Folder
        GlyphPaths{ L"M 3 6 a 1.5 1.5 0 0 1 1.5 -1.5 h 3 l 2 2 h 6 A 1.5 1.5 0 0 1 17 8 v 6 a 1.5 1.5 0 0 1 -1.5 1.5 h -11 A 1.5 1.5 0 0 1 3 14 z", L"" },
        // Pin
        GlyphPaths{ L"M 12.3 3.3 l 4.4 4.4 -3 1.2 -2.7 2.7 0.2 3 -1.2 1.2 -6 -6 1.2 -1.2 3 0.2 2.7 -2.7 z M 7 13 l -3.5 3.5", L"" },
        // More
        GlyphPaths{ L"", L"M 3.7 10 a 1.3 1.3 0 1 0 2.6 0 a 1.3 1.3 0 1 0 -2.6 0 z M 8.7 10 a 1.3 1.3 0 1 0 2.6 0 a 1.3 1.3 0 1 0 -2.6 0 z M 13.7 10 a 1.3 1.3 0 1 0 2.6 0 a 1.3 1.3 0 1 0 -2.6 0 z" },
        // Down
        GlyphPaths{ L"M 5.5 8 l 4.5 4.5 L 14.5 8", L"" },
        // Up
        GlyphPaths{ L"M 5.5 12 L 10 7.5 l 4.5 4.5", L"" },
        // Person
        GlyphPaths{ L"M 7 7 a 3 3 0 1 0 6 0 a 3 3 0 1 0 -6 0 z M 4 16.5 c 0.6 -3 3 -4.5 6 -4.5 s 5.4 1.5 6 4.5", L"" },
        // Warn
        GlyphPaths{ L"M 10 3.5 l 7 12.5 H 3 z M 10 8.5 v 3.5 M 10 14 v 0.1", L"" },
        // Lock
        GlyphPaths{ L"M 6 9 h 8 a 1.5 1.5 0 0 1 1.5 1.5 v 4.5 a 1.5 1.5 0 0 1 -1.5 1.5 h -8 a 1.5 1.5 0 0 1 -1.5 -1.5 v -4.5 a 1.5 1.5 0 0 1 1.5 -1.5 z M 7 9 V 6.5 a 3 3 0 0 1 6 0 V 9", L"" },
        // Globe
        GlyphPaths{ L"M 3.5 10 a 6.5 6.5 0 1 0 13 0 a 6.5 6.5 0 1 0 -13 0 z M 3.5 10 h 13 M 10 3.5 c 4 4 4 9 0 13 M 10 3.5 c -4 4 -4 9 0 13", L"" },
        // Retry
        GlyphPaths{ L"M 15.5 7.5 A 6 6 0 1 0 16 11 M 16 4 v 4 h -4", L"" },
        // Close
        GlyphPaths{ L"M 5.5 5.5 l 9 9 M 14.5 5.5 l -9 9", L"" },
        // Plus
        GlyphPaths{ L"M 10 4 v 12 M 4 10 h 12", L"" },
        // PullRequest
        GlyphPaths{ L"M 3.7 5 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 3.7 15 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 12.7 15 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 5.5 6.8 v 6.4 M 14.5 13.2 V 8 A 2.5 2.5 0 0 0 12 5.5 H 9.5 M 11.5 3.5 l -2 2 2 2", L"" },
        // Merged
        GlyphPaths{ L"M 4.2 5 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 4.2 15 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 12.7 11 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 6 6.8 v 6.4 M 6 7 c 0 2.5 2.8 4 6.7 4", L"" },
        // Issue
        GlyphPaths{ L"M 3.5 10 a 6.5 6.5 0 1 0 13 0 a 6.5 6.5 0 1 0 -13 0 z M 8.6 10 a 1.4 1.4 0 1 0 2.8 0 a 1.4 1.4 0 1 0 -2.8 0 z", L"M 8.6 10 a 1.4 1.4 0 1 0 2.8 0 a 1.4 1.4 0 1 0 -2.8 0 z" },
        // Ticket
        GlyphPaths{ L"M 3.5 10 a 6.5 6.5 0 1 0 13 0 a 6.5 6.5 0 1 0 -13 0 z M 10 6 v 4 l 2.5 2", L"" },
        // Settings
        GlyphPaths{ L"M 4 6.5 h 7 M 15 6.5 h 1 M 4 13.5 h 1 M 9 13.5 h 7 M 11.2 6.5 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z M 5.2 13.5 a 1.8 1.8 0 1 0 3.6 0 a 1.8 1.8 0 1 0 -3.6 0 z", L"" },
        // Size
        GlyphPaths{ L"M 8 16 h 8 V 8 M 4 12 V 4 h 8 M 16 16 L 4 4", L"" },
        // Number
        GlyphPaths{ L"M 5 8 h 10 M 5 12 h 10 M 8.5 4.5 l -1 11 M 12.5 4.5 l -1 11", L"" },
        // Terminal
        GlyphPaths{ L"M 4.5 4 h 11 a 1.5 1.5 0 0 1 1.5 1.5 v 9 a 1.5 1.5 0 0 1 -1.5 1.5 h -11 a 1.5 1.5 0 0 1 -1.5 -1.5 v -9 a 1.5 1.5 0 0 1 1.5 -1.5 z M 6 8 l 2.5 2 L 6 12 M 10 12.5 h 4", L"" },
        // Follow
        GlyphPaths{ L"M 4 4 l 12 4.6 -5.2 2.2 -2.2 5.2 z M 11 11 l 5 5", L"" },
        // View
        GlyphPaths{ L"M 2.5 10 C 4.3 6.6 6.9 5 10 5 s 5.7 1.6 7.5 5 C 15.7 13.4 13.1 15 10 15 s -5.7 -1.6 -7.5 -5 z M 7.7 10 a 2.3 2.3 0 1 0 4.6 0 a 2.3 2.3 0 1 0 -4.6 0 z", L"" },
    };
}
