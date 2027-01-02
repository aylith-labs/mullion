// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// This file contains much of the code related to tab management for the
// TerminalPage. Things like opening new tabs, selecting different tabs,
// switching tabs, should all be handled in this file. Hypothetically, in the
// future, the contents of this file could be moved to a separate class
// entirely.
//

#include "pch.h"
#include "TerminalPage.h"
#include "Utils.h"
#include "../../types/inc/utils.hpp"
#include "../../inc/til/string.h"
#include <til/io.h>

#include "AppLogic.h"
#include "CrashRecovery.h"
#include "TabRowControl.h"
#include "TmuxControl.h"
#include "SettingsPaneContent.h"
#include "DebugTapConnection.h"
#include "DesktopNotification.h"
#include "CommandFinish.h"
#include "..\TerminalSettingsModel\FileUtils.h"
#include "../TerminalSettingsAppAdapterLib/TerminalSettings.h"

#include <shlobj.h>

using namespace winrt;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::System;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::UI::Text;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Pickers;
using namespace winrt::Windows::Storage::Provider;
using namespace winrt::Microsoft::Terminal;
using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::TerminalConnection;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace ::TerminalApp;
using namespace ::Microsoft::Console;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
    using IInspectable = Windows::Foundation::IInspectable;
}

namespace winrt::TerminalApp::implementation
{
    // Method Description:
    // - Open a new tab. This will create the TerminalControl hosting the
    //   terminal, and add a new Tab to our list of tabs. The method can
    //   optionally be provided a NewTerminalArgs, which will be used to create
    //   a tab using the values in that object.
    // Arguments:
    // - newTerminalArgs: An object that may contain a blob of parameters to
    //   control which profile is created and with possible other
    //   configurations. See TerminalSettings::CreateWithNewTerminalArgs for more details.
    // - existingConnection: An optional connection that is already established to a PTY
    //   for this tab to host instead of creating one.
    //   If not defined, the tab will create the connection.
    HRESULT TerminalPage::_OpenNewTab(const INewContentArgs& newContentArgs)
    try
    {
        if (const auto& newTerminalArgs{ newContentArgs.try_as<NewTerminalArgs>() })
        {
            const auto profile{ _settings.GetProfileForArgs(newTerminalArgs) };
            // GH#11114: GetProfileForArgs can return null if the index is higher
            // than the number of available profiles.
            if (!profile)
            {
                return S_FALSE;
            }
            const auto settings{ Settings::TerminalSettings::CreateWithNewTerminalArgs(_settings, _currentWindowSettings(), newTerminalArgs) };

            // Try to handle auto-elevation
            if (_maybeElevate(newTerminalArgs, settings, profile))
            {
                return S_OK;
            }
            // We can't go in the other direction (elevated->unelevated)
            // unfortunately. This seems to be due to Centennial quirks. It works
            // unpackaged, but not packaged.
        }

        // This call to _MakePane won't return nullptr, we already checked that
        // case above with the _maybeElevate call.
        _CreateNewTabFromPane(_MakePane(newContentArgs, nullptr));
        return S_OK;
    }
    CATCH_RETURN();

    // Method Description:
    // - Sets up state, event handlers, etc on a tab object that was just made.
    // Arguments:
    // - newTabImpl: the uninitialized tab.
    // - insertPosition: Optional parameter to indicate the position of tab.
    void TerminalPage::_InitializeTab(winrt::com_ptr<Tab> newTabImpl, uint32_t insertPosition)
    {
        const auto currentTab = _GetFocusedTabImpl();

        newTabImpl->Initialize(_currentWindowSettings());

        // If insert position is not passed, calculate it
        if (insertPosition == -1)
        {
            insertPosition = _tabs.Size();
            if (_currentWindowSettings().NewTabPosition() == NewTabPosition::AfterCurrentTab)
            {
                auto currentTabIndex = _GetFocusedTabIndex();
                if (currentTabIndex.has_value())
                {
                    insertPosition = currentTabIndex.value() + 1;
                }
            }
        }

        // Pinned tabs come first, and a new tab isn't one of them.
        insertPosition = std::max(insertPosition, _PinnedTabCount());

        // Add the new tab to the list of our tabs.
        _tabs.InsertAt(insertPosition, *newTabImpl);
        _mruTabs.Append(*newTabImpl);

        newTabImpl->SetDispatch(*_actionDispatch);
        newTabImpl->SetActionMap(_settings.ActionMap());

        // Give the tab its index in the _tabs vector so it can manage its own SwitchToTab command.
        _UpdateTabIndices();

        // Hookup our event handlers to the new terminal
        _RegisterTabEvents(*newTabImpl);
        _hookTabCard(newTabImpl);

        // Don't capture a strong ref to the tab. If the tab is removed as this
        // is called, we don't really care anymore about handling the event.
        auto weakTab = make_weak(newTabImpl);

        // When the tab's active pane changes, we'll want to lookup a new icon
        // for it. The Title change will be propagated upwards through the tab's
        // PropertyChanged event handler.
        newTabImpl->ActivePaneChanged({ get_weak(), &TerminalPage::_activePaneChanged });

        // The RaiseVisualBell event has been bubbled up to here from the pane,
        // the next part of the chain is bubbling up to app logic, which will
        // forward it to app host.
        newTabImpl->TabRaiseVisualBell([weakTab, weakThis{ get_weak() }]() {
            auto page{ weakThis.get() };
            auto tab{ weakTab.get() };

            if (page && tab)
            {
                page->RaiseVisualBell.raise(nullptr, nullptr);
            }
        });

        // When a tab requests a desktop toast notification, send the toast
        // and handle activation by summoning this window and switching to the tab.
        newTabImpl->TabToastNotificationRequested([weakThis{ get_weak() }, weakTab{ newTabImpl->get_weak() }](const winrt::hstring& title, const winrt::hstring& body, const winrt::TerminalApp::IPaneContent& content) {
            if (const auto page{ weakThis.get() })
            {
                if (const auto tab{ weakTab.get() })
                {
                    page->_SendDesktopNotification(title, body, tab, content);
                }
            }
        });

        newTabImpl->TabTextMatched([weakThis{ get_weak() }, weakTab{ newTabImpl->get_weak() }](const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::TextMatchedEventArgs& args) {
            const auto page{ weakThis.get() };
            const auto tab{ weakTab.get() };
            if (page && tab)
            {
                page->_OnTextMatched(tab, content, args);
            }
        });

        newTabImpl->TabCommandFinished([weakThis{ get_weak() }, weakTab{ newTabImpl->get_weak() }](const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::CommandFinishedEventArgs& args) {
            const auto page{ weakThis.get() };
            const auto tab{ weakTab.get() };
            if (page && tab)
            {
                page->_OnCommandFinished(tab, content, args);
            }
        });

        newTabImpl->TabProgramStatusChanged([weakThis{ get_weak() }, weakTab{ newTabImpl->get_weak() }](const winrt::TerminalApp::TerminalPaneContent& content) {
            const auto page{ weakThis.get() };
            const auto tab{ weakTab.get() };
            if (page && tab && page->_IsLookingAtPane(tab, content))
            {
                content.GetTermControl().MarkProgramStatusSeen();
            }
        });

        auto tabViewItem = newTabImpl->TabViewItem();
        _tabView.TabItems().InsertAt(insertPosition, tabViewItem);

        // Set this tab's icon to the icon from the content
        _UpdateTabIcon(*newTabImpl);

        tabViewItem.PointerPressed({ this, &TerminalPage::_OnTabPointerPressed });

        // When the tab requests close, try to close it (prompt for approval, if required)
        newTabImpl->CloseRequested([weakTab, weakThis{ get_weak() }](auto&& /*s*/, auto&& /*e*/) {
            auto page{ weakThis.get() };
            auto tab{ weakTab.get() };

            if (page && tab)
            {
                page->_HandleCloseTabRequested(*tab);
            }
        });

        // When the tab is closed, remove it from our list of tabs.
        newTabImpl->Closed([weakTab, weakThis{ get_weak() }](auto&& /*s*/, auto&& /*e*/) {
            const auto page = weakThis.get();
            const auto tab = weakTab.get();

            if (page && tab)
            {
                page->_RemoveTab(*tab, /*allowReplacementTab*/ true);
            }
        });

        // The tab might want us to toss focus into the control, especially when
        // transient UIs (like the context menu, or the renamer) are dismissed.
        newTabImpl->RequestFocusActiveControl([weakThis{ get_weak() }]() {
            if (const auto page{ weakThis.get() })
            {
                page->_FocusCurrentTab(false);
            }
        });

        newTabImpl->GroupNameClicked([weakTab, weakThis{ get_weak() }]() {
            const auto page = weakThis.get();
            const auto tab = weakTab.get();
            if (page && tab)
            {
                page->_ToggleTabGroup(tab->Group());
            }
        });
        if (const auto menu = tabViewItem.ContextFlyout())
        {
            menu.Opening([weakTab, weakThis{ get_weak() }](auto&&, auto&&) {
                const auto page = weakThis.get();
                const auto tab = weakTab.get();
                if (page && tab)
                {
                    page->_FillTabGroupMenu(tab);
                }
            });
        }

        // This kicks off TabView::SelectionChanged, in response to which
        // we'll attach the terminal's Xaml control to the Xaml root.
        _tabView.SelectedItem(tabViewItem);

        _SettleTabGroup(insertPosition);
        _ApplyNewTabGroup(newTabImpl, currentTab);
    }

