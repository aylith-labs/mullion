// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "WebEmbedHost.h"
#include "HyperlinkHtmlHost.h"

#include "WebEmbedHost.g.cpp"

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::WebViews;

namespace
{
    using CertificateError = Event<ICoreWebView2ServerCertificateErrorDetectedEventHandler, ICoreWebView2, ICoreWebView2ServerCertificateErrorDetectedEventArgs>;
    using PermissionRequested = Event<ICoreWebView2PermissionRequestedEventHandler, ICoreWebView2, ICoreWebView2PermissionRequestedEventArgs>;
    using DownloadStarting = Event<ICoreWebView2DownloadStartingEventHandler, ICoreWebView2, ICoreWebView2DownloadStartingEventArgs>;
    using SignInRequested = Event<ICoreWebView2BasicAuthenticationRequestedEventHandler, ICoreWebView2, ICoreWebView2BasicAuthenticationRequestedEventArgs>;
    using ProcessFailed = Event<ICoreWebView2ProcessFailedEventHandler, ICoreWebView2, ICoreWebView2ProcessFailedEventArgs>;
    using ClientCertificateRequested = Event<ICoreWebView2ClientCertificateRequestedEventHandler, ICoreWebView2, ICoreWebView2ClientCertificateRequestedEventArgs>;

    bool isWeb(const std::wstring_view uri)
    {
        return til::starts_with_insensitive_ascii(uri, L"https://") || til::starts_with_insensitive_ascii(uri, L"http://");
    }

    // scheme://host:port, lower-cased, or empty for anything Uri will not parse.
    std::wstring originOf(std::wstring_view uri)
    {
        try
        {
            const winrt::Windows::Foundation::Uri parsed{ winrt::hstring{ uri } };
            auto origin = fmt::format(L"{}://{}:{}", std::wstring_view{ parsed.SchemeName() }, std::wstring_view{ parsed.Host() }, parsed.Port());
            std::transform(origin.begin(), origin.end(), origin.begin(), ::towlower);
            return origin;
        }
        catch (...)
        {
            return {};
        }
    }
}

namespace winrt::Microsoft::Terminal::Control::implementation
{
    WebEmbedHost::WebEmbedHost(const FrameworkElement& host, uint64_t parentWindow) :
        _surface{ std::make_unique<WebViewSurface>(host, reinterpret_cast<HWND>(parentWindow)) }
    {
    }

    WebEmbedHost::~WebEmbedHost()
    {
        *_alive = false;
    }

    bool WebEmbedHost::IsAvailable() noexcept
    {
        return HyperlinkHtmlHost::IsAvailable();
    }

    void WebEmbedHost::Show(const winrt::hstring& url, bool dark)
    {
        if (url.empty() || !*_alive)
        {
            return;
        }

        _url = url;
        _origin = originOf(url);
        _dark = dark;
        _visible = true;
        _focusBeforeShow = ::GetFocus();

        if (const auto controller = _surface->Controller())
        {
            LOG_IF_FAILED(controller->put_IsVisible(TRUE));
            _surface->ApplyBounds();
            _navigate();
            return;
        }
        _create();
    }

    void WebEmbedHost::Hide()
    {
        _visible = false;

        // A page that was clicked into holds Win32 keyboard focus, and hiding it does not
        // move it: the terminal would stop getting keys with nothing on screen to say
        // why. Taken back only from a window inside our own, never from another app.
        const auto focused = ::GetFocus();
        const auto parent = _surface->Parent();
        const auto restoreFocus = _focusBeforeShow && focused && focused != _focusBeforeShow &&
                                  ::IsWindow(_focusBeforeShow) && parent &&
                                  (focused == parent || ::IsChild(parent, focused));

        if (const auto controller = _surface->Controller())
        {
            LOG_IF_FAILED(controller->put_IsVisible(FALSE));
        }
        if (restoreFocus)
        {
            ::SetFocus(_focusBeforeShow);
        }
        _focusBeforeShow = nullptr;
    }

