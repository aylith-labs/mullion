// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Answers what a viewer page asks for, in place of a server: the pages that come with
// Mullion, and the file that was opened. Nothing else, and nothing from the network.
// inc/ViewerInput.h decides which is which.

#pragma once

#include <OrzmaProtocol.h>

#include "WebViewCallbacks.h"

namespace Microsoft::Terminal::WebViews
{
    // Every request of this page comes here from now on, those of its workers included.
    HRESULT WatchViewerRequests(ICoreWebView2* webView);

    // What was opened: a file, or something that a program sent, which goes by a name only.
    struct Viewed
    {
        std::wstring file;
        std::shared_ptr<const std::string> sent;
    };

    // Reads the file away from the UI thread, which is the one this is called on.
    safe_void_coroutine AnswerViewer(winrt::com_ptr<ICoreWebView2Environment> environment,
                                     winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args,
                                     Viewed viewed,
                                     winrt::Windows::UI::Core::CoreDispatcher dispatcher);

    // The same for a page that a program sent. It is the only thing that it can ask for.
    // And for one of a program that was written for orzma: a page, or any file of a folder.
    safe_void_coroutine AnswerProgram(winrt::com_ptr<ICoreWebView2Environment> environment,
                                      winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args,
                                      std::shared_ptr<const ::Microsoft::Terminal::Orzma::Registration> registration,
                                      winrt::Windows::UI::Core::CoreDispatcher dispatcher);

    void AnswerPage(ICoreWebView2Environment* environment, ICoreWebView2WebResourceRequestedEventArgs* args, std::wstring_view address, const std::shared_ptr<const std::string>& page);
}
