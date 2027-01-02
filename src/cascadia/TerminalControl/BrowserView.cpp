// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "BrowserView.h"
#include "HyperlinkHtmlHost.h"
#include "ViewerFiles.h"

#include <BrowserInput.h>
#include <ViewerInput.h>

#include <winrt/Windows.Data.Json.h>

#include "BrowserKeyEventArgs.g.cpp"
#include "BrowserNewPage.g.cpp"
#include "BrowserView.g.cpp"

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::WebViews;
namespace BrowserInput = ::Microsoft::Terminal::BrowserInput;
namespace ViewerInput = ::Microsoft::Terminal::ViewerInput;

namespace
{
    // The pages a person opened keep to a profile of their own. Those of the link card
    // ("WebPages") and of the integrations (the default one) never see what it knows.
    constexpr auto profileName = L"Browser";
    // What shows a file keeps nothing.
    constexpr auto viewerProfileName = L"Viewers";

    using SourceChanged = Event<ICoreWebView2SourceChangedEventHandler, ICoreWebView2, ICoreWebView2SourceChangedEventArgs>;
    using HistoryChanged = Event<ICoreWebView2HistoryChangedEventHandler, ICoreWebView2, IUnknown>;
    using TitleChanged = Event<ICoreWebView2DocumentTitleChangedEventHandler, ICoreWebView2, IUnknown>;
    using FullScreenChanged = Event<ICoreWebView2ContainsFullScreenElementChangedEventHandler, ICoreWebView2, IUnknown>;
    using WindowCloseRequested = Event<ICoreWebView2WindowCloseRequestedEventHandler, ICoreWebView2, IUnknown>;
    using ProcessFailed = Event<ICoreWebView2ProcessFailedEventHandler, ICoreWebView2, ICoreWebView2ProcessFailedEventArgs>;
    using FocusChanged = Event<ICoreWebView2FocusChangedEventHandler, ICoreWebView2Controller, IUnknown>;
    using MoveFocusRequested = Event<ICoreWebView2MoveFocusRequestedEventHandler, ICoreWebView2Controller, ICoreWebView2MoveFocusRequestedEventArgs>;
    using FindStarted = Done<ICoreWebView2FindStartCompletedHandler>;
    using FindCountChanged = Event<ICoreWebView2FindMatchCountChangedEventHandler, ICoreWebView2Find, IUnknown>;
    using FindIndexChanged = Event<ICoreWebView2FindActiveMatchIndexChangedEventHandler, ICoreWebView2Find, IUnknown>;
    using DataCleared = Done<ICoreWebView2ClearBrowsingDataCompletedHandler>;
    using ResourceRequested = Event<ICoreWebView2WebResourceRequestedEventHandler, ICoreWebView2, ICoreWebView2WebResourceRequestedEventArgs>;
    using MessageReceived = Event<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2, ICoreWebView2WebMessageReceivedEventArgs>;
    using PermissionRequested = Event<ICoreWebView2PermissionRequestedEventHandler, ICoreWebView2, ICoreWebView2PermissionRequestedEventArgs>;
    using DownloadStarting = Event<ICoreWebView2DownloadStartingEventHandler, ICoreWebView2, ICoreWebView2DownloadStartingEventArgs>;
    using ContextMenuRequested = Event<ICoreWebView2ContextMenuRequestedEventHandler, ICoreWebView2, ICoreWebView2ContextMenuRequestedEventArgs>;

    bool isDown(const int vkey) noexcept
    {
        // What the message said, and what the keyboard says: the key itself comes from
        // another process, and either of the two can be a moment behind.
        return ::GetKeyState(vkey) < 0 || ::GetAsyncKeyState(vkey) < 0;
    }

    // A browser's menu over a file has a dozen entries that are about a web page. These
    // are about what is selected.
    void keepEditingItems(ICoreWebView2ContextMenuRequestedEventArgs* args)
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

namespace winrt::Microsoft::Terminal::Control::implementation
{
#pragma region BrowserNewPage

    BrowserNewPage::BrowserNewPage(ICoreWebView2Environment* environment, ICoreWebView2NewWindowRequestedEventArgs* args, winrt::hstring address) :
        _address{ std::move(address) }
    {
        _environment.copy_from(environment);
        _args.copy_from(args);
        THROW_IF_FAILED(args->GetDeferral(_deferral.put()));
    }

    BrowserNewPage::~BrowserNewPage()
    {
        Answer(nullptr);
    }

