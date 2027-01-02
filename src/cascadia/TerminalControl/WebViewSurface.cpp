// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "WebViewSurface.h"

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Hosting;
namespace WUX = winrt::Windows::UI::Xaml;

namespace Microsoft::Terminal::WebViews
{
    WebViewSurface::WebViewSurface(const FrameworkElement& host, const HWND parent) :
        WebViewSurface{ host, parent, nullptr }
    {
    }

    WebViewSurface::WebViewSurface(const FrameworkElement& host, const HWND parent, const FrameworkElement& around) :
        _host{ host },
        _around{ around },
        _parent{ parent }
    {
        // A pane has no window handle of its own to give. Whatever holds focus on this
        // thread is inside the Terminal's window -- this runs from a click in it -- and
        // its root is the window keyboard focus has to come back to.
        if (!_parent)
        {
            if (const auto focused = ::GetFocus())
            {
                _parent = ::GetAncestor(focused, GA_ROOT);
            }
        }
        if (!_parent)
        {
            _parent = ::GetActiveWindow();
        }

        // The page is a visual of this element's own, sized with it.
        const auto compositor = ElementCompositionPreview::GetElementVisual(host).Compositor();
        _visual = compositor.CreateContainerVisual();
        _visual.RelativeSizeAdjustment({ 1.0f, 1.0f });
        ElementCompositionPreview::SetElementChildVisual(host, _visual);

        _sizeChanged = host.SizeChanged(winrt::auto_revoke, [this](auto&&, auto&&) { ApplyBounds(); });
        if (around)
        {
            return;
        }

        // The element can be moved without being resized: by another pane, by the tabs.
        _layoutUpdated = host.LayoutUpdated(winrt::auto_revoke, [this](auto&&, auto&&) { ApplyBounds(); });

        // XAML gets the pointer, not the page: every event goes across by hand.
        _pointerMovedRevoker = host.PointerMoved(winrt::auto_revoke, [this](auto&&, const auto& args) { PointerMoved(args); });
        _pointerPressedRevoker = host.PointerPressed(winrt::auto_revoke, [this](auto&&, const auto& args) { PointerPressed(args); });
        _pointerReleasedRevoker = host.PointerReleased(winrt::auto_revoke, [this](auto&&, const auto& args) { PointerReleased(args); });
        _pointerWheelRevoker = host.PointerWheelChanged(winrt::auto_revoke, [this](auto&&, const auto& args) { PointerWheel(args); });
        _pointerExitedRevoker = host.PointerExited(winrt::auto_revoke, [this](auto&&, const auto& args) {
            if (!_pointerCaptured)
            {
                PointerLeft(args);
            }
        });
        _pointerCaptureLost = host.PointerCaptureLost(winrt::auto_revoke, [this](auto&&, auto&&) {
            _pointerCaptured = false;
        });
    }

    void WebViewSurface::PointerMoved(const WUX::Input::PointerRoutedEventArgs& args)
    {
        _forwardPointer(args, COREWEBVIEW2_MOUSE_EVENT_KIND_MOVE, 0);
        if (_cursor)
        {
            ::SetCursor(_cursor);
        }
    }

    void WebViewSurface::PointerPressed(const WUX::Input::PointerRoutedEventArgs& args)
    {
        _pressedOrReleased(args, true);
    }

    void WebViewSurface::PointerReleased(const WUX::Input::PointerRoutedEventArgs& args)
    {
        _pressedOrReleased(args, false);
    }

    void WebViewSurface::PointerWheel(const WUX::Input::PointerRoutedEventArgs& args)
    {
        const auto element = _pointerSpace();
        if (!element)
        {
            return;
        }
        const auto properties = args.GetCurrentPoint(element).Properties();
        // The wheel delta travels as a signed WORD in an unsigned field, as it does
        // in WM_MOUSEWHEEL.
        const auto delta = static_cast<uint32_t>(static_cast<int32_t>(properties.MouseWheelDelta()));
        _forwardPointer(args, properties.IsHorizontalMouseWheel() ? COREWEBVIEW2_MOUSE_EVENT_KIND_HORIZONTAL_WHEEL : COREWEBVIEW2_MOUSE_EVENT_KIND_WHEEL, delta);
    }

