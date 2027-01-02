// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Answers what a viewer page asks for, in place of a server: the pages that come with
// Mullion, and the file that was opened. Nothing else, and nothing from the network.
// inc/ViewerInput.h decides which is which.

#pragma once

#include "WebViewCallbacks.h"

namespace Microsoft::Terminal::WebViews
{
    // Every request of this page comes here from now on, those of its workers included.
    HRESULT WatchViewerRequests(ICoreWebView2* webView);

    // Reads the file away from the UI thread, which is the one this is called on.
    safe_void_coroutine AnswerViewer(winrt::com_ptr<ICoreWebView2Environment> environment,
                                     winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args,
                                     std::wstring file,
                                     winrt::Windows::UI::Core::CoreDispatcher dispatcher);
}
