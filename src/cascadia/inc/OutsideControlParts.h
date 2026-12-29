// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the question about a program outside, the list under the badge, the
// Outside control settings page and the Activity page have in common: colours,
// icons, words and the reason a program gave (doc/control-pipe.md, "Asking
// first"). Included by TerminalApp and by the settings editor. Each has its own
// copy of the strings this uses, all of them named OutsideParts_*.
//
// Colours and icons are those of the link card.
//
// Everything a program sent is only ever the Text of a TextBlock or a Run. None
// of it goes near XamlReader, a link or anything else that can be pressed.

#pragma once

#include <LibraryResources.h>

#include <winrt/Microsoft.Terminal.Settings.Model.h>
#include <winrt/Microsoft.Terminal.UI.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Markup.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>

#include <array>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "FileIcons.h"
#include "../TerminalControl/LinkCardIcons.h"

namespace OutsideParts
{
    namespace WUX = winrt::Windows::UI::Xaml;
    namespace WUXC = winrt::Windows::UI::Xaml::Controls;
    namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;

    inline constexpr std::wstring_view MonoFamily{ L"Cascadia Mono, Consolas" };

    enum class Tone
    {
        Text,
        Quiet,
        Card,
        Edge,
        Band,
        Code,
        Divider,
        Control,
        ControlEdge,
        FieldEdge,
        Hover,
        Selected,
        Accent,
        OnAccent,
        Need,
        Bad,
        Good,
        Warm,
        WarmText,
        Shadow,
        Clear,
    };

    // Beside those of the link card.
    enum class Mark
    {
        Say,
        Shield,
        No,
        Clock,
        Eye,
        Type,
        Act,
        Front,
        Remote,
        Key,
        Search,
        Check,
        Warn,
        Close,
        Plus,
        Down,
        Up,
        Right,
        Retry,
        Settings,
        More,
        Terminal,
    };

    namespace details
    {
        using GlyphPaths = ::Microsoft::Terminal::LinkCard::GlyphPaths;

        inline GlyphPaths PathsOf(Mark mark) noexcept
        {
            using ::Microsoft::Terminal::LinkCard::Glyph;
            const auto card = [](Glyph glyph) { return ::Microsoft::Terminal::LinkCard::GlyphData.at(static_cast<size_t>(glyph)); };
            switch (mark)
            {
            case Mark::Say:
                return { L"M 4 4 h 12 a 1.2 1.2 0 0 1 1.2 1.2 v 7.6 A 1.2 1.2 0 0 1 16 14 h -5.5 L 7 17 v -3 H 4 a 1.2 1.2 0 0 1 -1.2 -1.2 V 5.2 A 1.2 1.2 0 0 1 4 4 z M 6.5 7.6 h 7 M 6.5 10.4 h 4.5", L"" };
            case Mark::Shield:
                return { L"M 10 3 l 5.5 2 v 4.5 c 0 3.5 -2.3 6 -5.5 7.5 c -3.2 -1.5 -5.5 -4 -5.5 -7.5 V 5 z", L"" };
            case Mark::No:
                return { L"M 3.5 10 a 6.5 6.5 0 1 0 13 0 a 6.5 6.5 0 1 0 -13 0 z M 5.5 14.5 l 9 -9", L"" };
            case Mark::Clock:
                return card(Glyph::Ticket);
            case Mark::Eye:
                return { L"M 2.5 10 c 1.7 -3.2 4.3 -4.8 7.5 -4.8 s 5.8 1.6 7.5 4.8 c -1.7 3.2 -4.3 4.8 -7.5 4.8 S 4.2 13.2 2.5 10 z M 7.8 10 a 2.2 2.2 0 1 0 4.4 0 a 2.2 2.2 0 1 0 -4.4 0 z", L"" };
            case Mark::Type:
                return { L"M 10 4.5 v 11 M 7.5 3.5 c 1.5 0 2.5 0.5 2.5 1.5 c 0 -1 1 -1.5 2.5 -1.5 M 7.5 16.5 c 1.5 0 2.5 -0.5 2.5 -1.5 c 0 1 1 1.5 2.5 1.5 M 7 7.5 H 4 A 1 1 0 0 0 3 8.5 v 3 a 1 1 0 0 0 1 1 h 3 M 13 7.5 h 3 a 1 1 0 0 1 1 1 v 3 a 1 1 0 0 1 -1 1 h -3", L"" };
            case Mark::Act:
                return { L"M 11.5 3 L 5 11 h 4.5 l -1 6 L 15 9 h -4.5 z", L"" };
            case Mark::Front:
                return { L"M 8.5 3.5 h 6.5 a 1.5 1.5 0 0 1 1.5 1.5 v 5.5 a 1.5 1.5 0 0 1 -1.5 1.5 h -6.5 a 1.5 1.5 0 0 1 -1.5 -1.5 v -5.5 a 1.5 1.5 0 0 1 1.5 -1.5 z M 4.5 7.5 A 1.5 1.5 0 0 0 3.5 9 v 6 a 1.5 1.5 0 0 0 1.5 1.5 h 7 a 1.5 1.5 0 0 0 1.5 -1.5", L"" };
            case Mark::Remote:
                return { L"M 3.5 5.5 L 8 10 l -4.5 4.5 M 16.5 5.5 L 12 10 l 4.5 4.5", L"" };
            case Mark::Key:
                return { L"M 4 12.5 a 3 3 0 1 0 6 0 a 3 3 0 1 0 -6 0 z M 9.2 10.3 L 16 3.5 M 13 6.5 l 2.5 2.5", L"" };
            case Mark::Search:
                return { L"M 4 9 a 5 5 0 1 0 10 0 a 5 5 0 1 0 -10 0 z M 13 13 l 3.5 3.5", L"" };
            case Mark::Check:
                return card(Glyph::Check);
            case Mark::Warn:
                return card(Glyph::Warn);
            case Mark::Close:
                return card(Glyph::Close);
            case Mark::Plus:
                return card(Glyph::Plus);
            case Mark::Down:
                return card(Glyph::Down);
            case Mark::Up:
                return card(Glyph::Up);
            case Mark::Right:
                return { L"M 8 5.5 l 4.5 4.5 L 8 14.5", L"" };
            case Mark::Retry:
                return card(Glyph::Retry);
            case Mark::Settings:
                return card(Glyph::Settings);
            case Mark::More:
                return card(Glyph::More);
            case Mark::Terminal:
            default:
                return card(Glyph::Terminal);
            }
        }

        // What each tone is called in the dictionary below, in the order of Tone.
        inline constexpr std::array ToneKeys{
            L"OutsideText", L"OutsideQuiet", L"OutsideCard", L"OutsideEdge", L"OutsideBand", L"OutsideCode", L"OutsideDivider", L"OutsideControl", L"OutsideControlEdge", L"OutsideFieldEdge", L"OutsideHover", L"OutsideSelected", L"OutsideAccent", L"OutsideOnAccent", L"OutsideNeed", L"OutsideBad", L"OutsideGood", L"OutsideWarm", L"OutsideWarmText", L"OutsideShadow", L"OutsideClear"
        };
        static_assert(ToneKeys.size() == static_cast<size_t>(Tone::Clear) + 1);