    // Method Description:
    // - Create a new tab using a specified pane as the root.
    // Arguments:
    // - pane: The pane to use as the root.
    // - insertPosition: Optional parameter to indicate the position of tab.
    TerminalApp::Tab TerminalPage::_CreateNewTabFromPane(std::shared_ptr<Pane> pane, uint32_t insertPosition)
    {
        if (pane)
        {
            auto newTabImpl = winrt::make_self<Tab>(pane);
            _InitializeTab(newTabImpl, insertPosition);
            return *newTabImpl;
        }
        return nullptr;
    }

    // Method Description:
    // - Get the icon of the currently focused terminal control, and set its
    //   tab's icon to that icon.
    // Arguments:
    // - tab: the Tab to update the title for.
    void TerminalPage::_UpdateTabIcon(Tab& tab)
    {
        tab.WorkingLook(_WorkingLook());

        if (const auto content{ tab.GetActiveContent() })
        {
            auto icon{ content.Icon() };
            const auto windowSettings = _currentWindowSettings();

            // The tabIconStyle setting overrides the theme when the user has
            // actually set one. Has* is false until they do, so a theme that
            // specifies an icon style keeps it until the Settings UI control is
            // touched - the Settings UI cannot write theme values at all, which
            // is why this override exists. See doc/json-only-settings.md.
            const auto theme = _settings.GlobalSettings().CurrentTheme(windowSettings);
            auto iconStyle = windowSettings.HasTabIconStyle() ?
                                 windowSettings.TabIconStyle() :
                                 ((theme && theme.Tab()) ? theme.Tab().IconStyle() : IconStyle::Default);

            if (iconStyle != IconStyle::Hidden)
            {
                if (const auto agent{ _AgentIcon(content) }; !agent.empty())
                {
                    icon = agent;
                    if (_settings.GlobalSettings().AgentIcons() == AgentIconStyle::Monochrome)
                    {
                        iconStyle = IconStyle::Monochrome;
                    }
                }
            }

            tab.UpdateIcon(icon, iconStyle);
        }
    }

    // Method Description:
    // - Handle changes to the tab width set by the user
    void TerminalPage::_UpdateTabWidthMode()
    {
        // Equal and Compact are width arithmetic: TabView::UpdateTabWidths
        // divides the strip's available *width* among the items and writes an
        // explicit Width onto each one. That lives in the compiled MUX binary,
        // so re-templating the control cannot talk it out of it, and in a
        // vertical strip it fights the layout - tabs come out sized to a
        // fraction of a 200px column rather than filling it.
        //
        // SizeToContent is the one mode that doesn't do width math, so pin it
        // there and let the item style stretch the tabs to the column instead.
        // The user's tabWidthMode is left untouched in the settings and comes
        // back the moment the strip is horizontal again; the Settings UI greys
        // the control out meanwhile so the inert state is visible.
        _tabView.TabWidthMode(_TabStripIsVertical() ?
                                  winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode::SizeToContent :
                                  _currentWindowSettings().TabWidthMode());
    }

    // Method Description:
    // - Handle changes in tab layout.
    void TerminalPage::_UpdateTabView()
    {
        // The tab row should only be visible if:
        // - we're not in focus mode
        // - we're not in full screen, or the user has enabled fullscreen tabs
        // - there is more than one tab, or the user has chosen to always show tabs
        const auto isVisible = !_isInFocusMode &&
                               (!_isFullscreen || _showTabsFullscreen) &&
                               (_currentWindowSettings().ShowTabsInTitlebar() ||
                                (_tabs.Size() > 1) ||
                                _currentWindowSettings().AlwaysShowTabs());

        if (_tabView)
        {
            // collapse/show the tabs themselves
            _tabView.Visibility(isVisible ? Visibility::Visible : Visibility::Collapsed);
            _QueueTabWidths();
        }
        if (_tabRow)
        {
            // collapse/show the row that the tabs are in.
            // NaN is the special value XAML uses for "Auto" sizing.
            if (_TabStripIsVertical())
            {
                // The strip owns a column here, so its width is what hides it,
                // and the splitter has to go with it - a 4px grab handle
                // floating beside nothing is worse than useless.
                _tabRow.Width(isVisible ? NAN : 0);
                if (_tabStripSplitter)
                {
                    _tabStripSplitter.Visibility(isVisible ? Visibility::Visible : Visibility::Collapsed);
                }

                // The sidebar holds the new tab button as well as the tab row, so
                // zeroing the row alone would leave the button to be clipped by a
                // 0-width column rather than actually hidden.
                if (_tabStripPanel)
                {
                    _tabStripPanel.Visibility(isVisible ? Visibility::Visible : Visibility::Collapsed);
                }

                const auto root = this->Root();
                const uint32_t stripColIdx = _tabPosition == TabPosition::Left ? 0u : 2u;
                if (root.ColumnDefinitions().Size() > stripColIdx)
                {
                    root.ColumnDefinitions().GetAt(stripColIdx).Width(
                        GridLengthHelper::FromPixels(isVisible ? _tabStripWidth : 0.0));
                }
            }
            else
            {
                _tabRow.Height(isVisible ? NAN : 0);
            }
        }
    }

    // Method Description:
    // - Duplicates specified tab
    // Arguments:
    // - tab: tab to duplicate
    void TerminalPage::_DuplicateTab(const Tab& tab)
    {
        try
        {
            // TODO: GH#5047 - We're duplicating the whole profile, which might
            // be a dangling reference to old settings.
            //
            // In the future, it may be preferable to just duplicate the
            // current control's live settings (which will include changes
            // made through VT).
            // Duplicate tabs intentionally ignore NewTabPosition() and always open next to the source tab.
            const auto insertPosition = tab.TabViewIndex() + 1;
            const auto group = tab.Group();
            const auto duplicate = _GetTabImpl(_CreateNewTabFromPane(_MakePane(nullptr, tab, nullptr), insertPosition));
            if (duplicate && group)
            {
                // It is right behind the source tab already.
                duplicate->Group(group);
                _UpdateTabGroups();
            }

            const auto runtimeTabText{ tab.GetTabText() };
            if (!runtimeTabText.empty())
            {
                if (auto newTab{ _GetFocusedTabImpl() })
                {
                    newTab->SetTabText(runtimeTabText);
                }
            }
        }
        CATCH_LOG();
    }

    // Method Description:
    // - Exports the content of the Terminal Buffer inside the tab
    // Arguments:
    // - tab: tab to export
    safe_void_coroutine TerminalPage::_ExportTab(const Tab& tab, winrt::hstring filepath)
    {
        // This will be used to set up the file picker "filter", to select .txt
        // files by default.
        static constexpr COMDLG_FILTERSPEC supportedFileTypes[] = {
            { L"Text Files (*.txt)", L"*.txt" },
            { L"All Files (*.*)", L"*.*" }
        };
        // An arbitrary GUID to associate with all instances of this
        // dialog, so they all re-open in the same path as they were
        // open before:
        static constexpr winrt::guid clientGuidExportFile{ 0xF6AF20BB, 0x0800, 0x48E6, { 0xB0, 0x17, 0xA1, 0x4C, 0xD8, 0x73, 0xDD, 0x58 } };

        try
        {
            if (const auto control{ tab.GetActiveTerminalControl() })
            {
                auto path = filepath;

                if (path.empty())
                {
                    // GH#11356 - we can't use the UWP apis for writing the file,
                    // because they don't work elevated (shocker) So just use the
                    // shell32 file picker manually.
                    std::wstring filename{ tab.Title() };
                    filename = til::clean_filename(filename);

                    // GH#20188: yield before the dialog so that the Enter from the Command Palette doesn't leak into the terminal.
                    // Low priority, so the Command Palette's close paints first.
                    co_await wil::resume_foreground(Dispatcher(), CoreDispatcherPriority::Low);
                    path = co_await SaveFilePicker(*_hostingHwnd, [filename = std::move(filename)](auto&& dialog) {
                        THROW_IF_FAILED(dialog->SetClientGuid(clientGuidExportFile));
                        try
                        {
                            // Default to the Downloads folder
                            auto folderShellItem{ winrt::capture<IShellItem>(&SHGetKnownFolderItem, FOLDERID_Downloads, KF_FLAG_DEFAULT, nullptr) };
                            dialog->SetDefaultFolder(folderShellItem.get());
                        }
                        CATCH_LOG(); // non-fatal
                        THROW_IF_FAILED(dialog->SetFileTypes(ARRAYSIZE(supportedFileTypes), supportedFileTypes));
                        THROW_IF_FAILED(dialog->SetFileTypeIndex(1)); // the array is 1-indexed
                        THROW_IF_FAILED(dialog->SetDefaultExtension(L"txt"));

                        // Default to using the tab title as the file name
                        THROW_IF_FAILED(dialog->SetFileName((filename + L".txt").c_str()));
                    });
                }
                else
                {
                    // The file picker isn't going to give us paths with
                    // environment variables, but the user might have set one in
                    // the settings. Expand those here.

                    path = winrt::hstring{ wil::ExpandEnvironmentStringsW<std::wstring>(path.c_str()) };
                }

                if (!path.empty())
                {
                    const auto buffer = control.ReadEntireBuffer();
                    til::io::write_utf8_string_to_file_atomic(std::filesystem::path{ std::wstring_view{ path } }, til::u16u8(buffer));
                }
            }
        }
        CATCH_LOG();
    }

