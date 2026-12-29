// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "AgentEntry.g.h"
#include "AgentsViewModel.g.h"
#include "ViewModelHelpers.h"
#include "Utils.h"
#include <cppwinrt_utils.h>
#include <KnownAgents.h>

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct AgentEntry : AgentEntryT<AgentEntry>
    {
        AgentEntry(const ::Mullion::Agents::Agent& agent, bool monochrome);

        winrt::hstring Name() const;
        winrt::hstring Program() const;
        winrt::hstring Support() const;
        Windows::UI::Xaml::Controls::IconSource Icon() const;

        void Monochrome(bool monochrome);

        til::property_changed_event PropertyChanged;

    private:
        // One of ::Mullion::Agents::Known
        const ::Mullion::Agents::Agent& _agent;
        bool _monochrome;
        Windows::UI::Xaml::Controls::IconSource _icon{ nullptr };
        void _MakeIcon();
    };

    struct AgentsViewModel : AgentsViewModelT<AgentsViewModel>, ViewModelHelper<AgentsViewModel>
    {
    public:
        AgentsViewModel(Model::CascadiaSettings settings);

        using ViewModelHelper<AgentsViewModel>::PropertyChanged;

        // Not GETSET_BINDABLE_ENUM_SETTING: its setters announce nothing, and each of these
        // changes what the rest of the page shows.
        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> AgentIconsList() const noexcept { return _AgentIconsList; }
        Windows::Foundation::IInspectable CurrentAgentIcons();
        void CurrentAgentIcons(const Windows::Foundation::IInspectable& enumEntry);

        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> WorkingIndicatorList() const noexcept { return _WorkingIndicatorList; }
        Windows::Foundation::IInspectable CurrentWorkingIndicator();
        void CurrentWorkingIndicator(const Windows::Foundation::IInspectable& enumEntry);

        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> WorkingAnimationList() const noexcept { return _WorkingAnimationList; }
        Windows::Foundation::IInspectable CurrentWorkingAnimation();
        void CurrentWorkingAnimation(const Windows::Foundation::IInspectable& enumEntry);

        bool ShowsAgentIcons() const;
        winrt::hstring MoreAgents() const;
        void MoreAgents(const winrt::hstring& value);
        bool IsWorkingIndicatorAnimated() const;
        Microsoft::Terminal::UI::WorkingLook WorkingPreview() const;
        static Microsoft::Terminal::UI::WorkingLook LookOf(const Windows::Foundation::IInspectable& workingAnimation);

        bool ShowProgramStatus() const;
        void ShowProgramStatus(bool value);

        PERMANENT_OBSERVABLE_PROJECTED_SETTING(_Settings.GlobalSettings(), ResumeAgents);
        bool RestoreEnabled() const;

        Windows::Foundation::Collections::IObservableVector<Editor::AgentEntry> Samples() const noexcept { return _samples; }
        Windows::Foundation::Collections::IObservableVector<Editor::AgentEntry> Agents() const noexcept { return _agents; }

    private:
        Model::CascadiaSettings _Settings;
        Windows::Foundation::Collections::IObservableVector<Editor::AgentEntry> _samples{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Editor::AgentEntry> _agents{ nullptr };

        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> _AgentIconsList;
        Windows::Foundation::Collections::IMap<Model::AgentIconStyle, Editor::EnumEntry> _AgentIconsMap;
        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> _WorkingIndicatorList;
        Windows::Foundation::Collections::IMap<Model::WorkingIndicatorStyle, Editor::EnumEntry> _WorkingIndicatorMap;
        Windows::Foundation::Collections::IObservableVector<Editor::EnumEntry> _WorkingAnimationList;
        Windows::Foundation::Collections::IMap<Model::WorkingAnimation, Editor::EnumEntry> _WorkingAnimationMap;
    };
}

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(AgentsViewModel);
}