        // In pieces, because a string literal has a limit.
        inline std::wstring Dictionary()
        {
            struct Color
            {
                const wchar_t* key;
                const wchar_t* light;
                const wchar_t* dark;
                const wchar_t* contrast;
            };
            static constexpr auto text = L"{ThemeResource SystemColorWindowTextColor}";
            static constexpr auto window = L"{ThemeResource SystemColorWindowColor}";
            static constexpr auto high = L"{ThemeResource SystemColorHighlightColor}";
            static constexpr auto onHigh = L"{ThemeResource SystemColorHighlightTextColor}";
            static constexpr std::array colors{
                Color{ L"OutsideText", L"#E4000000", L"#FFFFFF", text },
                Color{ L"OutsideQuiet", L"#A6000000", L"#B8FFFFFF", text },
                Color{ L"OutsideCard", L"#FFFFFF", L"#2C2C2C", window },
                Color{ L"OutsideEdge", L"#6B757575", L"#4A4A4A", text },
                Color{ L"OutsideBand", L"#F3F3F3", L"#222222", window },
                Color{ L"OutsideCode", L"#F3F3F3", L"#1F1F1F", window },
                Color{ L"OutsideDivider", L"#17000000", L"#1AFFFFFF", text },
                Color{ L"OutsideControl", L"#FDFDFD", L"#383838", L"{ThemeResource SystemColorButtonFaceColor}" },
                Color{ L"OutsideControlEdge", L"#21000000", L"#454545", L"{ThemeResource SystemColorButtonTextColor}" },
                Color{ L"OutsideFieldEdge", L"#3D000000", L"#454545", L"{ThemeResource SystemColorButtonTextColor}" },
                Color{ L"OutsideHover", L"#0D000000", L"#12FFFFFF", L"#00FFFFFF" },
                Color{ L"OutsideSelected", L"#17000000", L"#1FFFFFFF", L"#00FFFFFF" },
                Color{ L"OutsideAccent", L"{ThemeResource SystemAccentColorDark1}", L"{ThemeResource SystemAccentColorLight2}", high },
                Color{ L"OutsideOnAccent", L"#FFFFFF", L"#000000", onHigh },
                Color{ L"OutsideNeed", L"#B3470A", L"#FFAB70", text },
                Color{ L"OutsideBad", L"#97231D", L"#FFB4AE", text },
                Color{ L"OutsideGood", L"#0E5A28", L"#8CE5A9", text },
                Color{ L"OutsideWarm", L"#FBEFCC", L"#453710", window },
                Color{ L"OutsideWarmText", L"#5F4200", L"#F6D67A", text },
                Color{ L"OutsideShadow", L"#05000000", L"#0F000000", L"#00FFFFFF" },
                Color{ L"OutsideClear", L"#00FFFFFF", L"#00FFFFFF", L"#00FFFFFF" },
                // The ring of what is pointed at. Without it nothing shows in a contrast theme.
                Color{ L"OutsideHoverEdge", L"#00FFFFFF", L"#00FFFFFF", high },
            };

            std::wstring out{ LR"(<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><ResourceDictionary.ThemeDictionaries>)" };
            for (const auto& [theme, color] : std::array<std::pair<const wchar_t*, const wchar_t * Color::*>, 3>{ { { L"Light", &Color::light }, { L"Dark", &Color::dark }, { L"HighContrast", &Color::contrast } } })
            {
                out.append(L"<ResourceDictionary x:Key=\"").append(theme).append(L"\">");
                for (const auto& one : colors)
                {
                    out.append(L"<SolidColorBrush x:Key=\"").append(one.key).append(L"\" Color=\"").append(one.*color).append(L"\"/>");
                }
                out.append(L"</ResourceDictionary>");
            }
            out.append(LR"(</ResourceDictionary.ThemeDictionaries>
<Style x:Key="OutsideSubtle" TargetType="Button">
<Setter Property="Foreground" Value="{ThemeResource OutsideText}"/><Setter Property="Background" Value="{ThemeResource OutsideClear}"/><Setter Property="BorderBrush" Value="{ThemeResource OutsideClear}"/><Setter Property="BorderThickness" Value="1"/><Setter Property="CornerRadius" Value="4"/>
<Setter Property="FontSize" Value="14"/><Setter Property="FontWeight" Value="Normal"/><Setter Property="MinWidth" Value="32"/><Setter Property="MinHeight" Value="0"/><Setter Property="Height" Value="32"/><Setter Property="Padding" Value="8,0"/>
<Setter Property="HorizontalAlignment" Value="Left"/><Setter Property="VerticalAlignment" Value="Center"/><Setter Property="HorizontalContentAlignment" Value="Center"/>
<Setter Property="UseSystemFocusVisuals" Value="True"/><Setter Property="FocusVisualPrimaryBrush" Value="{ThemeResource OutsideText}"/><Setter Property="FocusVisualPrimaryThickness" Value="2"/><Setter Property="FocusVisualSecondaryThickness" Value="0"/><Setter Property="FocusVisualMargin" Value="-1"/>
<Setter Property="Template"><Setter.Value><ControlTemplate TargetType="Button">
<Grid Background="{TemplateBinding Background}" CornerRadius="{TemplateBinding CornerRadius}">
<VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates"><VisualState x:Name="Normal"/>
<VisualState x:Name="PointerOver"><VisualState.Setters><Setter Target="Wash.Background" Value="{ThemeResource OutsideHover}"/><Setter Target="Ring.BorderBrush" Value="{ThemeResource OutsideHoverEdge}"/></VisualState.Setters></VisualState>
<VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Wash.Background" Value="{ThemeResource OutsideSelected}"/><Setter Target="Ring.BorderBrush" Value="{ThemeResource OutsideHoverEdge}"/></VisualState.Setters></VisualState>
<VisualState x:Name="Disabled"><VisualState.Setters><Setter Target="Inner.Opacity" Value="0.5"/></VisualState.Setters></VisualState></VisualStateGroup></VisualStateManager.VisualStateGroups>
<Border x:Name="Wash" BorderBrush="{TemplateBinding BorderBrush}" BorderThickness="{TemplateBinding BorderThickness}" CornerRadius="{TemplateBinding CornerRadius}"/>
<Border x:Name="Ring" BorderThickness="1" CornerRadius="{TemplateBinding CornerRadius}"/>
<ContentPresenter x:Name="Inner" Padding="{TemplateBinding Padding}" HorizontalAlignment="{TemplateBinding HorizontalContentAlignment}" VerticalAlignment="Center" Content="{TemplateBinding Content}"/>
</Grid></ControlTemplate></Setter.Value></Setter></Style>
<Style x:Key="OutsideButton" TargetType="Button" BasedOn="{StaticResource OutsideSubtle}"><Setter Property="Background" Value="{ThemeResource OutsideControl}"/><Setter Property="BorderBrush" Value="{ThemeResource OutsideControlEdge}"/><Setter Property="Padding" Value="11,0"/></Style>
<Style x:Key="OutsideAccentButton" TargetType="Button" BasedOn="{StaticResource OutsideSubtle}"><Setter Property="Background" Value="{ThemeResource OutsideAccent}"/><Setter Property="Foreground" Value="{ThemeResource OutsideOnAccent}"/><Setter Property="Padding" Value="11,0"/></Style>
<Style x:Key="OutsideRow" TargetType="Button" BasedOn="{StaticResource OutsideSubtle}"><Setter Property="HorizontalAlignment" Value="Stretch"/><Setter Property="HorizontalContentAlignment" Value="Stretch"/><Setter Property="Height" Value="36"/><Setter Property="FocusVisualMargin" Value="1"/></Style>
)");
            out.append(LR"(<Style x:Key="OutsideChoice" TargetType="RadioButton">
<Setter Property="Foreground" Value="{ThemeResource OutsideText}"/><Setter Property="Background" Value="{ThemeResource OutsideClear}"/><Setter Property="FontSize" Value="13"/><Setter Property="MinWidth" Value="0"/><Setter Property="MinHeight" Value="0"/><Setter Property="Height" Value="28"/><Setter Property="Padding" Value="11,0"/><Setter Property="CornerRadius" Value="4"/>
<Setter Property="UseSystemFocusVisuals" Value="True"/><Setter Property="FocusVisualPrimaryBrush" Value="{ThemeResource OutsideText}"/><Setter Property="FocusVisualPrimaryThickness" Value="2"/><Setter Property="FocusVisualSecondaryThickness" Value="0"/><Setter Property="FocusVisualMargin" Value="-1"/>
<Setter Property="Template"><Setter.Value><ControlTemplate TargetType="RadioButton">
<Grid x:Name="All" CornerRadius="{TemplateBinding CornerRadius}">
<VisualStateManager.VisualStateGroups>
<VisualStateGroup x:Name="CommonStates"><VisualState x:Name="Normal"/><VisualState x:Name="PointerOver"><VisualState.Setters><Setter Target="Wash.Background" Value="{ThemeResource OutsideHover}"/></VisualState.Setters></VisualState><VisualState x:Name="Pressed"><VisualState.Setters><Setter Target="Wash.Background" Value="{ThemeResource OutsideSelected}"/></VisualState.Setters></VisualState><VisualState x:Name="Disabled"><VisualState.Setters><Setter Target="All.Opacity" Value="0.45"/></VisualState.Setters></VisualState></VisualStateGroup>
<VisualStateGroup x:Name="CheckStates"><VisualState x:Name="Checked"><VisualState.Setters><Setter Target="Face.Opacity" Value="1"/><Setter Target="Inner.Foreground" Value="{ThemeResource OutsideOnAccent}"/></VisualState.Setters></VisualState><VisualState x:Name="Unchecked"/><VisualState x:Name="Indeterminate"/></VisualStateGroup>
</VisualStateManager.VisualStateGroups>
<Border x:Name="Face" Background="{ThemeResource OutsideAccent}" CornerRadius="{TemplateBinding CornerRadius}" Opacity="0"/>
<Border x:Name="Wash" CornerRadius="{TemplateBinding CornerRadius}" Background="{TemplateBinding Background}"/>
<ContentPresenter x:Name="Inner" Padding="{TemplateBinding Padding}" HorizontalAlignment="Center" VerticalAlignment="Center" Content="{TemplateBinding Content}" Foreground="{TemplateBinding Foreground}"/>
</Grid></ControlTemplate></Setter.Value></Setter></Style>
</ResourceDictionary>)");
            return out;
        }

