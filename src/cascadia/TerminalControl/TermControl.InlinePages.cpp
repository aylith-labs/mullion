// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Live pages and files over the output of this terminal: doc/inline-pages.md.

#include "pch.h"
#include "TermControl.h"
#include "ControlCore.h"
#include "ControlInteractivity.h"
#include "HyperlinkHtmlHost.h"
#include "InlinePages.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    void TermControl::_startPages()
    {
        _inlinePages = std::make_shared<::Microsoft::Terminal::WebViews::InlinePages>(PagesCanvas(), reinterpret_cast<HWND>(OwningHwnd()));
        _core->PageLayer(_inlinePages);
    }

    void TermControl::_stopPages()
    {
        if (const auto pages = std::exchange(_inlinePages, nullptr))
        {
            _core->PageLayer(nullptr);
            pages->Close();
        }
    }
}
