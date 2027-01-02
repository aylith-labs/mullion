// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <memory>
#include <vector>

// The cell that a live page or a file starts at, which a program placed over its output.
// The row owns it. So it scrolls and reflows with its line, and is gone when the line is:
// whoever drew the page only has to look whether its weak_ptr still leads anywhere.
struct PageAnchor
{
    int column = 0;
    // Not any more, once the page was moved or closed. The next one in this row clears it away.
    bool used = true;
};

// Nearly no row ever has one. A pointer that is null costs the others the least.
using PageAnchors = std::unique_ptr<std::vector<std::shared_ptr<PageAnchor>>>;
