// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "InlinePage.h"
#include "HyperlinkHtmlHost.h"
#include "OrzmaScript.h"
#include "ViewerFiles.h"

#include <BrowserInput.h>
#include <PublicProxy.h>
#include <ViewerInput.h>
#include <til/hash.h>

#include <winrt/Windows.Data.Json.h>

using namespace ::Microsoft::Terminal::WebViews;
namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;
namespace BrowserInput = ::Microsoft::Terminal::BrowserInput;
namespace Orzma = ::Microsoft::Terminal::Orzma;
namespace ViewerInput = ::Microsoft::Terminal::ViewerInput;
namespace PublicProxy = ::Microsoft::Terminal::PublicProxy;
using winrt::Microsoft::Terminal::Control::implementation::HyperlinkHtmlHost;

namespace
{
    using AuthenticationRequested = Event<ICoreWebView2BasicAuthenticationRequestedEventHandler, ICoreWebView2, ICoreWebView2BasicAuthenticationRequestedEventArgs>;
    using CertificateRequested = Event<ICoreWebView2ClientCertificateRequestedEventHandler, ICoreWebView2, ICoreWebView2ClientCertificateRequestedEventArgs>;
    using ContextMenuRequested = Event<ICoreWebView2ContextMenuRequestedEventHandler, ICoreWebView2, ICoreWebView2ContextMenuRequestedEventArgs>;
    using DownloadStarting = Event<ICoreWebView2DownloadStartingEventHandler, ICoreWebView2, ICoreWebView2DownloadStartingEventArgs>;
    using FocusChanged = Event<ICoreWebView2FocusChangedEventHandler, ICoreWebView2Controller, IUnknown>;
    using ChildFrameCreated = Event<ICoreWebView2FrameChildFrameCreatedEventHandler, ICoreWebView2Frame, ICoreWebView2FrameCreatedEventArgs>;
    using FrameCreated = Event<ICoreWebView2FrameCreatedEventHandler, ICoreWebView2, ICoreWebView2FrameCreatedEventArgs>;
    using FrameDestroyed = Event<ICoreWebView2FrameDestroyedEventHandler, ICoreWebView2Frame, IUnknown>;
    using FrameMessageReceived = Event<ICoreWebView2FrameWebMessageReceivedEventHandler, ICoreWebView2Frame, ICoreWebView2WebMessageReceivedEventArgs>;
    using MessageReceived = Event<ICoreWebView2WebMessageReceivedEventHandler, ICoreWebView2, ICoreWebView2WebMessageReceivedEventArgs>;
    using MoveFocusRequested = Event<ICoreWebView2MoveFocusRequestedEventHandler, ICoreWebView2Controller, ICoreWebView2MoveFocusRequestedEventArgs>;
    using PermissionRequested = Event<ICoreWebView2PermissionRequestedEventHandler, ICoreWebView2, ICoreWebView2PermissionRequestedEventArgs>;
    using ProcessFailed = Event<ICoreWebView2ProcessFailedEventHandler, ICoreWebView2, ICoreWebView2ProcessFailedEventArgs>;
    using ProgramStarting = Event<ICoreWebView2LaunchingExternalUriSchemeEventHandler, ICoreWebView2, ICoreWebView2LaunchingExternalUriSchemeEventArgs>;
    using ScriptAdded = Completed<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, const wchar_t>;
    using SourceChanged = Event<ICoreWebView2SourceChangedEventHandler, ICoreWebView2, ICoreWebView2SourceChangedEventArgs>;
    using ResourceRequested = Event<ICoreWebView2WebResourceRequestedEventHandler, ICoreWebView2, ICoreWebView2WebResourceRequestedEventArgs>;

    // A page that gets the keyboard later than this after a click took it by itself.
    constexpr ULONGLONG FocusTime = 3000;

    // No name leads anywhere, no connection gets further than a port that nobody listens on,
    // and calls between browsers have to take that way as well. (Chromium has a switch with
    // "force-" before the name of that one too, and the browser here ignores it.) What a page
    // does ask for is answered before any of this: ViewerFiles.cpp.
    constexpr auto noNetwork = L"--host-resolver-rules=\"MAP * ~NOTFOUND\" --proxy-server=\"http://127.0.0.1:9\" --proxy-bypass-list=\"<-loopback>\" "
                               L"--webrtc-ip-handling-policy=disable_non_proxied_udp --disable-quic --disable-background-networking --no-pings";

    std::wstring publicOnly(const uint16_t port)
    {
        return fmt::format(FMT_COMPILE(L"--proxy-server=\"http://127.0.0.1:{}\" --proxy-bypass-list=\"<-loopback>\" --webrtc-ip-handling-policy=disable_non_proxied_udp --disable-quic"), port);
    }

