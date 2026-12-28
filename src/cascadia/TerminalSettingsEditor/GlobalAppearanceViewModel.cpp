// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "GlobalAppearanceViewModel.h"
#include "GlobalAppearanceViewModel.g.cpp"
#include "EnumEntry.h"
#include "../../types/inc/utils.hpp"

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::Foundation::Collections;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    constexpr std::wstring_view systemThemeName{ L"system" };
    constexpr std::wstring_view darkThemeName{ L"dark" };
    constexpr std::wstring_view lightThemeName{ L"light" };
    constexpr std::wstring_view legacySystemThemeName{ L"legacySystem" };
    constexpr std::wstring_view legacyDarkThemeName{ L"legacyDark" };
    constexpr std::wstring_view legacyLightThemeName{ L"legacyLight" };

    GlobalAppearanceViewModel::GlobalAppearanceViewModel(Model::GlobalAppSettings globalSettings, Model::WindowSettings windowSettings) :
        _GlobalSettings{ globalSettings },
        _WindowSettings{ windowSettings },
        _ThemeList{ single_threaded_observable_vector<Model::Theme>() }
    {
        INITIALIZE_BINDABLE_ENUM_SETTING(NewTabPosition, NewTabPosition, NewTabPosition, L"Globals_NewTabPosition", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(NewTabGroup, NewTabGroup, Model::NewTabGroup, L"Globals_NewTabGroup", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(TabWidthMode, TabViewWidthMode, winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode, L"Globals_TabWidthMode", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(TabPosition, TabPosition, Model::TabPosition, L"Globals_TabPosition", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(NewTabButtonPosition, NewTabButtonPosition, Model::NewTabButtonPosition, L"Globals_NewTabButtonPosition", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(TabIconStyle, IconStyle, Model::IconStyle, L"Globals_TabIconStyle", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(TabCloseButton, TabCloseButtonVisibility, Model::TabCloseButtonVisibility, L"Globals_TabCloseButton", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(DockWindow, WindowDock, Model::WindowDock, L"Globals_DockWindow", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(PaneTitlebarVisibility, PaneTitlebarVisibility, Model::PaneTitlebarVisibility, L"Globals_PaneTitlebarVisibility", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(Motion, MotionPreference, Model::MotionPreference, L"Globals_Motion", L"Content");
        _UpdateThemeList();
    }

    // Function Description:
    // - Updates the list of all themes available to choose from.
    void GlobalAppearanceViewModel::_UpdateThemeList()
    {
        // Surprisingly, though this is called every time we navigate to the page,
        // the list does not keep growing on each navigation.
        const auto& ThemeMap{ _GlobalSettings.Themes() };
        for (const auto& pair : ThemeMap)
        {
            _ThemeList.Append(pair.Value());
        }
    }

    winrt::Windows::Foundation::IInspectable GlobalAppearanceViewModel::CurrentTheme()
    {
        return _GlobalSettings.CurrentTheme(_WindowSettings);
    }

    // Get the name out of the newly selected item, stash that as the Theme name
    // set for the globals. That controls which theme is actually the current
    // theme.
    void GlobalAppearanceViewModel::CurrentTheme(const winrt::Windows::Foundation::IInspectable& tag)
    {
        if (const auto& theme{ tag.try_as<Model::Theme>() })
        {
            _WindowSettings.Theme(Model::ThemePair{ theme.Name() });
        }
    }

    // Method Description:
    // - Convert the names of the inbox themes to some more descriptive,
    //   well-known values. If the passed in theme isn't an inbox one, then just
    //   return its set Name.
    //    - "light" becomes "Light"
    //    - "dark" becomes "Dark"
    //    - "system" becomes "Use Windows theme"
    // - These values are all localized based on the app language.
    // Arguments:
    // - theme: the theme to get the display name for.
    // Return Value:
    // - the potentially localized name to use for this Theme.
    winrt::hstring GlobalAppearanceViewModel::ThemeNameConverter(const Model::Theme& theme)
    {
        if (theme.Name() == darkThemeName)
        {
            return RS_(L"Globals_ThemeDark/Content");
        }
        else if (theme.Name() == lightThemeName)
        {
            return RS_(L"Globals_ThemeLight/Content");
        }
        else if (theme.Name() == systemThemeName)
        {
            return RS_(L"Globals_ThemeSystem/Content");
        }
        else if (theme.Name() == legacyDarkThemeName)
        {
            return RS_(L"Globals_ThemeDarkLegacy/Content");
        }
        else if (theme.Name() == legacyLightThemeName)
        {
            return RS_(L"Globals_ThemeLightLegacy/Content");
        }
        else if (theme.Name() == legacySystemThemeName)
        {
            return RS_(L"Globals_ThemeSystemLegacy/Content");
        }
        return theme.Name();
    }

    bool GlobalAppearanceViewModel::InvertedDisableAnimations()
    {
        return !_WindowSettings.DisableAnimations();
    }

    void GlobalAppearanceViewModel::InvertedDisableAnimations(bool value)
    {
        _WindowSettings.DisableAnimations(!value);
    }

    bool GlobalAppearanceViewModel::TabWidthModeEnabled()
    {
        const auto position = _WindowSettings.TabPosition();
        return position != Model::TabPosition::Left && position != Model::TabPosition::Right;
    }

    // The exact mirror of TabWidthModeEnabled: the new tab button only has
    // somewhere to move to when the strip is a column. A horizontal strip puts
    // the button beside the tabs whatever this says.
    bool GlobalAppearanceViewModel::NewTabButtonPositionEnabled()
    {
        const auto position = _WindowSettings.TabPosition();
        return position == Model::TabPosition::Left || position == Model::TabPosition::Right;
    }

    // Both dropdowns' IsEnabled depend on the tab position dropdown, and nothing
    // else would tell them that the position moved -- the bindable enum setter
    // writes straight through to the settings without raising anything. So say
    // so here.
    void GlobalAppearanceViewModel::TabPositionChanged(const winrt::Windows::Foundation::IInspectable& /* sender */, const Controls::SelectionChangedEventArgs& /* args */)
    {
        _NotifyChanges(L"TabWidthModeEnabled", L"NewTabButtonPositionEnabled");
    }

    winrt::Windows::Foundation::IReference<Microsoft::Terminal::Core::Color> GlobalAppearanceViewModel::CurrentInactivePaneDimColor()
    {
        if (const auto text = _WindowSettings.InactivePaneDimColor(); !text.empty())
        {
            try
            {
                return static_cast<Microsoft::Terminal::Core::Color>(::Microsoft::Console::Utils::ColorFromHexString(winrt::to_string(text)));
            }
            CATCH_LOG();
        }
        return nullptr;
    }

    void GlobalAppearanceViewModel::CurrentInactivePaneDimColor(const winrt::Windows::Foundation::IReference<Microsoft::Terminal::Core::Color>& value)
    {
        const auto text = value ? winrt::to_hstring(::Microsoft::Console::Utils::ColorToHexString(til::color{ value.Value() })) : winrt::hstring{};
        if (_WindowSettings.InactivePaneDimColor() != text)
        {
            _WindowSettings.InactivePaneDimColor(text);
            _NotifyChanges(L"CurrentInactivePaneDimColor");
        }
    }

    // The docked size is a fraction of the screen for a window that is docked to
    // an edge. With no edge chosen there is nothing for it to be a fraction of.
    bool GlobalAppearanceViewModel::DockSizeEnabled()
    {
        return _WindowSettings.DockWindow() != Model::WindowDock::Off;
    }

    // Same reason as TabPositionChanged: GETSET_BINDABLE_ENUM_SETTING's setter
    // writes straight through without raising PropertyChanged, so the slider
    // would otherwise stay greyed until the page was rebuilt.
    void GlobalAppearanceViewModel::DockWindowChanged(const winrt::Windows::Foundation::IInspectable& /* sender */, const Controls::SelectionChangedEventArgs& /* args */)
    {
        _NotifyChanges(L"DockSizeEnabled");
    }

    void GlobalAppearanceViewModel::ShowTitlebarToggled(const winrt::Windows::Foundation::IInspectable& /* sender */, const RoutedEventArgs& /* args */)
    {
        // Set AlwaysShowTabs to true if ShowTabsInTitlebar was toggled OFF -> ON
        if (!ShowTabsInTitlebar())
        {
            AlwaysShowTabs(true);
        }
    }

}