    void BrowserNewPage::Answer(ICoreWebView2* page) noexcept
    {
        if (_deferral)
        {
            if (page)
            {
                LOG_IF_FAILED(_args->put_NewWindow(page));
            }
            // Unhandled, WebView2 opens a window of its own.
            LOG_IF_FAILED(_args->put_Handled(TRUE));
            LOG_IF_FAILED(_deferral->Complete());
            _deferral = nullptr;
            _args = nullptr;
        }
    }

#pragma endregion

    BrowserView::BrowserView(const FrameworkElement& host, const uint64_t parentWindow) :
        _surface{ std::make_unique<WebViewSurface>(host, reinterpret_cast<HWND>(parentWindow)) },
        _dispatcher{ host.Dispatcher() }
    {
        _surface->Pressed = [this]() { Pressed.raise(*this, nullptr); };
    }

    BrowserView::~BrowserView()
    {
        *_alive = false;
    }

    bool BrowserView::IsAvailable() noexcept
    {
        return HyperlinkHtmlHost::IsAvailable();
    }

#pragma region Coming and going

    void BrowserView::Load(const winrt::hstring& address)
    {
        if (_closed || _isViewer() || BrowserInput::LeadsTo(address) != BrowserInput::Leads::OnTheWeb)
        {
            return;
        }
        _address = address;
        _title = {};
        if (_webView)
        {
            _navigate();
        }
        else
        {
            _create();
        }
        Changed.raise(*this, nullptr);
    }

    void BrowserView::OpenFile(const winrt::hstring& path)
    {
        if (_closed || (!_isViewer() && (_webView || _creating)) || ViewerInput::KindOf(path) == ViewerInput::Kind::None)
        {
            return;
        }
        _file = path;
        _title = {};
        if (_state == BrowserState::Stopped)
        {
            // A page that hangs doesn't go anywhere else either.
            _drop();
        }
        if (_webView)
        {
            _navigate();
        }
        else
        {
            _create();
        }
        Changed.raise(*this, nullptr);
    }

    void BrowserView::Adopt(const Control::BrowserNewPage& page)
    {
        if (_closed || _isViewer() || _webView || _creating || !page)
        {
            return;
        }
        _adopting.copy_from(winrt::get_self<BrowserNewPage>(page));
        _environment.copy_from(_adopting->Environment());
        _address = BrowserInput::LeadsTo(page.Address()) == BrowserInput::Leads::OnTheWeb ? page.Address() : winrt::hstring{};
        // The page that opened it waits for this, on screen or not.
        _creating = true;
        _loading = true;
        _createController();
        Changed.raise(*this, nullptr);
    }

    void BrowserView::Visible(const bool visible)
    {
        if (_visible == visible || _closed)
        {
            return;
        }
        _visible = visible;

        if (const auto controller = _surface->Controller())
        {
            LOG_IF_FAILED(controller->put_IsVisible(visible));
            if (const auto webView19 = _webView.try_as<ICoreWebView2_19>())
            {
                LOG_IF_FAILED(webView19->put_MemoryUsageTargetLevel(visible ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW));
            }
            if (visible)
            {
                _surface->ApplyBounds();
            }
        }
        else if (visible)
        {
            _create();
        }
    }

    void BrowserView::_create()
    {
        if (_creating || _webView || !_visible || (_address.empty() && !_isViewer()))
        {
            return;
        }
        if (!_surface->Parent())
        {
            _failed(E_HANDLE);
            return;
        }
        _creating = true;
        _loading = true;

        const auto onEnvironment = make_callback<EnvironmentCompleted>([alive = _alive, this](HRESULT hr, ICoreWebView2Environment* environment) {
            if (!*alive)
            {
                return;
            }
            if (FAILED(hr) || !environment)
            {
                _failed(FAILED(hr) ? hr : E_POINTER);
                return;
            }
            _environment.copy_from(environment);
            _createController();
        });
        if (const auto hr = HyperlinkHtmlHost::CreateEnvironment(onEnvironment.get()); FAILED(hr))
        {
            _failed(hr);
        }
    }