    // The machine's own cookies, for as long as a page of it is open. Only some characters
    // may be in the name of a profile.
    std::wstring profileOf(const PageNetwork network, const std::wstring_view host)
    {
        switch (network)
        {
        case PageNetwork::None:
            return L"Inline";
        case PageNetwork::Here:
        case PageNetwork::Program:
            return L"InlineHere";
        default:
            return fmt::format(FMT_COMPILE(L"Inline{:016x}"), til::hash(host));
        }
    }

    // What is pasted next goes into a shell. A page may write to the clipboard after any click
    // in it, and change what somebody copies. There is no setting against the one or the other,
    // so this runs before the page's own scripts, in all of its frames.
    constexpr auto noClipboard = LR"((() => {
    const command = Document.prototype.execCommand;
    Object.defineProperty(Document.prototype, 'execCommand', { value(name, ...rest) {
        return /^\s*(copy|cut|paste)\s*$/i.test(String(name)) ? false : command.call(this, String(name), ...rest);
    } });
    if (window.Clipboard) {
        for (const name of ['read', 'readText', 'write', 'writeText']) {
            Object.defineProperty(Clipboard.prototype, name, { value: () => Promise.reject(new DOMException('Not allowed', 'NotAllowedError')) });
        }
    }
    for (const name of ['copy', 'cut']) {
        addEventListener(name, event => event.stopImmediatePropagation(), true);
    }
})())";

    // An origin that no other page has, or they would share what they store. Cookies too, and
    // those are shared by everything below the last two parts of a name.
    std::wstring ownAddress()
    {
        GUID id{};
        THROW_IF_FAILED(CoCreateGuid(&id));
        return fmt::format(FMT_COMPILE(L"https://{:08x}{:04x}{:04x}.invalid/"), id.Data1, id.Data2, id.Data3);
    }
}

PageNetwork Microsoft::Terminal::WebViews::NetworkFor(const RichPlacement::Content& content, const std::wstring_view self)
{
    return content.program            ? PageNetwork::Program :
           !content.meta.IsUrl()      ? PageNetwork::None :
           content.meta.host == self ? PageNetwork::Here :
                                       PageNetwork::Public;
}

#pragma region PageEnvironments

void PageEnvironments::Get(const PageNetwork which, Then then)
{
    auto& entry = _entries.at(static_cast<size_t>(which));
    if (entry.environment)
    {
        then(entry.environment.get());
        return;
    }
    entry.waiting.push_back(std::move(then));
    if (entry.waiting.size() > 1)
    {
        return;
    }

    const auto done = [weak = weak_from_this(), which](const HRESULT hr, ICoreWebView2Environment* environment) {
        LOG_IF_FAILED(hr);
        if (const auto self = weak.lock())
        {
            auto& entry = self->_entries.at(static_cast<size_t>(which));
            entry.environment.copy_from(SUCCEEDED(hr) ? environment : nullptr);
            for (const auto& waiting : std::exchange(entry.waiting, {}))
            {
                waiting(entry.environment.get());
            }
        }
    };
    const auto handler = make_callback<EnvironmentCompleted>(done);
    auto hr = E_UNEXPECTED;
    switch (which)
    {
    case PageNetwork::None:
        hr = HyperlinkHtmlHost::CreateEnvironment(L"NoNetwork", noNetwork, handler.get());
        break;
    case PageNetwork::Here:
        hr = HyperlinkHtmlHost::CreateEnvironment(handler.get());
        break;
    case PageNetwork::Public:
        if (const auto port = PublicProxy::Port())
        {
            hr = HyperlinkHtmlHost::CreateEnvironment(L"Public", publicOnly(port), handler.get());
        }
        break;
    case PageNetwork::Program:
        hr = HyperlinkHtmlHost::CreateEnvironment(L"Programs", {}, handler.get(), L"orzma");
        break;
    }
    if (FAILED(hr))
    {
        done(hr, nullptr);
    }
}

void PageEnvironments::Forget(const PageNetwork which)
{
    _entries.at(static_cast<size_t>(which)).environment = nullptr;
}

#pragma endregion

InlinePage::InlinePage(std::shared_ptr<PageEnvironments> environments,
                       std::shared_ptr<const RichPlacement::Content> content,
                       const PageNetwork network,
                       const winrt::Windows::UI::Xaml::FrameworkElement& host,
                       const HWND window,
                       const winrt::Windows::UI::Xaml::FrameworkElement& around,
                       Owner owner) :
    _environments{ std::move(environments) },
    _content{ std::move(content) },
    _network{ network },
    _owner{ std::move(owner) },
    _surface{ std::make_unique<WebViewSurface>(host, window, around) },
    _dispatcher{ host.Dispatcher() }
{
    _surface->Pressed = [this]() {
        _focusGiven = GetTickCount64();
        if (!std::exchange(_heard, true))
        {
            // They start without a sound. Whoever clicks in one wants to hear it.
            if (const auto webView8 = _webView.try_as<ICoreWebView2_8>())
            {
                LOG_IF_FAILED(webView8->put_IsMuted(FALSE));
            }
        }
        _owner.Pressed();
    };
}

