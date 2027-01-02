// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <ThrottledFunc.h>

#include "TerminalPage.g.h"
#include "Tab.h"
#include "AppKeyBindings.h"
#include "AppCommandlineArgs.h"
#include "HyperlinkPreviewService.h"
#include "RenameWindowRequestedArgs.g.h"
#include "OpenWindowRequestedArgs.g.h"
#include "SummonWindowByIdRequestedArgs.g.h"
#include "RequestMoveContentArgs.g.h"
#include "LaunchPositionRequest.g.h"
#include "WindowListEntry.g.h"
#include "SettingsRequest.g.h"
#include "WindowListRequest.g.h"
#include "Toast.h"
#include "JumplistIconCache.h"
#include "OutsidePanel.h"
#include "ActivityRecord.h"

#include "WindowsPackageManagerFactory.h"

#define DECLARE_ACTION_HANDLER(action) void _Handle##action(const IInspectable& sender, const Microsoft::Terminal::Settings::Model::ActionEventArgs& args);

namespace TerminalAppLocalTests
{
    class TabTests;
    class SettingsTests;
}

namespace Mullion::Agents
{
    struct Agent;
}

// Only named by reference here; the definition is in SlotPromotion.h, which
// TerminalPage.SlotPromotion.cpp includes.
namespace TerminalApp::SlotPromotion
{
    struct StagedBuild;
}

// Likewise: defined in PaneSessionCapture.h, which
// TerminalPage.SessionResume.cpp includes.
namespace TerminalApp::SessionResume
{
    struct PaneProbe;
    struct CaptureOutput;
}

namespace Microsoft::Terminal::Core
{
    class ControlKeyStates;
}

namespace winrt::Microsoft::Terminal::Settings
{
    struct TerminalSettingsCreateResult;
}

namespace winrt::TerminalApp::implementation
{
    struct TerminalPaneContent;
    struct BrowserPaneContent;

    struct TerminalSettingsCache;
    struct TmuxControl;

    inline constexpr uint32_t DefaultRowsToScroll{ 3 };

    // Vertical tab strip geometry, for TabPosition::Left and ::Right.
    //
    // The clamp is what Edge and VS Code settled on: under ~100px a tab title is
    // down to a couple of characters and the strip is worse than useless, and
    // past ~400px it eats a serious fraction of the terminal on a 1080p display.
    inline constexpr double TabStripDefaultWidth{ 200.0 };
    inline constexpr double TabStripMinWidth{ 100.0 };
    inline constexpr double TabStripMaxWidth{ 400.0 };
    inline constexpr double TabStripSplitterWidth{ 4.0 };

    enum StartupState : int
    {
        NotInitialized = 0,
        InStartup = 1,
        Initialized = 2
    };

    enum ScrollDirection : int
    {
        ScrollUp = 0,
        ScrollDown = 1
    };

    enum class ConfirmCloseDialogKind
    {
        Pane,
        Tab,
        MultiplePanes,
        MultipleTabs,
        Window,
        CloseAll
    };

    struct RenameWindowRequestedArgs : RenameWindowRequestedArgsT<RenameWindowRequestedArgs>
    {
        WINRT_PROPERTY(winrt::hstring, ProposedName);

    public:
        RenameWindowRequestedArgs(const winrt::hstring& name) :
            _ProposedName{ name } {};
    };

    struct OpenWindowRequestedArgs : OpenWindowRequestedArgsT<OpenWindowRequestedArgs>
    {
        WINRT_PROPERTY(winrt::hstring, Name);

    public:
        OpenWindowRequestedArgs(const winrt::hstring& name) :
            _Name{ name } {};
    };

    struct SummonWindowByIdRequestedArgs : SummonWindowByIdRequestedArgsT<SummonWindowByIdRequestedArgs>
    {
        WINRT_PROPERTY(uint64_t, WindowId);

    public:
        SummonWindowByIdRequestedArgs(uint64_t id) :
            _WindowId{ id } {};
    };

    class PoppedOutPaneContent;

    struct RequestMoveContentArgs : RequestMoveContentArgsT<RequestMoveContentArgs>
    {
        WINRT_PROPERTY(winrt::hstring, Window);
        WINRT_PROPERTY(winrt::hstring, Content);
        WINRT_PROPERTY(uint32_t, TabIndex);
        WINRT_PROPERTY(Windows::Foundation::IReference<Windows::Foundation::Point>, WindowPosition);
        WINRT_PROPERTY(bool, PoppedOut, false);

    public:
        RequestMoveContentArgs(const winrt::hstring window, const winrt::hstring content, uint32_t tabIndex) :
            _Window{ window },
            _Content{ content },
            _TabIndex{ tabIndex } {};
    };

    struct LaunchPositionRequest : LaunchPositionRequestT<LaunchPositionRequest>
    {
        LaunchPositionRequest() = default;

        til::property<winrt::Microsoft::Terminal::Settings::Model::LaunchPosition> Position;
    };

    struct WindowListEntry : WindowListEntryT<WindowListEntry>
    {
        WindowListEntry() = default;

        til::property<uint64_t> Id;
        til::property<winrt::hstring> Name;
    };

    struct SettingsRequest : SettingsRequestT<SettingsRequest>
    {
        SettingsRequest(const winrt::hstring& page, const winrt::hstring& argument, const int32_t index, const uint64_t window) :
            _Page{ page },
            _Argument{ argument },
            _Index{ index },
            _Window{ window } {}

        WINRT_PROPERTY(bool, Handled, false);

    public:
        winrt::hstring Page() const noexcept { return _Page; }
        winrt::hstring Argument() const noexcept { return _Argument; }
        int32_t Index() const noexcept { return _Index; }
        uint64_t Window() const noexcept { return _Window; }

    private:
        winrt::hstring _Page;
        winrt::hstring _Argument;
        int32_t _Index;
        uint64_t _Window;
    };

    struct WindowListRequest : WindowListRequestT<WindowListRequest>
    {
        WindowListRequest() :
            _Entries{ winrt::single_threaded_vector<winrt::TerminalApp::WindowListEntry>() } {}

        winrt::Windows::Foundation::Collections::IVector<winrt::TerminalApp::WindowListEntry> Entries() const { return _Entries; }

    private:
        winrt::Windows::Foundation::Collections::IVector<winrt::TerminalApp::WindowListEntry> _Entries;
    };

    struct WinGetSearchParams
    {
        winrt::Microsoft::Management::Deployment::PackageMatchField Field;
        winrt::Microsoft::Management::Deployment::PackageFieldMatchOption MatchOption;
    };

    struct TerminalPage : TerminalPageT<TerminalPage>
    {
    public:
        TerminalPage(TerminalApp::WindowProperties properties, const TerminalApp::ContentManager& manager);

        // This implements shobjidl's IInitializeWithWindow, but due to a XAML Compiler bug we cannot
        // put it in our inheritance graph. https://github.com/microsoft/microsoft-ui-xaml/issues/3331
        STDMETHODIMP Initialize(HWND hwnd);

        void SetSettings(Microsoft::Terminal::Settings::Model::CascadiaSettings settings, bool needRefreshUI);

        void Create();
        Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();

        bool ShouldImmediatelyHandoffToElevated(const Microsoft::Terminal::Settings::Model::CascadiaSettings& settings) const;
        void HandoffToElevated(const Microsoft::Terminal::Settings::Model::CascadiaSettings& settings);

        hstring Title();

        void TitlebarClicked();
        void WindowVisibilityChanged(const bool showOrHide);

        float CalcSnappedDimension(const bool widthOrHeight, const float dimension) const;

        winrt::hstring ApplicationDisplayName();
        winrt::hstring ApplicationVersion();

        CommandPalette LoadCommandPalette();
        SuggestionsControl LoadSuggestionsUI();

