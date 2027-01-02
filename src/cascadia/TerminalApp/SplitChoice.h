// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// SplitChoice.h
//
// Which way a new pane splits the one it was asked for, or that it can't.
//
// Whether two panes fit is a question about the size of the page. A page that was not
// laid out yet has none, and asking anyway answers "no" every time: a saved window then
// came back without its splits, and its next save made that permanent. Without a size
// the split is made. The panes share out whatever the page gets.
//
// A pane that comes back isn't asked about at all. It had its place before, a note above it may
// take the room only for now, and the program in it may still run: without a pane it would end.
//
// Pure std, header-only: Control.Unit.Tests includes it directly.

#pragma once

#include <optional>

namespace TerminalApp::SplitChoice
{
    // `fits` is only asked about a page with a size. It returns the direction to split in,
    // never `automatic`, or nothing when there is no room for two panes. `fallback` is what
    // `automatic` becomes without a size.
    template<typename Direction, typename Fits>
    std::optional<Direction> Choose(const Direction wanted, const Direction automatic, const Direction fallback, const float width, const float height, const bool comesBack, Fits&& fits)
    {
        if (width > 0 && height > 0 && !comesBack)
        {
            return fits();
        }
        return wanted == automatic ? fallback : wanted;
    }
}