    void BrowserView::_createController()
    {
        const auto onComposition = make_callback<CompositionCompleted>([alive = _alive, this](HRESULT hr, ICoreWebView2CompositionController* composition) {
            if (!*alive)
            {
                winrt::com_ptr<ICoreWebView2Controller> controller;
                if (composition && SUCCEEDED_LOG(composition->QueryInterface(controller.put())))
                {
                    LOG_IF_FAILED(controller->Close());
                }
                return;
            }
            if (SUCCEEDED(hr))
            {
                hr = composition ? S_OK : E_POINTER;
            }
            if (SUCCEEDED(hr))
            {
                _creating = false;
                _surface->Attach(composition);
                hr = _configure();
            }
            if (FAILED(hr))
            {
                _failed(hr);
            }
        });

        const auto hr = [&]() -> HRESULT {
            const auto environment10 = _environment.try_as<ICoreWebView2Environment10>();
            RETURN_HR_IF_NULL(E_NOINTERFACE, environment10);
            winrt::com_ptr<ICoreWebView2ControllerOptions> options;
            RETURN_IF_FAILED(environment10->CreateCoreWebView2ControllerOptions(options.put()));
            RETURN_IF_FAILED(options->put_ProfileName(_isViewer() ? viewerProfileName : profileName));
            RETURN_IF_FAILED(options->put_IsInPrivateModeEnabled(_isViewer()));
            return environment10->CreateCoreWebView2CompositionControllerWithOptions(_surface->Parent(), options.get(), onComposition.get());
        }();
        if (FAILED(hr))
        {
            _failed(hr);
        }
    }

    // What has to be in place before the first page. Without any of it there is no page.
    HRESULT BrowserView::_configure()
    {
        const auto controller = _surface->Controller();
        RETURN_IF_FAILED(controller->get_CoreWebView2(_webView.put()));
        RETURN_HR_IF_NULL(E_POINTER, _webView);

        winrt::com_ptr<ICoreWebView2Settings> settings;
        RETURN_IF_FAILED(_webView->get_Settings(settings.put()));
        // Nothing of ours is there for a page to call.
        RETURN_IF_FAILED(settings->put_AreHostObjectsAllowed(FALSE));
        RETURN_IF_FAILED(settings->put_IsWebMessageEnabled(_isViewer()));
        RETURN_IF_FAILED(_listen());
        if (_isViewer())
        {
            RETURN_IF_FAILED(_configureViewer(settings.get()));
        }
        else if (const auto webView28 = _webView.try_as<ICoreWebView2_28>())
        {
            LOG_IF_FAILED(webView28->get_Find(_find.put()));
        }
        if (_find)
        {
            EventRegistrationToken token{};
            LOG_IF_FAILED(_find->add_MatchCountChanged(make_callback<FindCountChanged>([alive = _alive, this](IUnknown*) {
                                                           if (*alive)
                                                           {
                                                               _foundChanged();
                                                           }
                                                       }).get(),
                                                       &token));
            LOG_IF_FAILED(_find->add_ActiveMatchIndexChanged(make_callback<FindIndexChanged>([alive = _alive, this](IUnknown*) {
                                                                 if (*alive)
                                                                 {
                                                                     _foundChanged();
                                                                 }
                                                             }).get(),
                                                             &token));
        }

        SetDark(_dark);
        LOG_IF_FAILED(controller->put_IsVisible(_visible));
        _state = BrowserState::Ready;

        if (const auto adopting = std::exchange(_adopting, nullptr))
        {
            adopting->Answer(_webView.get());
        }
        else
        {
            _navigate();
        }
        if (std::exchange(_focusWhenReady, false))
        {
            TakeFocus();
        }
        Changed.raise(*this, nullptr);
        return S_OK;
    }

    // The page is ours, and what it shows may have been made to break out of it.
    HRESULT BrowserView::_configureViewer(ICoreWebView2Settings* settings)
    {
        RETURN_IF_FAILED(settings->put_AreDevToolsEnabled(FALSE));
        // It makes its content larger, not itself.
        RETURN_IF_FAILED(settings->put_IsZoomControlEnabled(FALSE));
        winrt::com_ptr<ICoreWebView2Settings3> settings3;
        if (SUCCEEDED_LOG(settings->QueryInterface(settings3.put())))
        {
            // Ctrl+F is the page's, and there is nothing to print or to go back to.
            LOG_IF_FAILED(settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE));
        }