    // Method Description:
    // - Record the configuration information of the last closed thing .
    // - Will occasionally prune the list so it doesn't grow infinitely.
    // Arguments:
    // - args: the list of actions to take to remake the pane/tab
    void TerminalPage::_AddPreviouslyClosedPaneOrTab(std::vector<ActionAndArgs>&& args)
    {
        // Just make sure we don't get infinitely large, but still
        // maintain a large replay buffer.
        if (const auto size = _previouslyClosedPanesAndTabs.size(); size > 150)
        {
            const auto it = _previouslyClosedPanesAndTabs.begin();
            // delete 50 at a time so that we don't have to do an erase
            // of the buffer every time when at capacity.
            _previouslyClosedPanesAndTabs.erase(it, it + (size - 100));
        }

        _previouslyClosedPanesAndTabs.emplace_back(args);
    }

    // Method Description:
    // - If this window has a name, persist its current workspace layout to
    //   ApplicationState. Intended to be called from the close-pane / close-tab
    //   paths while tab/pane content is still alive (before it gets torn down).
    void TerminalPage::_SaveWorkspaceIfNeeded()
    {
        const auto& windowName = _WindowProperties.WindowName();
        if (!windowName.empty())
        {
            if (const auto layout = GetWindowLayout())
            {
                ApplicationState::SharedInstance().SaveWorkspace(windowName, layout);
            }
        }
    }

    // Method Description:
    // - Removes the tab (both TerminalControl and XAML) after prompting for approval
    // Arguments:
    // - tab: the tab to remove
    // - skipConfirmClose: if true, skip the confirmOnClose check. Used when
    //   an aggregate confirmation has already been shown (i.e. close other tabs)
    winrt::Windows::Foundation::IAsyncAction TerminalPage::_HandleCloseTabRequested(winrt::TerminalApp::Tab tab, bool skipConfirmClose)
    {
        winrt::com_ptr<TerminalPage> strong;

        // Why this tab is closing, taken now: a confirmation dialog below
        // suspends this coroutine, and the caller's scope is gone by the time
        // it resumes. Re-established around tab.Close().
        const auto cause{ ::TerminalApp::ActivityCause::Current() };

        if (const auto tabImpl{ _GetTabImpl(tab) }; tabImpl && _SettingsRefusesClose(tabImpl->GetRootPane()))
        {
            co_return;
        }

        if (tab.ReadOnly())
        {
            const auto weak = get_weak();

            auto warningResult = co_await _ShowCloseReadOnlyDialog();

            strong = weak.get();

            // If the user didn't explicitly click on close tab - leave
            if (!strong || warningResult != ContentDialogResult::Primary)
            {
                co_return;
            }
        }

        // Skip the per-tab confirmOnClose check when the caller has already
        // shown an aggregate confirmation dialog (e.g. _RemoveTabs).
        if (!skipConfirmClose)
        {
            const auto tabImpl = _GetTabImpl(tab);
            if (tabImpl && _ShouldWarnOnCloseTab(tabImpl))
            {
                const auto weak = get_weak();

                auto warningResult = co_await _ShowConfirmCloseDialog(ConfirmCloseDialogKind::Tab);
                strong = weak.get();
                if (!strong || warningResult != ContentDialogResult::Primary)
                {
                    co_return;
                }
            }
        }

        if (const auto tabImpl{ _GetTabImpl(tab) })
        {
            if (const auto tmux{ _TmuxOf(tabImpl) })
            {
                tmux->CloseWindow(tabImpl);
                co_return;
            }
        }

        auto t = winrt::get_self<implementation::Tab>(tab);
        auto actions = t->BuildStartupActions(BuildStartupKind::None);
        _AddPreviouslyClosedPaneOrTab(std::move(actions));

        // If this is the last tab in a named window, persist the workspace
        // layout now while tab content is still alive. After tab.Close()
        // the pane content will be torn down by the time _RemoveTab runs.
        if (_tabs.Size() == 1)
        {
            _SaveWorkspaceIfNeeded();
        }

        ::TerminalApp::ActivityCause::Scope scope{ cause };
        tab.Close();
    }

    // A tab leaving the strip: tabClose, or tabMove when it is going to another
    // window (ActivityCause's `moving`). Its panes each write their own
    // paneClose as Shutdown closes them; this row ties them together.
    void TerminalPage::_recordTabRemoved(const winrt::TerminalApp::Tab& tab, const uint32_t tabIndex) noexcept
    try
    {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        if (!AL::Enabled())
        {
            return;
        }

        const auto cause{ ::TerminalApp::ActivityCause::Current() };
        AL::Entry entry;
        entry.kind = cause.moving ? AL::Kind::TabMove : AL::Kind::TabClose;
        if (_WindowProperties)
        {
            entry.windowId = _WindowProperties.WindowId();
        }
        entry.tabIndex = tabIndex;
        entry.title = tab.Title();
        if (const auto tabImpl{ _GetTabImpl(tab) })
        {
            // Zero panes when the tab's last pane closed first and took the
            // tab with it: that pane's paneClose is the row just before.
            uint32_t panes{ 0 };
            entry.sessions = ::TerminalApp::ActivityRecord::SessionsOf(tabImpl->GetRootPane(), panes);
            entry.paneCount = panes;
        }
        ::TerminalApp::ActivityRecord::ApplyCause(entry, cause);
        AL::Record(entry);
    }
    CATCH_LOG()

    // A terminal pane was just made: paneOpen, with whoever asked for it. The
    // process itself starts later, when the control connects, and writes its
    // own profileLaunch with the same sessionId.
    void TerminalPage::_recordPaneOpened(const std::shared_ptr<Pane>& pane) noexcept
    try
    {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        _layoutChanged();
        if (!pane || !AL::Enabled())
        {
            return;
        }

        const auto cause{ ::TerminalApp::ActivityCause::Current() };
        pane->WalkTree([&](const auto& p) {
            if (const auto content = p->GetContent())
            {
                AL::Entry entry;
                entry.kind = AL::Kind::PaneOpen;
                if (_WindowProperties)
                {
                    entry.windowId = _WindowProperties.WindowId();
                }
                ::TerminalApp::ActivityRecord::DescribeContent(entry, content);
                // Always "notConnected" this early, except for a pane moved
                // in from another window, whose process is already running.
                if (entry.connectionState == L"notConnected")
                {
                    entry.connectionState.clear();
                }
                ::TerminalApp::ActivityRecord::ApplyCause(entry, cause);
                AL::Record(entry);
            }
        });
    }
    CATCH_LOG()

    // Every request to close this window goes through here, so it is recorded
    // with its cause: the tabs and sessions still in it go with the window.
    // They get no paneClose rows of their own; `sessions` names them.
    void TerminalPage::_raiseCloseWindowRequested(const std::wstring_view detail)
    {
        _recordWindowClose(detail);
        CloseWindowRequested.raise(*this, nullptr);
    }

    void TerminalPage::_recordWindowClose(const std::wstring_view detail) noexcept
    {
        try
        {
            namespace AL = ::Microsoft::Terminal::ActivityLog;
            if (AL::Enabled())
            {
                // Nothing more specific in scope means the window's own close:
                // its X button, Alt+F4, the system menu.
                const auto cause{ ::TerminalApp::ActivityCause::Any() ? ::TerminalApp::ActivityCause::Current() :
                                                                        ::TerminalApp::ActivityCause::Cause{ .cause = L"windowClose" } };
                AL::Entry entry;
                entry.kind = AL::Kind::WindowClose;
                if (_WindowProperties)
                {
                    entry.windowId = _WindowProperties.WindowId();
                    entry.title = _WindowProperties.WindowName();
                }
                entry.tabCount = _tabs.Size();
                uint32_t panes{ 0 };
                for (const auto& tab : _tabs)
                {
                    if (const auto tabImpl{ _GetTabImpl(tab) })
                    {
                        uint32_t tabPanes{ 0 };
                        const auto sessions{ ::TerminalApp::ActivityRecord::SessionsOf(tabImpl->GetRootPane(), tabPanes) };
                        panes += tabPanes;
                        if (!sessions.empty())
                        {
                            if (!entry.sessions.empty())
                            {
                                entry.sessions += L',';
                            }
                            entry.sessions += sessions;
                        }
                    }
                }
                entry.paneCount = panes;
                ::TerminalApp::ActivityRecord::ApplyCause(entry, cause);
                if (!detail.empty())
                {
                    entry.detail = entry.detail.empty() ? std::wstring{ detail } : entry.detail + L"; " + std::wstring{ detail };
                }
                AL::Record(entry);
            }
        }
        CATCH_LOG();
    }

