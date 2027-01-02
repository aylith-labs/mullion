// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// WebView2 takes its callbacks as COM objects. These templates make one out of a
// lambda, for every shape the page hosts in this folder need.

#pragma once

#include <atomic>
#include <functional>

// See HyperlinkHtmlHost.h for why the warning level drops around this include.
#pragma warning(push, 3)
#include <WebView2.h>
#pragma warning(pop)

namespace Microsoft::Terminal::WebViews
{
    template<typename I>
    struct ComCallback : I
    {
        ULONG STDMETHODCALLTYPE AddRef() noexcept override { return ++_refCount; }
        ULONG STDMETHODCALLTYPE Release() noexcept override
        {
            const auto remaining = --_refCount;
            if (remaining == 0)
            {
                delete this;
            }
            return remaining;
        }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) noexcept override
        {
            if (!ppvObject)
            {
                return E_POINTER;
            }
            if (riid == __uuidof(IUnknown) || riid == __uuidof(I))
            {
                *ppvObject = static_cast<I*>(this);
                AddRef();
                return S_OK;
            }
            *ppvObject = nullptr;
            return E_NOINTERFACE;
        }

    protected:
        virtual ~ComCallback() = default;

    private:
        std::atomic<ULONG> _refCount{ 1 };
    };

    // Invoke(HRESULT, Result*) -- the creation completions.
    template<typename I, typename Result>
    struct Completed final : ComCallback<I>
    {
        explicit Completed(std::function<void(HRESULT, Result*)> callback) :
            _callback{ std::move(callback) } {}
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, Result* result) noexcept override
        try
        {
            _callback(errorCode, result);
            return S_OK;
        }
        CATCH_RETURN()

    private:
        std::function<void(HRESULT, Result*)> _callback;
    };

    // Invoke(HRESULT) -- something was done that has no result.
    template<typename I>
    struct Done final : ComCallback<I>
    {
        explicit Done(std::function<void(HRESULT)> callback) :
            _callback{ std::move(callback) } {}
        HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode) noexcept override
        try
        {
            _callback(errorCode);
            return S_OK;
        }
        CATCH_RETURN()

    private:
        std::function<void(HRESULT)> _callback;
    };

    // Invoke(Sender*, Args*) -- the events.
    template<typename I, typename Sender, typename Args>
    struct Event final : ComCallback<I>
    {
        explicit Event(std::function<void(Args*)> callback) :
            _callback{ std::move(callback) } {}
        HRESULT STDMETHODCALLTYPE Invoke(Sender* /*sender*/, Args* args) noexcept override
        try
        {
            _callback(args);
            return S_OK;
        }
        CATCH_RETURN()

    private:
        std::function<void(Args*)> _callback;
    };

    template<typename T, typename... A>
    winrt::com_ptr<T> make_callback(A&&... args)
    {
        winrt::com_ptr<T> result;
        result.attach(new T{ std::forward<A>(args)... });
        return result;
    }

    using EnvironmentCompleted = Completed<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, ICoreWebView2Environment>;
    using CompositionCompleted = Completed<ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler, ICoreWebView2CompositionController>;
    using NavigationStarting = Event<ICoreWebView2NavigationStartingEventHandler, ICoreWebView2, ICoreWebView2NavigationStartingEventArgs>;
    using NavigationCompleted = Event<ICoreWebView2NavigationCompletedEventHandler, ICoreWebView2, ICoreWebView2NavigationCompletedEventArgs>;
    using NewWindowRequested = Event<ICoreWebView2NewWindowRequestedEventHandler, ICoreWebView2, ICoreWebView2NewWindowRequestedEventArgs>;
    using ContentLoading = Event<ICoreWebView2ContentLoadingEventHandler, ICoreWebView2, ICoreWebView2ContentLoadingEventArgs>;
    using AcceleratorKey = Event<ICoreWebView2AcceleratorKeyPressedEventHandler, ICoreWebView2Controller, ICoreWebView2AcceleratorKeyPressedEventArgs>;
    using CursorChanged = Event<ICoreWebView2CursorChangedEventHandler, ICoreWebView2CompositionController, IUnknown>;
}