        inline bool IsContrast() noexcept
        {
            HIGHCONTRASTW contrast{ sizeof(contrast) };
            return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && WI_IsFlagSet(contrast.dwFlags, HCF_HIGHCONTRASTON);
        }

        inline winrt::Windows::UI::Color Mix(const winrt::Windows::UI::Color& over, const winrt::Windows::UI::Color& under, double share) noexcept
        {
            const auto one = [&](uint8_t a, uint8_t b) { return static_cast<uint8_t>(a * share + b * (1 - share) + 0.5); };
            return { 255, one(over.R, under.R), one(over.G, under.G), one(over.B, under.B) };
        }
    }

    inline WUX::Thickness Sides(double left, double top, double right, double bottom)
    {
        return WUX::ThicknessHelper::FromLengths(left, top, right, bottom);
    }

    template<typename Handler>
    auto Guarded(Handler handler)
    {
        return [handler = std::move(handler)](auto&&... args) mutable {
            try
            {
                handler(std::forward<decltype(args)>(args)...);
            }
            CATCH_LOG();
        };
    }

    // Colours and parts for one theme. Whoever draws with it draws again when the
    // theme changes.
    class Kit
    {
    public:
        explicit Kit(WUX::ElementTheme theme) :
            _dark{ theme == WUX::ElementTheme::Dark },
            _contrast{ details::IsContrast() },
            _resources{ WUX::Markup::XamlReader::Load(winrt::hstring{ details::Dictionary() }).as<WUX::ResourceDictionary>() }
        {
            _colors = _resources.ThemeDictionaries().Lookup(winrt::box_value(_contrast ? L"HighContrast" : _dark ? L"Dark" :
                                                                                                                     L"Light"))
                          .as<WUX::ResourceDictionary>();
        }

        bool IsDark() const noexcept { return _dark; }

        // For the resources of the outermost element that buttons are put in,
        // and of no other: XAML refuses to share them.
        const WUX::ResourceDictionary& Resources() const noexcept { return _resources; }

        WUX::Media::Brush Brush(Tone tone) const
        {
            return _colors.Lookup(winrt::box_value(details::ToneKeys.at(static_cast<size_t>(tone)))).as<WUX::Media::Brush>();
        }

        winrt::Windows::UI::Color Color(Tone tone) const
        {
            return Brush(tone).as<WUX::Media::SolidColorBrush>().Color();
        }

        // Behind a reason: a little of the colour of its edge.
        winrt::Windows::UI::Color Tint(Tone tone) const
        {
            const auto share = _contrast ? 0.0 : !_dark ? 0.09 :
                               tone == Tone::Accent     ? 0.16 :
                                                          0.14;
            return details::Mix(Color(tone), Color(Tone::Card), share);
        }

        WUX::Style Style(std::wstring_view key) const
        {
            return _resources.Lookup(winrt::box_value(winrt::hstring{ key })).as<WUX::Style>();
        }

        WUXC::Viewbox Icon(Mark mark, Tone tone, double size) const
        {
            static constexpr std::wstring_view markup{
                LR"(<Viewbox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" IsHitTestVisible="False"><Canvas Width="20" Height="20"><Path Data="{}" StrokeEndLineCap="Round" StrokeLineJoin="Round" StrokeStartLineCap="Round" /><Path Data="{}" /></Canvas></Viewbox>)"
            };
            const auto paths = details::PathsOf(mark);
            const auto box = WUX::Markup::XamlReader::Load(winrt::hstring{ fmt::format(fmt::runtime(markup), paths.stroke, paths.fill) }).as<WUXC::Viewbox>();
            const auto parts = box.Child().as<WUXC::Canvas>().Children();
            const auto brush = Brush(tone);
            const auto stroke = parts.GetAt(0).as<WUX::Shapes::Path>();
            stroke.Stroke(brush);
            stroke.StrokeThickness(size < 16 ? 1.6 : 1.35);
            parts.GetAt(1).as<WUX::Shapes::Path>().Fill(brush);
            box.Width(size);
            box.Height(size);
            box.VerticalAlignment(WUX::VerticalAlignment::Center);
            _silent(box);
            return box;
        }

        WUXC::TextBlock Text(const winrt::hstring& text, Tone tone = Tone::Text, double size = 14, bool strong = false) const
        {
            WUXC::TextBlock block;
            block.Text(text);
            block.FontSize(size);
            block.LineHeight(size > 14 ? 22 : size > 13 ? 20 :
                                          size > 12     ? 18 :
                                                          16);
            block.LineStackingStrategy(WUX::LineStackingStrategy::BlockLineHeight);
            block.TextTrimming(WUX::TextTrimming::CharacterEllipsis);
            block.VerticalAlignment(WUX::VerticalAlignment::Center);
            block.Foreground(Brush(tone));
            if (strong)
            {
                block.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
            }
            return block;
        }

        WUXC::TextBlock Mono(const winrt::hstring& text, Tone tone = Tone::Text, double size = 13, bool strong = false) const
        {
            const auto block = Text(text, tone, size, strong);
            block.FontFamily(WUX::Media::FontFamily{ winrt::hstring{ MonoFamily } });
            return block;
        }

        WUXC::TextBlock Wrapped(const WUXC::TextBlock& block) const
        {
            block.TextWrapping(WUX::TextWrapping::Wrap);
            block.TextTrimming(WUX::TextTrimming::None);
            return block;
        }

    private:
        static void _silent(const WUX::DependencyObject& element)
        {
            WUX::Automation::AutomationProperties::SetAccessibilityView(element, WUX::Automation::Peers::AccessibilityView::Raw);
        }

