// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A background made of soft spots of color, which may move slowly. All of it is
// the compositor's work: the pane draws nothing for it, not even for the motion.

#include "pch.h"
#include "ControlCore.h"
#include "TermControl.h"

#include <winrt/Windows.System.Power.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.ViewManagement.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

#include "../inc/Gradient.h"

using namespace winrt::Windows::UI::Composition;
using namespace winrt::Windows::UI::Xaml::Hosting;
using namespace winrt::Windows::Foundation::Numerics;
using winrt::Windows::System::Power::EnergySaverStatus;
using winrt::Windows::System::Power::PowerManager;
using namespace std::chrono_literals;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct TermControl::GradientBackground
    {
        struct Spot
        {
            ::Gradient::Point point;
            ContainerVisual place{ nullptr };
            SpriteVisual color{ nullptr };
        };

        std::vector<Spot> spots;
        GradientMotion motion = GradientMotion::None;
        // Cuts off what reaches out of the pane.
        ContainerVisual frame{ nullptr };
        ContainerVisual turn{ nullptr };
        bool started = false;
        bool moving = false;

        winrt::Windows::UI::ViewManagement::UISettings system;
        winrt::Windows::UI::ViewManagement::UISettings::AnimationsEnabledChanged_revoker animationsChanged;
        PowerManager::EnergySaverStatusChanged_revoker energySaverChanged;
        winrt::Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker sizeChanged;
    };

    void TermControl::_setBackgroundGradient(const IControlAppearance& appearance)
    try
    {
        std::vector<::Gradient::Point> points;
        if (const auto lines = appearance.BackgroundGradient(); lines && !winrt::Windows::UI::ViewManagement::AccessibilitySettings{}.HighContrast())
        {
            for (const auto& line : lines)
            {
                if (const auto point = ::Gradient::Parse(line); point && points.size() < ::Gradient::MaxPoints)
                {
                    points.push_back(*point);
                }
            }
        }
        const auto motion = appearance.BackgroundGradientMotion();

        if (_gradient && _gradient->motion == motion && std::equal(points.begin(), points.end(), _gradient->spots.begin(), _gradient->spots.end(), [](const auto& point, const auto& spot) { return point == spot.point; }))
        {
            _gradient->frame.Opacity(_core->Opacity());
            return;
        }

        const auto host = BackgroundGradient();
        _gradient.reset();
        ElementCompositionPreview::SetElementChildVisual(host, nullptr);
        if (points.empty())
        {
            return;
        }

        auto gradient = std::make_shared<GradientBackground>();
        const auto compositor = ElementCompositionPreview::GetElementVisual(host).Compositor();
        gradient->motion = motion;
        gradient->frame = compositor.CreateContainerVisual();
        gradient->frame.Clip(compositor.CreateInsetClip());
        gradient->frame.Opacity(_core->Opacity());
        gradient->turn = compositor.CreateContainerVisual();
        gradient->frame.Children().InsertAtTop(gradient->turn);

        for (const auto& point : points)
        {
            const auto color = [&](const double strength) {
                return winrt::Windows::UI::Color{ gsl::narrow_cast<uint8_t>(point.a * strength), point.r, point.g, point.b };
            };
            const auto brush = compositor.CreateRadialGradientBrush();
            // Falls off the way a blurred spot does. A straight line would show an edge.
            for (const auto& [offset, strength] : { std::pair{ 0.0f, 1.0 }, std::pair{ 0.25f, 0.82 }, std::pair{ 0.5f, 0.45 }, std::pair{ 0.75f, 0.13 }, std::pair{ 1.0f, 0.0 } })
            {
                brush.ColorStops().Append(compositor.CreateColorGradientStop(offset, color(strength)));
            }

            GradientBackground::Spot spot{ .point = point };
            spot.color = compositor.CreateSpriteVisual();
            spot.color.AnchorPoint({ 0.5f, 0.5f });
            spot.color.Brush(brush);
            spot.place = compositor.CreateContainerVisual();
            spot.place.Children().InsertAtTop(spot.color);
            gradient->turn.Children().InsertAtTop(spot.place);
            gradient->spots.push_back(std::move(spot));
        }

        gradient->sizeChanged = host.SizeChanged(winrt::auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_layoutGradient();
            }
        });

        if (motion != GradientMotion::None)
        {
            // Both of these come from another thread.
            const auto changed = [weakThis = get_weak(), dispatcher = Dispatcher()](auto&&...) {
                dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weakThis]() {
                    if (const auto self = weakThis.get(); self && !self->_IsClosing())
                    {
                        self->_updateGradientMotion();
                    }
                });
            };
            gradient->animationsChanged = gradient->system.AnimationsEnabledChanged(winrt::auto_revoke, changed);
            gradient->energySaverChanged = PowerManager::EnergySaverStatusChanged(winrt::auto_revoke, changed);
        }

        _gradient = std::move(gradient);
        _layoutGradient();
        ElementCompositionPreview::SetElementChildVisual(host, _gradient->frame);
        _updateGradientMotion();
    }
    CATCH_LOG()

    void TermControl::_layoutGradient()
    {
        if (!_gradient)
        {
            return;
        }

        const auto host = BackgroundGradient();
        const float2 size{ gsl::narrow_cast<float>(host.ActualWidth()), gsl::narrow_cast<float>(host.ActualHeight()) };
        const auto longer = std::max(size.x, size.y);
        _gradient->frame.Size(size);
        _gradient->turn.Size(size);
        _gradient->turn.CenterPoint({ size.x / 2, size.y / 2, 0 });
        for (const auto& spot : _gradient->spots)
        {
            const auto diameter = gsl::narrow_cast<float>(spot.point.size / 100 * longer * 2);
            spot.place.Offset({ gsl::narrow_cast<float>(spot.point.x / 100 * size.x), gsl::narrow_cast<float>(spot.point.y / 100 * size.y), 0 });
            spot.color.Size({ diameter, diameter });
            spot.color.CenterPoint({ diameter / 2, diameter / 2, 0 });
        }
    }

    // Method Description:
    // - Lets the gradient move, or holds it where it is: while the window can't be
    //   seen, while the battery is being saved, and if Windows shows no animations.
    void TermControl::_updateGradientMotion()
    try
    {
        if (!_gradient || _gradient->motion == GradientMotion::None)
        {
            return;
        }

        auto& gradient = *_gradient;
        const auto move = _windowVisible && gradient.system.AnimationsEnabled() && PowerManager::EnergySaverStatus() != EnergySaverStatus::On;
        if (move == gradient.moving)
        {
            return;
        }
        gradient.moving = move;

        if (!gradient.started)
        {
            gradient.started = true;
            const auto compositor = gradient.frame.Compositor();
            if (gradient.motion == GradientMotion::Orbit)
            {
                const auto turn = compositor.CreateScalarKeyFrameAnimation();
                turn.InsertKeyFrame(1, 360, compositor.CreateLinearEasingFunction());
                turn.Duration(120s);
                turn.IterationBehavior(AnimationIterationBehavior::Forever);
                gradient.turn.StartAnimation(L"RotationAngleInDegrees", turn);
            }

            for (size_t i = 0; i < gradient.spots.size(); ++i)
            {
                const auto& color = gradient.spots[i].color;
                // No two alike, so that the picture as a whole doesn't repeat.
                const auto step = gsl::narrow_cast<int>(i % 5);
                if (gradient.motion == GradientMotion::Drift)
                {
                    // A circle that begins and ends where the spot belongs.
                    static constexpr auto points = 12;
                    static constexpr auto reach = 0.07f;
                    const auto linear = compositor.CreateLinearEasingFunction();
                    const auto direction = gsl::narrow_cast<float>(i) * 2.4f;
                    const auto path = compositor.CreateVector3KeyFrameAnimation();
                    path.SetReferenceParameter(L"frame", gradient.frame);
                    for (auto n = 0; n <= points; ++n)
                    {
                        const auto angle = direction + (i % 2 ? -6.2831853f : 6.2831853f) * gsl::narrow_cast<float>(n) / points;
                        path.InsertExpressionKeyFrame(gsl::narrow_cast<float>(n) / points,
                                                      winrt::hstring{ fmt::format(FMT_COMPILE(L"Vector3({:.4f}, {:.4f}, 0) * Max(frame.Size.X, frame.Size.Y)"), (cosf(direction) - cosf(angle)) * reach, (sinf(direction) - sinf(angle)) * reach) },
                                                      linear);
                    }
                    path.Duration(std::chrono::seconds{ 28 + step * 7 });
                    path.IterationBehavior(AnimationIterationBehavior::Forever);
                    color.StartAnimation(L"Offset", path);
                }
                else if (gradient.motion == GradientMotion::Breathe)
                {
                    const auto ease = compositor.CreateCubicBezierEasingFunction({ 0.45f, 0 }, { 0.55f, 1 });
                    const auto breath = compositor.CreateVector3KeyFrameAnimation();
                    breath.InsertKeyFrame(0, { 1, 1, 1 });
                    breath.InsertKeyFrame(0.5f, { 1.25f, 1.25f, 1 }, ease);
                    breath.InsertKeyFrame(1, { 1, 1, 1 }, ease);
                    breath.Duration(std::chrono::seconds{ 10 + step * 2 });
                    breath.IterationBehavior(AnimationIterationBehavior::Forever);
                    color.StartAnimation(L"Scale", breath);
                }
            }
            return;
        }

        const auto hold = [&](const CompositionObject& object, const wchar_t* property) {
            if (const auto controller = object.TryGetAnimationController(property))
            {
                move ? controller.Resume() : controller.Pause();
            }
        };
        hold(gradient.turn, L"RotationAngleInDegrees");
        for (const auto& spot : gradient.spots)
        {
            hold(spot.color, L"Offset");
            hold(spot.color, L"Scale");
        }
    }
    CATCH_LOG()

    void TermControl::_gradientOpacityChanged()
    {
        if (_gradient)
        {
            _gradient->frame.Opacity(_core->Opacity());
        }
    }
}
