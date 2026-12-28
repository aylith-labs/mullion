// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>

#include "WorkingIndicator.h"
#include "WorkingIndicator.g.cpp"

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Media::Animation;

namespace winrt::Microsoft::Terminal::UI::implementation
{
    DependencyProperty WorkingIndicator::_LookProperty{ nullptr };
    DependencyProperty WorkingIndicator::_IsActiveProperty{ nullptr };

    namespace
    {
        // When, in seconds, and how much.
        using Frames = std::vector<std::pair<double, double>>;

        // Moves one number of a named part. Only opacity and transforms are used: those run on
        // the compositor, so a tab that is busy for hours costs the UI thread nothing.
        std::wstring _animate(const std::wstring_view part, const std::wstring_view property, const Frames& frames, const bool smooth = false)
        {
            std::wstring xaml{ L"<DoubleAnimationUsingKeyFrames Storyboard.TargetName='" };
            xaml += part;
            xaml += L"' Storyboard.TargetProperty='";
            xaml += property;
            xaml += L"'>";
            for (const auto& [time, value] : frames)
            {
                xaml += smooth ? L"<EasingDoubleKeyFrame KeyTime='0:0:" : L"<LinearDoubleKeyFrame KeyTime='0:0:";
                xaml += fmt::format(FMT_COMPILE(L"{:.2f}' Value='{:.2f}'"), time, value);
                xaml += smooth ? L"><EasingDoubleKeyFrame.EasingFunction><SineEase EasingMode='EaseInOut'/></EasingDoubleKeyFrame.EasingFunction></EasingDoubleKeyFrame>" : L"/>";
            }
            xaml += L"</DoubleAnimationUsingKeyFrames>";
            return xaml;
        }

        std::wstring _dot(const std::wstring_view name, const double x, const double y, const double size, const std::wstring_view inner = {})
        {
            std::wstring xaml{ L"<Ellipse HorizontalAlignment='Left' VerticalAlignment='Top' RenderTransformOrigin='0.5,0.5' Fill='{ThemeResource AccentFillColorDefaultBrush}' x:Name='" };
            xaml += name;
            xaml += fmt::format(FMT_COMPILE(L"' Width='{0:.2f}' Height='{0:.2f}' Margin='{1:.2f},{2:.2f},0,0'>"), size, x, y);
            xaml += inner;
            xaml += L"</Ellipse>";
            return xaml;
        }

        std::wstring _picture(const std::wstring_view parts, const std::wstring_view movement)
        {
            std::wstring xaml{ L"<Grid Width='16' Height='16' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>" };
            if (!movement.empty())
            {
                xaml += L"<Grid.Resources><Storyboard x:Key='Movement' RepeatBehavior='Forever'>";
                xaml += movement;
                xaml += L"</Storyboard></Grid.Resources>";
            }
            xaml += parts;
            xaml += L"</Grid>";
            return xaml;
        }

        constexpr std::array<std::wstring_view, 3> Parts{ L"A", L"B", L"C" };

        std::wstring _dots(const bool moves)
        {
            std::wstring parts;
            std::wstring movement;
            for (size_t i = 0; i < Parts.size(); ++i)
            {
                const auto nth = static_cast<double>(i);
                parts += _dot(til::at(Parts, i), 1 + nth * 5.25, 6.25, 3.5);
                if (moves)
                {
                    const auto start = nth * 0.2;
                    movement += _animate(til::at(Parts, i), L"Opacity", { { 0, 0.3 }, { start, 0.3 }, { start + 0.2, 1 }, { start + 0.6, 0.3 }, { 1.2, 0.3 } });
                }
            }
            return _picture(parts, movement);
        }

        std::wstring _bars()
        {
            static constexpr std::array<std::array<double, 5>, 3> heights{ {
                { 0.3, 1.0, 0.5, 0.8, 0.3 },
                { 0.8, 0.4, 1.0, 0.3, 0.8 },
                { 0.5, 0.8, 0.3, 1.0, 0.5 },
            } };
            std::wstring parts;
            std::wstring movement;
            for (size_t i = 0; i < Parts.size(); ++i)
            {
                parts += L"<Rectangle Width='3' Height='12' HorizontalAlignment='Left' RadiusX='1' RadiusY='1' RenderTransformOrigin='0.5,1' Fill='{ThemeResource AccentFillColorDefaultBrush}'";
                parts += fmt::format(FMT_COMPILE(L" Margin='{:.2f},0,0,0'><Rectangle.RenderTransform><ScaleTransform x:Name='{}'/></Rectangle.RenderTransform></Rectangle>"), 1.5 + static_cast<double>(i) * 5, til::at(Parts, i));

                Frames frames;
                for (size_t step = 0; step < 5; ++step)
                {
                    frames.emplace_back(static_cast<double>(step) * 0.28, til::at(til::at(heights, i), step));
                }
                movement += _animate(til::at(Parts, i), L"ScaleY", frames, true);
            }
            return _picture(parts, movement);
        }

        std::wstring _pulse()
        {
            const auto dot = _dot(L"A", 3, 3, 10, L"<Ellipse.RenderTransform><ScaleTransform x:Name='B'/></Ellipse.RenderTransform>");
            const Frames size{ { 0, 0.55 }, { 0.8, 1 }, { 1.6, 0.55 } };
            return _picture(dot,
                            _animate(L"A", L"Opacity", { { 0, 0.5 }, { 0.8, 1 }, { 1.6, 0.5 } }, true) +
                                _animate(L"B", L"ScaleX", size, true) +
                                _animate(L"B", L"ScaleY", size, true));
        }

