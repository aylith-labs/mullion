// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Mark mode with vi keys, the part that is seen: the cursor, the badge that
// tells the state, and the search box.

#include "pch.h"
#include "ControlCore.h"
#include "TermControl.h"

#include <LibraryResources.h>

using namespace ::Microsoft::Terminal::Core;
using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // Method Description:
    // - Shows vi mode the way it is now, or hides what there is of it.
    // Return Value:
    // - true if vi mode is on, and nothing else has to show the selection's ends.
    bool TermControl::_updateViMode()
    {
        const auto info = _core->ViInfo();
        const auto cursor = ViModeCursor();
        const auto badge = ViModeBadge();
        if (!info)
        {
            cursor.Visibility(Visibility::Collapsed);
            badge.Visibility(Visibility::Collapsed);
            return false;
        }

        if (info->Visible)
        {
            const auto cell = _core->FontSizeInDips();
            const auto position = _toPosInDips(Core::Point{ info->Position.x, info->Position.y });
            cursor.Width(static_cast<double>(cell.Width) * info->Cells);
            cursor.Height(cell.Height);
            Controls::Canvas::SetLeft(cursor, position.X - SwapChainPanel().ActualOffset().x);
            Controls::Canvas::SetTop(cursor, position.Y - SwapChainPanel().ActualOffset().y);

            // The colour of the text stands out from the background in every scheme.
            const til::color color{ _core->ForegroundColor() };
            const Media::SolidColorBrush stroke{ static_cast<winrt::Windows::UI::Color>(color) };
            const Media::SolidColorBrush fill{ static_cast<winrt::Windows::UI::Color>(color.with_alpha(0x60)) };
            cursor.Stroke(stroke);
            cursor.Fill(fill);
        }
        cursor.Visibility(info->Visible ? Visibility::Visible : Visibility::Collapsed);

        auto text = RS_(L"ViModeBadge");
        switch (info->Selecting)
        {
        case ::Microsoft::Terminal::Core::Terminal::ViSelecting::Characters:
            text = RS_(L"ViModeBadgeSelect");
            break;
        case ::Microsoft::Terminal::Core::Terminal::ViSelecting::Lines:
            text = RS_(L"ViModeBadgeLines");
            break;
        case ::Microsoft::Terminal::Core::Terminal::ViSelecting::Block:
            text = RS_(L"ViModeBadgeBlock");
            break;
        default:
            break;
        }
        ViModeBadgeText().Text(text);
        ViModeBadgeKeys().Text(info->Pending);
        ViModeBadgeKeys().Visibility(info->Pending.empty() ? Visibility::Collapsed : Visibility::Visible);
        badge.Visibility(Visibility::Visible);
        return true;
    }

    void TermControl::_viSearchRequested(const bool goForward)
    {
        CreateSearchBoxControl();
        if (_searchBox)
        {
            // What was found last stays with the keys that repeat it. Here a new search begins.
            _searchBox->PopulateTextbox({});
            _searchBox->SetDirection(goForward);
        }
    }

    // Method Description:
    // - Ends typing in the search box by going to what was found.
    // Return Value:
    // - false if nothing was found, and the search box should stay.
    bool TermControl::_finishViSearch(const SearchRequest& request)
    {
        if (!_core->ViSearch(request))
        {
            return false;
        }
        _CloseSearchBoxControl(nullptr, nullptr);
        return true;
    }
}