        EventRegistrationToken token{};
        RETURN_IF_FAILED(_webView->add_WebResourceRequested(make_callback<ResourceRequested>([alive = _alive, this](ICoreWebView2WebResourceRequestedEventArgs* args) {
                                                                if (!*alive)
                                                                {
                                                                    return;
                                                                }
                                                                winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> kept;
                                                                kept.copy_from(args);
                                                                AnswerViewer(_environment, std::move(kept), std::wstring{ _file }, _dispatcher);
                                                            }).get(),
                                                            &token));
        RETURN_IF_FAILED(WatchViewerRequests(_webView.get()));
        RETURN_IF_FAILED(_webView->add_WebMessageReceived(make_callback<MessageReceived>([alive = _alive, this](ICoreWebView2WebMessageReceivedEventArgs* args) {
                                                              if (*alive)
                                                              {
                                                                  _messageReceived(args);
                                                              }
                                                          }).get(),
                                                          &token));
        RETURN_IF_FAILED(_webView->add_PermissionRequested(make_callback<PermissionRequested>([](ICoreWebView2PermissionRequestedEventArgs* args) {
                                                               LOG_IF_FAILED(args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY));
                                                           }).get(),
                                                           &token));
        const auto webView11 = _webView.try_as<ICoreWebView2_11>();
        RETURN_HR_IF_NULL(E_NOINTERFACE, webView11);
        RETURN_IF_FAILED(webView11->add_DownloadStarting(make_callback<DownloadStarting>([](ICoreWebView2DownloadStartingEventArgs* args) {
                                                             LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                             LOG_IF_FAILED(args->put_Handled(TRUE));
                                                         }).get(),
                                                         &token));
        RETURN_IF_FAILED(webView11->add_ContextMenuRequested(make_callback<ContextMenuRequested>(&keepEditingItems).get(), &token));
        return S_OK;
    }

    HRESULT BrowserView::_listen()
    {
        const auto controller = _surface->Controller();
        EventRegistrationToken token{};

        RETURN_IF_FAILED(_webView->add_NavigationStarting(make_callback<NavigationStarting>([alive = _alive, this](ICoreWebView2NavigationStartingEventArgs* args) {
                                                              if (*alive)
                                                              {
                                                                  _navigationStarting(args, false);
                                                              }
                                                          }).get(),
                                                          &token));
        RETURN_IF_FAILED(_webView->add_FrameNavigationStarting(make_callback<NavigationStarting>([alive = _alive, this](ICoreWebView2NavigationStartingEventArgs* args) {
                                                                   if (*alive)
                                                                   {
                                                                       _navigationStarting(args, true);
                                                                   }
                                                               }).get(),
                                                               &token));
        RETURN_IF_FAILED(_webView->add_NewWindowRequested(make_callback<NewWindowRequested>([alive = _alive, this](ICoreWebView2NewWindowRequestedEventArgs* args) {
                                                              if (*alive)
                                                              {
                                                                  _newWindowRequested(args);
                                                              }
                                                          }).get(),
                                                          &token));
        RETURN_IF_FAILED(_webView->add_ContentLoading(make_callback<ContentLoading>([alive = _alive, this](ICoreWebView2ContentLoadingEventArgs*) {
                                                          if (*alive)
                                                          {
                                                              _background(!_isViewer());
                                                          }
                                                      }).get(),
                                                      &token));
        RETURN_IF_FAILED(_webView->add_NavigationCompleted(make_callback<NavigationCompleted>([alive = _alive, this](ICoreWebView2NavigationCompletedEventArgs*) {
                                                               if (*alive)
                                                               {
                                                                   _loading = false;
                                                                   Changed.raise(*this, nullptr);
                                                               }
                                                           }).get(),
                                                           &token));
        RETURN_IF_FAILED(_webView->add_SourceChanged(make_callback<SourceChanged>([alive = _alive, this](ICoreWebView2SourceChangedEventArgs*) {
                                                         if (!*alive)
                                                         {
                                                             return;
                                                         }
                                                         wil::unique_cotaskmem_string source;
                                                         THROW_IF_FAILED(_webView->get_Source(&source));
                                                         const std::wstring_view address{ source.get() };
                                                         _address = BrowserInput::LeadsTo(address) == BrowserInput::Leads::OnTheWeb ? winrt::hstring{ address } : winrt::hstring{};
                                                         Changed.raise(*this, nullptr);
                                                     }).get(),
                                                     &token));
        RETURN_IF_FAILED(_webView->add_HistoryChanged(make_callback<HistoryChanged>([alive = _alive, this](IUnknown*) {
                                                          if (!*alive)
                                                          {
                                                              return;
                                                          }
                                                          BOOL back = FALSE;
                                                          BOOL forward = FALSE;
                                                          LOG_IF_FAILED(_webView->get_CanGoBack(&back));
                                                          LOG_IF_FAILED(_webView->get_CanGoForward(&forward));
                                                          _canGoBack = back;
                                                          _canGoForward = forward;
                                                          Changed.raise(*this, nullptr);
                                                      }).get(),
                                                      &token));
        RETURN_IF_FAILED(_webView->add_DocumentTitleChanged(make_callback<TitleChanged>([alive = _alive, this](IUnknown*) {
                                                                if (!*alive)
                                                                {
                                                                    return;
                                                                }
                                                                wil::unique_cotaskmem_string title;
                                                                THROW_IF_FAILED(_webView->get_DocumentTitle(&title));
                                                                _title = winrt::hstring{ title.get() };
                                                                Changed.raise(*this, nullptr);
                                                            }).get(),
                                                            &token));
        RETURN_IF_FAILED(_webView->add_ContainsFullScreenElementChanged(make_callback<FullScreenChanged>([alive = _alive, this](IUnknown*) {
                                                                            BOOL full = FALSE;
                                                                            if (*alive && SUCCEEDED_LOG(_webView->get_ContainsFullScreenElement(&full)))
                                                                            {
                                                                                _fullScreen = full;
                                                                                Changed.raise(*this, nullptr);
                                                                            }
                                                                        }).get(),
                                                                        &token));
        RETURN_IF_FAILED(_webView->add_WindowCloseRequested(make_callback<WindowCloseRequested>([alive = _alive, this](IUnknown*) {
                                                                if (*alive)
                                                                {
                                                                    CloseRequested.raise(*this, nullptr);
                                                                }
                                                            }).get(),
                                                            &token));
        RETURN_IF_FAILED(_webView->add_ProcessFailed(make_callback<ProcessFailed>([alive = _alive, this](ICoreWebView2ProcessFailedEventArgs* args) {
                                                         if (*alive)
                                                         {
                                                             _processFailed(args);
                                                         }
                                                     }).get(),
                                                     &token));

        RETURN_IF_FAILED(controller->add_AcceleratorKeyPressed(make_callback<AcceleratorKey>([alive = _alive, this](ICoreWebView2AcceleratorKeyPressedEventArgs* args) {
                                                                   if (*alive)
                                                                   {
                                                                       _acceleratorKeyPressed(args);
                                                                   }
                                                               }).get(),
                                                               &token));
        RETURN_IF_FAILED(controller->add_MoveFocusRequested(make_callback<MoveFocusRequested>([alive = _alive, this](ICoreWebView2MoveFocusRequestedEventArgs* args) {
                                                                if (!*alive)
                                                                {
                                                                    return;
                                                                }
                                                                LOG_IF_FAILED(args->put_Handled(TRUE));
                                                                COREWEBVIEW2_MOVE_FOCUS_REASON reason{};
                                                                if (_isViewer() && SUCCEEDED_LOG(args->get_Reason(&reason)))
                                                                {
                                                                    // There is nothing around it, so it starts again at the other end.
                                                                    LOG_IF_FAILED(_surface->Controller()->MoveFocus(reason));
                                                                }
                                                                else
                                                                {
                                                                    TabbedOut.raise(*this, nullptr);
                                                                }
                                                            }).get(),
                                                            &token));
        RETURN_IF_FAILED(controller->add_GotFocus(make_callback<FocusChanged>([alive = _alive, this](IUnknown*) {
                                                      if (*alive)
                                                      {
                                                          _hasFocus = true;
                                                      }
                                                  }).get(),
                                                  &token));
        RETURN_IF_FAILED(controller->add_LostFocus(make_callback<FocusChanged>([alive = _alive, this](IUnknown*) {
                                                       if (*alive)
                                                       {
                                                           _hasFocus = false;
                                                       }
                                                   }).get(),
                                                   &token));
        return S_OK;
    }

    void BrowserView::_failed(const HRESULT hr)
    {
        LOG_HR(hr);
        _drop();
        _state = BrowserState::Unavailable;
        Changed.raise(*this, nullptr);
    }

    // Lets go of the browser, and keeps what was asked for.
    void BrowserView::_drop()
    {
        *_alive = false;
        _alive = std::make_shared<bool>(true);
        _surface->Detach();
        _find = nullptr;
        _webView = nullptr;
        _environment = nullptr;
        // Destroyed unanswered, it tells the page that asked that nothing was opened.
        _adopting = nullptr;
        _creating = false;
        _loading = false;
        _hasFocus = false;
        _fullScreen = false;
        _canGoBack = false;
        _canGoForward = false;
        _foundCount = 0;
        _foundIndex = 0;
    }

    void BrowserView::Close()
    {
        if (_closed)
        {
            return;
        }
        ReturnFocus();
        _closed = true;
        _drop();
        _surface->Close();
        _state = BrowserState::Empty;
    }