        std::wstring _orbit()
        {
            std::wstring parts{ L"<Ellipse Width='12' Height='12' Opacity='0.35' StrokeThickness='1.5' Stroke='{ThemeResource AccentFillColorDefaultBrush}'/>"
                                L"<Grid><Grid.RenderTransform><RotateTransform x:Name='B' CenterX='8' CenterY='8'/></Grid.RenderTransform>" };
            parts += _dot(L"A", 5.75, 0.5, 4.5);
            parts += L"</Grid>";
            return _picture(parts, _animate(L"B", L"Angle", { { 0, 0 }, { 1.2, 360 } }));
        }

        // What command line programs show. Text can only change on the UI thread.
        std::wstring _braille()
        {
            static constexpr std::wstring_view steps{ L"\x280B\x2819\x2839\x2838\x283C\x2834\x2826\x2827\x2807\x280F" };
            std::wstring movement{ L"<ObjectAnimationUsingKeyFrames Duration='0:0:1' Storyboard.TargetName='A' Storyboard.TargetProperty='Text'>" };
            for (size_t i = 0; i < steps.size(); ++i)
            {
                movement += fmt::format(FMT_COMPILE(L"<DiscreteObjectKeyFrame KeyTime='0:0:{:.2f}' Value='{}'/>"), static_cast<double>(i) * 0.1, til::at(steps, i));
            }
            movement += L"</ObjectAnimationUsingKeyFrames>";
            return _picture(L"<TextBlock x:Name='A' HorizontalAlignment='Center' VerticalAlignment='Center' FontFamily='Cascadia Mono, Consolas, Segoe UI Symbol' FontSize='14' "
                            L"Foreground='{ThemeResource AccentFillColorDefaultBrush}' Text='&#x280B;'/>",
                            movement);
        }
    }

    WorkingIndicator::WorkingIndicator()
    {
        _InitializeProperties();

        IsTabStop(false);
        IsHitTestVisible(false);
        Width(16);
        Height(16);
        Visibility(Windows::UI::Xaml::Visibility::Collapsed);
        // Whoever shows it says in words what it stands for.
        Automation::AutomationProperties::SetAccessibilityView(*this, Automation::Peers::AccessibilityView::Raw);

        // A storyboard that belongs to something outside the tree keeps running.
        Loaded([this](auto&&, auto&&) { _Update(); });
        Unloaded([this](auto&&, auto&&) { _Update(); });
    }

    void WorkingIndicator::_InitializeProperties()
    {
        static auto [[maybe_unused]] registered = [] {
            _LookProperty = DependencyProperty::Register(
                L"Look",
                xaml_typename<Microsoft::Terminal::UI::WorkingLook>(),
                xaml_typename<Microsoft::Terminal::UI::WorkingIndicator>(),
                PropertyMetadata{ winrt::box_value(Microsoft::Terminal::UI::WorkingLook::Ring), &WorkingIndicator::_OnChanged });

            _IsActiveProperty = DependencyProperty::Register(
                L"IsActive",
                xaml_typename<bool>(),
                xaml_typename<Microsoft::Terminal::UI::WorkingIndicator>(),
                PropertyMetadata{ winrt::box_value(false), &WorkingIndicator::_OnChanged });

            return true;
        }();
    }

    void WorkingIndicator::_OnChanged(const DependencyObject& sender, const DependencyPropertyChangedEventArgs& /*e*/)
    {
        if (const auto indicator{ sender.try_as<Microsoft::Terminal::UI::WorkingIndicator>() })
        {
            winrt::get_self<WorkingIndicator>(indicator)->_Update();
        }
    }

    void WorkingIndicator::_Stop()
    {
        if (_movement)
        {
            _movement.Stop();
            _movement = nullptr;
        }
        Content(nullptr);
        _shown.reset();
    }

    void WorkingIndicator::_Update()
    {
        const auto active{ IsActive() };
        Visibility(active ? Windows::UI::Xaml::Visibility::Visible : Windows::UI::Xaml::Visibility::Collapsed);
        if (!active || !IsLoaded())
        {
            _Stop();
            return;
        }

        const auto look{ Look() };
        if (_shown == look)
        {
            return;
        }
        _Stop();
        _shown = look;

        if (look == WorkingLook::Ring)
        {
            winrt::Microsoft::UI::Xaml::Controls::ProgressRing ring;
            ring.MinWidth(0);
            ring.MinHeight(0);
            ring.Width(15);
            ring.Height(15);
            ring.IsActive(true);
            Content(ring);
            return;
        }

        try
        {
            const auto xaml{ look == WorkingLook::Dots    ? _dots(true) :
                             look == WorkingLook::Bars    ? _bars() :
                             look == WorkingLook::Pulse   ? _pulse() :
                             look == WorkingLook::Orbit   ? _orbit() :
                             look == WorkingLook::Braille ? _braille() :
                                                            _dots(false) };
            const auto picture{ Markup::XamlReader::Load(xaml).as<Controls::Grid>() };
            Content(picture);
            if (const auto movement{ picture.Resources().TryLookup(winrt::box_value(L"Movement")).try_as<Storyboard>() })
            {
                movement.Begin();
                _movement = movement;
            }
        }
        CATCH_LOG();
    }
}
