// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "SessionRestore.h"
#include "SessionRestore.g.cpp"

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Navigation;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    SessionRestore::SessionRestore()
    {
        InitializeComponent();
    }

    void SessionRestore::OnNavigatedTo(const NavigationEventArgs& e)
    {
        const auto args = e.Parameter().as<Editor::NavigateToPageArgs>();
        _ViewModel = args.ViewModel().as<Editor::SessionRestoreViewModel>();
        BringIntoViewWhenLoaded(args.ElementToFocus());

        TraceLoggingWrite(
            g_hTerminalSettingsEditorProvider,
            "NavigatedToPage",
            TraceLoggingDescription("Event emitted when the user navigates to a page in the settings UI"),
            TraceLoggingValue("sessionRestore", "PageId", "The identifier of the page that was navigated to"),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
    }

    void SessionRestore::KeptProgram_Open(const Windows::Foundation::IInspectable& sender, const RoutedEventArgs& /*e*/)
    {
        _ViewModel.OpenKeptProgram(sender.as<FrameworkElement>().Tag().as<Editor::KeptProgram>());
    }

    void SessionRestore::KeptProgram_End(const Windows::Foundation::IInspectable& sender, const RoutedEventArgs& /*e*/)
    {
        _ViewModel.EndKeptProgram(sender.as<FrameworkElement>().Tag().as<Editor::KeptProgram>());
    }
}