    // Removes the tab (both TerminalControl and XAML).
    // NOTE: Don't call this directly, but rather `tab.Close()`.
    // Arguments:
    // - allowReplacementTab: true when this is the user closing a tab, in which
    //   case closeWindowOnLastTab gets a say in what happens once the last one
    //   is gone. False for the paths that remove a tab because it moved to
    //   another window - tearing the only tab out of a window should still
    //   leave that window closed, not replace what you just took.
    void TerminalPage::_RemoveTab(const winrt::TerminalApp::Tab& tab, const bool allowReplacementTab)
    {
        uint32_t tabIndex{};
        if (!_tabs.IndexOf(tab, tabIndex))
        {
            // The tab is already removed
            return;
        }

        // We use _removing flag to suppress _OnTabSelectionChanged events
        // that might get triggered while removing
        _removing = true;
        auto unsetRemoving = wil::scope_exit([&]() noexcept { _removing = false; });

        const auto focusedTabIndex{ _GetFocusedTabIndex() };

        // Before Shutdown, while the panes still say what they were.
        _recordTabRemoved(tab, tabIndex);
        for (const auto& tmux : _tmuxControls)
        {
            tmux->TabRemoved(_GetTabImpl(tab));
        }

        // NOTE: Workspace persistence for named windows used to live here,
        // but by the time _RemoveTab runs the pane content may already be
        // torn down (e.g. from the close-pane path). Instead, workspace
        // saves are handled earlier:
        //  - Close-pane (last pane): in _HandleClosePaneRequested
        //  - Close-tab: in _HandleCloseTabRequested

        // Removing the tab from the collection should destroy its control and disconnect its connection,
        // but it doesn't always do so. The UI tree may still be holding the control and preventing its destruction.
        tab.Shutdown();

        // What a program was allowed in this tab only ends with it.
        if (_settings.GlobalSettings().ControlPipeAsks())
        {
            if (const auto tabImpl{ _GetTabImpl(tab) })
            {
                winrt::Microsoft::Terminal::Settings::Model::OutsideControl::SharedInstance().TabClosed(tabImpl->OutsideId());
            }
        }

        uint32_t mruIndex{};
        if (_mruTabs.IndexOf(tab, mruIndex))
        {
            _mruTabs.RemoveAt(mruIndex);
        }

        if (tab == _settingsTab)
        {
            _settingsTab = nullptr;
            _settingsInFront = nullptr;
        }

        if (_stashed.draggedTab && *_stashed.draggedTab == tab)
        {
            _stashed.draggedTab = nullptr;
        }

        _tabs.RemoveAt(tabIndex);
        _tabView.TabItems().RemoveAt(tabIndex);
        _UpdateTabIndices();

        // What the tab had to say about progress, or a program waiting for the user, went with it.
        SetTaskbarProgress.raise(*this, nullptr);

        // To close the window here, we need to close the hosting window.
        if (_tabs.Size() == 0)
        {
            if (allowReplacementTab && !_poppedOut && !_currentWindowSettings().CloseWindowOnLastTab() && !::TerminalApp::CrashRecovery::IsSettingsOnly())
            {
                // Keep the window and start it over with a fresh tab. Leaving an
                // empty window would be worse than either alternative: there is
                // no UI for a tabless Terminal, so it would sit there as a blank
                // rectangle with no way back other than the command palette.
                ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"lastTabReplaced", .detail = L"closeWindowOnLastTab is off" } };
                LOG_IF_FAILED(_OpenNewTab(nullptr));
            }
            else
            {
                // If we are supposed to save state, make sure we clear it out
                // if the user manually closed all tabs.
                // Do this only if we are the last window; the monarch will notice
                // we are missing and remove us that way otherwise.
                _raiseCloseWindowRequested(L"its last tab closed");
            }
        }
        else if (focusedTabIndex.has_value() && focusedTabIndex.value() == gsl::narrow_cast<uint32_t>(tabIndex))
        {
            // Manually select the new tab to get focus, rather than relying on TabView since:
            // 1. We want to customize this behavior (e.g., use MRU logic)
            // 2. In fullscreen (GH#5799) and focus (GH#7916) modes the _OnTabItemsChanged is not fired
            // 3. When rearranging tabs (GH#7916) _OnTabItemsChanged is suppressed

            const auto newSelectedTab = _mruTabs.GetAt(0);
            _UpdatedSelectedTab(newSelectedTab);
            _tabView.SelectedItem(newSelectedTab.TabViewItem());
        }

        // GH#5559 - If we were in the middle of a drag/drop, end it by clearing
        // out our state.
        if (_rearranging)
        {
            _rearranging = false;
            _rearrangeFrom = std::nullopt;
            _rearrangeTo = std::nullopt;
        }
    }

    // Method Description:
    // - Sets focus to the tab to the right or left the currently selected tab.
    void TerminalPage::_SelectNextTab(const bool bMoveRight, const Windows::Foundation::IReference<Microsoft::Terminal::Settings::Model::TabSwitcherMode>& customTabSwitcherMode)
    {
        const auto index{ _GetFocusedTabIndex().value_or(0) };
        const auto tabSwitchMode = customTabSwitcherMode ? customTabSwitcherMode.Value() : _currentWindowSettings().TabSwitcherMode();
        if (tabSwitchMode == TabSwitcherMode::Disabled)
        {
            auto tabCount = _tabs.Size();
            // Wraparound math. By adding tabCount and then calculating
            // modulo tabCount, we clamp the values to the range [0,
            // tabCount) while still supporting moving leftward from 0 to
            // tabCount - 1.
            auto newTabIndex = index;
            do
            {
                newTabIndex = ((tabCount + newTabIndex + (bMoveRight ? 1 : -1)) % tabCount);
                // The tabs of a collapsed group are out of the way.
                const auto group = _GetTabImpl(_tabs.GetAt(newTabIndex))->Group();
                if (!group || !group->Collapsed)
                {
                    break;
                }
            } while (newTabIndex != index);
            _SelectTab(newTabIndex);
        }
        else
        {
            const auto p = LoadCommandPalette();
            p.SetTabs(_tabs, _mruTabs);

            // Otherwise, set up the tab switcher in the selected mode, with
            // the given ordering, and make it visible.
            p.EnableTabSwitcherMode(index, tabSwitchMode);
            p.Visibility(Visibility::Visible);
            p.SelectNextItem(bMoveRight);
        }
    }

    // Method Description:
    // - Sets focus to the desired tab. Returns false if the provided tabIndex
    //   is greater than the number of tabs we have.
    // - During startup, we'll immediately set the selected tab as focused.
    // - After startup, we'll dispatch an async method to set the selected
    //   item of the TabView, which will then also trigger a
    //   TabView::SelectionChanged, handled in
    //   TerminalPage::_OnTabSelectionChanged
    // Return Value:
    // true iff we were able to select that tab index, false otherwise
    bool TerminalPage::_SelectTab(uint32_t tabIndex)
    {
        // GH#9369 - if the argument is out of range, then clamp to the number
        // of available tabs. Previously, we'd just silently do nothing if the
        // value was greater than the number of tabs.
        tabIndex = std::clamp(tabIndex, 0u, _tabs.Size() - 1);

        auto tab{ _tabs.GetAt(tabIndex) };
        // GH#11107 - Always just set the item directly first so that if
        // tab movement is done as part of multiple actions following calls
        // to _GetFocusedTab will return the correct tab.
        _tabView.SelectedItem(tab.TabViewItem());

        if (_startupState == StartupState::InStartup)
        {
            _UpdatedSelectedTab(tab);
        }
        else
        {
            _SetFocusedTab(tab);
        }

        return true;
    }

    // Method Description:
    // - This method is called once a tab was selected in tab switcher
    //   We'll use this event to select the relevant tab
    // Arguments:
    // - tab - tab to select
    // Return Value:
    // - <none>
    void TerminalPage::_OnSwitchToTabRequested(const IInspectable& /*sender*/, const winrt::TerminalApp::Tab& tab)
    {
        uint32_t index{};
        if (_tabs.IndexOf(tab, index))
        {
            _SelectTab(index);
        }
    }

    // Method Description:
    // - Returns the index in our list of tabs of the currently focused tab. If
    //      no tab is currently selected, returns nullopt.
    // Return Value:
    // - the index of the currently focused tab if there is one, else nullopt
    std::optional<uint32_t> TerminalPage::_GetFocusedTabIndex() const noexcept
    {
        // GH#1117: This is a workaround because _tabView.SelectedIndex()
        //          sometimes return incorrect result after removing some tabs
        uint32_t focusedIndex;
        if (_tabView.TabItems().IndexOf(_tabView.SelectedItem(), focusedIndex))
        {
            return focusedIndex;
        }
        return std::nullopt;
    }

    // Method Description:
    // - Returns the index in our list of tabs of the currently focused tab. If
    //      no tab is currently selected, returns nullopt.
    // Return Value:
    // - the index of the currently focused tab if there is one, else nullopt
    std::optional<uint32_t> TerminalPage::_GetTabIndex(const TerminalApp::Tab& tab) const noexcept
    {
        uint32_t i;
        if (_tabs.IndexOf(tab, i))
        {
            return i;
        }
        return std::nullopt;
    }

    // Method Description:
    // - returns the currently focused tab. This might return null,
    //   so make sure to check the result!
    winrt::TerminalApp::Tab TerminalPage::_GetFocusedTab() const noexcept
    {
        if (auto index{ _GetFocusedTabIndex() })
        {
            return _tabs.GetAt(*index);
        }
        return nullptr;
    }

    // Method Description:
    // - returns a com_ptr to the currently focused tab implementation. This might return null,
    //   so make sure to check the result!
    winrt::com_ptr<Tab> TerminalPage::_GetFocusedTabImpl() const noexcept
    {
        if (auto tab{ _GetFocusedTab() })
        {
            return _GetTabImpl(tab);
        }
        return nullptr;
    }

    // Method Description:
    // - returns a tab corresponding to a view item. This might return null,
    //   so make sure to check the result!
    winrt::TerminalApp::Tab TerminalPage::_GetTabByTabViewItem(const IInspectable& tabViewItem) const noexcept
    {
        uint32_t tabIndexFromControl{};
        const auto items{ _tabView.TabItems() };
        if (items.IndexOf(tabViewItem, tabIndexFromControl) && tabIndexFromControl < _tabs.Size())
        {
            // If IndexOf returns true, we've actually got an index
            return _tabs.GetAt(tabIndexFromControl);
        }
        return nullptr;
    }

    // Method Description:
    // - An async method for changing the focused tab on the UI thread. This
    //   method will _only_ set the selected item of the TabView, which will
    //   then also trigger a TabView::SelectionChanged event, which we'll handle
    //   in TerminalPage::_OnTabSelectionChanged, where we'll mark the new tab
    //   as focused.
    // Arguments:
    // - tab: tab to focus.
    // Return Value:
    // - <none>
    safe_void_coroutine TerminalPage::_SetFocusedTab(const winrt::TerminalApp::Tab tab)
    {
        // GH#1117: This is a workaround because _tabView.SelectedIndex(tabIndex)
        //          sometimes set focus to an incorrect tab after removing some tabs
        auto weakThis{ get_weak() };

        if (!_tabView.Dispatcher().HasThreadAccess())
        {
            co_await winrt::resume_foreground(_tabView.Dispatcher());
        }

        if (auto page{ weakThis.get() })
        {
            // Make sure the tab was not removed
            uint32_t tabIndex{};
            if (_tabs.IndexOf(tab, tabIndex))
            {
                _tabView.SelectedItem(tab.TabViewItem());
            }
        }
    }

    // Mullion: a Settings pane holding edits nobody saved gets a say before it is
    // closed, as the dialog host's Close button does (MainPage::ConfirmClose).
    // True means it refused, and the page is now saying why; closing again goes
    // ahead.
    bool TerminalPage::_SettingsRefusesClose(const std::shared_ptr<Pane>& pane)
    {
        return pane && pane->WalkTree([](const auto& p) -> bool {
            // Not content.try_as<SettingsPaneContent>(). SettingsPaneContent is a bare
            // implements<SettingsPaneContent, IPaneContent>, so that asks for
            // IPaneContent, which every pane content answers, and reinterprets the
            // result as a SettingsPaneContent. Releasing it then decrements the real
            // object's vtable pointer, and the pane's next event revoke fail-fasts
            // (Ctrl+Shift+W on any terminal pane). Only the settings pane's root is
            // a MainPage, and asking for that is a typed query.
            const auto content{ p->GetContent() };
            const auto root{ content ? content.GetRoot() : nullptr };
            const auto page{ root ? root.try_as<winrt::Microsoft::Terminal::Settings::Editor::MainPage>() : nullptr };
            return page && !page.ConfirmClose();
        });
    }

    // Method Description:
    // - Disables read-only mode on pane if the user wishes to close it and read-only mode is enabled.
    // Arguments:
    // - pane: the pane that is about to be closed.
    // Return Value:
    // - bool indicating whether the (read-only) pane can be closed.
    winrt::Windows::Foundation::IAsyncOperation<bool> TerminalPage::_PaneConfirmCloseReadOnly(std::shared_ptr<Pane> pane)
    {
        if (_SettingsRefusesClose(pane))
        {
            co_return false;
        }

        if (pane->ContainsReadOnly())
        {
            const auto weak = get_weak();

            auto warningResult = co_await _ShowCloseReadOnlyDialog();

            const auto strong = weak.get();

            // If the user didn't explicitly click on close tab - leave
            if (!strong || warningResult != ContentDialogResult::Primary)
            {
                co_return false;
            }

            // Clean read-only mode to prevent additional prompt if closing the pane triggers closing of a hosting tab
            pane->WalkTree([](const auto& p) {
                if (const auto control{ p->GetTerminalControl() })
                {
                    if (control.ReadOnly())
                    {
                        control.ToggleReadOnly();
                    }
                }
            });
        }
        co_return true;
    }

    // Method Description:
    // - Removes the pane from the tab it belongs to.
    // Arguments:
    // - pane: the pane to close.
    void TerminalPage::_HandleClosePaneRequested(std::shared_ptr<Pane> pane)
    {
        for (const auto& tmux : _tmuxControls)
        {
            // It says so once the pane is gone.
            if (tmux->ClosePane(pane))
            {
                return;
            }
        }

        // Build the list of actions to recreate the closed pane,
        // BuildStartupActions returns the "first" pane and the rest of
        // its actions are assuming that first pane has been created first.
        // This doesn't handle refocusing anything in particular, the
        // result will be that the last pane created is focused. In the
        // case of a single pane that is the desired behavior anyways.
        auto state = pane->BuildStartupActions(0, 1, BuildStartupKind::None);
        {
            ActionAndArgs splitPaneAction{};
            splitPaneAction.Action(ShortcutAction::SplitPane);
            SplitPaneArgs splitPaneArgs{ SplitDirection::Automatic, state.firstPane->GetTerminalArgsForPane(BuildStartupKind::None) };
            splitPaneAction.Args(splitPaneArgs);

            state.args.emplace(state.args.begin(), std::move(splitPaneAction));
        }
        _AddPreviouslyClosedPaneOrTab(std::move(state.args));

        // If this is the last pane on the last tab of a named window, persist
        // the workspace layout now while the pane content is still alive.
        // We can't wait until _RemoveTab, because pane->Close() below will
        // destroy the content before _RemoveTab is reached.
        if (_tabs.Size() == 1)
        {
            if (const auto activeTab{ _GetFocusedTabImpl() })
            {
                if (activeTab->GetLeafPaneCount() == 1)
                {
                    _SaveWorkspaceIfNeeded();
                }
            }
        }

        // If specified, detach before closing to directly update the pane structure
        pane->Close();
    }

    // Method Description:
    // - Close the currently focused pane. If the pane is the last pane in the
    //   tab, the tab will also be closed. This will happen when we handle the
    //   tab's Closed event.
    safe_void_coroutine TerminalPage::_CloseFocusedPane()
    {
        // Taken before the confirmation can suspend us; see _HandleCloseTabRequested.
        const auto cause{ ::TerminalApp::ActivityCause::Current() };
        if (const auto activeTab{ _GetFocusedTabImpl() })
        {
            _UnZoomIfNeeded();

            if (const auto pane{ activeTab->GetActivePane() })
            {
                const auto weak = get_weak();

                // Check if we should warn before closing a single pane
                // (only triggers on Always. Automatic doesn't warn for single pane)
                const auto setting = _settings.GlobalSettings().ConfirmOnClose();
                if (setting == ConfirmOnClose::Always)
                {
                    // If this is the last pane, closing it closes the tab,
                    // so use the tab dialog text instead.
                    const auto kind = activeTab->GetLeafPaneCount() == 1 ? ConfirmCloseDialogKind::Tab : ConfirmCloseDialogKind::Pane;
                    auto warningResult = co_await _ShowConfirmCloseDialog(kind);

                    // Hold a strong reference to `this` for the rest of the
                    // method; we may be the last holder after `co_await`.
                    auto strong = weak.get();
                    if (!strong || warningResult != ContentDialogResult::Primary)
                    {
                        co_return;
                    }
                }

                if (co_await _PaneConfirmCloseReadOnly(pane))
                {
                    if (const auto strong = weak.get())
                    {
                        ::TerminalApp::ActivityCause::Scope scope{ cause };
                        _HandleClosePaneRequested(pane);
                    }
                }
            }
        }
    }

    // Method Description:
    // - Close all panes with the given IDs sequentially.
    // - Shows a single aggregate confirmation dialog upfront if the confirmOnClose setting warrants it.
    // Arguments:
    // - weakTab: weak reference to the tab that the panes belong to.
    // - paneIds: collection of the IDs of the panes that are marked for removal.
    safe_void_coroutine TerminalPage::_ClosePanes(weak_ref<Tab> weakTab, std::vector<uint32_t> paneIds)
    {
        const auto cause{ ::TerminalApp::ActivityCause::Current() };

        // Show a single aggregate confirmation for closing multiple panes.
        if (_settings.GlobalSettings().ConfirmOnClose() != ConfirmOnClose::Never)
        {
            const auto weak = get_weak();
            auto warningResult = co_await _ShowConfirmCloseDialog(ConfirmCloseDialogKind::MultiplePanes);

            // Hold a strong reference to `this` after the co_await; we may
            // be the last holder if the page was being torn down.
            auto strong = weak.get();
            if (!strong || warningResult != ContentDialogResult::Primary)
            {
                co_return;
            }
        }
        ::TerminalApp::ActivityCause::Scope scope{ cause };
        _CloseRemainingPanes(weakTab, std::move(paneIds));
    }

    // Method Description:
    // - Recursively closes panes by ID, chaining each close via the
    //   ClosedByParent callback. Called after confirmation has already
    //   been handled by _ClosePanes.
    // Arguments:
    // - weakTab: weak reference to the tab that the panes belong to
    // - paneIds: remaining pane IDs to close
    void TerminalPage::_CloseRemainingPanes(weak_ref<Tab> weakTab, std::vector<uint32_t> paneIds)
    {
        if (auto strongTab{ weakTab.get() })
        {
            // Close all unfocused panes one by one
            while (!paneIds.empty())
            {
                const auto id = paneIds.back();
                paneIds.pop_back();

                if (const auto pane{ strongTab->GetRootPane()->FindPane(id) })
                {
                    if (_TmuxOf(strongTab))
                    {
                        _HandleClosePaneRequested(pane);
                        continue;
                    }

                    // The next pane closes from this callback, later, once the
                    // parent has finished with this one; it carries the cause.
                    pane->ClosedByParent([ids{ std::move(paneIds) }, weakThis{ get_weak() }, weakTab, cause{ ::TerminalApp::ActivityCause::Current() }]() {
                        if (auto strongThis{ weakThis.get() })
                        {
                            ::TerminalApp::ActivityCause::Scope scope{ cause };
                            strongThis->_CloseRemainingPanes(weakTab, std::move(ids));
                        }
                    });
                    // Close the pane which will eventually trigger the closed by parent event
                    _HandleClosePaneRequested(pane);
                    break;
                }
            }
        }
    }

    // Method Description:
    // - Close the tab at the given index.
    void TerminalPage::_CloseTabAtIndex(uint32_t index)
    {
        if (index >= _tabs.Size())
        {
            return;
        }
        if (auto tab{ _tabs.GetAt(index) })
        {
            _HandleCloseTabRequested(tab);
        }
    }

    // Method Description:
    // - Closes provided tabs one by one
    // - Shows a single aggregate confirmation dialog upfront if the confirmOnClose setting warrants it.
    // Arguments:
    // - tabs - tabs to remove
    safe_void_coroutine TerminalPage::_RemoveTabs(const std::vector<winrt::TerminalApp::Tab> tabs)
    {
        if (tabs.empty())
        {
            co_return;
        }

        const auto cause{ ::TerminalApp::ActivityCause::Current() };

        // Show a single aggregate confirmation instead of per-tab dialogs.
        const auto weak = get_weak();
        if (_settings.GlobalSettings().ConfirmOnClose() != ConfirmOnClose::Never)
        {
            auto warningResult = co_await _ShowConfirmCloseDialog(ConfirmCloseDialogKind::MultipleTabs);

            // Hold a strong reference to `this` after the co_await so that
            // the for-loop below can safely dispatch on us.
            auto strong = weak.get();
            if (!strong || warningResult != ContentDialogResult::Primary)
            {
                co_return;
            }
        }

        for (auto& tab : tabs)
        {
            winrt::Windows::Foundation::IAsyncAction action{ nullptr };
            if (const auto strong = weak.get())
            {
                // Scoped to the call only: _HandleCloseTabRequested takes the
                // cause on entry, and the co_await below must not hold it.
                ::TerminalApp::ActivityCause::Scope scope{ cause };
                action = _HandleCloseTabRequested(tab, /*skipConfirmClose*/ true);
            }

            if (!action)
            {
                co_return;
            }

            co_await action;
        }
    }
    // Method Description:
    // - Responds to changes in the TabView's item list by changing the
    //   tabview's visibility.
    // - This method is also invoked when tabs are dragged / dropped as part of
    //   tab reordering and this method hands that case as well in concert with
    //   TabDragStarting and TabDragCompleted handlers that are set up in
    //   TerminalPage::Create()
    // Arguments:
    // - sender: the control that originated this event
    // - eventArgs: the event's constituent arguments
    void TerminalPage::_OnTabItemsChanged(const IInspectable& /*sender*/, const Windows::Foundation::Collections::IVectorChangedEventArgs& eventArgs)
    {
        if (_rearranging)
        {
            if (eventArgs.CollectionChange() == Windows::Foundation::Collections::CollectionChange::ItemRemoved)
            {
                _rearrangeFrom = eventArgs.Index();
            }

            if (eventArgs.CollectionChange() == Windows::Foundation::Collections::CollectionChange::ItemInserted)
            {
                _rearrangeTo = eventArgs.Index();
            }
        }

        if (const auto p = CommandPaletteElement())
        {
            p.Visibility(Visibility::Collapsed);
        }
        _UpdateTabView();
        _layoutChanged();
    }

    void TerminalPage::_OnTabPointerPressed(const IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e)
    {
        if (!_tabItemMiddleClickHookEnabled || !e.GetCurrentPoint(nullptr).Properties().IsMiddleButtonPressed())
        {
            return;
        }

        const auto tabViewItem = sender.try_as<MUX::Controls::TabViewItem>();
        if (!tabViewItem || !tabViewItem.CapturePointer(e.Pointer()))
        {
            return;
        }

        _tabItemMiddleClickExited = false;

        _tabItemMiddleClickPointerEntered = tabViewItem.PointerEntered(winrt::auto_revoke, [this](auto&&, auto&& e) {
            _tabItemMiddleClickExited = false;
            e.Handled(true);
        });
        _tabItemMiddleClickPointerExited = tabViewItem.PointerExited(winrt::auto_revoke, [this](auto&&, auto&& e) {
            _tabItemMiddleClickExited = true;
            e.Handled(true);
        });
        _tabItemMiddleClickPointerCaptureLost = tabViewItem.PointerCaptureLost(winrt::auto_revoke, [this](auto&& sender, auto&& e) {
            // The WinUI TabView calls CapturePointer() internally and it's not reference counted,
            // so when it calls ReleasePointerCapture() in its PointerReleased handler,
            // we get a PointerCaptureLost before we receive the PointerReleased event.
            // This makes typical handling of PointerReleased events on our side difficult.
            // Well, whatever, now we just hook PointerCaptureLost because we know WinUI will trigger it.

            _tabItemMiddleClickPointerEntered.revoke();
            _tabItemMiddleClickPointerExited.revoke();
            _tabItemMiddleClickPointerCaptureLost.revoke();

            if (!_tabItemMiddleClickExited && !e.GetCurrentPoint(nullptr).Properties().IsMiddleButtonPressed())
            {
                _OnTabPointerReleasedCloseTab(std::move(sender));
            }

            e.Handled(true);
        });
        e.Handled(true);
    }

    safe_void_coroutine TerminalPage::_OnTabPointerReleasedCloseTab(IInspectable sender)
    {
        // WinUI asynchronously updates its tab view items, so it may happen that we're given a
        // `TabViewItem` that still contains a `Tab` which has actually already been removed.
        // First we must yield once, to flush out whatever TabView is currently doing.
        const auto weak = get_weak();
        co_await wil::resume_foreground(Dispatcher());
        const auto strong = weak.get();
        if (!strong)
        {
            co_return;
        }

        const auto tab = _GetTabByTabViewItem(sender);
        if (!tab)
        {
            co_return;
        }

        // `tab.Shutdown()` in `_RemoveTab()` sets the content to null = This checks if the tab is closed.
        // A pinned tab has no close button, and this is a shortcut for that.
        if (tab.Content() && !tab.IsPinned())
        {
            ::TerminalApp::ActivityCause::Scope scope{ { .cause = L"middleClick" } };
            _HandleCloseTabRequested(tab);
        }
    }

    // For WindowEmperor, which then saves all windows before long. A crash doesn't wait for the
    // next time it does so anyway.
    void TerminalPage::_layoutChanged() noexcept
    try
    {
        if (const auto logic = AppLogic::Current())
        {
            logic->LayoutChanged.raise(nullptr, nullptr);
        }
    }
    CATCH_LOG()

    void TerminalPage::_UpdatedSelectedTab(const winrt::TerminalApp::Tab& tab)
    {
        _settingsInFront = tab && tab == _settingsTab ? ::TerminalApp::CrashRecovery::SettingsInFront() : nullptr;

        // The line under the tab a question is about is only for one that isn't open.
        const auto outside = wil::scope_exit([&]() { _outsideDrawn(); });

        // Unfocus all the tabs.
        for (const auto& tab : _tabs)
        {
            tab.Focus(FocusState::Unfocused);
        }

        try
        {
            _tabContent.Children().Clear();
            _tabContent.Children().Append(tab.Content());

            // GH#7409: If the tab switcher is open, then we _don't_ want to
            // automatically focus the new tab here. The tab switcher wants
            // to be able to "preview" the selected tab as the user tabs
            // through the menu, but if we toss the focus to the control
            // here, then the user won't be able to navigate the ATS any
            // longer.
            //
            // When the tab switcher is eventually dismissed, the focus will
            // get tossed back to the focused terminal control, so we don't
            // need to worry about focus getting lost.
            const auto p = CommandPaletteElement();
            if (!p || p.Visibility() != Visibility::Visible)
            {
                tab.Focus(FocusState::Programmatic);
                _UpdateMRUTab(tab);
                _updateAllTabCloseButtons();
            }

            tab.TabViewItem().StartBringIntoView();

            // Raise an event that our title changed
            TitleChanged.raise(*this, nullptr);
            _UpdateTitlebarStripTitle();

            _updateThemeColors();

            auto tabImpl = _GetTabImpl(tab);
            if (tabImpl)
            {
                auto profile = tabImpl->GetFocusedProfile();
                _UpdateBackground(profile);
            }

            _adjustProcessPriorityThrottled->Run();
        }
        CATCH_LOG();
    }

    void TerminalPage::_UpdateBackground(const winrt::Microsoft::Terminal::Settings::Model::Profile& profile)
    {
        if (profile && _currentWindowSettings().UseBackgroundImageForWindow())
        {
            _SetBackgroundImage(profile.DefaultAppearance());
        }
    }

    // Method Description:
    // - Responds to the TabView control's Selection Changed event (to move a
    //      new terminal control into focus) when not in in the middle of a tab rearrangement.
    // Arguments:
    // - sender: the control that originated this event
    // - eventArgs: the event's constituent arguments
    void TerminalPage::_OnTabSelectionChanged(const IInspectable& sender, const WUX::Controls::SelectionChangedEventArgs& /*eventArgs*/)
    {
        // The selected tab is shown even in a collapsed group.
        _UpdateTabGroups();

        if (!_rearranging && !_removing)
        {
            auto tabView = sender.as<MUX::Controls::TabView>();
            auto selectedIndex = tabView.SelectedIndex();
            if (selectedIndex >= 0 && selectedIndex < gsl::narrow_cast<int32_t>(_tabs.Size()))
            {
                const auto tab{ _tabs.GetAt(selectedIndex) };
                _UpdatedSelectedTab(tab);
            }
        }
    }

    // Method Description:
    // - Updates all tabs with their current index in _tabs.
    // Arguments:
    // - <none>
    // Return Value:
    // - <none>
    void TerminalPage::_UpdateTabIndices()
    {
        const auto size = _tabs.Size();
        const auto pinned = _PinnedTabCount();
        for (uint32_t i = 0; i < size; ++i)
        {
            auto tab{ _tabs.GetAt(i) };
            auto tabImpl{ winrt::get_self<Tab>(tab) };
            tabImpl->UpdateTabViewIndex(i, size, pinned);
        }
        _UpdateTabGroups();
    }

    uint32_t TerminalPage::_PinnedTabCount() const
    {
        uint32_t count = 0;
        for (const auto& tab : _tabs)
        {
            count += tab.IsPinned() ? 1 : 0;
        }
        return count;
    }

    // Method Description:
    // - The nearest place to `index` where the given tab may be. Pinned tabs come
    //   first, and stay among themselves.
    uint32_t TerminalPage::_ClampTabIndex(const winrt::TerminalApp::Tab& tab, const int32_t index) const
    {
        const auto pinned = gsl::narrow_cast<int32_t>(_PinnedTabCount());
        const auto first = tab.IsPinned() ? 0 : pinned;
        const auto last = (tab.IsPinned() ? pinned : gsl::narrow_cast<int32_t>(_tabs.Size())) - 1;
        return gsl::narrow_cast<uint32_t>(std::clamp(index, first, std::max(first, last)));
    }

    // Method Description:
    // - Bumps the tab in its in-order index up to the top of the mru list.
    // Arguments:
    // - tab: tab to bump.
    // Return Value:
    // - <none>
    void TerminalPage::_UpdateMRUTab(const winrt::TerminalApp::Tab& tab)
    {
        uint32_t mruIndex;
        if (_mruTabs.IndexOf(tab, mruIndex))
        {
            if (mruIndex > 0)
            {
                _mruTabs.RemoveAt(mruIndex);
                _mruTabs.InsertAt(0, tab);
            }
        }
    }

    // Method Description:
    // - Moves the tab to another index in the tabs row (if required).
    // Arguments:
    // - currentTabIndex: the current index of the tab to move
    // - suggestedNewTabIndex: the new index of the tab, might get clamped to fit into the tabs row boundaries,
    //   and to keep pinned tabs together
    // Return Value:
    // - <none>
    void TerminalPage::_TryMoveTab(const uint32_t currentTabIndex,
                                   const int32_t suggestedNewTabIndex)
    {
        auto tab = _tabs.GetAt(currentTabIndex);
        const auto newTabIndex = _ClampTabIndex(tab, suggestedNewTabIndex);
        if (currentTabIndex != newTabIndex)
        {
            auto tabViewItem = tab.TabViewItem();
            _tabs.RemoveAt(currentTabIndex);
            _tabs.InsertAt(newTabIndex, tab);
            _UpdateTabIndices();

            _tabView.TabItems().RemoveAt(currentTabIndex);
            _tabView.TabItems().InsertAt(newTabIndex, tabViewItem);
            _tabView.SelectedItem(tabViewItem);
            _SettleTabGroup(newTabIndex);

            if (auto autoPeer = Automation::Peers::FrameworkElementAutomationPeer::FromElement(*this))
            {
                const auto tabTitle = tab.Title();
                autoPeer.RaiseNotificationEvent(Automation::Peers::AutomationNotificationKind::ActionCompleted,
                                                Automation::Peers::AutomationNotificationProcessing::ImportantMostRecent,
                                                RS_fmt(L"TerminalPage_TabMovedAnnouncement_Direction", tabTitle, newTabIndex + 1),
                                                L"TerminalPageMoveTabWithDirection" /* unique name for this notification category */);
            }
        }
    }

    void TerminalPage::_TabDragStarted(const IInspectable& /*sender*/,
                                       const IInspectable& /*eventArgs*/)
    {
        _rearranging = true;
        _rearrangeFrom = std::nullopt;
        _rearrangeTo = std::nullopt;
    }

    void TerminalPage::_TabDragCompleted(const IInspectable& /*sender*/,
                                         const IInspectable& /*eventArgs*/)
    {
        auto& from{ _rearrangeFrom };
        auto& to{ _rearrangeTo };

        if (from.has_value() && to.has_value() && to != from)
        {
            try
            {
                auto& tabs{ _tabs };
                auto tab = tabs.GetAt(from.value());
                tabs.RemoveAt(from.value());
                // Dropped among the pinned tabs without being one, or the other
                // way around: go to the nearest place that is right.
                tabs.InsertAt(to.value(), tab);
                if (const auto allowed = gsl::narrow_cast<int>(_ClampTabIndex(tab, to.value())); allowed != to.value())
                {
                    tabs.RemoveAt(to.value());
                    tabs.InsertAt(allowed, tab);

                    // This is not the user's doing anymore.
                    const auto items = _tabView.TabItems();
                    const auto item = tab.TabViewItem();
                    const auto dropped = to.value();
                    _rearranging = false;
                    items.RemoveAt(dropped);
                    items.InsertAt(allowed, item);
                    to = allowed;
                }
                _rearranging = false;
                _SettleTabGroup(to.value());
                // A collapsed group came along, so it may be elsewhere by now.
                to = gsl::narrow_cast<int>(_GetTabIndex(tab).value_or(to.value()));
                _UpdateTabIndices();
            }
            CATCH_LOG();
        }

        _rearranging = false;

        if (to.has_value() &&
            *to < gsl::narrow_cast<int32_t>(TabRow().TabView().TabItems().Size()))
        {
            // Selecting the dropped tab
            TabRow().TabView().SelectedIndex(to.value());
        }

        from = std::nullopt;
        to = std::nullopt;
    }

    void TerminalPage::_DismissTabContextMenus()
    {
        for (const auto& tab : _tabs)
        {
            if (tab.TabViewItem().ContextFlyout())
            {
                tab.TabViewItem().ContextFlyout().Hide();
            }
        }
    }

    void TerminalPage::_FocusCurrentTab(const bool focusAlways)
    {
        // We don't want to set focus on the tab if fly-out is open as it will
        // be closed TODO GH#5400: consider checking we are not in the opening
        // state, by hooking both Opening and Open events
        if (focusAlways || !_newTabButton.Flyout().IsOpen())
        {
            // Return focus to the active control
            if (auto tab{ _GetFocusedTab() })
            {
                tab.Focus(FocusState::Programmatic);
                _UpdateMRUTab(tab);
                _updateAllTabCloseButtons();
            }
        }
    }

    bool TerminalPage::_HasMultipleTabs() const
    {
        return _tabs.Size() > 1;
    }

    // Method Description:
    // - How many tabs are worth warning about losing - which is every tab except
    //   the Settings tab.
    // - Settings holds no session and no scrollback. Closing it loses nothing,
    //   so a window showing one terminal and the settings page should be as
    //   quiet to close as a window showing one terminal, and a threshold of 3
    //   should mean three terminals rather than two and a settings page.
    uint32_t TerminalPage::_TabCountWorthWarningAbout() const
    {
        auto count{ _tabs.Size() };
        if (_settingsTab && count > 0)
        {
            --count;
        }
        return count;
    }

    // Method Description:
    // - Attempts to find and focus the given tab in this window.
    // Arguments:
    // - tab: The tab to focus.
    // Return Value:
    // - true if the tab was found and focused, false otherwise.
    bool TerminalPage::FocusTab(const winrt::TerminalApp::Tab& tab)
    {
        if (const auto tabIndex{ _GetTabIndex(tab) })
        {
            _SelectTab(tabIndex.value());
            return true;
        }
        return false;
    }

    // Method Description:
    // - Whether this window is active, with the given pane as the active one.
    bool TerminalPage::_IsLookingAtPane(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::IPaneContent& content) const
    {
        if (!_activated || tab != _GetFocusedTabImpl())
        {
            return false;
        }
        const auto activePane{ tab->GetActivePane() };
        return activePane && activePane->GetContent() == content;
    }

    // Method Description:
    // - A command in one of our panes ended. If it ran for at least as long as the
    //   pane's profile asks for, tells the user in the ways the profile asks for.
    void TerminalPage::_OnCommandFinished(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::CommandFinishedEventArgs& args)
    {
        // Whatever ran here is gone, also when that can't be seen from outside, as in WSL.
        auto& foreground = winrt::get_self<TerminalPaneContent>(content)->Foreground;
        foreground.Program.clear();
        foreground.Process.reset();
        foreground.NextLook = std::chrono::steady_clock::time_point{};
        _lookForAgents->Run();

        const auto profile{ content.GetProfile() };
        if (!profile)
        {
            return;
        }

        const auto when{ profile.NotifyOnCommandFinish() };
        if (when == CommandFinishNotification::Never ||
            args.Duration() < std::chrono::seconds{ std::max(1, profile.NotifyOnCommandFinishAfter()) } ||
            (when == CommandFinishNotification::Unfocused && _IsLookingAtPane(tab, content)))
        {
            return;
        }

        const auto action{ profile.NotifyOnCommandFinishAction() };
        if (WI_IsFlagSet(action, CommandFinishAction::Tab))
        {
            tab->ShowBellIndicator(true);
            if (tab == _GetFocusedTabImpl())
            {
                // Selecting the tab clears the mark. This one is selected already.
                tab->ActivateBellIndicatorTimer();
            }
        }
        if (WI_IsFlagSet(action, CommandFinishAction::Taskbar))
        {
            RaiseVisualBell.raise(nullptr, nullptr);
        }
        if (WI_IsFlagSet(action, CommandFinishAction::Notification))
        {
            const auto exitCode{ args.ExitCode() };
            const auto code{ exitCode ? exitCode.Value() : 0u };
            const winrt::hstring title{ code == 0            ? RS_(L"CommandFinished_Title") :
                                        code == UINT32_MAX ? RS_(L"CommandFinished_FailedTitle") :
                                                               winrt::hstring{ RS_fmt(L"CommandFinished_FailedWithCodeTitle", code) } };

            const auto duration{ ::TerminalApp::CommandFinish::FormatDuration(std::chrono::duration_cast<std::chrono::seconds>(args.Duration())) };
            const auto command{ ::TerminalApp::CommandFinish::Shorten(args.Command()) };
            const winrt::hstring body{ command.empty() ? RS_fmt(L"CommandFinished_BodyNoCommand", duration) :
                                                         RS_fmt(L"CommandFinished_Body", command, duration) };
            _SendDesktopNotification(title, body, tab, content, true);
        }
    }

    // Method Description:
    // - Text the user wants to know about appeared in one of our panes. Tells them
    //   in the ways the pane's profile asks for, unless they are looking at it.
    void TerminalPage::_OnTextMatched(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::TextMatchedEventArgs& args)
    {
        const auto profile{ content.GetProfile() };
        if (!profile || _IsLookingAtPane(tab, content))
        {
            return;
        }

        const auto action{ profile.WatchForAction() };
        if (WI_IsFlagSet(action, CommandFinishAction::Tab))
        {
            tab->AddTextMatches(args.Count());
        }
        if (WI_IsFlagSet(action, CommandFinishAction::Taskbar))
        {
            RaiseVisualBell.raise(nullptr, nullptr);
        }
        if (WI_IsFlagSet(action, CommandFinishAction::Notification))
        {
            const winrt::hstring title{ RS_fmt(L"TextMatched_Title", ::TerminalApp::CommandFinish::Shorten(args.Text(), 60)) };
            const auto line{ ::TerminalApp::CommandFinish::Shorten(args.Line()) };
            const winrt::hstring body{ args.Count() > 1 ? RS_fmt(L"TextMatched_BodyMore", line, args.Count() - 1) : line };
            _SendDesktopNotification(title, body, tab, content, true, [weakControl{ winrt::make_weak(content.GetTermControl()) }, args]() {
                if (const auto control{ weakControl.get() })
                {
                    control.GoToMatch(args);
                }
            });
        }
    }

    // Method Description:
    // - Sends a desktop toast notification with the given title and body.
    //   When the toast is activated (clicked), the window is summoned and
    //   the originating tab is focused.
    // Arguments:
    // - tabTitle: The title to display in the notification.
    // - body: The body text. If empty, a standard tab-activity message is built.
    // - tab: The tab to switch to when the toast is activated.
    // - evenWhenFocused: send it although the user is looking at the pane.
    void TerminalPage::_SendDesktopNotification(const winrt::hstring& tabTitle, const winrt::hstring& body, const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::IPaneContent& content, const bool evenWhenFocused, std::function<void()> onActivated)
    {
        // Don't send a notification if the window is focused and the requesting
        // pane is the active pane. The user is already looking at it - unless
        // the pane's profile sets compatibility.notifyWhenFocused, for a pane
        // hosting something that has views of its own (a multiplexer) and
        // means its notifications for panes the window cannot show.
        const auto terminalContent{ content.try_as<winrt::TerminalApp::TerminalPaneContent>() };
        const auto profile{ terminalContent ? terminalContent.GetProfile() : nullptr };
        const auto notifyWhenFocused{ evenWhenFocused || (profile && profile.NotifyWhenFocused()) };
        if (!notifyWhenFocused && _IsLookingAtPane(tab, content))
        {
            return;
        }

        // Build the notification message.
        // If a custom body is provided (e.g. from OSC 777), use the title/body directly.
        // Otherwise, build the standard tab-activity notification message.
        winrt::hstring notificationTitle;
        winrt::hstring message;
        if (!body.empty())
        {
            notificationTitle = tabTitle;
            message = body;
        }
        else
        {
            // Use the window name if available for context; otherwise just use the tab title.
            // Use the raw WindowName (not WindowNameForDisplay) so we don't include
            // the "<unnamed window>" placeholder in the notification body.
            const auto windowName = _WindowProperties ? _WindowProperties.WindowName() : winrt::hstring{};
            if (!windowName.empty())
            {
                message = RS_fmt(L"NotificationMessage_TabActivityInWindow", std::wstring_view{ tabTitle }, std::wstring_view{ windowName });
            }
            else
            {
                message = RS_fmt(L"NotificationMessage_TabActivity", std::wstring_view{ tabTitle });
            }
            notificationTitle = CascadiaSettings::ApplicationDisplayName();
        }

        // Use the Tab object's identity hash as a stable toast tag.
        // This survives tab reordering and cross-window moves.
        const auto tabHash = std::hash<winrt::Windows::Foundation::IUnknown>{}(*tab);
#ifdef _WIN64
        const hstring tabTag{ fmt::format(FMT_COMPILE(L"wt-tab-{:016x}"), tabHash) };
#else
        const hstring tabTag{ fmt::format(FMT_COMPILE(L"wt-tab-{:08x}"), tabHash) };
#endif

        const implementation::DesktopNotificationArgs args{
            .Title = notificationTitle,
            .Message = message,
            .Tag = tabTag
        };

        implementation::DesktopNotification::SendNotification(args, [weakThis{ get_weak() }, weakTab{ tab->get_weak() }, weakContent{ winrt::make_weak(content) }, onActivated = std::move(onActivated)]() {
            if (const auto page{ weakThis.get() })
            {
                // The toast Activated callback runs on a background thread.
                // Marshal to the UI thread for tab focus and window summon.
                page->Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weakPage{ page->get_weak() }, weakTab, weakContent, onActivated]() {
                    if (const auto p{ weakPage.get() })
                    {
                        if (const auto t{ weakTab.get() })
                        {
                            // Try to find and focus the tab in this window first.
                            if (const auto tabIndex{ p->_GetTabIndex(*t) })
                            {
                                p->SummonWindowRequested.raise(nullptr, nullptr);
                                p->_SelectTab(tabIndex.value());

                                // Focus the specific pane that raised the notification.
                                if (const auto paneContent{ weakContent.get() })
                                {
                                    const auto rootPane = t->GetRootPane();
                                    rootPane->WalkTree([&](const auto& pane) {
                                        if (pane->GetContent() == paneContent)
                                        {
                                            rootPane->FocusPane(pane);
                                        }
                                    });
                                }
                                if (onActivated)
                                {
                                    onActivated();
                                }
                            }
                            else
                            {
                                // The tab may have moved to another window.
                                // Raise FocusTabRequested so the emperor can
                                // search all windows for it.
                                p->FocusTabRequested.raise(nullptr, *t);
                            }
                        }
                        else
                        {
                            // Tab was closed. Just summon this window.
                            p->SummonWindowRequested.raise(nullptr, nullptr);
                        }
                    }
                });
            }
        });
    }
}
