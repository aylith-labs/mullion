// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "LinkPreviewView.g.h"

namespace winrt::TerminalApp::implementation
{
    struct LinkPreviewView : LinkPreviewViewT<LinkPreviewView>
    {
    public:
        LinkPreviewView();

        void SetLinkSettings(const winrt::Microsoft::Terminal::Control::IControlSettings& settings, int32_t depth);
        void SetPreviewProvider(const winrt::Microsoft::Terminal::Control::IHyperlinkPreviewProvider& provider);
        void ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath);


        // For the card of a tab, which has the page button. See TerminalPage.TabCard.cpp.
        //
        // Raised after every render and whenever the page opens or closes.
        std::function<void()> Updated;
        // The title while the integration has none for this link. Empty: the link itself.
        void FallbackTitle(const winrt::hstring& title) { _fallbackTitle = title; }
        // The window the page gives keyboard focus back to.
        void HostWindow(uint64_t window) { _hostWindow = window; }
        bool HasPage();
        bool PageOpen() const noexcept { return _embedOpen; }
        winrt::hstring PageLabel();
        void TogglePage();
        // The integration could not say anything about the link.
        bool Failed() const { return _failed; }
        // Leaves out what the integration can do to the thing behind the link.
        void HideActions() { _hideActions = true; }
        // A card has no height of its own for the page to fill.
        void PageHeight(double height);
        // Nothing more is asked for, and the page is gone.
        void Close();

    private:
        friend struct LinkPreviewViewT<LinkPreviewView>; // for Xaml to bind events

        winrt::Microsoft::Terminal::Control::IControlSettings _linkSettings{ nullptr };
        int32_t _depth{ 0 };
        winrt::Microsoft::Terminal::Control::IHyperlinkPreviewProvider _provider{ nullptr };
        winrt::Microsoft::Terminal::Control::HyperlinkPreview _preview{ nullptr };
        winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::Terminal::Control::HyperlinkPreview> _filePreviewOperation{ nullptr };

        // What this view is showing, echoed back into every refresh and action so
        // they run against the same thing the first fetch did.
        winrt::hstring _sourceText;
        winrt::hstring _fallbackTitle;
        uint64_t _hostWindow{ 0 };
        bool _failed{ false };
        bool _hideActions{ false };
        const winrt::hstring& _untitled() const noexcept { return _fallbackTitle.empty() ? _sourceText : _fallbackTitle; }
        winrt::hstring _resolvedFilePath;
        winrt::hstring _integrationHint;

        // A second ShowLink can arrive while the first is still in flight. Same guard the
        // card uses, for the same reason.
        uint32_t _generation{ 0 };

        // -1 is the field list, 0.. index into the preview's own Tabs.
        int32_t _selectedTab{ -1 };

        winrt::Microsoft::Terminal::Control::HyperlinkPreviewAction _action{ nullptr };
        winrt::hstring _undoChoiceId;
        winrt::Windows::Foundation::IInspectable _undoDefaultContent{ nullptr };

        safe_void_coroutine _fetch(uint32_t generation);
        safe_void_coroutine _invokeAction(uint32_t generation, winrt::hstring actionKey, winrt::hstring choiceId);

        void _clear();
        void _render(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview);
        void _renderFields(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview);
        void _renderBody(const winrt::Microsoft::Terminal::Control::HyperlinkPreviewTab& tab);
        // Shared by Body tabs and by each comment in a Comments tab: both carry text
        // whose formatting is declared by the tab, not by the item.
        winrt::Windows::UI::Xaml::UIElement _makeBodyElement(const winrt::hstring& body, const winrt::hstring& format);
        void _renderComments(const winrt::Microsoft::Terminal::Control::HyperlinkPreviewTab& tab);
        void _rebuildTabStrip(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview);
        void _showTab(int32_t index);
        // A tab the integration named but did not fill in, asked for on the first
        // visit to it. Takes the preview by value: it is what the answer is
        // written into, and it has to outlive the fetch.
        safe_void_coroutine _requestTab(uint32_t generation, winrt::Microsoft::Terminal::Control::HyperlinkPreview preview, int32_t index, winrt::hstring tabKey);
        void _rebuildActions(const winrt::Microsoft::Terminal::Control::HyperlinkPreview& preview);
        void _fillActionOptions(std::wstring_view filter);
        void _filterChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Controls::TextChangedEventArgs& e);
        void _updateActionFields();
        void _updateApplyState();
        void _setActionBusy(bool busy);
        winrt::Microsoft::Terminal::Control::HyperlinkPreviewActionOption _selectedOption();
        winrt::Windows::Foundation::Collections::IMap<winrt::hstring, winrt::hstring> _collectFieldValues();
        void _setError(const winrt::hstring& message);
        winrt::Microsoft::Terminal::Control::StreamerMode::Changed_revoker _streamerModeChanged;
        void _followStreamerMode();

        winrt::Windows::UI::Xaml::UIElement _makeFieldRows(const std::vector<winrt::Microsoft::Terminal::Control::HyperlinkPreviewField>& fields);

        void _tabClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _applyClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _undoClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _optionChanged(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);

        // The integration's own web page, in place of the summary. Created on first use;
        // survives a change of link, so a second session opens straight onto its page while
        // it is switched on.
        winrt::Microsoft::Terminal::Control::WebEmbedHost _embedHost{ nullptr };
        bool _embedOpen{ false };
        void _updateEmbed();
        void _leaveEmbed();
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(LinkPreviewView);
}
