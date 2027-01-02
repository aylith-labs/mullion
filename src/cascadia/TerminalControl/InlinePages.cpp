// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "InlinePages.h"
#include "HyperlinkHtmlHost.h"

#include <winrt/Windows.UI.Xaml.Hosting.h>

using namespace ::Microsoft::Terminal::WebViews;
namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;
namespace WUC = winrt::Windows::UI::Composition;
using winrt::Microsoft::Terminal::Control::implementation::HyperlinkHtmlHost;
using winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;

InlinePages::InlinePages(const winrt::Windows::UI::Xaml::FrameworkElement& layer, const HWND window) :
    _layer{ layer },
    _dispatcher{ layer.Dispatcher() },
    _window{ window }
{
}

InlinePages::~InlinePages()
{
    Close();
}

void InlinePages::Close() noexcept
try
{
    if (std::exchange(_closed, true))
    {
        return;
    }
    std::vector<std::shared_ptr<Page>> pages;
    {
        const std::scoped_lock lock{ _mutex };
        pages.swap(_pages);
    }
    for (const auto& page : pages)
    {
        if (page->controller)
        {
            LOG_IF_FAILED(page->controller->Close());
        }
    }
    if (const auto layer = _layer.get(); layer && _root)
    {
        ElementCompositionPreview::SetElementChildVisual(layer, nullptr);
    }
    _root = nullptr;
}
CATCH_LOG()

// The render thread.
void InlinePages::Present(const PageFrame& frame) noexcept
try
{
    const std::scoped_lock lock{ _mutex };

    // Only what is new or gone is worth a trip to the UI thread, or the text would wait for it.
    const auto same = frame.cell == _frame.cell && frame.scale == _frame.scale &&
                      std::ranges::equal(frame.pages, _frame.pages, [](const auto& a, const auto& b) {
                          return a.serial == b.serial && a.content == b.content && a.rows == b.rows && a.columns == b.columns && a.hidden == b.hidden;
                      });
    _frame = frame;

    for (const auto& page : _pages)
    {
        const auto shown = std::ranges::find(frame.pages, page->serial, &RichPlacement::Shown::serial);
        if (shown == frame.pages.end())
        {
            page->window.IsVisible(false);
        }
        else
        {
            _place(*page, *shown, frame.cell);
        }
    }

    if (!same && !std::exchange(_updating, true))
    {
        _dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = weak_from_this()]() {
            if (const auto self = weak.lock())
            {
                self->_update();
            }
        });
    }
}
CATCH_LOG()

void InlinePages::_place(const Page& page, const RichPlacement::Shown& shown, const til::size cell)
{
    if (!shown.part)
    {
        page.window.IsVisible(false);
        return;
    }
    const auto& part = *shown.part;
    const auto x = [&](const int columns) { return static_cast<float>(columns * cell.width); };
    const auto y = [&](const int rows) { return static_cast<float>(rows * cell.height); };
    page.window.Offset({ x(shown.left), y(std::max(shown.top, 0)), 0 });
    page.window.Size({ x(part.columns), y(part.rows) });
    page.whole.Offset({ -x(part.left), -y(part.top), 0 });
    page.window.IsVisible(true);
}