InlinePage::~InlinePage()
{
    Close();
}

void InlinePage::Close() noexcept
{
    if (std::exchange(*_alive, false))
    {
        ReturnFocus();
        _frames.clear();
        _webView = nullptr;
        _environment = nullptr;
        _surface->Close();
    }
}

void InlinePage::_setState(const State state)
{
    if (std::exchange(_state, state) != state)
    {
        _owner.Changed();
    }
}

void InlinePage::Start(const bool dark)
{
    _dark = dark;
    if (_creating || _webView)
    {
        return;
    }
    _creating = true;
    _setState(State::Starting);
    _environments->Get(_network, [weak = weak_from_this()](ICoreWebView2Environment* environment) {
        const auto self = weak.lock();
        if (!self || !*self->_alive)
        {
            return;
        }
        if (!environment)
        {
            self->_creating = false;
            self->_setState(State::Stopped);
            return;
        }
        self->_environment.copy_from(environment);
        self->_createController();
    });
}

void InlinePage::_createController()
{
    const auto onComposition = make_callback<CompositionCompleted>([weak = weak_from_this()](HRESULT hr, ICoreWebView2CompositionController* composition) {
        const auto self = weak.lock();
        if (!self || !*self->_alive)
        {
            winrt::com_ptr<ICoreWebView2Controller> controller;
            if (composition && SUCCEEDED_LOG(composition->QueryInterface(controller.put())))
            {
                LOG_IF_FAILED(controller->Close());
            }
            return;
        }
        self->_creating = false;
        if (SUCCEEDED(hr))
        {
            hr = composition ? S_OK : E_POINTER;
        }
        if (SUCCEEDED(hr))
        {
            self->_surface->Attach(composition);
            hr = self->_configure();
        }
        if (FAILED_LOG(hr))
        {
            // Without one of its locks there is no page.
            self->_webView = nullptr;
            self->_surface->Detach();
            self->_setState(State::Stopped);
        }
    });

    const auto hr = [&]() -> HRESULT {
        const auto environment10 = _environment.try_as<ICoreWebView2Environment10>();
        RETURN_HR_IF_NULL(E_NOINTERFACE, environment10);
        winrt::com_ptr<ICoreWebView2ControllerOptions> options;
        RETURN_IF_FAILED(environment10->CreateCoreWebView2ControllerOptions(options.put()));
        RETURN_IF_FAILED(options->put_ProfileName(profileOf(_network, _content->meta.host).c_str()));
        RETURN_IF_FAILED(options->put_IsInPrivateModeEnabled(TRUE));
        return environment10->CreateCoreWebView2CompositionControllerWithOptions(_surface->Parent(), options.get(), onComposition.get());
    }();
    if (FAILED_LOG(hr))
    {
        _creating = false;
        _setState(State::Stopped);
    }
}

HRESULT InlinePage::_configure()
{
    const auto controller = _surface->Controller();
    RETURN_IF_FAILED(controller->get_CoreWebView2(_webView.put()));
    RETURN_HR_IF_NULL(E_POINTER, _webView);
    RETURN_IF_FAILED(_lockDown());
    RETURN_IF_FAILED(_listen());
    Dark(_dark);
    LOG_IF_FAILED(controller->put_IsVisible(_visible));
    if (_file.empty())
    {
        return _addScripts();
    }
    _navigate();
    return S_OK;
}

// And then goes there. What runs before the page's own scripts has to be in place before.
HRESULT InlinePage::_addScripts()
{
    std::vector<std::wstring> scripts;
    const auto& program = _content->program;
    // What a program shows of its own is no worse than what it could copy by itself.
    if (!program || _content->meta.IsUrl())
    {
        scripts.emplace_back(noClipboard);
    }
    if (program)
    {
        _secret = Orzma::details::hex(Orzma::details::random());
        scripts.push_back(Orzma::PageScript(*program->registration, _secret));
        scripts.insert(scripts.end(), program->registration->preload.begin(), program->registration->preload.end());
    }
    if (scripts.empty())
    {
        _ready = true;
        _navigate();
        return S_OK;
    }
    _scripts = scripts.size();
    for (const auto& script : scripts)
    {
        RETURN_IF_FAILED(_webView->AddScriptToExecuteOnDocumentCreated(script.c_str(), make_callback<ScriptAdded>([alive = _alive, this](const HRESULT hr, const wchar_t*) {
                                                                                           if (!*alive || !_webView)
                                                                                           {
                                                                                               return;
                                                                                           }
                                                                                           if (FAILED_LOG(hr))
                                                                                           {
                                                                                               _stop();
                                                                                               return;
                                                                                           }
                                                                                           if (--_scripts == 0)
                                                                                           {
                                                                                               _ready = true;
                                                                                               _navigate();
                                                                                           }
                                                                                       }).get()));
    }
    return S_OK;
}

