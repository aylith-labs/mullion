// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "winrt/Microsoft.UI.Xaml.Controls.h"

#include "TabHeaderControl.g.h"

namespace winrt::TerminalApp::implementation
{
    struct TabHeaderControl : TabHeaderControlT<TabHeaderControl>
    {
        TabHeaderControl();
        void BeginRename();
        void ShowTitle(bool show);
        void ShowGroup(const winrt::hstring& name, const winrt::hstring& toolTip, winrt::Windows::UI::Color color, bool attention);
        void HideGroup();
        void ShowIcon(const Windows::UI::Xaml::Controls::IconElement& icon);
        double GroupChipWidth();
        void ShowOutsideLine(bool show);
        void ShowOutsideSign(const winrt::hstring& toolTip);
        void GroupChipClickHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);

        void RenameBoxLostFocusHandler(const winrt::Windows::Foundation::IInspectable& sender,
                                       const winrt::Windows::UI::Xaml::RoutedEventArgs& e);

        bool InRename();

        til::event<TerminalApp::TitleChangeRequestedArgs> TitleChangeRequested;
        til::typed_event<> RenameEnded;
        til::typed_event<> GroupChipClicked;

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, Title, PropertyChanged.raise);
        // The tab's 1-based position, shown ahead of the title when
        // showTabIndex is on. Kept as a preformatted string so the control does
        // no arithmetic and the empty case costs nothing to render.
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, IndexLabel, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(bool, ShowIndex, PropertyChanged.raise, false);
        WINRT_OBSERVABLE_PROPERTY(bool, ShowPin, PropertyChanged.raise, false);
        WINRT_OBSERVABLE_PROPERTY(double, RenamerMaxWidth, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(winrt::TerminalApp::TerminalTabStatus, TabStatus, PropertyChanged.raise);

    private:
        bool _receivedKeyDown{ false };
        bool _renameCancelled{ false };
        bool _showTitle{ true };

        void _CloseRenameBox();
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TabHeaderControl);
}