        safe_void_coroutine RequestQuit();
        safe_void_coroutine CloseWindow();
        winrt::Microsoft::Terminal::Settings::Model::WindowLayout GetWindowLayout();
        void PersistState();
        std::vector<IPaneContent> Panes() const;

        // Promoting a staged build into the Dev slot. See
        // TerminalPage.SlotPromotion.cpp. Public because TerminalWindow calls it
        // when AppLogic notices the staged build change.
        void RefreshPendingPromotion();

        // Working out what each pane is running so the persisted layout can
        // bring it back. See TerminalPage.SessionResume.cpp. Both are called
        // from WindowEmperor and must run on the UI thread; the first hands
        // the expensive part off to a background thread, the second cannot
        // because it runs once the message pump has already stopped.
        safe_void_coroutine RefreshResumeCommands();
        void CaptureResumeCommandsNow(uint32_t timeoutMs);

        // The control pipe. See TerminalPage.ControlPipe.cpp; UI thread only.
        Windows::Foundation::Collections::IVector<TerminalApp::ControlPipePaneInfo> ControlPipeListPanes(hstring containing);
        TerminalApp::ControlPipeInspection ControlPipeInspect(uint32_t tabIndex, uint32_t paneId, hstring action, hstring requireContains, bool writes);
        TerminalApp::ControlPipeRunning ControlPipeWouldEnd(uint32_t tabIndex, uint32_t paneId, hstring action);
        TerminalApp::ControlPipeCaptureResult ControlPipeCapturePane(uint32_t tabIndex, uint32_t paneId, int32_t lines);
        TerminalApp::ControlPipeStatus ControlPipeSendInput(uint32_t tabIndex, uint32_t paneId, hstring text, hstring requireContains);
        TerminalApp::ControlPipeStatus ControlPipeFocusPane(uint32_t tabIndex, uint32_t paneId);
        TerminalApp::ControlPipeActionResult ControlPipeRunAction(uint32_t tabIndex, uint32_t paneId, hstring action, hstring requireContains, hstring caller, hstring reason, Microsoft::Terminal::Settings::Model::OutsideOrigin origin);
        TerminalApp::ControlPipeStatus ControlPipeHoverCell(uint32_t tabIndex, uint32_t paneId, int32_t row, int32_t column, hstring requireContains, hstring caller, hstring reason, Microsoft::Terminal::Settings::Model::OutsideOrigin origin);
        TerminalApp::ControlPipeStatus ControlPipeEndHover(uint32_t tabIndex, uint32_t paneId, hstring requireContains);
        TerminalApp::ControlPipeHoverResult ControlPipeReadHover(uint32_t tabIndex, uint32_t paneId);
        void ControlPipeCallRecorded(const TerminalApp::ControlPipeCall& call);

        // Asking before a program outside does something. See
        // TerminalPage.OutsideControl.cpp; UI thread only.
        void OutsideControlChanged(bool asks, bool leads);
        void OutsideControlNotify();
        bool OutsideControlGoToTab(uint64_t id);
        bool HasOutsideTab(uint64_t id) const;

        // A mullion:// link. See TerminalPage.Links.cpp
        safe_void_coroutine OpenLink(winrt::hstring text);

        // The page of a small window made for one pane. See TerminalPage.PopOut.cpp
        void PoppedOut(const bool poppedOut) noexcept { _poppedOut = poppedOut; }
        bool PoppedOut() const noexcept { return _poppedOut; }
        bool PutPaneBack(PoppedOutPaneContent& place, bool show);
        void ClosePoppedOutPane(const winrt::TerminalApp::TerminalPaneContent& program);

        void ToggleFocusMode();
        void ToggleFullscreen();
        void ToggleAlwaysOnTop();
        bool FocusMode() const;
        bool Fullscreen() const;
        bool AlwaysOnTop() const;
        bool ShowTabsFullscreen() const;
        void SetShowTabsFullscreen(bool newShowTabsFullscreen);
        void SetFullscreen(bool);
        void SetFocusMode(const bool inFocusMode);
        void Maximized(bool newMaximized);
        void RequestSetMaximized(bool newMaximized);

        void SetStartupActions(std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs> actions);
        // Where those actions came from, for the activity log's paneOpen rows:
        // "restore", "commandline", "startupActions", "moveContent". Not in
        // the IDL; TerminalWindow calls it on the implementation.
        void SetStartupOrigin(std::wstring origin, std::wstring detail);
        void SetStartupConnection(winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection connection);

        static std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs> ConvertExecuteCommandlineToActions(const Microsoft::Terminal::Settings::Model::ExecuteCommandlineArgs& args);

        winrt::TerminalApp::IDialogPresenter DialogPresenter() const;
        void DialogPresenter(winrt::TerminalApp::IDialogPresenter dialogPresenter);

        winrt::TerminalApp::TaskbarState TaskbarState() const;
        uint32_t ProgramsWaiting() const;
        bool FocusWaitingProgram();
        hstring TaskbarOverlayIconPath();

        void IdentifyWindow();
        void ActionSaved(winrt::hstring input, winrt::hstring name, winrt::hstring keyChord);
        void ActionSaveFailed(winrt::hstring message);
        void ShowTerminalWorkingDirectory();

        safe_void_coroutine ProcessStartupActions(std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs> actions,
                                                  const winrt::hstring cwd = winrt::hstring{},
                                                  const winrt::hstring env = winrt::hstring{});
        safe_void_coroutine CreateTabFromConnection(winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection connection);

        TerminalApp::WindowProperties WindowProperties() const noexcept { return _WindowProperties; };

        bool CanDragDrop() const noexcept;
        bool IsRunningElevated() const noexcept;
        void WindowMoved();

        void OpenSettingsUI();
        void OpenSettingsUITab();
        void ShowSettings(const winrt::hstring& page, const winrt::hstring& argument, int32_t index);
        void SettingsEnded();
        safe_void_coroutine OutsideTest();
        void _OpenSettingsAt(const winrt::hstring& page, const winrt::hstring& argument, int32_t index = -1);
        bool _OpenSettingsApart(const winrt::hstring& page, const winrt::hstring& argument, int32_t index);
        void _NavigateSettings(const winrt::hstring& page, const winrt::hstring& argument, int32_t index);
        static bool _worksInSettings(const Microsoft::Terminal::Settings::Model::Command& command);
        safe_void_coroutine _OpenSettingsDialog();
        void WindowActivated(const bool activated);
        bool FocusTab(const winrt::TerminalApp::Tab& tab);

        bool OnDirectKeyEvent(const uint32_t vkey, const uint8_t scanCode, const bool extended, const bool down);

        void AttachContent(Windows::Foundation::Collections::IVector<Microsoft::Terminal::Settings::Model::ActionAndArgs> args, uint32_t tabIndex);
        void SendContentToOther(winrt::TerminalApp::RequestReceiveContentArgs args);

        uint32_t NumberOfTabs() const;

        til::property_changed_event PropertyChanged;

        // -------------------------------- WinRT Events ---------------------------------
        til::typed_event<IInspectable, IInspectable> TitleChanged;
        til::typed_event<IInspectable, IInspectable> CloseWindowRequested;
        til::typed_event<IInspectable, winrt::Windows::UI::Xaml::UIElement> SetTitleBarContent;
        til::typed_event<IInspectable, IInspectable> FocusModeChanged;
        til::typed_event<IInspectable, IInspectable> FullscreenChanged;
        til::typed_event<IInspectable, IInspectable> ChangeMaximizeRequested;
        til::typed_event<IInspectable, IInspectable> AlwaysOnTopChanged;
        til::typed_event<IInspectable, IInspectable> RaiseVisualBell;
        til::typed_event<IInspectable, IInspectable> SetTaskbarProgress;
        til::typed_event<IInspectable, IInspectable> Initialized;
        til::typed_event<IInspectable, IInspectable> IdentifyWindowsRequested;
        til::typed_event<IInspectable, winrt::TerminalApp::RenameWindowRequestedArgs> RenameWindowRequested;
        til::typed_event<IInspectable, IInspectable> SummonWindowRequested;
        til::typed_event<IInspectable, winrt::TerminalApp::SummonWindowByIdRequestedArgs> SummonWindowByIdRequested;
        til::typed_event<IInspectable, winrt::TerminalApp::Tab> FocusTabRequested;
        til::typed_event<IInspectable, winrt::Microsoft::Terminal::Control::WindowSizeChangedEventArgs> WindowSizeChanged;

