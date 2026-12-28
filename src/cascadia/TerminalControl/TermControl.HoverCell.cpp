// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A hover without the mouse, for the control pipe's hover-cell (doc/control-pipe.md):
// what a link shows can be tried without moving the pointer the user is holding.
//
// It joins the pointer's own path where ControlInteractivity::PointerMoved leaves it,
// with a position turned into a cell. Everything after that is the same code: which link
// is there, which rule it has, the delay, and what is shown. What PointerMoved does before
// that is left out on purpose, because it is about the mouse and not about the link:
// reporting the move to a program that asked for the mouse, dragging a selection, and
// focus that follows the mouse.

#include "pch.h"
#include "TermControl.h"

#include "ControlInteractivity.h"

using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // The cell is counted from the top left of what the pane shows.
    void TermControl::HoverCell(const Core::Point cell)
    {
        if (!_IsClosing())
        {
            _pointerMoving = true;
            const auto moved = wil::scope_exit([&]() noexcept { _pointerMoving = false; });
            _core->SetHoveredCell(cell);
        }
    }

    // What _PointerExitedHandler does.
    void TermControl::EndHoverCell()
    {
        if (!_IsClosing())
        {
            _core->ClearHoveredCell();
            _scheduleLinkCardHide();
        }
    }

    // The link under the hovered cell as the buffer holds it, shown or not.
    winrt::hstring TermControl::HoveredLink() const
    {
        return !_IsClosing() && _core->HoveredCell() ? _core->HoveredUriText() : winrt::hstring{};
    }

    // What the hover has on screen: "line" and "card" for a link's card folded and
    // unfolded, "tooltip" for the tip of a restored line, "pane" when the link was sent to
    // a preview pane instead, "none" for nothing (yet).
    winrt::hstring TermControl::HoverKind()
    {
        if (const auto card = _shownLinkCard())
        {
            return card->IsUnfolded() ? L"card" : L"line";
        }
        if (RestoredTip().Visibility() == Visibility::Visible)
        {
            return L"tooltip";
        }
        return _lastPanePreviewUri.empty() ? L"none" : L"pane";
    }

    // The element HoverKind is about. Null for "none", and for "pane", which is not in here.
    FrameworkElement TermControl::HoverElement()
    {
        if (const auto card = _shownLinkCard())
        {
            return *card;
        }
        if (const auto tip = RestoredTip(); tip.Visibility() == Visibility::Visible)
        {
            return tip;
        }
        return nullptr;
    }

    // The card that came with the hover. A link whose card is pinned gets no second one, so
    // for that link it is the pinned one.
    winrt::com_ptr<LinkCard> TermControl::_shownLinkCard() const
    {
        if (auto card = _temporaryLinkCard())
        {
            return card;
        }
        const auto link = HoveredLink();
        const auto found = std::find_if(_linkCards.begin(), _linkCards.end(), [&](const auto& card) { return !link.empty() && card->Link().uri == link; });
        return found == _linkCards.end() ? nullptr : *found;
    }
}
