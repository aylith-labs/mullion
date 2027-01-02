// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What this terminal tells programs about live pages and files over the output. See
// doc/inline-pages.md.

#include "pch.h"
#include "ControlCore.h"
#include "HyperlinkHtmlHost.h"

#include "../../types/inc/utils.hpp"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // Nothing is looked up before a program sends its first message about a page.
    void ControlCore::_updatePageTypesUnderLock()
    {
        const auto show = _settings.ShowPagesInOutput();
        if (_showPages == show)
        {
            return;
        }
        _showPages = show;
        if (!show)
        {
            _terminal->Placements().Reset();
        }
        _terminal->SetPlacementTypesCallback([show]() -> std::vector<std::wstring> {
            // A page is no stronger than the program that asks for it. Elevated, that is too strong.
            if (!show || ::Microsoft::Console::Utils::IsRunningElevated() || !HyperlinkHtmlHost::IsAvailable())
            {
                return {};
            }
            return {
                L"url",
                L"text/html",
                L"application/pdf",
                L"image/svg+xml",
                L"video/mp4",
                L"video/webm",
                L"model/gltf-binary",
                L"model/obj",
                L"model/stl",
            };
        });
    }

    void ControlCore::PageShowing(const uint64_t serial, const ::Microsoft::Terminal::RichPlacement::Showing showing)
    {
        const auto lock = _terminal->LockForWriting();
        _terminal->Placements().SetShowing(serial, showing);
    }
}