        bool _dark;
        bool _contrast;
        WUX::ResourceDictionary _resources;
        WUX::ResourceDictionary _colors{ nullptr };
    };

    inline WUXC::StackPanel Row(double spacing = 0)
    {
        WUXC::StackPanel panel;
        panel.Orientation(WUXC::Orientation::Horizontal);
        panel.Spacing(spacing);
        return panel;
    }

    inline WUXC::StackPanel Column(double spacing = 0)
    {
        WUXC::StackPanel panel;
        panel.Spacing(spacing);
        return panel;
    }

    // Widths: 0 is as wide as it needs, below 0 a share of what is left.
    inline WUXC::Grid Columns(std::initializer_list<double> widths, double spacing = 0)
    {
        WUXC::Grid grid;
        grid.ColumnSpacing(spacing);
        for (const auto width : widths)
        {
            WUXC::ColumnDefinition column;
            column.Width(width == 0 ? WUX::GridLengthHelper::Auto() :
                         width < 0  ? WUX::GridLengthHelper::FromValueAndType(-width, WUX::GridUnitType::Star) :
                                      WUX::GridLengthHelper::FromPixels(width));
            grid.ColumnDefinitions().Append(column);
        }
        return grid;
    }

    template<typename T>
    T At(const WUXC::Grid& grid, int32_t column, const T& element)
    {
        WUXC::Grid::SetColumn(element, column);
        grid.Children().Append(element);
        return element;
    }

    inline void Name(const WUX::DependencyObject& element, const winrt::hstring& name)
    {
        WUX::Automation::AutomationProperties::SetName(element, name);
    }

    inline void Tip(const WUX::DependencyObject& element, const winrt::hstring& text)
    {
        WUXC::ToolTipService::SetToolTip(element, text.empty() ? nullptr : winrt::box_value(text));
    }

    // Whether streamer mode put dots into the text of this, see UI::HiddenText.
    inline bool HasHidden(const WUX::DependencyObject& element)
    {
        namespace Documents = WUX::Documents;
        const auto isHidden = [](const auto& self, const Documents::InlineCollection& inlines) -> bool {
            return std::any_of(inlines.begin(), inlines.end(), [&](const Documents::Inline& one) {
                if (const auto run = one.try_as<Documents::Run>())
                {
                    return winrt::Microsoft::Terminal::UI::HiddenText::Real(run) != run.Text();
                }
                const auto span = one.try_as<Documents::Span>();
                return span && self(self, span.Inlines());
            });
        };
        if (const auto text = element.try_as<WUXC::TextBlock>())
        {
            return isHidden(isHidden, text.Inlines());
        }
        if (const auto panel = element.try_as<WUXC::Panel>())
        {
            const auto children = panel.Children();
            return std::any_of(children.begin(), children.end(), [](const auto& child) { return HasHidden(child); });
        }
        if (const auto border = element.try_as<WUXC::Border>())
        {
            return border.Child() && HasHidden(border.Child());
        }
        const auto control = element.try_as<WUXC::ContentControl>();
        const auto content = control ? control.Content().try_as<WUX::DependencyObject>() : nullptr;
        return content && HasHidden(content);
    }

    // The whole text in a tip, but only while some of it is cut off. The tip hides
    // what the text itself hides.
    inline void TipWhenCut(const WUXC::TextBlock& block, const winrt::hstring& full)
    {
        block.IsTextTrimmedChanged(Guarded([full](const WUXC::TextBlock& sender, auto&&) {
            Tip(sender, !sender.IsTextTrimmed() ? winrt::hstring{} : HasHidden(sender) ? winrt::Microsoft::Terminal::UI::HiddenText::Of(full) : full);
        }));
    }

    // Marks above and below a letter can reach out of their line, onto what stands
    // there. No further than this.
    inline void ClipToSize(const WUX::FrameworkElement& element)
    {
        element.SizeChanged(Guarded([](const winrt::Windows::Foundation::IInspectable& sender, const WUX::SizeChangedEventArgs& e) {
            WUX::Media::RectangleGeometry area;
            area.Rect({ 0, 0, e.NewSize().Width, e.NewSize().Height });
            sender.as<WUX::UIElement>().Clip(area);
        }));
    }

    // A key that is held down presses nothing. The first press of it does, so
    // whoever holds Enter in the terminal and lands on a button has to let go first.
    inline bool IsHeldPress(const WUX::Input::KeyRoutedEventArgs& e)
    {
        using winrt::Windows::System::VirtualKey;
        const auto key = e.OriginalKey();
        return (key == VirtualKey::Enter || key == VirtualKey::Space || key == VirtualKey::GamepadA) && e.KeyStatus().WasKeyDown;
    }

    inline void IgnoreHeldKeys(const WUX::UIElement& element)
    {
        element.PreviewKeyDown(Guarded([](auto&&, const WUX::Input::KeyRoutedEventArgs& e) {
            if (IsHeldPress(e))
            {
                e.Handled(true);
            }
        }));
    }