#pragma endregion

#pragma region Where it goes

    void BrowserView::_navigate()
    {
        const auto address = _isViewer() ? winrt::hstring{ ViewerInput::PageAddress(_file, _dark) } : _address;
        if (!address.empty())
        {
            // Also after the one before took its process with it.
            _state = BrowserState::Ready;
            _loading = true;
            if (FAILED_LOG(_webView->Navigate(address.c_str())))
            {
                _loading = false;
            }
        }
    }

    void BrowserView::GoBack()
    {
        if (_webView)
        {
            _state = BrowserState::Ready;
            LOG_IF_FAILED(_webView->GoBack());
        }
    }

    void BrowserView::GoForward()
    {
        if (_webView)
        {
            _state = BrowserState::Ready;
            LOG_IF_FAILED(_webView->GoForward());
        }
    }

    void BrowserView::Reload()
    {
        if (_closed)
        {
            return;
        }
        if (_isViewer() && _state == BrowserState::Stopped)
        {
            _drop();
        }
        if (_webView)
        {
            _state = BrowserState::Ready;
            if (_isViewer())
            {
                // Its address says which theme it starts in, and that may be another one now.
                _navigate();
            }
            else
            {
                LOG_IF_FAILED(_webView->Reload());
            }
        }
        else
        {
            _state = BrowserState::Empty;
            _create();
        }
        Changed.raise(*this, nullptr);
    }

    void BrowserView::Stop()
    {
        if (_webView)
        {
            LOG_IF_FAILED(_webView->Stop());
        }
    }

    void BrowserView::ClearData()
    {
        const auto webView13 = _webView.try_as<ICoreWebView2_13>();
        winrt::com_ptr<ICoreWebView2Profile> profile;
        if (webView13 && SUCCEEDED_LOG(webView13->get_Profile(profile.put())))
        {
            if (const auto profile2 = profile.try_as<ICoreWebView2Profile2>())
            {
                LOG_IF_FAILED(profile2->ClearBrowsingDataAll(make_callback<DataCleared>([alive = _alive, this](HRESULT hr) {
                                                                 LOG_IF_FAILED(hr);
                                                                 if (*alive && _webView)
                                                                 {
                                                                     LOG_IF_FAILED(_webView->Reload());
                                                                 }
                                                             }).get()));
            }
        }
    }

    void BrowserView::_navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, const bool inFrame)
    {
        wil::unique_cotaskmem_string target;
        if (FAILED_LOG(args->get_Uri(&target)))
        {
            LOG_IF_FAILED(args->put_Cancel(TRUE));
            return;
        }

        const std::wstring_view uri{ target.get() };
        if (_isViewer())
        {
            // From one file to the next, by us. A page of its own never goes anywhere.
            const auto page = ViewerInput::PageAddress(_file, _dark);
            if (inFrame || uri.substr(0, uri.rfind(L'&')) != std::wstring_view{ page }.substr(0, page.rfind(L'&')))
            {
                LOG_IF_FAILED(args->put_Cancel(TRUE));
            }
            return;
        }
        const auto leads = BrowserInput::LeadsTo(uri);
        if (leads == BrowserInput::Leads::OnTheWeb || leads == BrowserInput::Leads::InThePage)
        {
            if (!inFrame)
            {
                _loading = true;
                Changed.raise(*this, nullptr);
            }
            return;
        }

        // A page must not start a program by itself. When somebody clicked, WebView2 asks
        // whether to open the program, and names it.
        BOOL clicked = FALSE;
        const auto wanted = std::exchange(_openingProgram, {}) == uri;
        if (leads == BrowserInput::Leads::ToAProgram && (wanted || (SUCCEEDED_LOG(args->get_IsUserInitiated(&clicked)) && clicked)))
        {
            return;
        }
        LOG_IF_FAILED(args->put_Cancel(TRUE));
    }

    // What viewers/host.js sends. Only the link is of any use to us: a pane is called what
    // its file is called, and the page shows its errors itself.
    void BrowserView::_messageReceived(ICoreWebView2WebMessageReceivedEventArgs* args)
    {
        using namespace winrt::Windows::Data::Json;
        wil::unique_cotaskmem_string source, text;
        THROW_IF_FAILED(args->get_Source(&source));
        THROW_IF_FAILED(args->get_WebMessageAsJson(&text));
        JsonObject message{ nullptr };
        if (!ViewerInput::IsViewerAddress(source.get()) || !JsonObject::TryParse(text.get(), message))
        {
            return;
        }
        const auto type = message.GetNamedString(L"type", L"");
        if (_state == BrowserState::Stopped)
        {
            // It only took its time.
            _state = BrowserState::Ready;
            Changed.raise(*this, nullptr);
        }
        if (type == L"ready")
        {
            // It may have changed while the page was on its way.
            _tellTheme();
        }
        else if (type == L"open")
        {
            const auto url = message.GetNamedString(L"url", L"");
            const auto leads = BrowserInput::LeadsTo(url);
            if (!ViewerInput::IsViewerAddress(url) && (leads == BrowserInput::Leads::OnTheWeb || til::starts_with_insensitive_ascii(std::wstring_view{ url }, L"mailto:")))
            {
                LinkRequested.raise(*this, url);
            }
        }
    }

    void BrowserView::_newWindowRequested(ICoreWebView2NewWindowRequestedEventArgs* args)
    {
        if (_isViewer())
        {
            LOG_IF_FAILED(args->put_Handled(TRUE));
            return;
        }

        wil::unique_cotaskmem_string target;
        BOOL clicked = FALSE;
        LOG_IF_FAILED(args->get_Uri(&target));
        LOG_IF_FAILED(args->get_IsUserInitiated(&clicked));
        const std::wstring_view uri{ target ? target.get() : L"" };

        // Unasked for, it is an advertisement.
        if (clicked)
        {
            switch (BrowserInput::LeadsTo(uri))
            {
            case BrowserInput::Leads::OnTheWeb:
            case BrowserInput::Leads::InThePage:
                // Nobody who takes it, and it is refused as it goes out of scope.
                NewPageRequested.raise(*this, winrt::make<BrowserNewPage>(_environment.get(), args, winrt::hstring{ uri }));
                return;
            case BrowserInput::Leads::ToAProgram:
                // There is no page in it. This one asks the question instead.
                LOG_IF_FAILED(args->put_Handled(TRUE));
                _openingProgram = uri;
                if (FAILED_LOG(_webView->Navigate(target.get())))
                {
                    _openingProgram.clear();
                }
                return;
            default:
                break;
            }
        }
        LOG_IF_FAILED(args->put_Handled(TRUE));
    }

    void BrowserView::_processFailed(ICoreWebView2ProcessFailedEventArgs* args)
    {
        COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
        LOG_IF_FAILED(args->get_ProcessFailedKind(&kind));
        switch (kind)
        {
        case COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE:
            // A web page may be back in a moment, and has shown something before. A file
            // that keeps its viewer busy for this long was most likely made to. When it is
            // only large, the page says so as soon as it is done.
            if (!_isViewer() || _state == BrowserState::Stopped)
            {
                return;
            }
            break;
        case COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED:
            // Everything of it is gone, and has to be made anew.
            _drop();
            break;
        case COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED:
            break;
        default:
            // A frame, a helper, or a page that takes its time.
            return;
        }
        _loading = false;
        _state = BrowserState::Stopped;
        Changed.raise(*this, nullptr);
    }