        til::typed_event<IInspectable, IInspectable> OpenSystemMenu;
        til::typed_event<IInspectable, IInspectable> QuitRequested;
        til::typed_event<IInspectable, winrt::Microsoft::Terminal::Control::ShowWindowArgs> ShowWindowChanged;
        til::typed_event<Windows::Foundation::IInspectable, Windows::Foundation::Collections::IVectorView<winrt::Microsoft::Terminal::Settings::Model::SettingsLoadWarnings>> ShowLoadWarningsDialog;

        til::typed_event<Windows::Foundation::IInspectable, winrt::TerminalApp::RequestMoveContentArgs> RequestMoveContent;
        til::typed_event<Windows::Foundation::IInspectable, winrt::TerminalApp::RequestReceiveContentArgs> RequestReceiveContent;

        til::typed_event<IInspectable, winrt::TerminalApp::LaunchPositionRequest> RequestLaunchPosition;
        til::typed_event<IInspectable, winrt::TerminalApp::WindowListRequest> RequestWindowList;
        til::typed_event<IInspectable, winrt::TerminalApp::OpenWindowRequestedArgs> RequestOpenWindow;
        til::typed_event<IInspectable, winrt::TerminalApp::WindowRequestedArgs> RequestNewWindow;

        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, TitlebarBrush, PropertyChanged.raise, nullptr);
        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, FrameBrush, PropertyChanged.raise, nullptr);

        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, SavedActionName, PropertyChanged.raise, L"");
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, SavedActionKeyChord, PropertyChanged.raise, L"");
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, SavedActionCommandLine, PropertyChanged.raise, L"");

    private:
        friend struct TerminalPageT<TerminalPage>; // for Xaml to bind events
        std::optional<HWND> _hostingHwnd;

        // The taskbar badge (showTabIconOnTaskbar). TaskbarOverlayIconPath is
        // asked on every title change, so the last answer is kept and only
        // recomputed when the focused tab's icon is different. The cache is
        // created on first use and dropped on a settings reload, because the
        // colour it tints glyphs in follows the theme.
        std::optional<::TerminalApp::JumplistIconCache> _taskbarIconCache;
        winrt::hstring _taskbarIconSource;
        winrt::hstring _taskbarIconPath;

        // If you add controls here, but forget to null them either here or in
        // the ctor, you're going to have a bad time. It'll mysteriously fail to
        // activate the app.
        // ALSO: If you add any UIElements as roots here, make sure they're
        // updated in App::_ApplyTheme. The roots currently is _tabRow
        // (which is a root when the tabs are in the titlebar.)
        Microsoft::UI::Xaml::Controls::TabView _tabView{ nullptr };
        TerminalApp::TabRowControl _tabRow{ nullptr };
        Windows::UI::Xaml::Controls::Grid _tabContent{ nullptr };
        Microsoft::UI::Xaml::Controls::SplitButton _newTabButton{ nullptr };

        // Which edge the tab strip is currently laid out on, and the grab handle
        // between the strip and the content when that edge is Left or Right.
        Microsoft::Terminal::Settings::Model::TabPosition _tabPosition{ Microsoft::Terminal::Settings::Model::TabPosition::Top };
        Windows::UI::Xaml::Controls::Border _tabStripSplitter{ nullptr };
        // What the root grid was last laid out for: the position asked for (not the
        // one a failure fell back to) and showTabsInTitlebar. _ApplyTabPosition only
        // rebuilds when this moves - see the note there for why that matters.
        std::optional<std::pair<Microsoft::Terminal::Settings::Model::TabPosition, bool>> _appliedTabLayout;

        // Whether the strip is currently laid out as a column. Records state
        // only - there is no longer a template to guard, since the TabView keeps
        // MUX's stock one for the life of the window.
        bool _tabViewIsVertical{ false };

        // MUX's TabListView template part, cached so the resize hook does not
        // have to walk the template on every SizeChanged. The stock template is
        // never replaced, so this stays valid for the life of the TabView and is
        // looked up exactly once.
        Windows::UI::Xaml::Controls::ListView _tabStripList{ nullptr };
        Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _tabStripSizeChangedRevoker;
        // While there is a sidebar: the page's size, which is the room its tabs have.
        Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _tabStripRoomRevoker;

        // The sidebar that holds the tab row and, beneath it, the footer taken
        // out of the TabView (the new tab button and the slot badge).
        //
        // The footer has to come out because MUX's stock TabContainerGrid is
        // four COLUMNS - header, tabs, add button, footer - and the footer's is
        // the Star one. Left where it is, it sits to the right of the tabs in a
        // 200px strip and eats the width. Rewriting those ColumnDefinitions is
        // not an option: TabView::UpdateTabWidths is compiled into MUX and holds
        // references to all four.
        //
        // _borrowedTabStripFooter is the TabView's TabStripFooter while this
        // grid holds it, and - exactly like _borrowedTabStripHeader - has to go
        // back before the grid is dropped, or the new tab button is gone from
        // every layout.
        Windows::UI::Xaml::Controls::Grid _tabStripPanel{ nullptr };
        Windows::Foundation::IInspectable _borrowedTabStripFooter{ nullptr };


        // Set while the tab row is parented to the titlebar, so the reset knows
        // to ask for it back. _currentWindowSettings().ShowTabsInTitlebar() is
        // not enough on its own: it stays true while the position is Left, when
        // the row is in the page body regardless.
        bool _tabRowInTitlebar{ false };

        // What goes in the titlebar for every position BUT Top, where the tab
        // row itself is not there to fill it: the active tab's title, and - when
        // the strip is vertical - the workspace button borrowed out of it.
        //
        // _borrowedTabStripHeader is the TabView's TabStripHeader while the
        // titlebar is holding it. A XAML element has exactly one parent, so it
        // has to be handed back before this grid is dropped or the workspace
        // button vanishes from every layout.
        Windows::UI::Xaml::Controls::Grid _titlebarStrip{ nullptr };
        Windows::UI::Xaml::Controls::TextBlock _titlebarTitle{ nullptr };
        Windows::Foundation::IInspectable _borrowedTabStripHeader{ nullptr };

        // Splitter drag state, only meaningful for Left/Right.
        bool _splitterDragging{ false };
        double _splitterDragStartX{ 0.0 };
        double _splitterDragStartWidth{ 0.0 };
        double _tabStripWidth{ TabStripDefaultWidth };
        Windows::UI::Xaml::Controls::MenuFlyout _workspaceFlyout{ nullptr };
        Windows::UI::Xaml::Controls::Button _workspaceDropdown{ nullptr };
        winrt::TerminalApp::ColorPickupFlyout _tabColorPicker{ nullptr };

        Microsoft::Terminal::Settings::Model::CascadiaSettings _settings{ nullptr };

        Windows::Foundation::Collections::IObservableVector<TerminalApp::Tab> _tabs;
        Windows::Foundation::Collections::IObservableVector<TerminalApp::Tab> _mruTabs;
        static winrt::com_ptr<Tab> _GetTabImpl(const TerminalApp::Tab& tab);
        std::shared_ptr<Pane> _controlPipeFindPane(uint32_t tabIndex, uint32_t paneId) const;
        bool _controlPipeRefuses(const Microsoft::Terminal::Settings::Model::ActionAndArgs& action, bool nested) const;
        // What an action would end: the root processes, and the tabs and panes
        // they are in.
        struct ControlPipeEnding
        {
            std::vector<unsigned long> roots;
            std::set<std::wstring> which;
        };
        void _controlPipeWouldEnd(const Microsoft::Terminal::Settings::Model::ActionAndArgs& action, uint32_t tabIndex, const std::shared_ptr<Pane>& pane, ControlPipeEnding& ending) const;
        // An action from the pipe is running. It types into one pane only, and
        // brings no window forward.
        bool _isRunningForPipe{ false };
        bool _controlPipePaneIsShown(uint32_t tabIndex, const std::shared_ptr<Pane>& pane) const;
        void _controlPipeForEachTerminalPane(const std::function<void(uint32_t, uint32_t, const winrt::guid&)>& visit);

        hstring _describePromotionCost();
        bool _armPromotionHelper(bool relaunch, const ::TerminalApp::SlotPromotion::StagedBuild& staged);
        safe_void_coroutine _PromoteSlotRequested(Windows::Foundation::IInspectable sender, Windows::Foundation::IInspectable args);
        void _ReconcileCiPollInterval();
        void _CopyBuildInfoRequested(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& args);
        void _ShowAllControlPipeCallsRequested(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& args);

        bool _resumeEnabled() const;
        std::vector<::TerminalApp::SessionResume::PaneProbe> _collectResumeProbes();
        // `probed`: sessions asked about this round; `unknown`: subset the
        // capture could not answer (WSL busy/backed off/timed out). Panes not
        // probed -- still Connecting, or Failed after Windows shutdown killed
        // child shells ahead of WM_ENDSESSION -- keep their cached command.
        // Keyed by session id; each value is the resume command and the directory to restore the pane in.
        void _applyResumeCommands(const std::map<std::wstring, std::pair<winrt::hstring, winrt::hstring>>& commands, const std::set<std::wstring>& probed, const std::set<std::wstring>& unknown);
        // For a look at some of the panes: only adds what it found.
        void _RememberResumeCommands(const ::TerminalApp::SessionResume::CaptureOutput& output);
        void _queueResumeCommand(const Microsoft::Terminal::Control::TermControl& control, const hstring& command);
        safe_void_coroutine _flushPendingResumes();
        safe_void_coroutine _runResumeCommand(Microsoft::Terminal::Control::TermControl control, hstring command);

        // Panes restored with something to re-run, collected as the layout is
        // rebuilt and acted on once as a batch -- so "ask first" can list all
        // of them in one dialog instead of one prompt per pane.
        std::vector<std::pair<Microsoft::Terminal::Control::TermControl, hstring>> _pendingResumes;
        bool _resumeFlushQueued{ false };

        // TerminalPage.TabCard.cpp
        struct TabCard;
        std::shared_ptr<TabCard> _tabCard;
        void _hookTabCard(const winrt::com_ptr<Tab>& tab);
        safe_void_coroutine _showTabCard(std::shared_ptr<TabCard> card, uint32_t generation);

        // TerminalPage.ShefrdMove.cpp
        safe_void_coroutine _moveTabsToShefrd(std::vector<winrt::TerminalApp::Tab> tabs);
        winrt::Windows::Foundation::IAsyncAction _showShefrdMessage(winrt::hstring text);
        std::atomic<bool> _movingToShefrd{ false };

        void _UpdateTabIndices();

        TerminalApp::Tab _settingsTab{ nullptr };
        // While it is the one that's open. See CrashRecovery.h.
        std::shared_ptr<void> _settingsInFront;
        // The settings page behind _settingsTab, so a deep link (the link tooltip's
        // "Matched by <rule>" line) can steer it after OpenSettingsUI has put it up.
        // Weak: the page belongs to its pane content, and the tab can be closed.
        winrt::weak_ref<winrt::Microsoft::Terminal::Settings::Editor::MainPage> _settingsUI{ nullptr };

        bool _isInFocusMode{ false };
        bool _isFullscreen{ false };
        bool _isMaximized{ false };
        bool _isAlwaysOnTop{ false };
        bool _showTabsFullscreen{ false };

        std::optional<uint32_t> _loadFromPersistedLayoutIdx{};

        bool _rearranging{ false };
        std::optional<int> _rearrangeFrom{};
        std::optional<int> _rearrangeTo{};
        bool _removing{ false };

        bool _activated{ false };
        bool _visible{ true };

        std::vector<std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs>> _previouslyClosedPanesAndTabs{};

        uint32_t _systemRowsToScroll{ DefaultRowsToScroll };

        // One for each tmux -CC that runs in here. See TmuxControl.
        std::vector<std::shared_ptr<TmuxControl>> _tmuxControls;
        void _ListenForTmux(const winrt::TerminalApp::TerminalPaneContent& content);
        std::shared_ptr<TmuxControl> _TmuxOf(const winrt::com_ptr<Tab>& tab) const;
        std::shared_ptr<TmuxControl> _TmuxOf(const winrt::TerminalApp::IPaneContent& content) const;
        bool _HeldByTmux(const winrt::com_ptr<Tab>& tab) const;
        static bool _IsPlainTerminal(const Microsoft::Terminal::Settings::Model::INewContentArgs& args);

        // use a weak reference to prevent circular dependency with AppLogic
        winrt::weak_ref<winrt::TerminalApp::IDialogPresenter> _dialogPresenter;

        winrt::com_ptr<AppKeyBindings> _bindings{ winrt::make_self<implementation::AppKeyBindings>() };
        winrt::com_ptr<ShortcutActionDispatch> _actionDispatch{ winrt::make_self<implementation::ShortcutActionDispatch>() };

        // Handed to every control this page creates, and rebuilt in place on a
        // settings reload -- the controls keep the same object, so they never
        // have to be told about it twice.
        winrt::com_ptr<HyperlinkPreviewService> _hyperlinkPreviewService{ winrt::make_self<implementation::HyperlinkPreviewService>() };
        // Set while a link preview pane has its "Pane only" switch on. Kept here as
        // well as pushed onto every control, so a control created while the switch
        // is on starts out silent too.

        winrt::Windows::UI::Xaml::Controls::Grid::LayoutUpdated_revoker _layoutUpdatedRevoker;
        StartupState _startupState{ StartupState::NotInitialized };

        std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs> _startupActions;
        winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection _startupConnection{ nullptr };

        std::shared_ptr<Toast> _windowIdToast{ nullptr };
        std::shared_ptr<Toast> _actionSavedToast{ nullptr };
        std::shared_ptr<Toast> _actionSaveFailedToast{ nullptr };
        std::shared_ptr<Toast> _windowCwdToast{ nullptr };
        std::shared_ptr<Toast> _buildInfoCopiedToast{ nullptr };

        winrt::Windows::UI::Xaml::Controls::TextBox::LayoutUpdated_revoker _renamerLayoutUpdatedRevoker;
        int _renamerLayoutCount{ 0 };
        bool _renamerPressedEnter{ false };

        TerminalApp::WindowProperties _WindowProperties{ nullptr };
        PaneResources _paneResources;

        TerminalApp::ContentManager _manager{ nullptr };

        Microsoft::Terminal::Settings::Model::WindowSettings _currentWindowSettings() const;

        std::shared_ptr<TerminalSettingsCache> _terminalSettingsCache{};

        struct StashedDragData
        {
            winrt::com_ptr<winrt::TerminalApp::implementation::Tab> draggedTab{ nullptr };
            winrt::Windows::Foundation::Point dragOffset{ 0, 0 };
        } _stashed;

        safe_void_coroutine _NewTerminalByDrop(const Windows::Foundation::IInspectable&, winrt::Windows::UI::Xaml::DragEventArgs e);

        __declspec(noinline) CommandPalette _loadCommandPaletteSlowPath();
        bool _commandPaletteIs(winrt::Windows::UI::Xaml::Visibility visibility);
        __declspec(noinline) SuggestionsControl _loadSuggestionsElementSlowPath();
        bool _suggestionsControlIs(winrt::Windows::UI::Xaml::Visibility visibility);

        winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::UI::Xaml::Controls::ContentDialogResult> _ShowDialogHelper(const std::wstring_view& name);

        void _ShowAboutDialog();
        winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::UI::Xaml::Controls::ContentDialogResult> _ShowConfirmCloseDialog(ConfirmCloseDialogKind kind);
        winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::UI::Xaml::Controls::ContentDialogResult> _ShowCloseReadOnlyDialog();
        winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::UI::Xaml::Controls::ContentDialogResult> _ShowMultiLinePasteWarningDialog();
        winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::UI::Xaml::Controls::ContentDialogResult> _ShowLargePasteWarningDialog();

        void _CreateNewTabFlyout();
        std::vector<winrt::Windows::UI::Xaml::Controls::MenuFlyoutItemBase> _CreateNewTabFlyoutItems(winrt::Windows::Foundation::Collections::IVector<Microsoft::Terminal::Settings::Model::NewTabMenuEntry> entries);
        winrt::Windows::UI::Xaml::Controls::IconElement _CreateNewTabFlyoutIcon(const winrt::hstring& icon);
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _CreateNewTabFlyoutProfile(const Microsoft::Terminal::Settings::Model::Profile profile, int profileIndex, const winrt::hstring& iconPathOverride);
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _CreateNewTabFlyoutAction(const winrt::hstring& actionId, const winrt::hstring& iconPathOverride);

        void _OpenNewTabDropdown();
        HRESULT _OpenNewTab(const Microsoft::Terminal::Settings::Model::INewContentArgs& newContentArgs);
        TerminalApp::Tab _CreateNewTabFromPane(std::shared_ptr<Pane> pane, uint32_t insertPosition = -1);

        std::wstring _evaluatePathForCwd(std::wstring_view path);

        winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection _CreateConnectionFromSettings(Microsoft::Terminal::Settings::Model::Profile profile, Microsoft::Terminal::Control::IControlSettings settings, const bool inheritCursor);
        winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection _duplicateConnectionForRestart(const TerminalApp::TerminalPaneContent& paneContent);
        void _restartPaneConnection(const TerminalApp::TerminalPaneContent&, const winrt::Windows::Foundation::IInspectable&);

        void _OpenNewWindow(const Microsoft::Terminal::Settings::Model::INewContentArgs& contentArgs);
        void _OpenWorkspaceWindow(const winrt::hstring name);

        void _OpenNewTerminalViaDropdown(const Microsoft::Terminal::Settings::Model::NewTerminalArgs newTerminalArgs);

        bool _displayingCloseDialog{ false };
        void _SettingsButtonOnClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& eventArgs);
        void _CommandPaletteButtonOnClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& eventArgs);
        void _AboutButtonOnClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& eventArgs);

        void _KeyDownHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _ShowKeySequence(const winrt::hstring& keys, bool waiting);

        // TerminalPage.Browser.cpp
        winrt::weak_ref<TerminalApp::BrowserPaneContent> _focusHeldFrom;
        winrt::com_ptr<BrowserPaneContent> _MakeBrowserContent();
        void _OpenInBrowserPane(const IInspectable& sender, const winrt::hstring& address);
        static bool _CanView(const winrt::hstring& path);
        void _OpenInViewer(const IInspectable& sender, const winrt::hstring& path);
        void _OpenBesideTerminal(const winrt::hstring& target, const winrt::hstring& path);
        void _ShowPage(const IInspectable& sender, bool viewer, const std::function<void(BrowserPaneContent&)>& show);
        void _OpenBrowserTab(const Microsoft::Terminal::Control::BrowserNewPage& newPage);
        void _BrowserKeyPressed(const TerminalApp::BrowserPaneContent& sender, const Microsoft::Terminal::Control::BrowserKeyEventArgs& e);
        void _LeaveBrowserPane(const TerminalApp::BrowserPaneContent& sender);
        void _ReleaseBrowserFocus();

        winrt::Microsoft::Terminal::Control::StreamerMode::Changed_revoker _streamerModeChanged;
        void _FollowStreamerMode();

        // What hangs from the badge. Null as long as nobody is asked.
        std::shared_ptr<OutsidePanel::Panel> _outside;
        std::optional<OutsidePanel::Badge> _outsideBadge;
        Windows::UI::Xaml::FrameworkElement::LayoutUpdated_revoker _outsideLayout;
        bool _outsideWired{ false };
        // The newest entry whose tab was marked.
        uint64_t _outsideMarked{ 0 };
        // Every window's page; all of them are on this thread.
        static inline std::vector<winrt::weak_ref<TerminalPage>> _outsidePages;
        void _makeOutside(const Microsoft::Terminal::Settings::Model::OutsideControl& control);
        void _outsideDrawn();
        // The way to who started a request. Without a page: its address.
        struct OutsideWay
        {
            winrt::weak_ref<TerminalPage> page;
            uint32_t tab;
            uint32_t pane;
        };
        static std::optional<OutsideWay> _outsideWayTo(const Microsoft::Terminal::Settings::Model::OutsideOrigin& origin);
        static void _outsideFollow(const Microsoft::Terminal::Settings::Model::OutsideOrigin& origin);
        void _placeOutside();
        void _drawOutsideBadge();
        void _outsideAfterMenu();
        bool _outsideAfterMenuWanted{ false };
        void _outsideTabAsked(uint64_t id);
        void _markTypedTabs(const Microsoft::Terminal::Settings::Model::OutsideControl& control);

        static ::Microsoft::Terminal::Core::ControlKeyStates _GetPressedModifierKeys() noexcept;
        static void _ClearKeyboardState(const WORD vkey, const WORD scanCode) noexcept;
        void _HookupKeyBindings(const Microsoft::Terminal::Settings::Model::IActionMapView& actionMap) noexcept;
        void _RegisterActionCallbacks();

        void _UpdateTitle(const Tab& tab);
        void _UpdateTabIcon(Tab& tab);
        void _UpdateTabView();
        void _UpdateTabWidthMode();

        // Which coding agent runs in a pane. See TerminalPage.Agents.cpp.
        std::shared_ptr<ThrottledFunc<>> _lookForAgents;
        bool _lookingForAgents{ false };
        bool _lookForAgentsAgain{ false };
        void _SetUpAgentLookup();
        void _WatchForAgents(const Microsoft::Terminal::Control::TermControl& control);
        safe_void_coroutine _LookForAgents();
        void _UpdateAllTabIcons();

        // Text typed into an agent and not sent. See TerminalPage.UnsentText.cpp.
        SafeDispatcherTimer _unsentTextTimer;
        void _SetUpUnsentText();
        void _LookForUnsentText();
        void _LookAtPrompt(const winrt::TerminalApp::TerminalPaneContent& content);
        void _OweUnsentText(const Microsoft::Terminal::Control::TermControl& control);
        void _RememberPaste(uint64_t contentId, std::wstring_view text);
        winrt::com_ptr<TerminalPaneContent> _ContentOf(uint64_t contentId) const;
        winrt::hstring _AgentIcon(const winrt::TerminalApp::IPaneContent& content) const;
        winrt::Microsoft::Terminal::UI::WorkingLook _WorkingLook() const;

        // Motion. Resolves globals.motion against the Windows animation setting
        // and writes the answer where the whole process can read it.
        bool _MotionEnabled() const;
        void _ApplyMotionPreference();

        // Tab strip placement. _ApplyTabPosition is always safe to call again:
        // it resets the root grid to its XAML shape first, which is what lets
        // the setting and the toggle action take effect without a new window.
        void _ApplyTabPosition();
        void _ApplyTabPositionCore(const Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);
        void _ResetRootGridLayout();
        void _BuildTabStripSplitter();
        void _SetTabStripOrientation(const bool vertical);
        void _BuildTabStripPanel();
        void _TeardownTabStripPanel();
        void _ApplyNewTabButtonPosition(const Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);
        void _ClampVerticalTabList();
        void _BuildTitlebarStrip(const bool borrowTabStripHeader);
        void _TeardownTitlebarStrip();
        void _UpdateTitlebarStripTitle();
        bool _TabStripIsVertical() const noexcept;
        void _SetBackgroundImage(const winrt::Microsoft::Terminal::Settings::Model::IAppearanceConfig& newAppearance);

        void _DuplicateTab(const Tab& tab);

        safe_void_coroutine _ExportTab(const Tab& tab, winrt::hstring filepath);

        winrt::Windows::Foundation::IAsyncAction _HandleCloseTabRequested(winrt::TerminalApp::Tab tab, bool skipConfirmClose = false);
        void _CloseTabAtIndex(uint32_t index);
        void _RemoveTab(const winrt::TerminalApp::Tab& tab, const bool allowReplacementTab = false);

        // The activity log's tab and window rows (ActivityRecord.h). Every
        // CloseWindowRequested goes through _raiseCloseWindowRequested, so a
        // window never closes without saying why.
        void _recordTabRemoved(const winrt::TerminalApp::Tab& tab, uint32_t tabIndex) noexcept;
        void _raiseCloseWindowRequested(std::wstring_view detail);
        void _recordWindowClose(std::wstring_view detail) noexcept;
        void _recordPaneOpened(const std::shared_ptr<Pane>& pane) noexcept;
        void _layoutChanged() noexcept;
        // SetStartupOrigin's value: where the startup actions came from.
        std::wstring _startupOrigin;
        std::wstring _startupOriginDetail;
        safe_void_coroutine _RemoveTabs(const std::vector<winrt::TerminalApp::Tab> tabs);
        void _SaveWorkspaceIfNeeded();

        void _InitializeTab(winrt::com_ptr<Tab> newTabImpl, uint32_t insertPosition = -1);
        void _RegisterTerminalEvents(Microsoft::Terminal::Control::TermControl term);
        void _RegisterTabEvents(Tab& hostingTab);

        void _DismissTabContextMenus();
        void _FocusCurrentTab(const bool focusAlways);
        bool _HasMultipleTabs() const;
        uint32_t _TabCountWorthWarningAbout() const;

        void _SelectNextTab(const bool bMoveRight, const Windows::Foundation::IReference<Microsoft::Terminal::Settings::Model::TabSwitcherMode>& customTabSwitcherMode);
        bool _SelectTab(uint32_t tabIndex);
        bool _MoveFocus(const Microsoft::Terminal::Settings::Model::FocusDirection& direction);
        bool _SwapPane(const Microsoft::Terminal::Settings::Model::FocusDirection& direction);
        bool _MovePane(const Microsoft::Terminal::Settings::Model::MovePaneArgs args);
        bool _MoveTab(winrt::com_ptr<Tab> tab, const Microsoft::Terminal::Settings::Model::MoveTabArgs args);

        std::shared_ptr<ThrottledFunc<>> _adjustProcessPriorityThrottled;
        void _adjustProcessPriority() const;

        template<typename F>
        bool _ApplyToActiveControls(F f) const
        {
            if (const auto tab{ _GetFocusedTabImpl() })
            {
                if (const auto activePane = tab->GetActivePane())
                {
                    activePane->WalkTree([&](auto p) {
                        if (const auto& control{ p->GetTerminalControl() })
                        {
                            f(control);
                        }
                    });

                    return true;
                }
            }
            return false;
        }

        winrt::Microsoft::Terminal::Control::TermControl _GetActiveControl() const;
        std::optional<uint32_t> _GetFocusedTabIndex() const noexcept;
        std::optional<uint32_t> _GetTabIndex(const TerminalApp::Tab& tab) const noexcept;
        TerminalApp::Tab _GetFocusedTab() const noexcept;
        winrt::com_ptr<Tab> _GetFocusedTabImpl() const noexcept;
        TerminalApp::Tab _GetTabByTabViewItem(const IInspectable& tabViewItem) const noexcept;

        void _HandleClosePaneRequested(std::shared_ptr<Pane> pane);
        bool _ShouldWarnOnClose() const;
        bool _ShouldWarnOnCloseTab(const winrt::com_ptr<Tab>& tab) const;
        safe_void_coroutine _SetFocusedTab(const winrt::TerminalApp::Tab tab);
        safe_void_coroutine _CloseFocusedPane();
        safe_void_coroutine _ClosePanes(weak_ref<Tab> weakTab, std::vector<uint32_t> paneIds);
        void _CloseRemainingPanes(weak_ref<Tab> weakTab, std::vector<uint32_t> paneIds);
        winrt::Windows::Foundation::IAsyncOperation<bool> _PaneConfirmCloseReadOnly(std::shared_ptr<Pane> pane);
        bool _SettingsRefusesClose(const std::shared_ptr<Pane>& pane);
        void _AddPreviouslyClosedPaneOrTab(std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs>&& args);

        void _Scroll(ScrollDirection scrollDirection, const Windows::Foundation::IReference<uint32_t>& rowsToScroll);

        void _SplitPane(const winrt::com_ptr<Tab>& tab,
                        const Microsoft::Terminal::Settings::Model::SplitDirection splitType,
                        const float splitSize,
                        std::shared_ptr<Pane> newPane);
        bool _ResizePane(const Microsoft::Terminal::Settings::Model::ResizeDirection& direction, const uint32_t percent);
        void _ToggleSplitOrientation();

        void _ScrollPage(ScrollDirection scrollDirection);
        void _ScrollToBufferEdge(ScrollDirection scrollDirection);
        void _SetAcceleratorForMenuItem(Windows::UI::Xaml::Controls::MenuFlyoutItem& menuItem, const winrt::Microsoft::Terminal::Control::KeyChord& keyChord);

        safe_void_coroutine _PasteFromClipboardHandler(const IInspectable sender,
                                                       const IInspectable eventArgs);

        safe_void_coroutine _OpenHyperlinkHandler(const IInspectable sender, const Microsoft::Terminal::Control::OpenHyperlinkEventArgs eventArgs);
        void _HyperlinkTooltipActionInvokedHandler(const IInspectable& sender, const Microsoft::Terminal::Control::HyperlinkTooltipActionInvokedEventArgs& eventArgs);
        void _ShowHyperlinkPreviewRequestedHandler(const IInspectable& sender, const Microsoft::Terminal::Control::ShowHyperlinkPreviewRequestedEventArgs& eventArgs);
        void _connectLinkCard();
        void _EditHyperlinkRuleRequestedHandler(const IInspectable& sender, const Microsoft::Terminal::Control::EditHyperlinkRuleRequestedEventArgs& eventArgs);
        void _LinkPreviewHideTooltipsChanged(const IInspectable& sender, const IInspectable& args);
        void _refreshHyperlinkPaneMode();
        static bool _IsUriSupported(const winrt::Windows::Foundation::Uri& parsedUri);
        static bool _IsLocalHostname(const std::wstring_view host) noexcept;
        std::wstring _GetWslDistroForControl(const IInspectable& sender) const;
        bool _IsUriConsideredSomewhatSafe(const winrt::Windows::Foundation::Uri& parsedUri, std::wstring_view launchTarget) const;

        void _ShowCouldNotOpenDialog(winrt::hstring reason, winrt::hstring uri);
        bool _CopyText(bool dismissSelection, bool singleLine, bool withControlSequences, Microsoft::Terminal::Control::CopyFormat formats);

        safe_void_coroutine _SetTaskbarProgressHandler(const IInspectable sender, const IInspectable eventArgs);

        safe_void_coroutine _copyToClipboard(IInspectable, Microsoft::Terminal::Control::WriteToClipboardEventArgs args) const;

        safe_void_coroutine _ControlNoticeRaisedHandler(const IInspectable sender, const Microsoft::Terminal::Control::NoticeEventArgs eventArgs);
        void _ShowControlNoticeDialog(const winrt::hstring& title, const winrt::hstring& message);

        safe_void_coroutine _LaunchSettings(const Microsoft::Terminal::Settings::Model::SettingsTarget target);

        bool _tabDragDropEnabled() const;
        void _TabDragStarted(const IInspectable& sender, const IInspectable& eventArgs);
        void _TabDragCompleted(const IInspectable& sender, const IInspectable& eventArgs);

        // BODGY: WinUI's TabView has a broken close event handler:
        // If the close button is disabled, middle-clicking the tab raises no close
        // event. Because that's dumb, we implement our own middle-click handling.
        // `_tabItemMiddleClickHookEnabled` is true whenever the close button is hidden,
        // and that enables all of the rest of this machinery (and this workaround).
        bool _tabItemMiddleClickHookEnabled = false;
        bool _tabItemMiddleClickExited = false;
        PointerEntered_revoker _tabItemMiddleClickPointerEntered;
        PointerExited_revoker _tabItemMiddleClickPointerExited;
        PointerCaptureLost_revoker _tabItemMiddleClickPointerCaptureLost;
        void _OnTabPointerPressed(const IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& eventArgs);
        safe_void_coroutine _OnTabPointerReleasedCloseTab(IInspectable sender);

        void _OnTabSelectionChanged(const IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& eventArgs);
        void _OnTabItemsChanged(const IInspectable& sender, const Windows::Foundation::Collections::IVectorChangedEventArgs& eventArgs);
        void _OnTabCloseRequested(const IInspectable& sender, const Microsoft::UI::Xaml::Controls::TabViewTabCloseRequestedEventArgs& eventArgs);
        void _OnFirstLayout(const IInspectable& sender, const IInspectable& eventArgs);
        void _UpdatedSelectedTab(const winrt::TerminalApp::Tab& tab);
        void _UpdateBackground(const winrt::Microsoft::Terminal::Settings::Model::Profile& profile);

        void _OnDispatchCommandRequested(const IInspectable& sender, const Microsoft::Terminal::Settings::Model::Command& command);
        void _OnCommandLineExecutionRequested(const IInspectable& sender, const winrt::hstring& commandLine);
        void _OnSwitchToTabRequested(const IInspectable& sender, const winrt::TerminalApp::Tab& tab);

        void _Find(const Tab& tab);

        winrt::Microsoft::Terminal::Control::TermControl _CreateNewControlAndContent(const winrt::Microsoft::Terminal::Settings::TerminalSettingsCreateResult& settings,
                                                                                     const winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection& connection);
        winrt::Microsoft::Terminal::Control::TermControl _SetupControl(const winrt::Microsoft::Terminal::Control::TermControl& term);
        winrt::Microsoft::Terminal::Control::TermControl _AttachControlToContent(const uint64_t& contentGuid);

        TerminalApp::IPaneContent _makeSettingsContent();
        std::shared_ptr<Pane> _MakeTerminalPane(const Microsoft::Terminal::Settings::Model::NewTerminalArgs& newTerminalArgs = nullptr,
                                                const winrt::TerminalApp::Tab& sourceTab = nullptr,
                                                winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection existingConnection = nullptr);
        std::shared_ptr<Pane> _MakePane(const Microsoft::Terminal::Settings::Model::INewContentArgs& newContentArgs = nullptr,
                                        const winrt::TerminalApp::Tab& sourceTab = nullptr,
                                        winrt::Microsoft::Terminal::TerminalConnection::ITerminalConnection existingConnection = nullptr);

        void _RefreshUIForSettingsReload();

        void _SetNewTabButtonColor(til::color color, til::color accentColor);
        void _ClearNewTabButtonColor();

        safe_void_coroutine _CompleteInitialization();

        void _FocusActiveControl(IInspectable sender, IInspectable eventArgs);

        void _UnZoomIfNeeded();

        static int _ComputeScrollDelta(ScrollDirection scrollDirection, const uint32_t rowsToScroll);
        static uint32_t _ReadSystemRowsToScroll();

        void _UpdateMRUTab(const winrt::TerminalApp::Tab& tab);

        void _TryMoveTab(const uint32_t currentTabIndex, const int32_t suggestedNewTabIndex);
        uint32_t _PinnedTabCount() const;

        // Tab groups, in TerminalPage.TabGroups.cpp
        bool _attachingContent{ false };
        bool _tabWidthsQueued{ false };
        std::vector<winrt::com_ptr<Tab>> _TabsOfGroup(const std::shared_ptr<TabGroup>& group) const;
        std::vector<std::shared_ptr<TabGroup>> _AllTabGroups() const;
        std::shared_ptr<TabGroup> _FindTabGroup(std::wstring_view name) const;
        std::shared_ptr<TabGroup> _MakeTabGroup(winrt::hstring name);
        void _PlaceTab(uint32_t from, uint32_t to);
        void _JoinTabGroup(const winrt::com_ptr<Tab>& tab, const std::shared_ptr<TabGroup>& group);
        void _LeaveTabGroup(const winrt::com_ptr<Tab>& tab);
        void _SettleTabGroup(uint32_t index);
        void _GatherTabGroup(const winrt::com_ptr<Tab>& tab);
        void _UpdateTabGroups();
        void _ToggleTabGroup(const std::shared_ptr<TabGroup>& group);
        void _ApplyNewTabGroup(const winrt::com_ptr<Tab>& tab, const winrt::com_ptr<Tab>& current);
        void _FillTabGroupMenu(const winrt::com_ptr<Tab>& tab);
        void _EditTabGroup(const std::shared_ptr<TabGroup>& group);
        bool _MoveTabGroup(const std::shared_ptr<TabGroup>& group, bool forward);
        void _CloseTabGroup(const std::shared_ptr<TabGroup>& group);
        void _QueueTabWidths();
        void _ShareTabWidths();

        uint32_t _ClampTabIndex(const winrt::TerminalApp::Tab& tab, const int32_t index) const;

        void _PreviewAction(const Microsoft::Terminal::Settings::Model::ActionAndArgs& args);
        void _PreviewActionHandler(const IInspectable& sender, const Microsoft::Terminal::Settings::Model::Command& args);
        void _EndPreview();
        void _RunRestorePreviews();
        void _PreviewColorScheme(const Microsoft::Terminal::Settings::Model::SetColorSchemeArgs& args);
        void _PreviewAdjustOpacity(const Microsoft::Terminal::Settings::Model::AdjustOpacityArgs& args);
        void _PreviewSendInput(const Microsoft::Terminal::Settings::Model::SendInputArgs& args);

        winrt::Microsoft::Terminal::Settings::Model::ActionAndArgs _lastPreviewedAction{ nullptr };
        std::vector<std::function<void()>> _restorePreviewFuncs{};

        HRESULT _OnNewConnection(const winrt::Microsoft::Terminal::TerminalConnection::ConptyConnection& connection);
        void _HandleToggleInboundPty(const IInspectable& sender, const Microsoft::Terminal::Settings::Model::ActionEventArgs& args);

        void _WindowRenamerActionClick(const IInspectable& sender, const IInspectable& eventArgs);
        void _RequestWindowRename(const winrt::hstring& newName);
        void _WindowRenamerKeyDown(const IInspectable& sender, const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _WindowRenamerKeyUp(const IInspectable& sender, const winrt::Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);

        void _UpdateTeachingTipTheme(winrt::Windows::UI::Xaml::FrameworkElement element);

        winrt::Microsoft::Terminal::Settings::Model::Profile GetClosestProfileForDuplicationOfProfile(const winrt::Microsoft::Terminal::Settings::Model::Profile& profile) const noexcept;

        bool _maybeElevate(const winrt::Microsoft::Terminal::Settings::Model::NewTerminalArgs& newTerminalArgs,
                           const winrt::Microsoft::Terminal::Settings::TerminalSettingsCreateResult& controlSettings,
                           const winrt::Microsoft::Terminal::Settings::Model::Profile& profile);
        void _OpenElevatedWT(winrt::Microsoft::Terminal::Settings::Model::NewTerminalArgs newTerminalArgs);

        safe_void_coroutine _ConnectionStateChangedHandler(winrt::weak_ref<Microsoft::Terminal::Control::TermControl> weakControl, const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args);
        void _settingsFailed() noexcept;
        void _CrashDetailsClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& args);
        void _SettingsAgainClick(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& args);
        void _CloseOnExitInfoDismissHandler(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::Foundation::IInspectable& args) const;
        // GH#11607: the controls whose failed connection the close-on-exit
        // bar is about, so it can close once none of them is in a pane.
        std::vector<std::pair<winrt::weak_ref<Microsoft::Terminal::Control::TermControl>, winrt::event_token>> _closeOnExitInfoBarControls;
        void _trackCloseOnExitInfoBarControl(const Microsoft::Terminal::Control::TermControl& control);
        void _forgetCloseOnExitInfoBarControls();
        void _dismissCloseOnExitInfoBarIfOrphaned();
        static bool _IsMessageDismissed(const winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage& message);
        static void _DismissMessage(const winrt::Microsoft::Terminal::Settings::Model::InfoBarMessage& message);

        void _updateThemeColors();
        void _updateAllTabCloseButtons();
        void _updatePaneResources(const winrt::Windows::UI::Xaml::ElementTheme& requestedTheme);

        safe_void_coroutine _ControlCompletionsChangedHandler(const winrt::Windows::Foundation::IInspectable sender, const winrt::Microsoft::Terminal::Control::CompletionsChangedEventArgs args);

        void _OpenSuggestions(const Microsoft::Terminal::Control::TermControl& sender, Windows::Foundation::Collections::IVector<winrt::Microsoft::Terminal::Settings::Model::Command> commandsCollection, winrt::TerminalApp::SuggestionsMode mode, winrt::hstring filterText);

        void _ShowWindowChangedHandler(const IInspectable sender, const winrt::Microsoft::Terminal::Control::ShowWindowArgs args);
        Windows::Foundation::IAsyncAction _SearchMissingCommandHandler(const IInspectable sender, const winrt::Microsoft::Terminal::Control::SearchMissingCommandEventArgs args);
        static Windows::Foundation::IAsyncOperation<Windows::Foundation::Collections::IVectorView<winrt::Microsoft::Management::Deployment::MatchResult>> _FindPackageAsync(hstring query);

        void _WindowSizeChanged(const IInspectable sender, const winrt::Microsoft::Terminal::Control::WindowSizeChangedEventArgs args);
        void _windowPropertyChanged(const IInspectable& sender, const winrt::Windows::UI::Xaml::Data::PropertyChangedEventArgs& args);

        void _onTabDragStarting(const winrt::Microsoft::UI::Xaml::Controls::TabView& sender, const winrt::Microsoft::UI::Xaml::Controls::TabViewTabDragStartingEventArgs& e);
        void _onTabStripDragOver(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::DragEventArgs& e);
        void _onTabStripDrop(winrt::Windows::Foundation::IInspectable sender, winrt::Windows::UI::Xaml::DragEventArgs e);
        void _onTabDroppedOutside(winrt::Windows::Foundation::IInspectable sender, winrt::Microsoft::UI::Xaml::Controls::TabViewTabDroppedOutsideEventArgs e);

        void _DetachPaneFromWindow(std::shared_ptr<Pane> pane);
        void _DetachTabFromWindow(const winrt::com_ptr<Tab>& tabImpl);
        void _MoveContent(std::vector<winrt::Microsoft::Terminal::Settings::Model::ActionAndArgs>&& actions,
                          const winrt::hstring& windowName,
                          const uint32_t tabIndex,
                          const std::optional<winrt::Windows::Foundation::Point>& dragPoint = std::nullopt,
                          const bool poppedOut = false);

        // Popping a pane out, in TerminalPage.PopOut.cpp
        winrt::hstring _pendingLink;
        bool _askingAboutLink{ false };

        bool _poppedOut{ false };
        uint64_t _poppedOutContentId{ 0 };
        winrt::Windows::UI::Xaml::DispatcherTimer _poppedOutBarTimer{ nullptr };
        bool _poppedOutBarHovered{ false };
        // Where in the window the pointer holds it.
        std::optional<POINT> _poppedOutDrag;
        std::pair<winrt::com_ptr<Tab>, std::shared_ptr<Pane>> _FindPaneWith(const winrt::TerminalApp::IPaneContent& content) const;
        winrt::com_ptr<PoppedOutPaneContent> _OwnPlace() const;
        winrt::com_ptr<TerminalPage> _HomeOfPoppedOut() const;
        bool _PopOutPane();
        bool _PutOwnPaneBack();
        void _BringPanesHome(const winrt::com_ptr<Tab>& tab);
        void _BringAllPanesHome();
        void _LosePoppedOutPane(const winrt::TerminalApp::TerminalPaneContent& program);
        void _PoppedOutPaneArrived(uint64_t contentId, const winrt::TerminalApp::TerminalPaneContent& program);
        void _SetUpPoppedOutBar();
        void _sendDraggedTabToWindow(const winrt::hstring& windowId, const uint32_t tabIndex, std::optional<winrt::Windows::Foundation::Point> dragPoint);

        void _PopulateContextMenu(const Microsoft::Terminal::Control::TermControl& control, const Microsoft::UI::Xaml::Controls::CommandBarFlyout& sender, const bool withSelection);
        void _PopulateQuickFixMenu(const Microsoft::Terminal::Control::TermControl& control, const Windows::UI::Xaml::Controls::MenuFlyout& sender);
        void _PopulateWorkspaceFlyout();
        bool _ReopenClosedWindow(const winrt::Microsoft::Terminal::Settings::Model::WindowLayout& layout);
        bool _ReopenLastClosedWindow();
        winrt::Windows::UI::Xaml::Controls::MenuFlyout _CreateRunAsAdminFlyout(int profileIndex);

        winrt::Microsoft::Terminal::Control::TermControl _senderOrActiveControl(const winrt::Windows::Foundation::IInspectable& sender);
        winrt::com_ptr<Tab> _senderOrFocusedTab(const IInspectable& sender);

        void _activePaneChanged(winrt::TerminalApp::Tab tab, Windows::Foundation::IInspectable args);
        safe_void_coroutine _doHandleSuggestions(Microsoft::Terminal::Settings::Model::SuggestionsArgs realArgs);

        void _SendDesktopNotification(const winrt::hstring& tabTitle, const winrt::hstring& body, const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::IPaneContent& content, const bool evenWhenFocused = false, std::function<void()> onActivated = {});
        void _OnTextMatched(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::TextMatchedEventArgs& args);
        bool _IsLookingAtPane(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::IPaneContent& content) const;
        void _OnCommandFinished(const winrt::com_ptr<Tab>& tab, const winrt::TerminalApp::TerminalPaneContent& content, const winrt::Microsoft::Terminal::Control::CommandFinishedEventArgs& args);

#pragma region ActionHandlers
        // These are all defined in AppActionHandlers.cpp
#define ON_ALL_ACTIONS(action) DECLARE_ACTION_HANDLER(action);
        ALL_SHORTCUT_ACTIONS
        INTERNAL_SHORTCUT_ACTIONS
#undef ON_ALL_ACTIONS
#pragma endregion

        friend class TerminalAppLocalTests::TabTests;
        friend class TerminalAppLocalTests::SettingsTests;
        friend struct TmuxControl;
    };
}

namespace winrt::TerminalApp::factory_implementation
{
    BASIC_FACTORY(TerminalPage);
    BASIC_FACTORY(WindowListEntry);
}