#pragma region Words

    // A sentence from the resources with things in it that are drawn differently:
    // `piece(0)` stands where {0} is. The text in between goes to `plain`.
    inline void Sentence(std::wstring_view format, const std::function<void(const winrt::hstring&)>& plain, const std::function<void(size_t)>& piece)
    {
        size_t from = 0;
        while (from < format.size())
        {
            const auto open = format.find(L'{', from);
            if (open == std::wstring_view::npos || open + 2 >= format.size() || format[open + 1] < L'0' || format[open + 1] > L'9' || format[open + 2] != L'}')
            {
                break;
            }
            if (open > from)
            {
                plain(winrt::hstring{ format.substr(from, open - from) });
            }
            piece(static_cast<size_t>(format[open + 1] - L'0'));
            from = open + 3;
        }
        if (from < format.size())
        {
            plain(winrt::hstring{ format.substr(from) });
        }
    }

    inline WUX::Documents::Run RunOf(const winrt::hstring& text, bool strong = false)
    {
        WUX::Documents::Run run;
        run.Text(text);
        if (strong)
        {
            run.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
        }
        return run;
    }

    // The same with every piece in bold.
    inline void Say(const WUXC::TextBlock& block, const winrt::hstring& format, const std::vector<winrt::hstring>& pieces)
    {
        const auto inlines = block.Inlines();
        Sentence(
            format,
            [&](const winrt::hstring& text) { inlines.Append(RunOf(text)); },
            [&](size_t index) {
                if (index < pieces.size())
                {
                    inlines.Append(RunOf(pieces[index], true));
                }
            });
    }

    inline winrt::hstring Plain(const winrt::hstring& format, const std::vector<winrt::hstring>& pieces)
    {
        std::wstring out;
        Sentence(
            format,
            [&](const winrt::hstring& text) { out.append(text); },
            [&](size_t index) {
                if (index < pieces.size())
                {
                    out.append(pieces[index]);
                }
            });
        return winrt::hstring{ out };
    }

    // A name a program gave itself is in quotes. One that Windows confirms isn't.
    inline winrt::hstring NameOf(const winrt::hstring& name, MTSM::OutsideHost host)
    {
        if (host == MTSM::OutsideHost::None)
        {
            return name;
        }
        if (name.empty())
        {
            return RS_(L"OutsideParts_NoName");
        }
        return Plain(host == MTSM::OutsideHost::Wsl ? RS_(L"OutsideParts_NameInWsl") : RS_(L"OutsideParts_Name"), { name });
    }

    inline winrt::hstring NameOf(const MTSM::OutsideQuestion& question)
    {
        return NameOf(question.Name(), question.Client().Host());
    }

    // What finds the requests of one program in the activity log: the file of
    // one that Windows knows, else the name it gives.
    inline winrt::hstring SearchFor(MTSM::OutsideHost host, const winrt::hstring& path, const winrt::hstring& name)
    {
        if (host != MTSM::OutsideHost::None || path.empty())
        {
            return name;
        }
        const std::wstring_view whole{ path };
        return winrt::hstring{ whole.substr(whole.find_last_of(L"\\/") + 1) };
    }

    // "Type", "List tabs", "Close tab"; what is done, without where.
    inline winrt::hstring Did(const MTSM::OutsideRequest& request)
    {
        switch (request.Kind())
        {
        case MTSM::OutsideKind::Type:
            return RS_(L"OutsideParts_DidType");
        case MTSM::OutsideKind::Front:
            return RS_(L"OutsideParts_DidFront");
        case MTSM::OutsideKind::Act:
            return !request.ActionName().empty() ? request.ActionName() :
                   request.Op() == L"install-skill" ? RS_(L"OutsideParts_DidInstallSkill") :
                                                      RS_(L"OutsideParts_DidAct");
        case MTSM::OutsideKind::See:
        default:
            return request.Op() == L"list-panes" ? RS_(L"OutsideParts_DidList") :
                   request.Op() == L"hover-cell" ? RS_(L"OutsideParts_DidHover") :
                                                   RS_(L"OutsideParts_DidRead");
        }
    }

    // "in mullion", or only "mullion" after "Bring to the front".
    inline winrt::hstring Where(const MTSM::OutsideRequest& request)
    {
        const auto title = request.TabTitle();
        return title.empty() || request.Kind() == MTSM::OutsideKind::Front ? title : Plain(RS_(L"OutsideParts_InTab"), { title });
    }

    inline Mark MarkOf(MTSM::OutsideKind kind) noexcept
    {
        return kind == MTSM::OutsideKind::Type  ? Mark::Type :
               kind == MTSM::OutsideKind::Act   ? Mark::Act :
               kind == MTSM::OutsideKind::Front ? Mark::Front :
                                                  Mark::Eye;
    }

    // "PowerShell scripts": all that Windows can't tell one of this kind from.
    inline winrt::hstring AllOf(MTSM::OutsideHost host)
    {
        switch (host)
        {
        case MTSM::OutsideHost::PowerShell:
            return RS_(L"OutsideParts_AllPowerShell");
        case MTSM::OutsideHost::CommandPrompt:
            return RS_(L"OutsideParts_AllCommandPrompt");
        case MTSM::OutsideHost::Python:
            return RS_(L"OutsideParts_AllPython");
        case MTSM::OutsideHost::Node:
            return RS_(L"OutsideParts_AllNode");
        case MTSM::OutsideHost::WindowsScript:
            return RS_(L"OutsideParts_AllWindowsScript");
        case MTSM::OutsideHost::VSCode:
            return RS_(L"OutsideParts_AllVSCode");
        case MTSM::OutsideHost::Wsl:
            return RS_(L"OutsideParts_AllWsl");
        default:
            return RS_(L"OutsideParts_AllOther");
        }
    }

    struct Answer
    {
        Mark mark;
        Tone tone;
        winrt::hstring text;
    };

    // How a request ended. `at` is what it is allowed until, for the answers that end.
    Answer AnswerOf(MTSM::OutsideOutcome outcome, MTSM::OutsideKind kind, int64_t at);

    namespace details
    {
        inline constexpr int64_t Second = 1000;
        inline constexpr int64_t Minute = 60 * Second;
        inline constexpr int64_t Hour = 60 * Minute;

        // The parts of a moment on this PC's clock, from milliseconds since 1970.
        inline SYSTEMTIME LocalTimeOf(int64_t when) noexcept
        {
            ULARGE_INTEGER ticks{};
            ticks.QuadPart = (static_cast<uint64_t>(std::max<int64_t>(when, 0)) + 11'644'473'600'000ull) * 10'000ull;
            const FILETIME file{ ticks.LowPart, ticks.HighPart };
            SYSTEMTIME utc{};
            SYSTEMTIME local{};
            FileTimeToSystemTime(&file, &utc);
            SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
            return local;
        }

        // Counts days, so that two moments can be told apart by date.
        inline int64_t DayOf(const SYSTEMTIME& time) noexcept
        {
            auto day = time;
            day.wHour = day.wMinute = day.wSecond = day.wMilliseconds = 0;
            FILETIME file{};
            SystemTimeToFileTime(&day, &file);
            return static_cast<int64_t>(((static_cast<uint64_t>(file.dwHighDateTime) << 32) | file.dwLowDateTime) / 864'000'000'000ull);
        }
    }

    // "18:40", in the user's own format.
    inline winrt::hstring ClockOf(int64_t when)
    {
        const auto time = details::LocalTimeOf(when);
        std::array<wchar_t, 80> text{};
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, text.data(), static_cast<int>(text.size()));
        return winrt::hstring{ text.data() };
    }

    // "just now", "4 min ago", "3 h ago", "yesterday", "64 days ago".
    inline winrt::hstring AgoOf(int64_t when, int64_t now)
    {
        if (when <= 0)
        {
            return RS_(L"OutsideParts_Never");
        }
        const auto passed = std::max<int64_t>(now - when, 0);
        if (passed < details::Minute)
        {
            return RS_(L"OutsideParts_JustNow");
        }
        if (passed < details::Hour)
        {
            return winrt::hstring{ RS_fmt(L"OutsideParts_MinutesAgo", passed / details::Minute) };
        }
        const auto days = details::DayOf(details::LocalTimeOf(now)) - details::DayOf(details::LocalTimeOf(when));
        if (days == 0 || passed < 6 * details::Hour)
        {
            return winrt::hstring{ RS_fmt(L"OutsideParts_HoursAgo", passed / details::Hour) };
        }
        return days == 1 ? RS_(L"OutsideParts_Yesterday") : winrt::hstring{ RS_fmt(L"OutsideParts_DaysAgo", days) };
    }

    // "Today, 17:40", "Yesterday, 09:12", "Thursday 2026-12-03".
    inline winrt::hstring DayOf(int64_t when, int64_t now)
    {
        const auto time = details::LocalTimeOf(when);
        const auto days = details::DayOf(details::LocalTimeOf(now)) - details::DayOf(time);
        if (days == 0 || days == 1)
        {
            return Plain(days == 0 ? RS_(L"OutsideParts_TodayAt") : RS_(L"OutsideParts_YesterdayAt"), { ClockOf(when) });
        }
        std::array<wchar_t, 80> name{};
        std::array<wchar_t, 80> date{};
        // The name in the language of the texts, the numbers the way this PC
        // writes them; the two need not be the same.
        std::array<wchar_t, LOCALE_NAME_MAX_LENGTH> language{};
        LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), language.data(), static_cast<int>(language.size()), 0);
        GetDateFormatEx(language.data(), 0, &time, L"dddd", name.data(), static_cast<int>(name.size()), nullptr);
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &time, nullptr, date.data(), static_cast<int>(date.size()), nullptr);
        return winrt::hstring{ std::wstring{ name.data() } + L" " + date.data() };
    }

    // The date and the time, for whoever wants them instead of "4 min ago".
    inline winrt::hstring DateTimeOf(int64_t when)
    {
        const auto time = details::LocalTimeOf(when);
        std::array<wchar_t, 80> date{};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &time, nullptr, date.data(), static_cast<int>(date.size()), nullptr);
        return winrt::hstring{ std::wstring{ date.data() } + L" " + std::wstring{ ClockOf(when) } };
    }

    inline Answer AnswerOf(MTSM::OutsideOutcome outcome, MTSM::OutsideKind kind, int64_t at)
    {
        using O = MTSM::OutsideOutcome;
        switch (outcome)
        {
        case O::AllowedByYou:
        case O::EnterFollowed:
        case O::AllowedNextTime:
            return { Mark::Check, Tone::Good, RS_(L"OutsideParts_YouAllowed") };
        case O::AlwaysAllowed:
            return { Mark::Check, Tone::Good, RS_(L"OutsideParts_AlwaysAllowed") };
        case O::AllowedForNow:
            return { Mark::Clock, Tone::Good, at > 0 ? winrt::hstring{ RS_fmt(L"OutsideParts_AllowedUntil", std::wstring_view{ ClockOf(at) }) } : RS_(L"OutsideParts_AllowedInTab") };
        case O::AllowedBySetting:
            return kind == MTSM::OutsideKind::See ? Answer{ Mark::Eye, Tone::Quiet, RS_(L"OutsideParts_ReadingAllowed") } :
                                                    Answer{ Mark::Check, Tone::Quiet, RS_(L"OutsideParts_AllowedBySetting") };
        case O::AllAllowed:
            return { Mark::Clock, Tone::Need, at > 0 ? winrt::hstring{ RS_fmt(L"OutsideParts_AllAllowedUntil", std::wstring_view{ ClockOf(at) }) } : RS_(L"OutsideParts_AllAllowed") };
        case O::Blocked:
        case O::RefusedBySetting:
            return { Mark::No, Tone::Bad, RS_(L"OutsideParts_Blocked") };
        case O::RefusedByYou:
            return { Mark::No, Tone::Bad, RS_(L"OutsideParts_YouRefused") };
        case O::NoReason:
            return { Mark::No, Tone::Bad, RS_(L"OutsideParts_NoReason") };
        case O::Busy:
        case O::TooLong:
            return { Mark::No, Tone::Bad, RS_(L"OutsideParts_Refused") };
        case O::NoAnswer:
        case O::Away:
        case O::HungUp:
            return { Mark::Clock, Tone::Need, RS_(L"OutsideParts_NoAnswer") };
        case O::NotAsked:
        default:
            return { Mark::Close, Tone::Quiet, RS_(L"OutsideParts_NotDone") };
        }
    }

    // What came of something that was allowed and yet not done. Empty if it was.
    inline winrt::hstring ResultOf(const MTSM::OutsideEntry& entry)
    {
        using O = MTSM::OutsideOutcome;
        const auto outcome = entry.Outcome();
        const auto allowed = outcome == O::AllowedByYou || outcome == O::EnterFollowed || outcome == O::AllowedNextTime || outcome == O::AlwaysAllowed || outcome == O::AllowedForNow || outcome == O::AllowedBySetting || outcome == O::AllAllowed;
        const auto result = entry.Result();
        return !allowed || entry.Ok() || result.empty() ? winrt::hstring{} : result == L"changed" ? RS_(L"OutsideParts_ChangedMeanwhile") : result;
    }