#pragma endregion

#pragma region Keyboard

    void BrowserView::TakeFocus()
    {
        if (const auto controller = _webView ? _surface->Controller() : nullptr)
        {
            // While somebody is in another window this would bring ours to the front. When
            // they come back, XAML gives the focus to what had it, and that asks again.
            if (::GetActiveWindow() != _surface->Parent())
            {
                return;
            }
            // It says so itself later, and may have to give it back before that.
            _hasFocus = SUCCEEDED_LOG(controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC));
        }
        else
        {
            _focusWhenReady = _creating;
        }
    }

    void BrowserView::ReturnFocus()
    {
        _focusWhenReady = false;
        // Never from another program.
        const auto parent = _surface->Parent();
        if (parent && std::exchange(_hasFocus, false) && ::GetActiveWindow() == parent)
        {
            ::SetFocus(parent);
        }
    }

    void BrowserView::_acceleratorKeyPressed(ICoreWebView2AcceleratorKeyPressedEventArgs* args)
    {
        COREWEBVIEW2_KEY_EVENT_KIND kind{};
        UINT key{};
        COREWEBVIEW2_PHYSICAL_KEY_STATUS status{};
        if (FAILED_LOG(args->get_KeyEventKind(&kind)) || FAILED_LOG(args->get_VirtualKey(&key)) || FAILED_LOG(args->get_PhysicalKeyStatus(&status)) ||
            (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN))
        {
            return;
        }

        const auto altGr = isDown(VK_RMENU) && isDown(VK_LCONTROL);
        if (altGr || (key >= VK_SHIFT && key <= VK_MENU) || key == VK_LWIN || key == VK_RWIN)
        {
            // Half a shortcut, or a way to type a character.
            return;
        }

        const auto pressed = winrt::make_self<BrowserKeyEventArgs>();
        pressed->virtualKey = gsl::narrow_cast<uint16_t>(key);
        pressed->scanCode = gsl::narrow_cast<uint16_t>(status.ScanCode);
        pressed->ctrl = isDown(VK_CONTROL);
        pressed->alt = status.IsMenuKeyDown || isDown(VK_MENU);
        pressed->shift = isDown(VK_SHIFT);
        pressed->win = isDown(VK_LWIN) || isDown(VK_RWIN);
        KeyPressed.raise(*this, *pressed);
        if (pressed->Handled())
        {
            LOG_IF_FAILED(args->put_Handled(TRUE));
        }
    }

