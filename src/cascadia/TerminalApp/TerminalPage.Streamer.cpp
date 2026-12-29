// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Streamer mode, as far as it concerns a window: the action, and the button in
// the tab row for as long as it is on.

#include "pch.h"
#include "TerminalPage.h"

#include "OutsidePanel.h"

using namespace winrt::Microsoft::Terminal::Settings::Model;
using StreamerMode = winrt::Microsoft::Terminal::Control::StreamerMode;

namespace winrt::TerminalApp::implementation
{
    void TerminalPage::_FollowStreamerMode()
    {
        // The first window finds it the way it was when Mullion was closed.
        static std::once_flag restored;
        std::call_once(restored, []() {
            StreamerMode::On(ApplicationState::SharedInstance().StreamerMode());
        });

        _tabRow.ShowStreamerMode(StreamerMode::On());
        _tabRow.StopStreamerModeRequested([](auto&&, auto&&) {
            StreamerMode::On(false);
        });
        _streamerModeChanged = StreamerMode::Changed(winrt::auto_revoke, [weakThis = get_weak(), dispatcher = Dispatcher()](auto&&, auto&&) {
            ApplicationState::SharedInstance().StreamerMode(StreamerMode::On());
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weakThis]() {
                if (const auto page = weakThis.get())
                {
                    page->_tabRow.ShowStreamerMode(StreamerMode::On());
                    if (page->_outside)
                    {
                        page->_outside->Refresh();
                    }
                }
            });
        });
    }

    void TerminalPage::_HandleToggleStreamerMode(const IInspectable& /*sender*/,
                                                 const ActionEventArgs& args)
    {
        StreamerMode::On(!StreamerMode::On());
        args.Handled(true);
    }
}
