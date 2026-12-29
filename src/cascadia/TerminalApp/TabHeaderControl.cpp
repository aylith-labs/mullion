// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "TabHeaderControl.h"

#include "../../types/inc/ColorFix.hpp"

#include "TabHeaderControl.g.cpp"

#include "../inc/OutsideControlParts.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;

namespace winrt
{
    namespace WUX = Windows::UI::Xaml;
}

namespace winrt::TerminalApp::implementation
{
    TabHeaderControl::TabHeaderControl()
    {
        InitializeComponent();

        // We'll only process the KeyUp event if we received an initial KeyDown event first.
        // Avoids issue immediately closing the tab rename when we see the enter KeyUp event that was
        // sent to the command palette to trigger the openTabRenamer action in the first place.
        HeaderRenamerTextBox().KeyDown([&](auto&&, auto&& e) {
            _receivedKeyDown = true;

            // GH#9632 - mark navigation buttons as handled.
            // This should prevent the tab view to use this key for navigation between tabs
            if (e.OriginalKey() == Windows::System::VirtualKey::Down ||
                e.OriginalKey() == Windows::System::VirtualKey::Up ||
                e.OriginalKey() == Windows::System::VirtualKey::Left ||
                e.OriginalKey() == Windows::System::VirtualKey::Right)
            {
                e.Handled(true);
            }
        });

        // NOTE: (Preview)KeyDown does not work here. If you use that, we'll
        // remove the TextBox from the UI tree, then the following KeyUp
        // will bubble to the NewTabButton, which we don't want to have
        // happen.
        HeaderRenamerTextBox().KeyUp([&](auto&&, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e) {
            if (_receivedKeyDown)
            {
                if (e.OriginalKey() == Windows::System::VirtualKey::Enter)
                {
                    // User is done making changes, close the rename box
                    _CloseRenameBox();
                }
                else if (e.OriginalKey() == Windows::System::VirtualKey::Escape)
                {
                    // User wants to discard the changes they made,
                    // set _renameCancelled to true and close the rename box
                    _renameCancelled = true;
                    _CloseRenameBox();
                }
            }
        });
    }

    // Method Description:
    // - Returns true if we're in the middle of a tab rename. This is used to
    //   mitigate GH#10112.
    // Arguments:
    // - <none>
    // Return Value:
    // - true if the renamer is open.
    bool TabHeaderControl::InRename()
    {
        return Windows::UI::Xaml::Visibility::Visible == HeaderRenamerTextBox().Visibility();
    }

    // Method Description:
    // - Whether the title is there to read. A pinned tab may be nothing but its
    //   icon. Renaming shows the title for as long as it takes.
    void TabHeaderControl::ShowTitle(const bool show)
    {
        _showTitle = show;
        if (!InRename())
        {
            HeaderTextBlock().Visibility(show ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed);
        }
    }

