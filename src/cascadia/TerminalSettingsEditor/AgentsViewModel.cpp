// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "AgentsViewModel.h"
#include "AgentsViewModel.g.cpp"
#include "EnumEntry.h"

#include <LibraryResources.h>

using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::UI::Xaml::Data;
namespace KnownAgents = ::Mullion::Agents;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    AgentEntry::AgentEntry(const KnownAgents::Agent& agent, const bool monochrome) :
        _agent{ agent },
        _monochrome{ monochrome }
    {
        _MakeIcon();
    }

    winrt::hstring AgentEntry::Name() const
    {
        return winrt::hstring{ _agent.Name };
    }

    winrt::hstring AgentEntry::Program() const
    {
        return winrt::hstring{ _agent.Program.empty() ? _agent.Id : _agent.Program };
    }

    winrt::hstring AgentEntry::Support() const
    {
        return _agent.Resumes ? RS_(L"Agents_SupportResume") : winrt::hstring{};
    }

    Windows::UI::Xaml::Controls::IconSource AgentEntry::Icon() const
    {
        return _icon;
    }

    void AgentEntry::Monochrome(const bool monochrome)
    {
        if (_monochrome != monochrome)
        {
            _monochrome = monochrome;
            _MakeIcon();
            PropertyChanged.raise(*this, PropertyChangedEventArgs{ L"Icon" });
        }
    }

    void AgentEntry::_MakeIcon()
    {
        const winrt::hstring path{ KnownAgents::IconOf(_agent) };
        _icon = _monochrome ? Microsoft::Terminal::UI::IconPathConverter::MonochromeIconSourceWUX(path) :
                              Microsoft::Terminal::UI::IconPathConverter::IconSourceWUX(path);
    }

    AgentsViewModel::AgentsViewModel(Model::CascadiaSettings settings) :
        _Settings{ settings }
    {
        INITIALIZE_BINDABLE_ENUM_SETTING(AgentIcons, AgentIconStyle, Model::AgentIconStyle, L"Agents_AgentIcons", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(WorkingIndicator, WorkingIndicatorStyle, Model::WorkingIndicatorStyle, L"Agents_WorkingIndicator", L"Content");
        INITIALIZE_BINDABLE_ENUM_SETTING(WorkingAnimation, WorkingAnimation, Model::WorkingAnimation, L"Agents_WorkingAnimation", L"Content");

        const auto monochrome = _Settings.GlobalSettings().AgentIcons() == Model::AgentIconStyle::Monochrome;
        std::vector<Editor::AgentEntry> agents;
        for (const auto& agent : KnownAgents::Known)
        {
            agents.emplace_back(winrt::make<AgentEntry>(agent, monochrome));
        }
        _agents = winrt::single_threaded_observable_vector<Editor::AgentEntry>(std::move(agents));

        std::vector<Editor::AgentEntry> samples;
        for (const auto name : { L"claude", L"codex", L"copilot", L"kimi" })
        {
            if (const auto agent = KnownAgents::Find(name))
            {
                samples.emplace_back(winrt::make<AgentEntry>(*agent, monochrome));
            }
        }
        _samples = winrt::single_threaded_observable_vector<Editor::AgentEntry>(std::move(samples));
    }

    // Qualified, as in SessionRestoreViewModel.cpp: a bare IInspectable is ambiguous here.
    Windows::Foundation::IInspectable AgentsViewModel::CurrentAgentIcons()
    {
        const auto key = _Settings.GlobalSettings().AgentIcons();
        return _AgentIconsMap.HasKey(key) ? winrt::box_value<Editor::EnumEntry>(_AgentIconsMap.Lookup(key)) : nullptr;
    }

    // None of these announce themselves: the binding called because the selection changed.
    void AgentsViewModel::CurrentAgentIcons(const Windows::Foundation::IInspectable& enumEntry)
    {
        const auto entry = enumEntry.try_as<Editor::EnumEntry>();
        if (!entry)
        {
            return;
        }
        const auto style = winrt::unbox_value<Model::AgentIconStyle>(entry.EnumValue());
        if (_Settings.GlobalSettings().AgentIcons() == style)
        {
            return;
        }
        _Settings.GlobalSettings().AgentIcons(style);

        for (const auto& list : { _samples, _agents })
        {
            for (const auto& agent : list)
            {
                winrt::get_self<AgentEntry>(agent)->Monochrome(style == Model::AgentIconStyle::Monochrome);
            }
        }
        _NotifyChanges(L"ShowsAgentIcons");
    }

    Windows::Foundation::IInspectable AgentsViewModel::CurrentWorkingIndicator()
    {
        const auto key = _Settings.GlobalSettings().WorkingIndicator();
        return _WorkingIndicatorMap.HasKey(key) ? winrt::box_value<Editor::EnumEntry>(_WorkingIndicatorMap.Lookup(key)) : nullptr;
    }

    void AgentsViewModel::CurrentWorkingIndicator(const Windows::Foundation::IInspectable& enumEntry)
    {
        const auto entry = enumEntry.try_as<Editor::EnumEntry>();
        if (!entry)
        {
            return;
        }
        const auto style = winrt::unbox_value<Model::WorkingIndicatorStyle>(entry.EnumValue());
        if (_Settings.GlobalSettings().WorkingIndicator() != style)
        {
            _Settings.GlobalSettings().WorkingIndicator(style);
            _NotifyChanges(L"IsWorkingIndicatorAnimated", L"WorkingPreview");
        }
    }

    Windows::Foundation::IInspectable AgentsViewModel::CurrentWorkingAnimation()
    {
        const auto key = _Settings.GlobalSettings().WorkingAnimation();
        return _WorkingAnimationMap.HasKey(key) ? winrt::box_value<Editor::EnumEntry>(_WorkingAnimationMap.Lookup(key)) : nullptr;
    }

    void AgentsViewModel::CurrentWorkingAnimation(const Windows::Foundation::IInspectable& enumEntry)
    {
        const auto entry = enumEntry.try_as<Editor::EnumEntry>();
        if (!entry)
        {
            return;
        }
        const auto animation = winrt::unbox_value<Model::WorkingAnimation>(entry.EnumValue());
        if (_Settings.GlobalSettings().WorkingAnimation() != animation)
        {
            _Settings.GlobalSettings().WorkingAnimation(animation);
            _NotifyChanges(L"WorkingPreview");
        }
    }

    bool AgentsViewModel::ShowsAgentIcons() const
    {
        return _Settings.GlobalSettings().AgentIcons() != Model::AgentIconStyle::Off;
    }

    winrt::hstring AgentsViewModel::MoreAgents() const
    {
        return JoinList(_Settings.GlobalSettings().MoreAgents());
    }

    void AgentsViewModel::MoreAgents(const winrt::hstring& value)
    {
        if (MoreAgents() != value)
        {
            _Settings.GlobalSettings().MoreAgents(SplitList(value));
            _NotifyChanges(L"MoreAgents");
        }
    }

    bool AgentsViewModel::IsWorkingIndicatorAnimated() const
    {
        return _Settings.GlobalSettings().WorkingIndicator() == Model::WorkingIndicatorStyle::Animated;
    }

    Microsoft::Terminal::UI::WorkingLook AgentsViewModel::WorkingPreview() const
    {
        // The two enums have the same order. TerminalPage.Agents.cpp checks that.
        return IsWorkingIndicatorAnimated() ? static_cast<Microsoft::Terminal::UI::WorkingLook>(_Settings.GlobalSettings().WorkingAnimation()) :
                                              Microsoft::Terminal::UI::WorkingLook::Static;
    }

    Microsoft::Terminal::UI::WorkingLook AgentsViewModel::LookOf(const Windows::Foundation::IInspectable& workingAnimation)
    {
        return static_cast<Microsoft::Terminal::UI::WorkingLook>(winrt::unbox_value_or<Model::WorkingAnimation>(workingAnimation, Model::WorkingAnimation::Ring));
    }

    bool AgentsViewModel::ShowProgramStatus() const
    {
        return _Settings.ProfileDefaults().ShowProgramStatus();
    }

    void AgentsViewModel::ShowProgramStatus(const bool value)
    {
        if (ShowProgramStatus() != value)
        {
            _Settings.ProfileDefaults().ShowProgramStatus(value);
            _NotifyChanges(L"ShowProgramStatus");
        }
    }

    // The same test as on the Session Restore page.
    bool AgentsViewModel::RestoreEnabled() const
    {
        return _Settings.GlobalSettings().FirstWindowPreference() != Model::FirstWindowPreference::DefaultProfile;
    }
}
