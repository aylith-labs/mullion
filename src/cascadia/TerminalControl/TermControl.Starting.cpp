// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The light that runs around the edge of a new pane until its shell is ready.

#include "pch.h"
#include "ControlCore.h"
#include "TermControl.h"

#include <winrt/Windows.UI.Xaml.Automation.h>

using namespace winrt::Windows::UI::Xaml;
using namespace std::chrono_literals;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // A shell that is ready sooner than this shows no light at all.
    static constexpr auto StartingLightDelay = 200ms;
    // No shell says that it won't show a prompt, so output that has come to a
    // rest means the same.
    static constexpr auto StartingLightRest = 800ms;
    static constexpr auto StartingLightLimit = 8s;
    static constexpr auto StartingLightTick = 50ms;
    static constexpr auto StartingLightTurn = 1800ms;
    static constexpr auto StartingLightFade = 250ms;
    static constexpr auto StartingLightMinWidth = 200.0;
    static constexpr auto StartingLightMinHeight = 100.0;

    static bool _animationsEnabled()
    {
        return Media::Animation::Timeline::AllowDependentAnimations() && winrt::Windows::UI::ViewManagement::UISettings{}.AnimationsEnabled();
    }

    // Method Description:
    // - Waits for the shell of a new pane, and shows that it's still starting if
    //   that takes a while. Does nothing if the user hasn't turned that on.
    void TermControl::_watchStarting()
    {
        if (!_core->Settings().ShowPaneStarting())
        {
            return;
        }

        _starting.emplace();
        _starting->begin = std::chrono::steady_clock::now();
        _starting->timer.Interval(StartingLightTick);
        _starting->timer.Tick([weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_startingTick();
            }
        });
        _starting->timer.Start();
    }

    void TermControl::_startingTick()
    {
        if (!_starting)
        {
            return;
        }

        const auto now = std::chrono::steady_clock::now();
        const auto progress = _core->GetStartProgress();
        const auto state = _core->ConnectionState();

        // Text that was restored from an earlier session isn't the shell's.
        if (state <= TerminalConnection::ConnectionState::Connecting)
        {
            _starting->output = progress.cursor;
            _starting->begin = now;
        }
        else if (_starting->output != progress.cursor)
        {
            _starting->output = progress.cursor;
            _starting->lastOutput = now;
        }

        if (progress.atPrompt || state > TerminalConnection::ConnectionState::Connected ||
            now - _starting->begin >= StartingLightLimit ||
            (_starting->lastOutput && now - *_starting->lastOutput >= StartingLightRest))
        {
            _endStarting(true);
            return;
        }

        if (!_starting->light && now - _starting->begin >= StartingLightDelay)
        {
            _showStartingLight();
        }
    }

    void TermControl::_showStartingLight()
    {
        const auto root = RootGrid();
        if (root.ActualWidth() < StartingLightMinWidth || root.ActualHeight() < StartingLightMinHeight)
        {
            _endStarting(false);
            return;
        }

        const auto accent = winrt::Windows::UI::ViewManagement::UISettings{}.GetColorValue(winrt::Windows::UI::ViewManagement::UIColorType::Accent);
        auto clear = accent;
        clear.A = 0;

        Controls::Grid light;
        light.IsHitTestVisible(false);
        Automation::AutomationProperties::SetAccessibilityView(light, Automation::Peers::AccessibilityView::Raw);

        const auto animate = _animationsEnabled();
        Media::Animation::Storyboard turn;

        // A thin line, and a wide faint one that makes it glow.
        for (const auto& [thickness, opacity] : { std::pair{ 8.0, 0.25 }, std::pair{ 4.0, 0.35 }, std::pair{ 1.5, 1.0 } })
        {
            Shapes::Rectangle edge;
            edge.StrokeThickness(thickness);
            edge.Opacity(opacity);

            if (animate)
            {
                Media::LinearGradientBrush brush;
                brush.StartPoint({ 0, 0.5 });
                brush.EndPoint({ 1, 0.5 });
                for (const auto& [color, offset] : { std::pair{ clear, 0.5 }, std::pair{ accent, 1.0 } })
                {
                    Media::GradientStop stop;
                    stop.Color(color);
                    stop.Offset(offset);
                    brush.GradientStops().Append(stop);
                }

                Media::RotateTransform rotation;
                rotation.CenterX(0.5);
                rotation.CenterY(0.5);
                brush.RelativeTransform(rotation);
                edge.Stroke(brush);

                Media::Animation::DoubleAnimation angle;
                angle.From(0.0);
                angle.To(360.0);
                angle.Duration(DurationHelper::FromTimeSpan(StartingLightTurn));
                angle.RepeatBehavior(Media::Animation::RepeatBehaviorHelper::Forever());
                angle.EnableDependentAnimation(true);
                Media::Animation::Storyboard::SetTarget(angle, rotation);
                Media::Animation::Storyboard::SetTargetProperty(angle, L"Angle");
                turn.Children().Append(angle);
            }
            else
            {
                edge.Stroke(Media::SolidColorBrush{ accent });
            }
            light.Children().Append(edge);
        }

        root.Children().Append(light);
        if (animate)
        {
            turn.Begin();
            _starting->turn = turn;
        }
        _starting->light = light;
    }

    // Method Description:
    // - Takes the light away.
    // Arguments:
    // - fade: whether it may take a moment to do so.
    void TermControl::_endStarting(const bool fade)
    {
        if (!_starting)
        {
            return;
        }

        const auto light = std::exchange(_starting->light, nullptr);
        const auto turn = std::exchange(_starting->turn, nullptr);
        _starting.reset();

        if (!light)
        {
            return;
        }

        const auto remove = [root = RootGrid(), light, turn]() {
            if (turn)
            {
                turn.Stop();
            }
            uint32_t index;
            if (root.Children().IndexOf(light, index))
            {
                root.Children().RemoveAt(index);
            }
        };

        if (!fade || !turn)
        {
            remove();
            return;
        }

        Media::Animation::DoubleAnimation opacity;
        opacity.To(0.0);
        opacity.Duration(DurationHelper::FromTimeSpan(StartingLightFade));
        Media::Animation::Storyboard::SetTarget(opacity, light);
        Media::Animation::Storyboard::SetTargetProperty(opacity, L"Opacity");
        Media::Animation::Storyboard out;
        out.Children().Append(opacity);
        out.Completed([remove](auto&&, auto&&) { remove(); });
        out.Begin();
    }
}