#pragma endregion

#pragma region Finding

    bool BrowserView::CanFind() const noexcept
    {
        return _find != nullptr;
    }

    void BrowserView::Find(const winrt::hstring& text)
    {
        if (!_find)
        {
            return;
        }
        if (text.empty())
        {
            StopFinding();
            return;
        }

        const auto environment15 = _environment.try_as<ICoreWebView2Environment15>();
        winrt::com_ptr<ICoreWebView2FindOptions> options;
        if (!environment15 || FAILED_LOG(environment15->CreateFindOptions(options.put())))
        {
            return;
        }
        LOG_IF_FAILED(options->put_FindTerm(text.c_str()));
        LOG_IF_FAILED(options->put_ShouldHighlightAllMatches(TRUE));
        LOG_IF_FAILED(options->put_SuppressDefaultFindDialog(TRUE));
        LOG_IF_FAILED(_find->Start(options.get(), make_callback<FindStarted>([alive = _alive, this](HRESULT hr) {
                                                     LOG_IF_FAILED(hr);
                                                     if (*alive)
                                                     {
                                                         _foundChanged();
                                                     }
                                                 }).get()));
    }

    void BrowserView::FindNext(const bool forward)
    {
        if (_find)
        {
            LOG_IF_FAILED(forward ? _find->FindNext() : _find->FindPrevious());
        }
    }

    void BrowserView::StopFinding()
    {
        if (_find)
        {
            LOG_IF_FAILED(_find->Stop());
        }
        _foundCount = 0;
        _foundIndex = 0;
        FoundChanged.raise(*this, nullptr);
    }

    void BrowserView::OpenViewerFind()
    {
        if (_isViewer() && _webView)
        {
            LOG_IF_FAILED(_webView->ExecuteScript(L"dispatchEvent(new KeyboardEvent('keydown', { key: 'f', ctrlKey: true, cancelable: true }))", nullptr));
        }
    }

    void BrowserView::_foundChanged()
    {
        INT32 count = 0;
        INT32 index = 0;
        LOG_IF_FAILED(_find->get_MatchCount(&count));
        LOG_IF_FAILED(_find->get_ActiveMatchIndex(&index));
        _foundCount = std::max(count, 0);
        _foundIndex = std::clamp(index, 0, _foundCount);
        FoundChanged.raise(*this, nullptr);
    }

