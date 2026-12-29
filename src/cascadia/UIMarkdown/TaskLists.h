// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// "- [x] Done": cmark follows CommonMark, which knows no task lists, so the box
// arrives as text at the start of the item. This takes it out of the tree.

#pragma once

#include <cmark.h>

#include <optional>
#include <string>

namespace TaskLists
{
    // Whether the box of a list item is ticked; nothing when the item has none. The box and
    // the space after it are gone from the item's text afterwards.
    inline std::optional<bool> TakeBox(cmark_node* item)
    {
        const auto paragraph = cmark_node_first_child(item);
        if (!paragraph || cmark_node_get_type(paragraph) != CMARK_NODE_PARAGRAPH)
        {
            return std::nullopt;
        }

        // A bracket could have been the start of a link, so what it was not is in pieces.
        std::string text;
        auto last = cmark_node_first_child(paragraph);
        for (auto node = last; node && text.size() < 4 && cmark_node_get_type(node) == CMARK_NODE_TEXT; node = cmark_node_next(node))
        {
            text += cmark_node_get_literal(node);
            last = node;
        }
        if (text.size() < 3 || text[0] != '[' || (text[1] != ' ' && text[1] != 'x' && text[1] != 'X') || text[2] != ']')
        {
            return std::nullopt;
        }
        const auto ticked = text[1] != ' ';
        if (text.size() > 3)
        {
            if (text[3] != ' ' && text[3] != '\t')
            {
                return std::nullopt;
            }
        }
        else if (const auto next = cmark_node_next(last); next && cmark_node_get_type(next) != CMARK_NODE_SOFTBREAK && cmark_node_get_type(next) != CMARK_NODE_LINEBREAK)
        {
            // "[x]**y**"
            return std::nullopt;
        }

        text.erase(0, 4);
        for (auto node = cmark_node_first_child(paragraph); node != last; node = cmark_node_first_child(paragraph))
        {
            cmark_node_free(node);
        }
        cmark_node_set_literal(last, text.c_str());
        return ticked;
    }
}