    void WebEmbedHost::Close()
    {
        Hide();
        *_alive = false;
        _surface->Close();
        _webView = nullptr;
        _environment = nullptr;
    }

    void WebEmbedHost::_create()
    {
        if (_creating || !_surface->Parent())
        {
            return;
        }
        _creating = true;

        const auto failed = [this](HRESULT hr) {
            LOG_HR(hr);
            _creating = false;
            _failed();
        };

        auto onComposition = make_callback<CompositionCompleted>([alive = _alive, this, failed](HRESULT hr, ICoreWebView2CompositionController* composition) {
            if (!*alive)
            {
                return;
            }
            if (FAILED(hr) || !composition)
            {
                failed(FAILED(hr) ? hr : E_POINTER);
                return;
            }
            _creating = false;
            _surface->Attach(composition);
            _configure();
        });

        auto onEnvironment = make_callback<EnvironmentCompleted>([alive = _alive, this, failed, onComposition](HRESULT hr, ICoreWebView2Environment* environment) {
            if (!*alive)
            {
                return;
            }
            if (FAILED(hr) || !environment)
            {
                failed(FAILED(hr) ? hr : E_POINTER);
                return;
            }
            _environment.copy_from(environment);
            const auto environment3 = _environment.try_as<ICoreWebView2Environment3>();
            if (!environment3)
            {
                failed(E_NOINTERFACE);
                return;
            }
            HRESULT created = S_OK;
            if (_IsWebPage)
            {
                // Without a profile that forgets there is no page, rather than one that
                // finds the cookies of another.
                const auto environment10 = _environment.try_as<ICoreWebView2Environment10>();
                winrt::com_ptr<ICoreWebView2ControllerOptions> options;
                created = environment10 ? environment10->CreateCoreWebView2ControllerOptions(options.put()) : E_NOINTERFACE;
                created = FAILED(created) ? created : options->put_ProfileName(L"WebPages");
                created = FAILED(created) ? created : options->put_IsInPrivateModeEnabled(TRUE);
                created = FAILED(created) ? created : environment10->CreateCoreWebView2CompositionControllerWithOptions(_surface->Parent(), options.get(), onComposition.get());
            }
            else
            {
                created = environment3->CreateCoreWebView2CompositionController(_surface->Parent(), onComposition.get());
            }
            if (FAILED(created))
            {
                failed(created);
            }
        });

        const auto hr = HyperlinkHtmlHost::CreateEnvironment(onEnvironment.get());
        if (FAILED(hr))
        {
            failed(hr);
        }
    }

    void WebEmbedHost::_configure()
    {
        const auto controller = _surface->Controller();
        if (!controller)
        {
            return;
        }

        LOG_IF_FAILED(controller->get_CoreWebView2(_webView.put()));
        if (!_webView)
        {
            _failed();
            return;
        }

        winrt::com_ptr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(_webView->get_Settings(settings.put())) && settings)
        {
            LOG_IF_FAILED(settings->put_AreDevToolsEnabled(FALSE));
            LOG_IF_FAILED(settings->put_IsStatusBarEnabled(FALSE));
            LOG_IF_FAILED(settings->put_IsZoomControlEnabled(FALSE));
        }

        EventRegistrationToken token{};

        // The page is an app with its own routing, so it may move around its own origin.
        // Leaving it is a link the user followed, and goes where the card's Open would.
        LOG_IF_FAILED(_webView->add_NavigationStarting(make_callback<NavigationStarting>([alive = _alive, this](ICoreWebView2NavigationStartingEventArgs* args) {
                                                           if (!*alive || !args)
                                                           {
                                                               return;
                                                           }
                                                           wil::unique_cotaskmem_string target;
                                                           LOG_IF_FAILED(args->get_Uri(&target));
                                                           if (_sameOrigin(target.get()))
                                                           {
                                                               return;
                                                           }
                                                           LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                           // A web page must not open the browser by itself.
                                                           BOOL clicked = FALSE;
                                                           LOG_IF_FAILED(args->get_IsUserInitiated(&clicked));
                                                           if (!_IsWebPage || clicked)
                                                           {
                                                               _openElsewhere(target.get());
                                                           }
                                                       }).get(),
                                                       &token));