#pragma endregion

    // The program as Windows confirms it, never one it claims to be.
    inline WUX::FrameworkElement ProgramIcon(const Kit& kit, MTSM::OutsideHost host, const winrt::hstring& path, double size)
    {
        WUXC::Border frame;
        frame.Width(size);
        frame.Height(size);
        WUX::Automation::AutomationProperties::SetAccessibilityView(frame, WUX::Automation::Peers::AccessibilityView::Raw);

        const auto fileType = [&](std::wstring_view type) {
            WUX::Media::Imaging::SvgImageSource source{ winrt::Windows::Foundation::Uri{ ::Microsoft::Terminal::FileIcons::UriForType(type, kit.IsDark()) } };
            // Without a size of its own it is drawn once at the size of the
            // image, which is nothing until the first layout.
            source.RasterizePixelWidth(size * 3);
            source.RasterizePixelHeight(size * 3);
            WUXC::Image image;
            image.Source(source);
            image.Stretch(WUX::Media::Stretch::Uniform);
            return image;
        };
        const auto ofFile = [&]() -> WUX::UIElement {
            // The picture in the file itself. A program without one gets the plain icon.
            if (!path.empty())
            {
                try
                {
                    if (const auto icon = winrt::Microsoft::Terminal::UI::IconPathConverter::IconWUX(path))
                    {
                        icon.Width(size);
                        icon.Height(size);
                        return icon;
                    }
                }
                CATCH_LOG();
            }
            return fileType(L"executable");
        };

        switch (host)
        {
        case MTSM::OutsideHost::PowerShell:
            frame.Child(fileType(L"powershell"));
            break;
        case MTSM::OutsideHost::Python:
            frame.Child(fileType(L"python"));
            break;
        case MTSM::OutsideHost::Node:
            frame.Child(fileType(L"javascript"));
            break;
        case MTSM::OutsideHost::Wsl:
        {
            WUX::Media::Imaging::BitmapImage source{ winrt::Windows::Foundation::Uri{ L"ms-appx:///ProfileIcons/{9acb9455-ca41-5af7-950f-6bca1bc9722f}.png" } };
            WUXC::Image image;
            image.Source(source);
            image.Stretch(WUX::Media::Stretch::Uniform);
            frame.Child(image);
            break;
        }
        case MTSM::OutsideHost::Unknown:
            frame.Child(kit.Icon(Mark::Warn, Tone::Need, size - 2));
            break;
        default:
            frame.Child(ofFile());
            break;
        }
        return frame;
    }

    inline WUXC::Button Pressable(const Kit& kit, std::wstring_view style, const WUX::UIElement& content, const winrt::hstring& name, const winrt::hstring& tip, std::function<void()> click)
    {
        WUXC::Button button;
        button.Style(kit.Style(style));
        button.Content(content);
        if (const auto row = content.try_as<WUX::FrameworkElement>(); row && style == L"OutsideRow")
        {
            ClipToSize(row);
        }
        Name(button, name);
        Tip(button, tip);
        if (click)
        {
            button.Click(Guarded([click = std::move(click)](auto&&, auto&&) { click(); }));
        }
        return button;
    }

    inline WUXC::Button TextButton(const Kit& kit, std::wstring_view style, const winrt::hstring& text, const winrt::hstring& tip, std::function<void()> click)
    {
        const auto label = kit.Text(text, style == L"OutsideAccentButton" ? Tone::OnAccent : Tone::Text);
        return Pressable(kit, style, label, text, tip, std::move(click));
    }

    inline WUXC::Button IconButton(const Kit& kit, Mark mark, const winrt::hstring& name, std::function<void()> click)
    {
        const auto button = Pressable(kit, L"OutsideSubtle", kit.Icon(mark, Tone::Text, 16), name, name, std::move(click));
        button.Padding(WUX::ThicknessHelper::FromUniformLength(0));
        return button;
    }

    struct Fact
    {
        winrt::hstring label;
        winrt::hstring value;
        bool mono{ false };
        // Put after the value.
        WUX::FrameworkElement extra{ nullptr };
    };

    // `selectable`: text that can be selected takes the keyboard when it is clicked.
    inline WUXC::Grid Facts(const Kit& kit, const std::vector<Fact>& facts, double labelWidth, double gap, bool selectable)
    {
        const auto grid = Columns({ labelWidth, -1 }, 12);
        grid.RowSpacing(gap);
        for (const auto& fact : facts)
        {
            const auto row = static_cast<int32_t>(grid.RowDefinitions().Size());
            WUXC::RowDefinition definition;
            definition.Height(WUX::GridLengthHelper::Auto());
            grid.RowDefinitions().Append(definition);

            const auto label = At(grid, 0, kit.Text(fact.label, Tone::Quiet, 13));
            label.VerticalAlignment(WUX::VerticalAlignment::Top);
            WUXC::Grid::SetRow(label, row);

            const auto value = kit.Wrapped(fact.mono ? kit.Mono(fact.value) : kit.Text(fact.value, Tone::Text, 13));
            value.IsTextSelectionEnabled(selectable);
            Name(value, winrt::hstring{ std::wstring{ fact.label } + L": " + fact.value });
            if (fact.extra)
            {
                const auto line = Row(10);
                line.Children().Append(value);
                line.Children().Append(fact.extra);
                WUXC::Grid::SetRow(line, row);
                At(grid, 1, line);
            }
            else
            {
                WUXC::Grid::SetRow(value, row);
                At(grid, 1, value);
            }
        }
        return grid;
    }