    // Method Description:
    // - Shows which group the tab is in: the group's name on its first tab, and
    //   a bar in its color on the others.
    // Arguments:
    // - name: the text to show, or nothing for a bar
    // - toolTip: what the name says when the pointer rests on it
    // - color: the color of the group
    // - attention: a tab of the group that isn't shown is waiting for the user
    void TabHeaderControl::ShowGroup(const winrt::hstring& name, const winrt::hstring& toolTip, const Windows::UI::Color color, const bool attention)
    {
        const auto chip = !name.empty();
        const WUX::Media::SolidColorBrush brush{ color };
        GroupChip().Visibility(chip ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
        GroupBar().Visibility(chip ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);
        GroupBar().Background(brush);
        if (chip)
        {
            const WUX::Media::SolidColorBrush text{ ColorFix::GetLightness(til::color{ color }) >= 0.6f ? Windows::UI::Colors::Black() : Windows::UI::Colors::White() };
            GroupChipSurface().Background(brush);
            GroupChipText().Text(name);
            GroupChipText().Foreground(text);
            GroupChipAttention().Foreground(text);
            GroupChipAttention().Visibility(attention ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
            WUX::Controls::ToolTipService::SetToolTip(GroupChip(), winrt::box_value(toolTip));
            WUX::Automation::AutomationProperties::SetName(GroupChip(), toolTip);
        }
    }

    // Method Description:
    // - Shows the tab's icon here instead of on the tab, or nothing for null.
    void TabHeaderControl::ShowIcon(const WUX::Controls::IconElement& icon)
    {
        GroupedIcon().Child(icon);
        GroupedIcon().Visibility(icon ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
    }

    void TabHeaderControl::ShowOutsideLine(const bool show)
    {
        if (show)
        {
            OutsideLine().Background(OutsideParts::Kit{ ActualTheme() }.Brush(OutsideParts::Tone::Accent));
        }
        OutsideLine().Visibility(show ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
    }

    void TabHeaderControl::ShowOutsideSign(const winrt::hstring& toolTip)
    {
        const auto show = !toolTip.empty();
        if (show)
        {
            OutsideSign().Child(OutsideParts::Kit{ ActualTheme() }.Icon(OutsideParts::Mark::Remote, OutsideParts::Tone::Accent, 16));
            WUX::Controls::ToolTipService::SetToolTip(OutsideSign(), winrt::box_value(toolTip));
            WUX::Automation::AutomationProperties::SetName(OutsideSign(), toolTip);
        }
        OutsideSign().Visibility(show ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
    }

    void TabHeaderControl::HideGroup()
    {
        GroupChip().Visibility(WUX::Visibility::Collapsed);
        GroupBar().Visibility(WUX::Visibility::Collapsed);
    }

    // Method Description:
    // - How much room the name of the group takes, with the gap after it.
    double TabHeaderControl::GroupChipWidth()
    {
        if (GroupChip().Visibility() == WUX::Visibility::Collapsed)
        {
            return 0;
        }
        constexpr auto infinity = std::numeric_limits<float>::infinity();
        GroupChip().Measure({ infinity, infinity });
        return GroupChip().DesiredSize().Width;
    }

    void TabHeaderControl::GroupChipClickHandler(const Windows::Foundation::IInspectable& /*sender*/, const WUX::RoutedEventArgs& /*e*/)
    {
        GroupChipClicked.raise(*this, nullptr);
    }

    // Method Description:
    // - Show the tab rename box for the user to rename the tab title
    // - We automatically use the previous title as the initial text of the box
    void TabHeaderControl::BeginRename()
    {
        _receivedKeyDown = false;
        _renameCancelled = false;

        HeaderTextBlock().Visibility(Windows::UI::Xaml::Visibility::Collapsed);
        HeaderRenamerTextBox().Visibility(Windows::UI::Xaml::Visibility::Visible);

        HeaderRenamerTextBox().Text(Title());
        HeaderRenamerTextBox().SelectAll();
        HeaderRenamerTextBox().Focus(Windows::UI::Xaml::FocusState::Programmatic);

        TraceLoggingWrite(
            g_hTerminalAppProvider, // handle to TerminalApp tracelogging provider
            "TabRenamerOpened",
            TraceLoggingDescription("Event emitted when the tab renamer is opened"),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
    }

    // Method Description:
    // - Event handler for when the rename box loses focus
    // - When the rename box loses focus, we send a request for the title change depending
    //   on whether the rename was cancelled
    void TabHeaderControl::RenameBoxLostFocusHandler(const Windows::Foundation::IInspectable& /*sender*/,
                                                     const Windows::UI::Xaml::RoutedEventArgs& /*e*/)
    {
        // If the context menu associated with the renamer text box is open we know it gained the focus.
        // In this case we ignore this event (we will regain the focus once the menu will be closed).
        const auto flyout = HeaderRenamerTextBox().ContextFlyout();
        if (flyout && flyout.IsOpen())
        {
            return;
        }

        // Log the data here, rather than in _CloseRenameBox. If we do it there,
        // it'll get fired twice, once when the key is pressed to commit/cancel,
        // and then again when the focus is lost

        TraceLoggingWrite(
            g_hTerminalAppProvider, // handle to TerminalApp tracelogging provider
            "TabRenamerClosed",
            TraceLoggingDescription("Event emitted when the tab renamer is closed"),
            TraceLoggingBoolean(_renameCancelled, "CancelledRename", "True if the user cancelled the rename, false if they committed."),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));

        _CloseRenameBox();
        if (!_renameCancelled)
        {
            TitleChangeRequested.raise(HeaderRenamerTextBox().Text());
        }
    }

    // Method Description:
    // - Hides the rename box and displays the title text block
    void TabHeaderControl::_CloseRenameBox()
    {
        if (HeaderRenamerTextBox().Visibility() == Windows::UI::Xaml::Visibility::Visible)
        {
            HeaderRenamerTextBox().Visibility(Windows::UI::Xaml::Visibility::Collapsed);
            HeaderTextBlock().Visibility(_showTitle ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed);
            RenameEnded.raise(*this, nullptr);
        }
    }
}