// What a page may not do. Every one of these has to work, or there is none.
HRESULT InlinePage::_lockDown()
{
    winrt::com_ptr<ICoreWebView2Settings> settings;
    RETURN_IF_FAILED(_webView->get_Settings(settings.put()));
    RETURN_IF_FAILED(settings->put_AreHostObjectsAllowed(FALSE));
    RETURN_IF_FAILED(settings->put_AreDevToolsEnabled(FALSE));
    RETURN_IF_FAILED(settings->put_AreDefaultScriptDialogsEnabled(FALSE));
    // The address of a link stays there when the pointer has left. And a link that leads out asks.
    LOG_IF_FAILED(settings->put_IsStatusBarEnabled(FALSE));
    RETURN_IF_FAILED(settings->put_IsZoomControlEnabled(_network != PageNetwork::None));
    const auto settings3 = settings.try_as<ICoreWebView2Settings3>();
    RETURN_HR_IF_NULL(E_NOINTERFACE, settings3);
    RETURN_IF_FAILED(settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE));
    if (const auto settings4 = settings.try_as<ICoreWebView2Settings4>())
    {
        LOG_IF_FAILED(settings4->put_IsGeneralAutofillEnabled(FALSE));
        LOG_IF_FAILED(settings4->put_IsPasswordAutosaveEnabled(FALSE));
    }
    if (const auto settings8 = settings.try_as<ICoreWebView2Settings8>(); settings8 && _network == PageNetwork::None)
    {
        // Nobody else has heard of these addresses.
        LOG_IF_FAILED(settings8->put_IsReputationCheckingRequired(FALSE));
    }

    const auto webView18 = _webView.try_as<ICoreWebView2_18>();
    RETURN_HR_IF_NULL(E_NOINTERFACE, webView18);
    RETURN_IF_FAILED(webView18->put_IsMuted(_network != PageNetwork::Program));

    EventRegistrationToken token{};
    RETURN_IF_FAILED(webView18->add_PermissionRequested(make_callback<PermissionRequested>([](ICoreWebView2PermissionRequestedEventArgs* args) {
                                                            LOG_IF_FAILED(args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY));
                                                        }).get(),
                                                        &token));
    RETURN_IF_FAILED(webView18->add_DownloadStarting(make_callback<DownloadStarting>([](ICoreWebView2DownloadStartingEventArgs* args) {
                                                         LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                         LOG_IF_FAILED(args->put_Handled(TRUE));
                                                     }).get(),
                                                     &token));
    RETURN_IF_FAILED(webView18->add_BasicAuthenticationRequested(make_callback<AuthenticationRequested>([](ICoreWebView2BasicAuthenticationRequestedEventArgs* args) {
                                                                     LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                                 }).get(),
                                                                 &token));
    RETURN_IF_FAILED(webView18->add_ClientCertificateRequested(make_callback<CertificateRequested>([](ICoreWebView2ClientCertificateRequestedEventArgs* args) {
                                                                   LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                               }).get(),
                                                               &token));
    RETURN_IF_FAILED(webView18->add_LaunchingExternalUriScheme(make_callback<ProgramStarting>([](ICoreWebView2LaunchingExternalUriSchemeEventArgs* args) {
                                                                   LOG_IF_FAILED(args->put_Cancel(TRUE));
                                                               }).get(),
                                                               &token));
    RETURN_IF_FAILED(webView18->add_ContextMenuRequested(make_callback<ContextMenuRequested>(&KeepEditingItems).get(), &token));
    RETURN_IF_FAILED(webView18->add_NewWindowRequested(make_callback<NewWindowRequested>([alive = _alive, this](ICoreWebView2NewWindowRequestedEventArgs* args) {
                                                           LOG_IF_FAILED(args->put_Handled(TRUE));
                                                           wil::unique_cotaskmem_string target;
                                                           BOOL clicked = FALSE;
                                                           if (*alive && SUCCEEDED_LOG(args->get_IsUserInitiated(&clicked)) && clicked && SUCCEEDED_LOG(args->get_Uri(&target)))
                                                           {
                                                               _openLink(target.get());
                                                           }
                                                       }).get(),
                                                       &token));
    RETURN_IF_FAILED(webView18->add_NavigationStarting(make_callback<NavigationStarting>([alive = _alive, this](ICoreWebView2NavigationStartingEventArgs* args) {
                                                           if (*alive)
                                                           {
                                                               _navigationStarting(args, false);
                                                           }
                                                       }).get(),
                                                       &token));
    RETURN_IF_FAILED(webView18->add_FrameNavigationStarting(make_callback<NavigationStarting>([alive = _alive, this](ICoreWebView2NavigationStartingEventArgs* args) {
                                                                if (*alive)
                                                                {
                                                                    _navigationStarting(args, true);
                                                                }
                                                            }).get(),
                                                            &token));

    if (_network == PageNetwork::Program)
    {
        RETURN_IF_FAILED(settings->put_IsWebMessageEnabled(TRUE));
        return _answerProgram(webView18.get());
    }

    const auto& type = _content->meta.type;
    const auto viewer = _network == PageNetwork::None && type != L"text/html";
    RETURN_IF_FAILED(settings->put_IsWebMessageEnabled(viewer));
    if (_network != PageNetwork::None)
    {
        return S_OK;
    }
    if (viewer)
    {
        _file = ViewerInput::NameForType(type);
        RETURN_HR_IF(E_INVALIDARG, _file.empty());
        RETURN_IF_FAILED(webView18->add_WebMessageReceived(make_callback<MessageReceived>([alive = _alive, this](ICoreWebView2WebMessageReceivedEventArgs* args) {
                                                               if (*alive)
                                                               {
                                                                   _messageReceived(args);
                                                               }
                                                           }).get(),
                                                           &token));
    }
    else
    {
        _address = ownAddress();
    }
    RETURN_IF_FAILED(webView18->add_WebResourceRequested(make_callback<ResourceRequested>([alive = _alive, this](ICoreWebView2WebResourceRequestedEventArgs* args) {
                                                             if (!*alive)
                                                             {
                                                                 return;
                                                             }
                                                             // Part of the content, which stays as long as somebody reads it.
                                                             const std::shared_ptr<const std::string> body{ _content, &_content->body };
                                                             if (_file.empty())
                                                             {
                                                                 AnswerPage(_environment.get(), args, _address, body);
                                                                 return;
                                                             }
                                                             winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> kept;
                                                             kept.copy_from(args);
                                                             AnswerViewer(_environment, std::move(kept), { _file, body }, _dispatcher);
                                                         }).get(),
                                                         &token));
    return WatchViewerRequests(_webView.get());
}

