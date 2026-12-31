/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- HyperlinkPreviewService.h

Abstract:
- The engine behind the hyperlink card's link previews: it runs the integration
  manifests the settings model discovered.

  One instance lives per TerminalPage and is handed to every TermControl the
  page creates, because credentials and settings belong to the app, not to a
  control. On a settings reload the same object is rebuilt in place, so the
  controls never need to be told about it again.

  Rebuild() takes the snapshot -- enabled integrations, their setting values,
  their credentials (read from the vault exactly ONCE, here, and never on a
  hover), and the compiled ICU regexes of their matchers. Everything after that
  reads the snapshot and never touches the settings model again.

  The compiled regexes are why the snapshot type is only forward-declared here:
  <icu.h> is not something TerminalPage.h should drag into every translation
  unit that includes it.

--*/
#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace winrt::TerminalApp::implementation
{
    // Defined in HyperlinkPreviewService.cpp.
    struct HyperlinkPreviewSnapshot;
    // Also defined there: what one run of a plugin's fetch steps produced. Held
    // only through a shared_ptr, which an incomplete type is enough for.
    struct HyperlinkPreviewPipeline;

    struct HyperlinkPreviewService : winrt::implements<HyperlinkPreviewService, winrt::Microsoft::Terminal::Control::IHyperlinkPreviewProvider>
    {
        HyperlinkPreviewService() = default;

        // Re-reads the enabled integrations and the window's text-match rules.
        // Safe to call from the UI thread at any time; in-flight fetches keep
        // running against the snapshot they started with.
        void Rebuild(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings,
                     const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);

        std::function<void(winrt::hstring, winrt::hstring, winrt::hstring, winrt::hstring)> LinkAction;
        // (integration id, setting key, value): writes one integration setting
        // to settings.json. How a pick made on a card -- which GitHub owner a
        // bare repo#number means -- outlives the session.
        std::function<void(winrt::hstring, winrt::hstring, winrt::hstring)> PersistIntegrationSetting;
        // The rest of what a card may change outside itself. All set by TerminalPage.
        std::function<bool(winrt::hstring, winrt::hstring, winrt::Windows::Foundation::Collections::IVector<winrt::Windows::Foundation::Collections::IVector<winrt::hstring>>)> PersistFieldRows;
        std::function<void(winrt::hstring, bool)> PersistWebSite;
        std::function<void(winrt::hstring)> OpenSettings;

        // Whether opening this path would run something, and showing it in
        // Explorer instead.
        static bool PathRuns(std::wstring_view path);
        static void RevealPath(std::wstring_view path);

        safe_void_coroutine InvokeLinkAction(winrt::hstring text, winrt::Microsoft::Terminal::Control::IControlSettings settings, winrt::hstring actionId);
        // IHyperlinkPreviewProvider
        winrt::hstring ResolveLink(const winrt::hstring& text, const winrt::hstring& integrationHint);
        winrt::hstring ResolveOpenAction(const winrt::hstring& text, const winrt::hstring& integrationHint);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetFilePreviewAsync(winrt::hstring resolvedFilePath);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetRemoteFilePreviewAsync(winrt::hstring remoteFileUri, winrt::hstring distro);
        bool CanPreview(const winrt::hstring& text, const winrt::hstring& integrationHint);
        winrt::Microsoft::Terminal::Control::HyperlinkPreview GetPreviewShell(const winrt::hstring& text, const winrt::hstring& integrationHint);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetPreviewAsync(winrt::hstring text, winrt::hstring integrationHint);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetFirstPreviewAsync(winrt::hstring text, winrt::hstring integrationHint);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> RefreshAsync(winrt::hstring text, winrt::hstring integrationHint);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreviewTab> GetTabAsync(winrt::hstring text, winrt::hstring integrationHint, winrt::hstring tabKey);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkActionResult> InvokeActionAsync(winrt::hstring text,
                                                                                                                                 winrt::hstring integrationHint,
                                                                                                                                 winrt::hstring actionKey,
                                                                                                                                 winrt::hstring choiceId,
                                                                                                                                 winrt::Windows::Foundation::Collections::IMap<winrt::hstring, winrt::hstring> fieldValues);
        winrt::Microsoft::Terminal::Control::HyperlinkPreview GetWebPreview(const winrt::hstring& uri);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetWebPreviewAsync(winrt::hstring uri, winrt::Microsoft::Terminal::Control::HyperlinkWebAllow allow, winrt::Microsoft::Terminal::Control::HyperlinkPreviewWebPage shown);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> GetWebImagesAsync(winrt::hstring uri);
        bool IsWebSiteAllowed(const winrt::hstring& host);
        void SetWebSiteAllowed(const winrt::hstring& host, bool allowed);
        winrt::Windows::Foundation::Collections::IVector<winrt::Microsoft::Terminal::Control::HyperlinkPreviewField> GetFieldCatalog(const winrt::hstring& service, const winrt::hstring& kind);
        winrt::hstring GetFieldKindLabel(const winrt::hstring& service, const winrt::hstring& kind);
        winrt::Windows::Foundation::Collections::IVector<winrt::Windows::Foundation::Collections::IVector<winrt::hstring>> GetFieldRows(const winrt::hstring& service, const winrt::hstring& kind);
        bool SaveFieldRows(const winrt::hstring& service, const winrt::hstring& kind, const winrt::Windows::Foundation::Collections::IVector<winrt::Windows::Foundation::Collections::IVector<winrt::hstring>>& rows);
        winrt::Windows::Foundation::IReference<winrt::Windows::Foundation::Size> GetCardSize(winrt::Microsoft::Terminal::Control::HyperlinkCardKind kind, bool line);
        winrt::Windows::Foundation::IReference<bool> GetCardOpen(winrt::Microsoft::Terminal::Control::HyperlinkCardKind kind, bool fullCard);
        void SaveCardOpen(winrt::Microsoft::Terminal::Control::HyperlinkCardKind kind, bool open, bool fullCard);
        void SaveCardSize(winrt::Microsoft::Terminal::Control::HyperlinkCardKind kind, bool line, const winrt::Windows::Foundation::Size& size);
        void ResetCardSize(winrt::Microsoft::Terminal::Control::HyperlinkCardKind kind, bool line);
        void OpenFile(const winrt::hstring& path);
        void ShowFileInExplorer(const winrt::hstring& path);
        void OpenSettingsPage(const winrt::hstring& page);

    private:
        struct CacheEntry
        {
            winrt::Microsoft::Terminal::Control::HyperlinkPreview Preview{ nullptr };
            // The step results the preview was built from, kept so a tab opened
            // later is built from the same answers the card was -- and so only a
            // deferred step has to be requested at that point.
            std::shared_ptr<HyperlinkPreviewPipeline> Pipeline;
            std::chrono::steady_clock::time_point Expiry{};
        };

        // GetPreviewAsync, GetFirstPreviewAsync and RefreshAsync differ only in whether
        // they may answer from the cache, and how long they wait.
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> _previewAsync(winrt::hstring text,
                                                                                                                        winrt::hstring integrationHint,
                                                                                                                        bool bypassCache,
                                                                                                                        bool first);

        // One run of an integration's requests, shared by everybody who asks for the same
        // thing before it has ended. The previews are guarded by _mutex.
        struct Flight
        {
            winrt::Microsoft::Terminal::Control::HyperlinkPreview First{ nullptr };
            winrt::Microsoft::Terminal::Control::HyperlinkPreview Whole{ nullptr };
            std::shared_ptr<HyperlinkPreviewPipeline> Pipeline;
            wil::unique_event HasFirst{ wil::EventOptions::ManualReset }; // or has ended
            wil::unique_event HasWhole{ wil::EventOptions::ManualReset };
        };
        // Fills the results in and says when there is a first answer. Does not throw.
        using Fetch = std::function<winrt::Microsoft::Terminal::Control::HyperlinkPreview(HyperlinkPreviewPipeline&, const std::function<void(const winrt::Microsoft::Terminal::Control::HyperlinkPreview&)>&)>;
        std::pair<std::shared_ptr<Flight>, bool> _join(const std::wstring& key);
        safe_void_coroutine _fly(std::shared_ptr<Flight> flight, Fetch fetch, int32_t cacheSeconds, std::wstring key);

        std::shared_ptr<const HyperlinkPreviewSnapshot> _currentSnapshot() const;
        winrt::Microsoft::Terminal::Control::HyperlinkPreview _cacheLookup(const std::wstring& key);
        std::shared_ptr<HyperlinkPreviewPipeline> _cachedPipeline(const std::wstring& key);
        // With _mutex held.
        void _cacheStore(const std::wstring& key,
                         const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview,
                         std::shared_ptr<HyperlinkPreviewPipeline> pipeline,
                         int32_t seconds);
        void _cacheErase(const std::wstring& key);

        mutable std::mutex _mutex;
        std::shared_ptr<const HyperlinkPreviewSnapshot> _snapshot;
        std::map<std::wstring, CacheEntry> _cache;
        std::map<std::wstring, std::shared_ptr<Flight>> _flights;
        // UI thread only. What the user can change from a card is read from here
        // rather than from the snapshot, so a change shows at once.
        winrt::Microsoft::Terminal::Settings::Model::GlobalAppSettings _globals{ nullptr };
        winrt::Microsoft::Terminal::Settings::Model::HyperlinkWebDetails _webDetails{ winrt::Microsoft::Terminal::Settings::Model::HyperlinkWebDetails::Never };
    };
}
