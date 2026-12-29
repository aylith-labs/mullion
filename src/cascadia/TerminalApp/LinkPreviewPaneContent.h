// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "LinkPreviewPaneContent.g.h"
#include "BasicPaneEvents.h"

namespace winrt::TerminalApp::implementation
{
    struct LinkPreviewPaneContent : LinkPreviewPaneContentT<LinkPreviewPaneContent>, BasicPaneEvents
    {
    public:
        LinkPreviewPaneContent();

        void SetPreviewProvider(const winrt::Microsoft::Terminal::Control::IHyperlinkPreviewProvider& provider);
        // Those of the terminal the next link comes from.
        void SetLinkSettings(const winrt::Microsoft::Terminal::Control::IControlSettings& settings);
        void ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath);
        void HoverLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath, bool preferred);
        void EndHover();

        bool HideTooltips() const;
        til::typed_event<winrt::Windows::Foundation::IInspectable, winrt::Windows::Foundation::IInspectable> HideTooltipsChanged;
        til::typed_event<winrt::Windows::Foundation::IInspectable, winrt::Microsoft::Terminal::Control::EditHyperlinkRuleRequestedEventArgs> EditRuleRequested;

#pragma region IPaneContent
        winrt::Windows::UI::Xaml::FrameworkElement GetRoot();

        void UpdateSettings(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings,
                            const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);

        winrt::Windows::Foundation::Size MinimumSize() { return { 1, 1 }; };
        void Focus(winrt::Windows::UI::Xaml::FocusState reason = winrt::Windows::UI::Xaml::FocusState::Programmatic);
        void Close();
        winrt::Microsoft::Terminal::Settings::Model::INewContentArgs GetNewTerminalArgs(BuildStartupKind kind) const;

        winrt::hstring Title();
        uint64_t TaskbarState() { return 0; }
        uint64_t TaskbarProgress() { return 0; }
        bool ReadOnly() { return false; }
        winrt::hstring Icon() const;
        winrt::Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() const noexcept { return nullptr; }
        winrt::Windows::UI::Xaml::Media::Brush BackgroundBrush() { return nullptr; }

        // See BasicPaneEvents for most generic event definitions
#pragma endregion

    private:
        // The card is inside of it and not the root itself: whoever listens for keys on the
        // root gets only those the card has no use for.
        winrt::Windows::UI::Xaml::Controls::Grid _root;
        winrt::Microsoft::Terminal::Control::LinkCard _card;
        winrt::Microsoft::Terminal::Control::IControlSettings _linkSettings{ nullptr };
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(LinkPreviewPaneContent);
}