    void WebViewSurface::PointerLeft(const WUX::Input::PointerRoutedEventArgs& args)
    {
        _forwardPointer(args, COREWEBVIEW2_MOUSE_EVENT_KIND_LEAVE, 0);
    }

    // What the pointer's place is measured in.
    FrameworkElement WebViewSurface::_pointerSpace() const
    {
        const auto around = _around.get();
        return around ? around : _host.get();
    }

    void WebViewSurface::MoveTo(const winrt::Windows::Foundation::Point corner)
    {
        _corner = corner;
        ApplyBounds();
    }

    WebViewSurface::~WebViewSurface()
    {
        // The element may be gone, and is not to be looked for from here.
        Detach();
    }

    void WebViewSurface::Attach(ICoreWebView2CompositionController* composition)
    {
        Detach();
        _alive = std::make_shared<bool>(true);
        _composition.copy_from(composition);
        _controller = _composition.try_as<ICoreWebView2Controller>();
        THROW_HR_IF_NULL(E_NOINTERFACE, _controller);

        // Sizes in pixels of the screen, which is also what the pointer is given in.
        if (const auto controller3 = _controller.try_as<ICoreWebView2Controller3>())
        {
            LOG_IF_FAILED(controller3->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS));
            LOG_IF_FAILED(controller3->put_ShouldDetectMonitorScaleChanges(FALSE));
        }
        // Transparent until the page paints, so nothing flashes white over a dark card.
        if (const auto controller2 = _controller.try_as<ICoreWebView2Controller2>())
        {
            LOG_IF_FAILED(controller2->put_DefaultBackgroundColor(COREWEBVIEW2_COLOR{ 0, 0, 0, 0 }));
        }
        LOG_IF_FAILED(_composition->put_RootVisualTarget(static_cast<::IUnknown*>(winrt::get_unknown(_visual))));