#pragma endregion

#pragma region Looks

    void BrowserView::SetDark(const bool dark)
    {
        _dark = dark;
        winrt::com_ptr<ICoreWebView2Profile> profile;
        if (const auto webView13 = _webView.try_as<ICoreWebView2_13>(); webView13 && SUCCEEDED_LOG(webView13->get_Profile(profile.put())))
        {
            LOG_IF_FAILED(profile->put_PreferredColorScheme(dark ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK : COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT));
        }
        _tellTheme();
    }

    void BrowserView::_tellTheme()
    {
        if (_isViewer() && _webView)
        {
            LOG_IF_FAILED(_webView->PostWebMessageAsJson(_dark ? LR"({"type":"theme","value":"dark"})" : LR"({"type":"theme","value":"light"})"));
        }
    }

    // What a browser has behind a page that brings no colour. Before there is one, the
    // pane shows through, so that nothing flashes white in the dark.
    void BrowserView::_background(const bool page)
    {
        winrt::com_ptr<ICoreWebView2Controller2> controller2;
        if (const auto controller = _surface->Controller(); controller && SUCCEEDED_LOG(controller->QueryInterface(controller2.put())))
        {
            LOG_IF_FAILED(controller2->put_DefaultBackgroundColor(page ? COREWEBVIEW2_COLOR{ 255, 255, 255, 255 } : COREWEBVIEW2_COLOR{ 0, 0, 0, 0 }));
        }
    }

    void BrowserView::WindowMoved()
    {
        _surface->WindowMoved();
    }

#pragma endregion
}