// The other end of OrzmaScript.h, and the addresses that only this page has.
HRESULT InlinePage::_answerProgram(ICoreWebView2_18* webView)
{
    EventRegistrationToken token{};
    RETURN_IF_FAILED(webView->add_WebMessageReceived(make_callback<MessageReceived>([alive = _alive, this](ICoreWebView2WebMessageReceivedEventArgs* args) {
                                                         if (*alive)
                                                         {
                                                             _programMessage(args, nullptr);
                                                         }
                                                     }).get(),
                                                     &token));
    RETURN_IF_FAILED(webView->add_FrameCreated(make_callback<FrameCreated>([alive = _alive, this](ICoreWebView2FrameCreatedEventArgs* args) {
                                                   if (*alive)
                                                   {
                                                       _frameCreated(args);
                                                   }
                                               }).get(),
                                               &token));

    const auto& registration = _content->program->registration;
    if (registration->kind == Orzma::Kind::Url)
    {
        if (!registration->bridge)
        {
            return S_OK;
        }
        return webView->add_SourceChanged(make_callback<SourceChanged>([alive = _alive, this](ICoreWebView2SourceChangedEventArgs*) {
                                              if (*alive)
                                              {
                                                  const auto& program = *_content->program;
                                                  program.Tell([&](auto& to) { to.AddressChanged(program.registration->handle, program.instance, Address()); });
                                              }
                                          }).get(),
                                          &token);
    }
    RETURN_IF_FAILED(webView->add_WebResourceRequested(make_callback<ResourceRequested>([alive = _alive, this](ICoreWebView2WebResourceRequestedEventArgs* args) {
                                                           if (*alive)
                                                           {
                                                               winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> kept;
                                                               kept.copy_from(args);
                                                               AnswerProgram(_environment, std::move(kept), _content->program->registration, _dispatcher);
                                                           }
                                                       }).get(),
                                                       &token));
    winrt::com_ptr<ICoreWebView2_22> webView22;
    if (SUCCEEDED(webView->QueryInterface(webView22.put())))
    {
        return webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(L"orzma://*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
    }
#pragma warning(suppress : 4996) // An older WebView2 has only this one.
    return webView->AddWebResourceRequestedFilter(L"orzma://*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
}

// Somebody can type in a frame too, and there the program wants its keys as well.
void InlinePage::_frameCreated(ICoreWebView2FrameCreatedEventArgs* args)
{
    winrt::com_ptr<ICoreWebView2Frame> created;
    THROW_IF_FAILED(args->get_Frame(created.put()));
    const auto frame = created.as<ICoreWebView2Frame2>();
    EventRegistrationToken token{};
    THROW_IF_FAILED(frame->add_WebMessageReceived(make_callback<FrameMessageReceived>([alive = _alive, this, which = frame.get()](ICoreWebView2WebMessageReceivedEventArgs* args) {
                                                      if (*alive)
                                                      {
                                                          _programMessage(args, which);
                                                      }
                                                  }).get(),
                                                  &token));
    THROW_IF_FAILED(frame->add_Destroyed(make_callback<FrameDestroyed>([alive = _alive, this, which = frame.get()](IUnknown*) {
                                             if (*alive)
                                             {
                                                 std::erase_if(_frames, [=](const auto& frame) { return frame.get() == which; });
                                             }
                                         }).get(),
                                         &token));
    // One in another frame. An older WebView2 says nothing of those.
    if (const auto frame7 = frame.try_as<ICoreWebView2Frame7>())
    {
        THROW_IF_FAILED(frame7->add_FrameCreated(make_callback<ChildFrameCreated>([alive = _alive, this](ICoreWebView2FrameCreatedEventArgs* args) {
                                                     if (*alive)
                                                     {
                                                         _frameCreated(args);
                                                     }
                                                 }).get(),
                                                 &token));
    }
    _frames.push_back(frame);
}

void InlinePage::_programMessage(ICoreWebView2WebMessageReceivedEventArgs* args, ICoreWebView2Frame2* frame)
{
    const auto& program = *_content->program;
    const auto& registration = *program.registration;
    wil::unique_cotaskmem_string text;
    if (SUCCEEDED(args->TryGetWebMessageAsString(&text)))
    {
        const auto key = Orzma::ReadPressedKey(text.get(), _secret);
        const auto keys = registration.keys.load();
        if (key && keys && Orzma::Wants(*keys, key->vkey, key->Sign(), key->held))
        {
            _owner.ProgramKey(*key);
        }
        return;
    }
    if (FAILED_LOG(args->get_WebMessageAsJson(&text)))
    {
        return;
    }
    const auto message = Orzma::details::parse(til::u16u8(text.get()));
    if (!message || !message->isObject())
    {
        return;
    }
    const auto kind = Orzma::details::text(*message, "kind").value_or("");
    if (kind == "orzma.ready")
    {
        // They may have changed since the script was made.
        if (const auto keys = registration.keys.load())
        {
            const auto message = til::u8u16(Orzma::KeysMessage(*keys));
            LOG_IF_FAILED(frame ? frame->PostWebMessageAsJson(message.c_str()) : _webView->PostWebMessageAsJson(message.c_str()));
        }
    }
    else if (registration.bridge && kind == "orzma.call" && !frame)
    {
        const auto id = Orzma::details::text(*message, "reqId");
        const auto method = Orzma::details::text(*message, "method");
        if (!id || id->empty() || !method)
        {
            return;
        }
        if (const auto to = program.program.lock())
        {
            to->Call(registration.handle, program.instance, *id, *method, (*message)["params"]);
        }
        else
        {
            Json::Value answer{ Json::objectValue };
            answer["kind"] = "orzma";
            answer["reqId"] = *id;
            answer["ok"] = false;
            answer["error"] = "owner_disconnected";
            Tell(til::u8u16(Orzma::details::line(answer)));
        }
    }
    else if (registration.bridge && kind == "orzma.emit")
    {
        if (const auto event = Orzma::details::text(*message, "event"))
        {
            program.Tell([&](auto& to) { to.Event(registration.handle, *event, (*message)["payload"]); });
        }
    }
}

void InlinePage::Tell(const std::wstring& message)
{
    if (_webView)
    {
        LOG_IF_FAILED(_webView->PostWebMessageAsJson(message.c_str()));
    }
    // What the program says is for the page, and only its keys are for the frames too.
    if (const auto keys = _content->program->registration->keys.load(); keys && std::exchange(_frameKeys, keys) != keys && !_frames.empty())
    {
        const auto known = til::u8u16(Orzma::KeysMessage(*keys));
        for (const auto& frame : _frames)
        {
            LOG_IF_FAILED(frame->PostWebMessageAsJson(known.c_str()));
        }
    }
}

void InlinePage::Navigate(const Orzma::Navigation& navigation)
{
    if (!_webView || !_ready)
    {
        return;
    }
    switch (navigation.action)
    {
    case Orzma::Navigation::Action::Back:
        LOG_IF_FAILED(_webView->GoBack());
        break;
    case Orzma::Navigation::Action::Forward:
        LOG_IF_FAILED(_webView->GoForward());
        break;
    case Orzma::Navigation::Action::Reload:
        LOG_IF_FAILED(_webView->Reload());
        break;
    case Orzma::Navigation::Action::To:
        if (_content->meta.IsUrl())
        {
            LOG_IF_FAILED(_webView->Navigate(navigation.url.c_str()));
        }
        break;
    }
}

void InlinePage::_focusIsHere(const bool here)
{
    if (std::exchange(_hasFocus, here) != here && _content->program)
    {
        const auto& program = *_content->program;
        program.Tell([&](auto& to) { to.FocusChanged(program.registration->handle, program.instance, here); });
        _owner.FocusChanged();
    }
}

// Only while the window is the active one, or this would bring it to the front.
void InlinePage::_focusTerminal()
{
    if (const auto parent = _surface->Parent(); parent && ::GetActiveWindow() == parent)
    {
        ::SetFocus(parent);
    }
}

HRESULT InlinePage::_listen()
{
    const auto controller = _surface->Controller();
    EventRegistrationToken token{};
    RETURN_IF_FAILED(_webView->add_ContentLoading(make_callback<ContentLoading>([alive = _alive, this](ICoreWebView2ContentLoadingEventArgs*) {
                                                      if (*alive)
                                                      {
                                                          _background();
                                                          _setState(State::Live);
                                                          _owner.Changed();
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
    RETURN_IF_FAILED(controller->add_GotFocus(make_callback<FocusChanged>([alive = _alive, this](IUnknown*) {
                                                  if (!*alive)
                                                  {
                                                      return;
                                                  }
                                                  if (_hasFocus || GetTickCount64() - _focusGiven <= FocusTime)
                                                  {
                                                      _focusIsHere(true);
                                                      return;
                                                  }
                                                  // It took it, and somebody is typing. Or this is late, and
                                                  // the keyboard is in the next page already.
                                                  _hadFocus = false;
                                                  if (!_owner.FocusTaken())
                                                  {
                                                      _focusTerminal();
                                                  }
                                              }).get(),
                                              &token));
    RETURN_IF_FAILED(controller->add_LostFocus(make_callback<FocusChanged>([alive = _alive, this](IUnknown*) {
                                                   if (*alive)
                                                   {
                                                       // There is no active window of ours then.
                                                       _hadFocus = _hasFocus && ::GetActiveWindow() != _surface->Parent();
                                                       _focusIsHere(false);
                                                   }
                                               }).get(),
                                               &token));
    RETURN_IF_FAILED(controller->add_MoveFocusRequested(make_callback<MoveFocusRequested>([alive = _alive, this](ICoreWebView2MoveFocusRequestedEventArgs* args) {
                                                            if (*alive)
                                                            {
                                                                // Tab, past the last thing in the page.
                                                                LOG_IF_FAILED(args->put_Handled(TRUE));
                                                                ReturnFocus();
                                                            }
                                                        }).get(),
                                                        &token));
    RETURN_IF_FAILED(controller->add_AcceleratorKeyPressed(make_callback<AcceleratorKey>([alive = _alive, this](ICoreWebView2AcceleratorKeyPressedEventArgs* args) {
                                                               COREWEBVIEW2_KEY_EVENT_KIND kind{};
                                                               UINT key{};
                                                               COREWEBVIEW2_PHYSICAL_KEY_STATUS status{};
                                                               if (!*alive || FAILED_LOG(args->get_KeyEventKind(&kind)) || FAILED_LOG(args->get_VirtualKey(&key)) || FAILED_LOG(args->get_PhysicalKeyStatus(&status)) ||
                                                                   (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN))
                                                               {
                                                                   return;
                                                               }
                                                               if ((IsDown(VK_RMENU) && IsDown(VK_LCONTROL)) || (key >= VK_SHIFT && key <= VK_MENU) || key == VK_LWIN || key == VK_RWIN)
                                                               {
                                                                   // A way to type a character, or half a shortcut.
                                                                   return;
                                                               }
                                                               _focusIsHere(true);
                                                               if (_owner.KeyPressed({ key, status.ScanCode, IsDown(VK_CONTROL), status.IsMenuKeyDown || IsDown(VK_MENU), IsDown(VK_SHIFT), IsDown(VK_LWIN) || IsDown(VK_RWIN) }))
                                                               {
                                                                   LOG_IF_FAILED(args->put_Handled(TRUE));
                                                               }
                                                           }).get(),
                                                           &token));
    return S_OK;
}

void InlinePage::_navigate()
{
    const auto address = !_file.empty()                     ? ViewerInput::PageAddress(_file, _dark) :
                         _network == PageNetwork::None ? _address :
                         _content->program              ? Orzma::AddressOf(*_content->program->registration) :
                                                         _content->meta.url;
    if (FAILED_LOG(_webView->Navigate(address.c_str())))
    {
        _setState(State::Stopped);
    }
}

void InlinePage::Show(std::shared_ptr<const RichPlacement::Content> content)
{
    _content = std::move(content);
    if (_webView && (_ready || !_file.empty()))
    {
        _navigate();
    }
}

std::wstring InlinePage::Address() const
{
    wil::unique_cotaskmem_string address;
    return _webView && SUCCEEDED_LOG(_webView->get_Source(&address)) ? std::wstring{ address.get() } : std::wstring{};
}

void InlinePage::_navigationStarting(ICoreWebView2NavigationStartingEventArgs* args, const bool inFrame)
{
    wil::unique_cotaskmem_string target;
    if (FAILED_LOG(args->get_Uri(&target)))
    {
        LOG_IF_FAILED(args->put_Cancel(TRUE));
        return;
    }
    const std::wstring_view uri{ target.get() };
    const auto leads = BrowserInput::LeadsTo(uri);

    auto stays = false;
    if (_network == PageNetwork::None)
    {
        const auto whole = uri.substr(0, uri.find(L'#'));
        const auto page = _file.empty() ? _address : ViewerInput::PageAddress(_file, _dark);
        // The last part of a viewer's address is the theme, which changes.
        stays = inFrame          ? _file.empty() && leads == BrowserInput::Leads::InThePage :
                _file.empty() ? whole == page :
                                whole.substr(0, whole.rfind(L'&')) == std::wstring_view{ page }.substr(0, page.rfind(L'&'));
    }
    else if (const auto origin = _content->program ? _content->program->registration->Origin() : std::wstring{}; !origin.empty())
    {
        // A page of its own stays there. What is in a part of it may come from anywhere.
        stays = uri.starts_with(origin) || leads == BrowserInput::Leads::InThePage || (inFrame && leads == BrowserInput::Leads::OnTheWeb);
    }
    else
    {
        stays = leads == BrowserInput::Leads::InThePage ||
                (leads == BrowserInput::Leads::OnTheWeb && (_network != PageNetwork::Public || !RichPlacement::IsLocalHost(RichPlacement::HostOf(uri))));
    }
    if (stays)
    {
        return;
    }
    LOG_IF_FAILED(args->put_Cancel(TRUE));
    BOOL clicked = FALSE;
    if (!_content->meta.IsUrl() && !inFrame && SUCCEEDED_LOG(args->get_IsUserInitiated(&clicked)) && clicked)
    {
        _openLink(uri);
    }
}

void InlinePage::_openLink(const std::wstring_view address)
{
    if (BrowserInput::LeadsTo(address) == BrowserInput::Leads::OnTheWeb && !ViewerInput::IsViewerAddress(address) && (_address.empty() || !address.starts_with(_address)))
    {
        _owner.OpenLink(std::wstring{ address });
    }
}

// From one of our own viewers.
void InlinePage::_messageReceived(ICoreWebView2WebMessageReceivedEventArgs* args)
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
    if (type == L"ready")
    {
        _tellTheme();
    }
    else if (type == L"open")
    {
        _openLink(message.GetNamedString(L"url", L""));
    }
}

void InlinePage::_background()
{
    winrt::com_ptr<ICoreWebView2Controller2> controller2;
    if (const auto controller = _surface->Controller(); controller && _file.empty() && SUCCEEDED_LOG(controller->QueryInterface(controller2.put())))
    {
        // What a browser has behind a page that brings no colour.
        LOG_IF_FAILED(controller2->put_DefaultBackgroundColor({ 255, 255, 255, 255 }));
    }
}

void InlinePage::_tellTheme()
{
    if (_webView && !_file.empty())
    {
        LOG_IF_FAILED(_webView->PostWebMessageAsJson(_dark ? LR"({"type":"theme","value":"dark"})" : LR"({"type":"theme","value":"light"})"));
    }
}

void InlinePage::Dark(const bool dark)
{
    _dark = dark;
    if (_webView)
    {
        // Its profile has a setting for this, and a private profile takes it and does nothing.
        LOG_IF_FAILED(_webView->CallDevToolsProtocolMethod(L"Emulation.setEmulatedMedia",
                                                           dark ? LR"({"features":[{"name":"prefers-color-scheme","value":"dark"}]})" :
                                                                  LR"({"features":[{"name":"prefers-color-scheme","value":"light"}]})",
                                                           nullptr));
    }
    _tellTheme();
}

void InlinePage::Visible(const bool visible)
{
    if (std::exchange(_visible, visible) == visible)
    {
        return;
    }
    if (!visible)
    {
        // What is typed has to go where somebody can see it.
        ReturnFocus();
    }
    const auto controller = _surface->Controller();
    if (!controller || !_webView)
    {
        return;
    }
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

void InlinePage::TakeFocus()
{
    // While somebody is in another window this would bring ours to the front.
    if (const auto controller = _webView ? _surface->Controller() : nullptr; controller && ::GetActiveWindow() == _surface->Parent())
    {
        _focusGiven = GetTickCount64();
        _focusIsHere(SUCCEEDED_LOG(controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC)));
    }
}

void InlinePage::ReturnFocus()
{
    _focusGiven = 0;
    _hadFocus = false;
    if (_hasFocus)
    {
        _focusIsHere(false);
        _focusTerminal();
    }
}

bool InlinePage::ResumeFocus()
{
    if (!std::exchange(_hadFocus, false) || !_visible)
    {
        return false;
    }
    TakeFocus();
    return true;
}

void InlinePage::_processFailed(ICoreWebView2ProcessFailedEventArgs* args)
{
    COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
    LOG_IF_FAILED(args->get_ProcessFailedKind(&kind));
    switch (kind)
    {
    case COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED:
        _environments->Forget(_network);
        break;
    case COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED:
        break;
    default:
        // A frame, a helper, or a page that takes its time.
        return;
    }
    _stop();
}

void InlinePage::_stop()
{
    ReturnFocus();
    _frames.clear();
    _webView = nullptr;
    _environment = nullptr;
    _surface->Detach();
    _setState(State::Stopped);
}