void InlinePages::_update()
{
    if (_closed)
    {
        return;
    }
    const auto layer = _layer.get();
    if (!layer)
    {
        return;
    }
    if (!_root)
    {
        _compositor = ElementCompositionPreview::GetElementVisual(layer).Compositor();
        _root = _compositor.CreateContainerVisual();
        ElementCompositionPreview::SetElementChildVisual(layer, _root);
    }

    std::vector<std::pair<std::shared_ptr<Page>, til::size>> created;
    std::vector<std::shared_ptr<Page>> gone;
    {
        const std::scoped_lock lock{ _mutex };
        _updating = false;
        const auto back = 1.0f / _frame.scale;
        _root.Scale({ back, back, 1.0f });

        std::erase_if(_pages, [&](const auto& page) {
            const auto shown = std::ranges::find(_frame.pages, page->serial, &RichPlacement::Shown::serial);
            const auto keep = shown != _frame.pages.end() && shown->content == page->content;
            if (!keep)
            {
                gone.push_back(page);
            }
            return !keep;
        });
        for (const auto& shown : _frame.pages)
        {
            if (std::ranges::find(_pages, shown.serial, [](const auto& page) { return page->serial; }) != _pages.end())
            {
                continue;
            }
            const auto page = std::make_shared<Page>();
            page->serial = shown.serial;
            page->content = shown.content;
            page->window = _compositor.CreateContainerVisual();
            page->window.Clip(_compositor.CreateInsetClip());
            page->whole = _compositor.CreateContainerVisual();
            page->window.Children().InsertAtTop(page->whole);
            _place(*page, shown, _frame.cell);
            _root.Children().InsertAtTop(page->window);
            _pages.push_back(page);
            created.emplace_back(page, til::size{ shown.columns * _frame.cell.width, shown.rows * _frame.cell.height });
        }
    }

    for (const auto& page : gone)
    {
        _root.Children().Remove(page->window);
        if (page->controller)
        {
            LOG_IF_FAILED(page->controller->Close());
        }
    }
    for (const auto& [page, size] : created)
    {
        _create(page, size);
    }
}

void InlinePages::_create(const std::shared_ptr<Page>& page, const til::size size)
{
    if (_environment)
    {
        _createController(page, size);
        return;
    }
    const auto onEnvironment = make_callback<EnvironmentCompleted>([weak = weak_from_this(), page, size](HRESULT hr, ICoreWebView2Environment* environment) {
        const auto self = weak.lock();
        if (!self || self->_closed || FAILED_LOG(hr) || !environment)
        {
            return;
        }
        self->_environment.copy_from(environment);
        self->_createController(page, size);
    });
    LOG_IF_FAILED(HyperlinkHtmlHost::CreateEnvironment(onEnvironment.get()));
}

void InlinePages::_createController(const std::shared_ptr<Page>& page, const til::size size)
{
    const auto onComposition = make_callback<CompositionCompleted>([weak = weak_from_this(), page, size](HRESULT hr, ICoreWebView2CompositionController* composition) {
        if (FAILED_LOG(hr) || !composition)
        {
            return;
        }
        page->composition.copy_from(composition);
        page->controller = page->composition.as<ICoreWebView2Controller>();
        const auto self = weak.lock();
        if (!self || self->_closed || FAILED_LOG(self->_configure(page, size)))
        {
            LOG_IF_FAILED(page->controller->Close());
        }
    });

    const auto environment10 = _environment.try_as<ICoreWebView2Environment10>();
    winrt::com_ptr<ICoreWebView2ControllerOptions> options;
    if (!environment10 || FAILED_LOG(environment10->CreateCoreWebView2ControllerOptions(options.put())))
    {
        return;
    }
    LOG_IF_FAILED(options->put_ProfileName(L"Viewers"));
    LOG_IF_FAILED(options->put_IsInPrivateModeEnabled(TRUE));
    LOG_IF_FAILED(environment10->CreateCoreWebView2CompositionControllerWithOptions(_window, options.get(), onComposition.get()));
}

HRESULT InlinePages::_configure(const std::shared_ptr<Page>& page, const til::size size)
{
    RETURN_IF_FAILED(page->controller->get_CoreWebView2(page->webView.put()));
    if (const auto controller3 = page->controller.try_as<ICoreWebView2Controller3>())
    {
        LOG_IF_FAILED(controller3->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS));
        LOG_IF_FAILED(controller3->put_ShouldDetectMonitorScaleChanges(FALSE));
        const std::scoped_lock lock{ _mutex };
        LOG_IF_FAILED(controller3->put_RasterizationScale(_frame.scale));
    }
    RETURN_IF_FAILED(page->composition->put_RootVisualTarget(static_cast<::IUnknown*>(winrt::get_unknown(page->whole))));
    RETURN_IF_FAILED(page->controller->put_Bounds({ 0, 0, size.width, size.height }));
    RETURN_IF_FAILED(page->controller->put_IsVisible(TRUE));
    RETURN_IF_FAILED(page->webView->NavigateToString(til::u8u16(page->content->body).c_str()));
    return S_OK;
}
