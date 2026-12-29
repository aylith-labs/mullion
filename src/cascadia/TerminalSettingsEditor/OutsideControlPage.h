// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "OutsideControlPage.g.h"
#include "OutsideControlViewModel.g.h"
#include "ViewModelHelpers.h"
#include "Utils.h"

#include <SafeDispatcherTimer.h>

namespace OutsideSettings
{
    class Programs;
}

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct OutsideControlViewModel : OutsideControlViewModelT<OutsideControlViewModel>, ViewModelHelper<OutsideControlViewModel>
    {
    public:
        OutsideControlViewModel(Model::CascadiaSettings settings);

        // DON'T YOU DARE ADD A `WINRT_CALLBACK(PropertyChanged` TO A CLASS DERIVED FROM ViewModelHelper. Do this instead:
        using ViewModelHelper<OutsideControlViewModel>::PropertyChanged;

        bool Asks() const { return _settings.GlobalSettings().ControlPipeAsks(); }

        void ShowActivity(const winrt::hstring& search) { ShowActivityRequested.raise(*this, search); }
        til::typed_event<winrt::Windows::Foundation::IInspectable, winrt::hstring> ShowActivityRequested;
        void AskTest() { AskTestRequested.raise(*this, nullptr); }
        til::typed_event<> AskTestRequested;

        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_settings.GlobalSettings(), ControlPipeEnabled);

    private:
        Model::CascadiaSettings _settings;
    };

    struct OutsideControlPage : public HasScrollViewer<OutsideControlPage>, OutsideControlPageT<OutsideControlPage>
    {
        OutsideControlPage();

        void OnNavigatedTo(const winrt::Windows::UI::Xaml::Navigation::NavigationEventArgs& e);
        void OnNavigatedFrom(const winrt::Windows::UI::Xaml::Navigation::NavigationEventArgs& e);

        void Preset_SelectionChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);
        void NoAnswer_SelectionChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);
        void Behind_SelectionChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);
        void AllowAllStart_Click(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);

        til::property_changed_event PropertyChanged;
        WINRT_OBSERVABLE_PROPERTY(Editor::OutsideControlViewModel, ViewModel, PropertyChanged.raise, nullptr);

    private:
        Model::OutsideControl _control{ nullptr };
        Editor::IHostedInWindow _windowRoot{ nullptr };
        std::shared_ptr<OutsideSettings::Programs> _programs;
        Model::OutsideControl::Changed_revoker _changedRevoker;
        Windows::UI::Xaml::Data::INotifyPropertyChanged::PropertyChanged_revoker _enabledRevoker;
        SafeDispatcherTimer _timer;
        // True while the page is set to what holds, which is no choice of anybody.
        bool _setting{ false };
        // The rules that are drawn. Empty: none yet.
        std::vector<Model::OutsideRule> _rulesDrawn;
        int64_t _untilDrawn{ -1 };

        void _refresh();
        void _drawRules();
        void _drawAllowAll();
        void _enable();
        winrt::fire_and_forget _chooseFile();
    };
}

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(OutsideControlPage);
    BASIC_FACTORY(OutsideControlViewModel);
}
