// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a mullion:// link does in this window. MullionLink.h reads it and says
// what one may ask for; WindowEmperor deals with those that go to some other
// window.
//
// Anyone can write such a link, and one click is all it takes to follow it. So
// a command never runs before the user has seen it here and agreed, and the
// answer that is one Enter away is "no".

#include "pch.h"
#include "TerminalPage.h"
#include "ActivityCause.h"
#include "TerminalPaneContent.h"
#include "../../types/inc/utils.hpp"

#include <LibraryResources.h>
#include <MullionLink.h>

using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt
{
    namespace WUX = Windows::UI::Xaml;
    namespace WUXC = Windows::UI::Xaml::Controls;
}

namespace winrt::TerminalApp::implementation
{
    safe_void_coroutine TerminalPage::OpenLink(winrt::hstring text)
    {
        if (_startupState != StartupState::Initialized)
        {
            // This window was made for it. _CompleteInitialization comes back here.
            _pendingLink = std::move(text);
            co_return;
        }

        const auto strong{ get_strong() };

        if (!_settings.GlobalSettings().MullionLinks())
        {
            _ShowControlNoticeDialog(RS_(L"LinkRefusedTitle"), RS_(L"LinkRefusedOff"));
            co_return;
        }

        const auto link{ MullionLink::Parse(text) };
        if (!link)
        {
            _ShowControlNoticeDialog(RS_(L"LinkRefusedTitle"), RS_(L"LinkRefusedUnknown"));
            co_return;
        }
        if (link->Kind == MullionLink::Kind::Workspace || link->Kind == MullionLink::Kind::Session)
        {
            // Had there been one, the link would not have come here.
            _ShowControlNoticeDialog(RS_(L"LinkRefusedTitle"), link->Kind == MullionLink::Kind::Workspace ? winrt::hstring{ RS_fmt(L"LinkNoWorkspace", link->Name) } : RS_(L"LinkNoSession"));
            co_return;
        }

        NewTerminalArgs newTab;
        if (!link->Folder.empty())
        {
            newTab.StartingDirectory(winrt::hstring{ link->Folder });
        }
        if (!link->Profile.empty())
        {
            Profile found{ nullptr };
            for (const auto& profile : _settings.ActiveProfiles())
            {
                if (til::equals_insensitive_ascii(profile.Name(), link->Profile))
                {
                    found = profile;
                    break;
                }
            }
            if (!found)
            {
                _ShowControlNoticeDialog(RS_(L"LinkRefusedTitle"), winrt::hstring{ RS_fmt(L"LinkNoProfile", link->Profile) });
                co_return;
            }
            newTab.Profile(::Microsoft::Console::Utils::GuidToString(found.Guid()));
        }

        if (link->Kind == MullionLink::Kind::Run)
        {
            // One at a time. A second link must not change the text of the
            // question while the first one's command waits for the answer.
            if (_askingAboutLink)
            {
                co_return;
            }
            _askingAboutLink = true;
            const auto asked = wil::scope_exit([&]() noexcept { _askingAboutLink = false; });

            const auto dialog{ FindName(L"LinkCommandDialog").try_as<WUXC::ContentDialog>() };
            if (!dialog)
            {
                co_return;
            }
            LinkCommandText().Text(winrt::hstring{ link->Command });
            LinkCommandWhere().Text(link->Folder.empty() ? winrt::hstring{} : winrt::hstring{ RS_fmt(L"LinkCommandFolder", link->Folder) });
            LinkCommandWhere().Visibility(link->Folder.empty() ? WUX::Visibility::Collapsed : WUX::Visibility::Visible);

            // The page with the link chose this moment. A click or a key meant for
            // it must not land on "Run".
            dialog.IsPrimaryButtonEnabled(false);
            WUX::DispatcherTimer timer;
            timer.Interval(std::chrono::milliseconds{ 1000 });
            const auto ticked = timer.Tick([dialog](const auto& sender, auto&&) {
                sender.template as<WUX::DispatcherTimer>().Stop();
                dialog.IsPrimaryButtonEnabled(true);
            });
            timer.Start();

            const auto answer{ co_await _ShowDialogHelper(L"LinkCommandDialog") };
            timer.Stop();
            timer.Tick(ticked);
            LinkCommandText().Text({});
            if (answer != WUXC::ContentDialogResult::Primary)
            {
                co_return;
            }
            newTab.Commandline(winrt::hstring{ link->Command });
        }

        ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"link", .detail = std::wstring{ text } } };
        if (link->Kind == MullionLink::Kind::Open)
        {
            LOG_IF_FAILED(_OpenNewTab(newTab));
        }
        // Nothing, if it runs as administrator: that is in a window of its own.
        else if (const auto pane{ _MakePane(newTab, nullptr) })
        {
            // Most commands are done in a moment, and the user wants to see what
            // this one said.
            if (const auto content{ pane->GetContent().try_as<TerminalApp::TerminalPaneContent>() })
            {
                winrt::get_self<TerminalPaneContent>(content)->StayOpen();
            }
            _CreateNewTabFromPane(pane);
        }
    }
}