        // The page decides the pointer's shape -- a hand over a link, a beam over text.
        EventRegistrationToken token{};
        LOG_IF_FAILED(_composition->add_CursorChanged(make_callback<CursorChanged>([alive = _alive, this](IUnknown* /*args*/) {
                                                          if (!*alive || !_composition)
                                                          {
                                                              return;
                                                          }
                                                          HCURSOR cursor{ nullptr };
                                                          if (SUCCEEDED(_composition->get_Cursor(&cursor)))
                                                          {
                                                              _cursor = cursor;
                                                              ::SetCursor(cursor);
                                                          }
                                                      }).get(),
                                                      &token));
        _bounds = {};
        _boundsScale = 0;
        ApplyBounds();
    }

    void WebViewSurface::Detach() noexcept
    {
        *_alive = false;
        if (_controller)
        {
            LOG_IF_FAILED(_controller->Close());
        }
        _controller = nullptr;
        _composition = nullptr;
        _cursor = nullptr;
        _holding = false;
        _held.clear();
    }

    void WebViewSurface::Close() noexcept
    try
    {
        _sizeChanged.revoke();
        _layoutUpdated.revoke();
        _pointerMovedRevoker.revoke();
        _pointerPressedRevoker.revoke();
        _pointerReleasedRevoker.revoke();
        _pointerWheelRevoker.revoke();
        _pointerExitedRevoker.revoke();
        _pointerCaptureLost.revoke();
        Detach();
        if (const auto host = _host.get())
        {
            ElementCompositionPreview::SetElementChildVisual(host, nullptr);
        }
        _visual = nullptr;
    }
    CATCH_LOG()

    double WebViewSurface::_scale() const
    {
        try
        {
            if (const auto host = _host.get())
            {
                if (const auto root = host.XamlRoot())
                {
                    return root.RasterizationScale();
                }
            }
        }
        CATCH_LOG();
        return 1.0;
    }

    void WebViewSurface::ApplyBounds()
    {
        const auto host = _host.get();
        if (!host || !_controller)
        {
            return;
        }

        const auto scale = _scale();
        if (!(scale > 0))
        {
            return;
        }

        // Where the element is in XAML's window, and where that is in the Terminal's.
        POINT corner{};
        try
        {
            if (host.XamlRoot())
            {
                const auto point = _pointerSpace().TransformToVisual(nullptr).TransformPoint(_corner);
                corner = { std::lround(point.X * scale), std::lround(point.Y * scale) };
            }
        }
        CATCH_LOG();
        if (!_island)
        {
            _island = ::FindWindowExW(_parent, nullptr, L"Windows.UI.Composition.DesktopWindowContentBridge", nullptr);
        }
        if (_island)
        {
            ::MapWindowPoints(_island, _parent, &corner, 1);
        }

        const RECT bounds{
            corner.x,
            corner.y,
            corner.x + std::lround(host.ActualWidth() * scale),
            corner.y + std::lround(host.ActualHeight() * scale),
        };
        if (scale == _boundsScale && ::EqualRect(&bounds, &_bounds))
        {
            return;
        }

        if (scale != _boundsScale)
        {
            if (const auto controller3 = _controller.try_as<ICoreWebView2Controller3>())
            {
                LOG_IF_FAILED(controller3->put_RasterizationScale(scale));
            }
            // WebView2 draws in pixels of the screen, and XAML scales everything under it.
            const auto back = static_cast<float>(1.0 / scale);
            _visual.Scale({ back, back, 1.0f });
        }
        _bounds = bounds;
        _boundsScale = scale;
        LOG_IF_FAILED(_controller->put_Bounds(bounds));
    }

    void WebViewSurface::WindowMoved()
    {
        if (_controller)
        {
            LOG_IF_FAILED(_controller->NotifyParentWindowPositionChanged());
        }
    }

    void WebViewSurface::_pressedOrReleased(const WUX::Input::PointerRoutedEventArgs& args, const bool pressed)
    {
        const auto element = _pointerSpace();
        if (!element)
        {
            return;
        }

        using winrt::Windows::UI::Input::PointerUpdateKind;
        auto event = pressed ? COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_DOWN : COREWEBVIEW2_MOUSE_EVENT_KIND_LEFT_BUTTON_UP;
        uint32_t data = 0;
        switch (args.GetCurrentPoint(element).Properties().PointerUpdateKind())
        {
        case PointerUpdateKind::RightButtonPressed:
        case PointerUpdateKind::RightButtonReleased:
            event = pressed ? COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_DOWN : COREWEBVIEW2_MOUSE_EVENT_KIND_RIGHT_BUTTON_UP;
            break;
        case PointerUpdateKind::MiddleButtonPressed:
        case PointerUpdateKind::MiddleButtonReleased:
            event = pressed ? COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_DOWN : COREWEBVIEW2_MOUSE_EVENT_KIND_MIDDLE_BUTTON_UP;
            break;
        case PointerUpdateKind::XButton1Pressed:
        case PointerUpdateKind::XButton1Released:
            event = pressed ? COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_DOWN : COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_UP;
            data = XBUTTON1;
            break;
        case PointerUpdateKind::XButton2Pressed:
        case PointerUpdateKind::XButton2Released:
            event = pressed ? COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_DOWN : COREWEBVIEW2_MOUSE_EVENT_KIND_X_BUTTON_UP;
            data = XBUTTON2;
            break;
        default:
            break;
        }

        if (pressed)
        {
            // A drag that leaves the element still belongs to the page.
            _pointerCaptured = !_around.get() && element.CapturePointer(args.Pointer());
            if (Pressed)
            {
                Pressed();
            }
            // Keyboard input follows a click, as it would in a browser. But XAML takes the
            // keyboard to a window of its own as soon as this returns, and a list that the
            // press opened closes when the page loses it. So the page gets it back first,
            // and the press after that.
            if (_controller && !std::exchange(_holding, true))
            {
                element.Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [alive = _alive, this]() {
                    if (*alive)
                    {
                        _letGo();
                    }
                });
            }
        }
        _forwardPointer(args, event, data);
        if (!pressed && _pointerCaptured)
        {
            element.ReleasePointerCapture(args.Pointer());
            _pointerCaptured = false;
        }
    }

    void WebViewSurface::_forwardPointer(const WUX::Input::PointerRoutedEventArgs& args, COREWEBVIEW2_MOUSE_EVENT_KIND kind, uint32_t mouseData)
    {
        // Ours either way: nothing under the page should also act on it.
        args.Handled(true);

        const auto space = _pointerSpace();
        if (!space || !_composition)
        {
            return;
        }

        const auto point = args.GetCurrentPoint(space);
        const auto properties = point.Properties();
        const auto position = point.Position();
        const auto scale = _scale();

        // In the page's own pixels, wherever the page is in the window.
        const POINT where{ std::lround((position.X - _corner.X) * scale), std::lround((position.Y - _corner.Y) * scale) };

        uint32_t keys = COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_NONE;
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_LEFT_BUTTON, properties.IsLeftButtonPressed());
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_RIGHT_BUTTON, properties.IsRightButtonPressed());
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_MIDDLE_BUTTON, properties.IsMiddleButtonPressed());
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON1, properties.IsXButton1Pressed());
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_X_BUTTON2, properties.IsXButton2Pressed());
        using winrt::Windows::System::VirtualKeyModifiers;
        const auto modifiers = args.KeyModifiers();
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_SHIFT, (modifiers & VirtualKeyModifiers::Shift) == VirtualKeyModifiers::Shift);
        WI_SetFlagIf(keys, COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS_CONTROL, (modifiers & VirtualKeyModifiers::Control) == VirtualKeyModifiers::Control);

        const PointerInput input{ kind, static_cast<COREWEBVIEW2_MOUSE_EVENT_VIRTUAL_KEYS>(keys), mouseData, where };
        if (_holding)
        {
            _held.push_back(input);
        }
        else
        {
            _send(input);
        }
    }

    void WebViewSurface::_letGo()
    {
        _holding = false;
        LOG_IF_FAILED(_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC));
        for (const auto& input : std::exchange(_held, {}))
        {
            _send(input);
        }
    }

    void WebViewSurface::_send(const PointerInput& input)
    {
        if (_composition)
        {
            LOG_IF_FAILED(_composition->SendMouseInput(input.kind, input.keys, input.data, input.where));
        }
    }

    bool IsDown(const int vkey) noexcept
    {
        return ::GetKeyState(vkey) < 0 || ::GetAsyncKeyState(vkey) < 0;
    }

    void KeepEditingItems(ICoreWebView2ContextMenuRequestedEventArgs* args)
    {
        static constexpr std::array<std::wstring_view, 8> kept{ L"undo", L"redo", L"cut", L"copy", L"paste", L"selectAll", L"copyImage", L"copyLinkLocation" };
        winrt::com_ptr<ICoreWebView2ContextMenuItemCollection> items;
        THROW_IF_FAILED(args->get_MenuItems(items.put()));
        UINT32 count = 0;
        THROW_IF_FAILED(items->get_Count(&count));
        for (auto i = count; i-- > 0;)
        {
            winrt::com_ptr<ICoreWebView2ContextMenuItem> item;
            wil::unique_cotaskmem_string name;
            THROW_IF_FAILED(items->GetValueAtIndex(i, item.put()));
            THROW_IF_FAILED(item->get_Name(&name));
            if (std::find(kept.begin(), kept.end(), std::wstring_view{ name.get() }) == kept.end())
            {
                THROW_IF_FAILED(items->RemoveValueAtIndex(i));
                --count;
            }
        }
        if (count == 0)
        {
            THROW_IF_FAILED(args->put_Handled(TRUE));
        }
    }
}
