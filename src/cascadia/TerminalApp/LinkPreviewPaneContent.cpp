// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "LinkPreviewPaneContent.h"
#include "../TerminalSettingsAppAdapterLib/TerminalSettings.h"
#include "LinkPreviewPaneContent.g.cpp"

using namespace winrt::Microsoft::Terminal;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt::TerminalApp::implementation
{
    LinkPreviewPaneContent::LinkPreviewPaneContent()
    {
        _root.Children().Append(_card);

        const auto weakThis = get_weak();
        _card.TitleChanged([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->TitleChanged.raise(*self, nullptr);
            }
        });
        _card.FollowingChanged([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->HideTooltipsChanged.raise(*self, nullptr);
            }
        });
        _card.EditRuleRequested([weakThis](auto&&, const Control::EditHyperlinkRuleRequestedEventArgs& args) {
            if (const auto self = weakThis.get())
            {
                self->EditRuleRequested.raise(*self, args);
            }
        });
        _card.CloseRequested([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->Close();
            }
        });
    }

    void LinkPreviewPaneContent::SetPreviewProvider(const Control::IHyperlinkPreviewProvider& provider)
    {
        // No window: a pane can be moved to another one.
        _card.FillPane(provider, 0);
        _card.LinkSettings(_linkSettings);
    }

    void LinkPreviewPaneContent::SetLinkSettings(const Control::IControlSettings& settings)
    {
        _linkSettings = settings;
        _card.LinkSettings(settings);
    }

    void LinkPreviewPaneContent::UpdateSettings(const CascadiaSettings& settings, const WindowSettings& windowSettings)
    {
        const auto profile = settings.FindProfile(windowSettings.DefaultProfile());
        if (!profile)
        {
            return;
        }
        const auto adapted = winrt::Microsoft::Terminal::Settings::TerminalSettings::CreateForPreview(settings, windowSettings, profile);
        if (_linkSettings)
        {
            // Which distribution a path belongs to follows from the terminal it was in.
            adapted->Commandline(_linkSettings.Commandline());
            adapted->PathTranslationStyle(_linkSettings.PathTranslationStyle());
        }
        SetLinkSettings(adapted.as<Control::IControlSettings>());
    }

    void LinkPreviewPaneContent::ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath)
    {
        _card.ShowLink(text, integrationHint, resolvedFilePath);
    }

    void LinkPreviewPaneContent::HoverLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath, const bool preferred)
    {
        _card.HoverLink(text, integrationHint, resolvedFilePath, preferred);
    }

    void LinkPreviewPaneContent::EndHover()
    {
        _card.EndHover();
    }

    bool LinkPreviewPaneContent::HideTooltips() const
    {
        return _card.IsFollowing();
    }

#pragma region IPaneContent

    winrt::Windows::UI::Xaml::FrameworkElement LinkPreviewPaneContent::GetRoot()
    {
        return _root;
    }

    void LinkPreviewPaneContent::Focus(winrt::Windows::UI::Xaml::FocusState /*reason*/)
    {
        _card.FocusFirst();
    }

    void LinkPreviewPaneContent::Close()
    {
        // This also turns following off, or the terminals would stay without cards.
        _card.Close();
        CloseRequested.raise(*this, nullptr);
    }

    INewContentArgs LinkPreviewPaneContent::GetNewTerminalArgs(BuildStartupKind /*kind*/) const
    {
        return BaseContentArgs(L"x-link-preview");
    }

    winrt::hstring LinkPreviewPaneContent::Title()
    {
        return _card.Title();
    }

    winrt::hstring LinkPreviewPaneContent::Icon() const
    {
        static constexpr std::wstring_view glyph{ L"\xE71B" }; // Link
        return winrt::hstring{ glyph };
    }

#pragma endregion
}