#pragma region The reason

    // One request's reason, and what it is the reason for if there are several.
    struct Reason
    {
        winrt::hstring what;
        bool whatIsText{ false };
        MTSM::OutsideReason reason{ nullptr };
    };

    struct ReasonLook
    {
        bool open{ false };
        // Given the button that opens and folds it, to say what a press does.
        std::function<void(const WUXC::Button&, bool open)> wire;
        // Given what it scrolls in, for whoever draws it anew at the same place.
        std::function<void(const WUXC::ScrollViewer&)> scrolls;
    };

    namespace details
    {
        inline constexpr double FoldedHeight = 76;
        inline constexpr double OpenHeight = 264;

        inline void AppendSpans(const Kit& kit, const WUXC::TextBlock& block, const winrt::Windows::Foundation::Collections::IVectorView<MTSM::OutsideSpan>& spans, bool isCodeBlock)
        {
            WUX::Documents::TextHighlighter code;
            code.Background(kit.Brush(Tone::Code));
            code.Foreground(kit.Brush(Tone::Text));
            int32_t at = 0;
            auto isNewLine = true;
            for (const auto& span : spans)
            {
                std::wstring text{ span.Text };
                if (!isCodeBlock)
                {
                    // Where a picture was left out nothing stands in its line. An
                    // empty line never means anything here: it ends the block.
                    if (isNewLine)
                    {
                        text.erase(0, std::min(text.find_first_not_of(L'\n'), text.size()));
                    }
                    const auto [first, last] = std::ranges::unique(text, [](const auto a, const auto b) { return a == L'\n' && b == L'\n'; });
                    text.erase(first, last);
                }
                if (text.empty())
                {
                    continue;
                }
                isNewLine = text.back() == L'\n';
                // Thin spaces around code: room inside its background.
                const auto isCode = !isCodeBlock && span.Code && span.Role == MTSM::OutsideSpanRole::Text;
                if (isCode)
                {
                    text = L"\x2009" + text + L"\x2009";
                }
                const auto run = RunOf(winrt::hstring{ text }, span.Bold || span.Role == MTSM::OutsideSpanRole::AddressHost);
                if (span.Italic)
                {
                    run.FontStyle(winrt::Windows::UI::Text::FontStyle::Italic);
                }
                if (span.Code || span.Role != MTSM::OutsideSpanRole::Text)
                {
                    run.FontFamily(WUX::Media::FontFamily{ winrt::hstring{ MonoFamily } });
                    run.FontSize(12);
                }
                if (span.Role == MTSM::OutsideSpanRole::Address)
                {
                    run.Foreground(kit.Brush(Tone::Quiet));
                }
                block.Inlines().Append(run);
                const auto length = static_cast<int32_t>(text.size());
                if (isCode)
                {
                    code.Ranges().Append({ at, length });
                }
                at += length;
            }
            if (code.Ranges().Size() != 0)
            {
                block.TextHighlighters().Append(code);
            }
        }

        // What the program wrote, as text and nothing but text. Every block is a
        // TextBlock of its own, so text that runs from right to left can't move
        // anything outside of it.
        inline WUXC::StackPanel ReasonBody(const Kit& kit, const MTSM::OutsideReason& reason)
        {
            const auto body = Column();
            auto last = MTSM::OutsideBlockKind::Paragraph;
            for (const auto& block : reason.Blocks())
            {
                const auto kind = block.Kind();
                const auto text = kit.Wrapped(kit.Text({}, Tone::Text, 13));
                text.LineHeight(kind == MTSM::OutsideBlockKind::Code ? 18 : 19);
                AppendSpans(kit, text, block.Spans(), kind == MTSM::OutsideBlockKind::Code);

                WUX::FrameworkElement element{ text };
                const auto isItem = kind == MTSM::OutsideBlockKind::Bullet || kind == MTSM::OutsideBlockKind::Numbered;
                if (isItem)
                {
                    const auto line = Columns({ 20, -1 });
                    const auto sign = At(line, 0, kit.Text(kind == MTSM::OutsideBlockKind::Bullet ? winrt::hstring{ L"\x2022" } : winrt::to_hstring(block.Number()) + L".", Tone::Text, 13));
                    sign.LineHeight(19);
                    sign.TextTrimming(WUX::TextTrimming::None);
                    sign.HorizontalAlignment(WUX::HorizontalAlignment::Right);
                    sign.VerticalAlignment(WUX::VerticalAlignment::Top);
                    sign.Margin(Sides(0, 0, 5, 0));
                    At(line, 1, text);
                    element = line;
                }
                else if (kind == MTSM::OutsideBlockKind::Code)
                {
                    text.FontFamily(WUX::Media::FontFamily{ winrt::hstring{ MonoFamily } });
                    text.FontSize(12);
                    WUXC::Border box;
                    box.Background(kit.Brush(Tone::Code));
                    box.CornerRadius(WUX::CornerRadiusHelper::FromUniformRadius(4));
                    box.Padding(Sides(10, 6, 10, 6));
                    box.Child(text);
                    element = box;
                }
                if (body.Children().Size() != 0)
                {
                    element.Margin(Sides(0, isItem && last == kind ? 2 : 6, 0, 0));
                }
                body.Children().Append(element);
                last = kind;
            }
            return body;
        }
    }

    inline bool IsSilent(const MTSM::OutsideReason& reason)
    {
        return !reason || reason.Blocks().Size() == 0;
    }

    // Why a program wants something, in its own words, and below that what Mullion
    // did to them. The words stay inside the coloured edge.
    inline WUXC::StackPanel ReasonCallout(const Kit& kit, const winrt::hstring& name, const std::vector<Reason>& reasons, const ReasonLook& look)
    {
        uint32_t pictures = 0;
        uint32_t hidden = 0;
        auto misnamed = false;
        auto cut = false;
        auto silent = true;
        for (const auto& one : reasons)
        {
            if (one.reason)
            {
                pictures += one.reason.Pictures();
                hidden += one.reason.Hidden();
                misnamed = misnamed || one.reason.Misnamed() != 0;
                cut = cut || one.reason.Cut();
                silent = silent && IsSilent(one.reason);
            }
        }

        const auto outer = Column(10);
        const auto tone = silent ? Tone::Need : Tone::Accent;
        const auto tint = kit.Tint(tone);

        WUXC::Border callout;
        callout.Background(WUX::Media::SolidColorBrush{ tint });
        callout.BorderBrush(kit.Brush(tone));
        callout.BorderThickness(Sides(3, 0, 0, 0));
        callout.CornerRadius(WUX::CornerRadiusHelper::FromRadii(0, 6, 6, 0));
        callout.Padding(Sides(12, 8, 12, 8));
        Name(callout, Plain(RS_(L"OutsideParts_ReasonFrom"), { name }));

        const auto inside = Column();
        const auto heading = Columns({ 16, 0, -1 }, 6);
        At(heading, 0, kit.Icon(silent ? Mark::Warn : Mark::Say, tone, 16));
        At(heading, 1, kit.Text(RS_(L"OutsideParts_Why"), tone, 13, true));
        const auto who = At(heading, 2, kit.Text(Plain(silent ? RS_(L"OutsideParts_GivesNoReason") : RS_(L"OutsideParts_Says"), { name }), silent ? Tone::Text : Tone::Quiet, 13));
        TipWhenCut(who, who.Text());
        inside.Children().Append(heading);

        if (!silent)
        {
            WUXC::StackPanel body{ nullptr };
            if (reasons.size() == 1)
            {
                body = details::ReasonBody(kit, reasons.front().reason);
            }
            else
            {
                body = Column(3);
                for (const auto& one : reasons)
                {
                    const auto line = Columns({ -0.44, -0.56 }, 12);
                    const auto what = At(line, 0, kit.Wrapped(one.whatIsText ? kit.Mono(one.what, Tone::Text, 12) : kit.Text(one.what, Tone::Text, 13)));
                    what.LineHeight(19);
                    what.MaxLines(2);
                    what.TextTrimming(WUX::TextTrimming::CharacterEllipsis);
                    what.VerticalAlignment(WUX::VerticalAlignment::Top);
                    At(line, 1, IsSilent(one.reason) ? WUX::FrameworkElement{ kit.Text(RS_(L"OutsideParts_SaysNothing"), Tone::Quiet, 13) } : WUX::FrameworkElement{ details::ReasonBody(kit, one.reason) });
                    body.Children().Append(line);
                }
            }

            const auto open = look.open || reasons.size() > 1;
            WUXC::ScrollViewer scroll;
            scroll.Margin(Sides(0, 3, 0, 0));
            scroll.Content(body);
            scroll.HorizontalScrollBarVisibility(WUXC::ScrollBarVisibility::Disabled);
            scroll.HorizontalScrollMode(WUXC::ScrollMode::Disabled);
            scroll.VerticalScrollBarVisibility(open ? WUXC::ScrollBarVisibility::Auto : WUXC::ScrollBarVisibility::Hidden);
            scroll.VerticalScrollMode(open ? WUXC::ScrollMode::Auto : WUXC::ScrollMode::Disabled);
            scroll.MaxHeight(open ? details::OpenHeight : details::FoldedHeight);
            scroll.IsTabStop(open);
            scroll.AllowFocusOnInteraction(false);
            Name(scroll, RS_(L"OutsideParts_WholeReason"));
            if (look.scrolls)
            {
                look.scrolls(scroll);
            }

            WUXC::Grid stack;
            stack.Children().Append(scroll);
            WUXC::Border fade{ nullptr };
            if (!open)
            {
                // The last lines go under before "Show all".
                fade = WUXC::Border{};
                fade.IsHitTestVisible(false);
                fade.VerticalAlignment(WUX::VerticalAlignment::Bottom);
                fade.Height(24);
                fade.Visibility(WUX::Visibility::Collapsed);
                WUX::Media::LinearGradientBrush brush;
                brush.StartPoint({ 0, 0 });
                brush.EndPoint({ 0, 1 });
                for (const auto at : { 0.0, 1.0 })
                {
                    auto color = tint;
                    color.A = at == 0.0 ? uint8_t{ 0 } : uint8_t{ 255 };
                    WUX::Media::GradientStop stop;
                    stop.Color(color);
                    stop.Offset(at);
                    brush.GradientStops().Append(stop);
                }
                fade.Background(brush);
                stack.Children().Append(fade);
            }
            inside.Children().Append(stack);

            if (reasons.size() == 1)
            {
                const auto label = Row(4);
                label.Children().Append(kit.Text(open ? RS_(L"OutsideParts_ShowLess") : RS_(L"OutsideParts_ShowAll"), Tone::Accent, 12));
                label.Children().Append(kit.Icon(open ? Mark::Up : Mark::Down, Tone::Accent, 12));
                const auto more = Pressable(kit, L"OutsideSubtle", label, open ? RS_(L"OutsideParts_ShowLess") : RS_(L"OutsideParts_ShowAll"), {}, {});
                if (look.wire)
                {
                    look.wire(more, open);
                }
                more.Height(24);
                more.Padding(Sides(4, 0, 4, 0));
                more.Margin(Sides(-4, 4, 0, -2));
                inside.Children().Append(more);
                if (!open)
                {
                    // Only if there is more. How tall it is isn't known before it is laid out.
                    more.Visibility(WUX::Visibility::Collapsed);
                    // The button holds it: a weak reference to an element that nothing
                    // else refers to is empty although the element is on screen.
                    more.Tag(fade);
                    body.SizeChanged(Guarded([weak = winrt::make_weak(more)](auto&&, const WUX::SizeChangedEventArgs& e) {
                        if (const auto button = weak.get())
                        {
                            const auto cutOff = e.NewSize().Height > details::FoldedHeight + 2 ? WUX::Visibility::Visible : WUX::Visibility::Collapsed;
                            button.Visibility(cutOff);
                            button.Tag().as<WUX::UIElement>().Visibility(cutOff);
                        }
                    }));
                }
            }
        }
        callout.Child(inside);
        outer.Children().Append(callout);

        // Mullion's own words, outside of the edge.
        std::wstring said;
        const auto add = [&](const winrt::hstring& sentence) {
            if (!said.empty())
            {
                said.push_back(L' ');
            }
            said.append(sentence);
        };
        const auto pictureText = pictures == 0 ? winrt::hstring{} : pictures == 1 ? RS_(L"OutsideParts_OnePicture") :
                                                                                    winrt::hstring{ RS_fmt(L"OutsideParts_Pictures", pictures) };
        const auto hiddenText = hidden == 0 ? winrt::hstring{} : hidden == 1 ? RS_(L"OutsideParts_OneHidden") :
                                                                               winrt::hstring{ RS_fmt(L"OutsideParts_Hidden", hidden) };
        if (pictures != 0 || hidden != 0)
        {
            const auto both = pictures != 0 && hidden != 0 ? Plain(RS_(L"OutsideParts_And"), { pictureText, hiddenText }) : pictures != 0 ? pictureText :
                                                                                                                                            hiddenText;
            add(Plain(RS_(L"OutsideParts_LeftOut"), { both }));
        }
        if (misnamed)
        {
            add(RS_(L"OutsideParts_Misnamed"));
        }
        if (cut)
        {
            add(RS_(L"OutsideParts_Cut"));
        }
        if (!said.empty())
        {
            const auto line = Columns({ 14, -1 }, 7);
            const auto sign = At(line, 0, kit.Icon(Mark::Shield, misnamed ? Tone::Need : Tone::Quiet, 14));
            sign.VerticalAlignment(WUX::VerticalAlignment::Top);
            sign.Margin(Sides(0, 1, 0, 0));
            const auto text = At(line, 1, kit.Wrapped(kit.Text(winrt::hstring{ said }, misnamed ? Tone::Need : Tone::Quiet, 12)));
            text.LineHeight(17);
            outer.Children().Append(line);
        }
        return outer;
    }

