// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The part of the preview provider the link card asks for things that are not an
// integration's: web pages, the rows of fields the user chose, the sizes the user
// dragged cards to, and opening files.

#include "pch.h"
#include "HyperlinkPreviewService.h"
#include "../inc/FileIcons.h"
#include "../inc/RunnableFiles.h"
#include "../../types/inc/utils.hpp"

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;

namespace winrt::TerminalApp::implementation
{
    namespace Control = winrt::Microsoft::Terminal::Control;
    namespace Model = winrt::Microsoft::Terminal::Settings::Model;

#pragma region Rows and sizes

    IVector<IVector<hstring>> HyperlinkPreviewService::GetFieldRows(const hstring& service, const hstring& kind)
    {
        return Model::LinkFieldCatalog::Rows(_globals, service, kind);
    }

    void HyperlinkPreviewService::SaveFieldRows(const hstring& service, const hstring& kind, const IVector<IVector<hstring>>& rows)
    {
        // The page's settings are the ones _globals came from, so the next
        // GetFieldRows already sees this.
        if (PersistFieldRows)
        {
            PersistFieldRows(service, kind, rows);
        }
    }

    static hstring CardSizeKey(const Control::HyperlinkCardKind kind, const bool line)
    {
        if (line)
        {
            return L"line";
        }
        switch (kind)
        {
        case Control::HyperlinkCardKind::Message:
            return L"message";
        case Control::HyperlinkCardKind::File:
            return L"file";
        case Control::HyperlinkCardKind::Image:
            return L"image";
        case Control::HyperlinkCardKind::Page:
            return L"page";
        case Control::HyperlinkCardKind::Link:
            return L"line";
        case Control::HyperlinkCardKind::Item:
        default:
            return L"item";
        }
    }

    IReference<Size> HyperlinkPreviewService::GetCardSize(const Control::HyperlinkCardKind kind, const bool line)
    {
        return Model::ApplicationState::SharedInstance().LinkCardSize(CardSizeKey(kind, line));
    }

    void HyperlinkPreviewService::SaveCardSize(const Control::HyperlinkCardKind kind, const bool line, const Size& size)
    {
        const auto key = CardSizeKey(kind, line);
        Model::ApplicationState::SharedInstance().SaveLinkCardSize(key, key == L"line" ? Size{ size.Width, 0 } : size);
    }

    void HyperlinkPreviewService::ResetCardSize(const Control::HyperlinkCardKind kind, const bool line)
    {
        Model::ApplicationState::SharedInstance().ResetLinkCardSize(CardSizeKey(kind, line));
    }

#pragma endregion

#pragma region Files

    bool HyperlinkPreviewService::PathRuns(const std::wstring_view path)
    {
        static const auto pathExt = wil::TryGetEnvironmentVariableW<std::wstring>(L"PATHEXT");
        return ::Microsoft::Terminal::RunnableFiles::Runs(path, pathExt);
    }

    void HyperlinkPreviewService::RevealPath(const std::wstring_view path)
    {
        if (path.empty() || path.find(L'"') != path.npos)
        {
            return;
        }
        const auto args = L"/select,\"" + std::wstring{ path } + L"\"";
        ShellExecuteW(nullptr, nullptr, L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }

    void HyperlinkPreviewService::OpenFile(const hstring& path)
    {
        // The page opens it: that is the one place that weighs a file against the
        // list of those that run, whether the request came from a card or a click.
        if (!path.empty() && LinkAction)
        {
            LinkAction(hstring{ ::Microsoft::Console::Utils::FilePathToUri(path) }, L"open", {}, path);
        }
    }

    void HyperlinkPreviewService::ShowFileInExplorer(const hstring& path)
    {
        RevealPath(path);
    }

    void HyperlinkPreviewService::OpenSettingsPage(const hstring& page)
    {
        if (OpenSettings)
        {
            OpenSettings(page);
        }
    }

#pragma endregion

#pragma region Web pages

    Control::HyperlinkPreview HyperlinkPreviewService::GetWebPreview(const hstring& uri)
    {
        const std::wstring_view text{ uri };
        if (!text.starts_with(L"http://") && !text.starts_with(L"https://"))
        {
            return nullptr;
        }

        Control::HyperlinkPreview preview;
        preview.SourceText(uri);
        preview.ResolvedUri(uri);
        preview.CardKind(Control::HyperlinkCardKind::Link);
        preview.LinkKind(L"webPage");
        preview.Fields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());
        preview.AllFields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());

        Control::HyperlinkPreviewWebPage page;
        try
        {
            page.Host(Uri{ uri }.Host());
        }
        catch (...)
        {
            return nullptr;
        }
        page.State(Control::HyperlinkWebState::NotAsked);
        page.CanAllowSite(true);
        preview.WebPage(page);
        return preview;
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetWebPreviewAsync(hstring uri, Control::HyperlinkWebAllow /*allow*/)
    {
        co_return GetWebPreview(uri);
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetWebImagesAsync(hstring uri)
    {
        co_return GetWebPreview(uri);
    }

    bool HyperlinkPreviewService::IsWebSiteAllowed(const hstring& host)
    {
        if (const auto sites = _globals ? _globals.HyperlinkWebDetailsSites() : nullptr)
        {
            for (const auto& site : sites)
            {
                if (til::equals_insensitive_ascii(site, host))
                {
                    return true;
                }
            }
        }
        return false;
    }

    void HyperlinkPreviewService::SetWebSiteAllowed(const hstring& host, const bool allowed)
    {
        if (!host.empty() && IsWebSiteAllowed(host) != allowed && PersistWebSite)
        {
            PersistWebSite(host, allowed);
        }
    }

#pragma endregion
}