        // target=_blank, window.open: never a second browser window.
        LOG_IF_FAILED(_webView->add_NewWindowRequested(make_callback<NewWindowRequested>([alive = _alive, this](ICoreWebView2NewWindowRequestedEventArgs* args) {
                                                           if (!*alive || !args)
                                                           {
                                                               return;
                                                           }
                                                           LOG_IF_FAILED(args->put_Handled(TRUE));
                                                           wil::unique_cotaskmem_string target;
                                                           LOG_IF_FAILED(args->get_Uri(&target));
                                                           BOOL clicked = FALSE;
                                                           LOG_IF_FAILED(args->get_IsUserInitiated(&clicked));
                                                           if (!_IsWebPage || clicked)
                                                           {
                                                               _openElsewhere(target.get());
                                                           }
                                                       }).get(),
                                                       &token));

        LOG_IF_FAILED(_webView->add_ContentLoading(make_callback<ContentLoading>([alive = _alive, this](ICoreWebView2ContentLoadingEventArgs* args) {
                                                       if (!*alive || !args)
                                                       {
                                                           return;
                                                       }
                                                       BOOL isErrorPage = FALSE;
                                                       LOG_IF_FAILED(args->get_IsErrorPage(&isErrorPage));
                                                       if (isErrorPage && _IsWebPage)
                                                       {
                                                           return;
                                                       }
                                                       _began = true;
                                                       if (_IsWebPage)
                                                       {
                                                           // What a browser has behind a page that brings no colour.
                                                           winrt::com_ptr<ICoreWebView2Controller2> controller2;
                                                           if (_surface->Controller() && SUCCEEDED(_surface->Controller()->QueryInterface(controller2.put())))
                                                           {
                                                               LOG_IF_FAILED(controller2->put_DefaultBackgroundColor(COREWEBVIEW2_COLOR{ 255, 255, 255, 255 }));
                                                           }
                                                       }
                                                       PageShown.raise(*this, nullptr);
                                                   }).get(),
                                                   &token));
        LOG_IF_FAILED(_webView->add_ProcessFailed(make_callback<ProcessFailed>([alive = _alive, this](ICoreWebView2ProcessFailedEventArgs* args) {
                                                      COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                                                      if (!*alive || !args || FAILED_LOG(args->get_ProcessFailedKind(&kind)))
                                                      {
                                                          return;
                                                      }
                                                      if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED)
                                                      {
                                                          // Everything of it is gone, and has to be made anew.
                                                          _surface->Detach();
                                                          _webView = nullptr;
                                                          _environment = nullptr;
                                                          _failed();
                                                      }
                                                      else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)
                                                      {
                                                          _failed();
                                                      }
                                                  }).get(),
                                                  &token));

        if (_IsWebPage)
        {
            _confine();
            if (!_webView)
            {
                return;
            }
        }

        // A development certificate on the integration's own server -- what its fetch
        // steps opt into with allowUntrustedCertificate. That origin only.
        if (const auto webView14 = _webView.try_as<ICoreWebView2_14>())
        {
            LOG_IF_FAILED(webView14->add_ServerCertificateErrorDetected(make_callback<CertificateError>([alive = _alive, this](ICoreWebView2ServerCertificateErrorDetectedEventArgs* args) {
                                                                            if (!*alive || !args)
                                                                            {
                                                                                return;
                                                                            }
                                                                            wil::unique_cotaskmem_string requestUri;
                                                                            LOG_IF_FAILED(args->get_RequestUri(&requestUri));
                                                                            LOG_IF_FAILED(args->put_Action(!_IsWebPage && _sameOrigin(requestUri.get()) ? COREWEBVIEW2_SERVER_CERTIFICATE_ERROR_ACTION_ALWAYS_ALLOW :
                                                                                                                                           COREWEBVIEW2_SERVER_CERTIFICATE_ERROR_ACTION_CANCEL));
                                                                        }).get(),
                                                                        &token));
        }

        // Esc inside the page never reaches XAML. Key-down only and not consumed, so the
        // page still sees it.
        LOG_IF_FAILED(controller->add_AcceleratorKeyPressed(make_callback<AcceleratorKey>([alive = _alive, this](ICoreWebView2AcceleratorKeyPressedEventArgs* args) {
                                                                 if (!*alive || !args)
                                                                 {
                                                                     return;
                                                                 }
                                                                 COREWEBVIEW2_KEY_EVENT_KIND kind{};
                                                                 UINT key{};
                                                                 if (SUCCEEDED(args->get_KeyEventKind(&kind)) && SUCCEEDED(args->get_VirtualKey(&key)) &&
                                                                     kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && key == VK_ESCAPE)
                                                                 {
                                                                     EscapePressed.raise(*this, nullptr);
                                                                 }
                                                             }).get(),
                                                             &token));

        LOG_IF_FAILED(controller->put_IsVisible(_visible ? TRUE : FALSE));
        _navigate();
    }

    void WebEmbedHost::_failed()
    {
        if (*_alive)
        {
            // Asking for it again is trying again.
            _loadedUrl = {};
            PageFailed.raise(*this, nullptr);
        }
    }

    // Everything a page of somebody else has no use for in a card. What cannot be taken
    // away is a reason not to show it.
    void WebEmbedHost::_confine()
    {
        const auto allowed = [&]() -> HRESULT {
            winrt::com_ptr<ICoreWebView2Settings> settings;
            RETURN_IF_FAILED(_webView->get_Settings(settings.put()));
            RETURN_IF_FAILED(settings->put_AreDefaultScriptDialogsEnabled(FALSE));
            RETURN_IF_FAILED(settings->put_AreDefaultContextMenusEnabled(FALSE));
            RETURN_IF_FAILED(settings->put_AreHostObjectsAllowed(FALSE));
            RETURN_IF_FAILED(settings->put_IsWebMessageEnabled(FALSE));
            RETURN_IF_FAILED(settings->put_IsBuiltInErrorPageEnabled(FALSE));
            const auto settings4 = settings.try_as<ICoreWebView2Settings4>();
            RETURN_HR_IF_NULL(E_NOINTERFACE, settings4);
            // Printing, finding and saving belong to a browser window.
            RETURN_IF_FAILED(settings4->put_AreBrowserAcceleratorKeysEnabled(FALSE));
            RETURN_IF_FAILED(settings4->put_IsPasswordAutosaveEnabled(FALSE));
            RETURN_IF_FAILED(settings4->put_IsGeneralAutofillEnabled(FALSE));

            const auto webView10 = _webView.try_as<ICoreWebView2_10>();
            RETURN_HR_IF_NULL(E_NOINTERFACE, webView10);
            RETURN_IF_FAILED(webView10->put_IsMuted(TRUE));

            EventRegistrationToken token{};
            RETURN_IF_FAILED(webView10->add_PermissionRequested(make_callback<PermissionRequested>([](ICoreWebView2PermissionRequestedEventArgs* args) {
                                                                    THROW_IF_FAILED(args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY));
                                                                }).get(),
                                                                &token));
            RETURN_IF_FAILED(webView10->add_DownloadStarting(make_callback<DownloadStarting>([](ICoreWebView2DownloadStartingEventArgs* args) {
                                                                 THROW_IF_FAILED(args->put_Cancel(TRUE));
                                                                 THROW_IF_FAILED(args->put_Handled(TRUE));
                                                             }).get(),
                                                             &token));
            RETURN_IF_FAILED(webView10->add_BasicAuthenticationRequested(make_callback<SignInRequested>([](ICoreWebView2BasicAuthenticationRequestedEventArgs* args) {
                                                                             THROW_IF_FAILED(args->put_Cancel(TRUE));
                                                                         }).get(),
                                                                         &token));
            RETURN_IF_FAILED(webView10->add_ClientCertificateRequested(make_callback<ClientCertificateRequested>([](ICoreWebView2ClientCertificateRequestedEventArgs* args) {
                                                                           THROW_IF_FAILED(args->put_Cancel(TRUE));
                                                                           THROW_IF_FAILED(args->put_Handled(TRUE));
                                                                       }).get(),
                                                                       &token));
            // A frame can lead to "ms-settings:" and the like as well.
            RETURN_IF_FAILED(webView10->add_FrameNavigationStarting(make_callback<NavigationStarting>([](ICoreWebView2NavigationStartingEventArgs* args) {
                                                                        wil::unique_cotaskmem_string target;
                                                                        THROW_IF_FAILED(args->get_Uri(&target));
                                                                        const std::wstring_view uri{ target.get() };
                                                                        if (!isWeb(uri) && !til::starts_with_insensitive_ascii(uri, L"about:") && !til::starts_with_insensitive_ascii(uri, L"data:") && !til::starts_with_insensitive_ascii(uri, L"blob:"))
                                                                        {
                                                                            THROW_IF_FAILED(args->put_Cancel(TRUE));
                                                                        }
                                                                    }).get(),
                                                                    &token));
            return webView10->add_NavigationCompleted(make_callback<NavigationCompleted>([alive = _alive, this](ICoreWebView2NavigationCompletedEventArgs* args) {
                                                          BOOL isSuccess = FALSE;
                                                          if (*alive && SUCCEEDED(args->get_IsSuccess(&isSuccess)) && !isSuccess && !_began)
                                                          {
                                                              _failed();
                                                          }
                                                      }).get(),
                                                      &token);
        }();
        if (FAILED(allowed))
        {
            LOG_HR(allowed);
            _surface->Detach();
            _webView = nullptr;
            _failed();
        }
    }

    void WebEmbedHost::_navigate()
    {
        if (!_webView || _url.empty())
        {
            return;
        }

        // Old runtimes have no profile to ask; the page's own prefers-color-scheme then
        // follows the OS instead of the Terminal's theme.
        if (const auto webView13 = _webView.try_as<ICoreWebView2_13>())
        {
            winrt::com_ptr<ICoreWebView2Profile> profile;
            if (SUCCEEDED(webView13->get_Profile(profile.put())) && profile)
            {
                LOG_IF_FAILED(profile->put_PreferredColorScheme(_dark ? COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK : COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT));
            }
        }
        if (_IsWebPage)
        {
            // An InPrivate profile takes that, gives it back and goes by Windows anyway.
            const auto scheme = _dark ? LR"({"features":[{"name":"prefers-color-scheme","value":"dark"}]})" : LR"({"features":[{"name":"prefers-color-scheme","value":"light"}]})";
            LOG_IF_FAILED(_webView->CallDevToolsProtocolMethod(L"Emulation.setEmulatedMedia", scheme, nullptr));
        }

        // Showing the page that is already there keeps it as the user left it.
        if (_url == _loadedUrl)
        {
            return;
        }
        _loadedUrl = _url;
        _began = false;
        if (FAILED_LOG(_webView->Navigate(_url.c_str())))
        {
            _failed();
        }
    }

    bool WebEmbedHost::_sameOrigin(LPCWSTR uri) const
    {
        return uri && !_origin.empty() && _origin == originOf(uri);
    }

    void WebEmbedHost::_openElsewhere(LPCWSTR uri)
    {
        if (uri && uri[0] != L'\0' && (!_IsWebPage || isWeb(uri)))
        {
            OpenLinkRequested.raise(*this, winrt::hstring{ uri });
        }
    }
}