#pragma endregion

    // A row of choices of which one holds: "Allow | Ask | Block". `chosen` is told
    // only what a person picks.
    inline WUXC::Border Choices(const Kit& kit, const winrt::hstring& name, const std::vector<winrt::hstring>& texts, int32_t selected, double height, std::function<void(int32_t)> chosen)
    {
        WUXC::Border frame;
        frame.Background(kit.Brush(Tone::Control));
        frame.BorderBrush(kit.Brush(Tone::FieldEdge));
        frame.BorderThickness(WUX::ThicknessHelper::FromUniformLength(1));
        frame.CornerRadius(WUX::CornerRadiusHelper::FromUniformRadius(4));
        frame.VerticalAlignment(WUX::VerticalAlignment::Center);
        Name(frame, name);
        const auto row = Row();
        row.XYFocusKeyboardNavigation(WUX::Input::XYFocusKeyboardNavigationMode::Enabled);
        row.TabFocusNavigation(WUX::Input::KeyboardNavigationMode::Once);

        // Each group on its own, or the buttons of two rows would undo each other.
        static std::atomic<uint32_t> groups{ 0 };
        const auto group = winrt::hstring{ L"OutsideChoices" } + winrt::to_hstring(++groups);
        for (int32_t i = 0; i < static_cast<int32_t>(texts.size()); ++i)
        {
            if (i != 0)
            {
                WUXC::Border line;
                line.Width(1);
                line.Background(kit.Brush(Tone::FieldEdge));
                line.Opacity(i == selected || i == selected + 1 ? 0 : 1);
                row.Children().Append(line);
            }
            WUXC::RadioButton button;
            button.Style(kit.Style(L"OutsideChoice"));
            button.GroupName(group);
            button.Content(winrt::box_value(texts[i]));
            Name(button, winrt::hstring{ std::wstring{ name } + L": " + texts[i] });
            button.Height(height - 2);
            if (height < 28)
            {
                button.FontSize(12);
                button.Padding(Sides(8, 0, 8, 0));
            }
            button.IsChecked(i == selected);
            button.Checked(Guarded([chosen, i](const winrt::Windows::Foundation::IInspectable& sender, auto&&) {
                if (const auto row = sender.as<WUX::FrameworkElement>().Parent().try_as<WUXC::StackPanel>())
                {
                    const auto parts = row.Children();
                    for (uint32_t line = 1; line < parts.Size(); line += 2)
                    {
                        const auto right = static_cast<int32_t>(line + 1) / 2;
                        parts.GetAt(line).Opacity(right == i || right == i + 1 ? 0 : 1);
                    }
                }
                if (chosen)
                {
                    chosen(i);
                }
            }));
            row.Children().Append(button);
        }
        frame.Child(row);
        return frame;
    }
}
