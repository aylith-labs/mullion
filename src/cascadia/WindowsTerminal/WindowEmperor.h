/*++
Copyright (c) Microsoft Corporation Licensed under the MIT license.

Class Name:
- WindowEmperor.h

Abstract:
- The WindowEmperor is our class for managing the single Terminal process
  with all our windows. It will be responsible for handling the commandline
  arguments. It will initially try to find another terminal process to
  communicate with. If it does, it'll hand off to the existing process.
- If it determines that it should create a window, it will set up a new thread
  for that window, and a message loop on the main thread for handling global
  state, such as hotkeys and the notification icon.

--*/

#pragma once

#include "ControlPipeAsking.h"
#include "ControlPipeServer.h"
#include "ResourceSampler.h"
#include "SettingsProcess.h"

class AppHost;

class WindowEmperor
{
public:
    enum UserMessages : UINT
    {
        WM_CLOSE_TERMINAL_WINDOW = WM_USER,
        WM_MESSAGE_BOX_CLOSED,
        WM_IDENTIFY_ALL_WINDOWS,
        WM_NOTIFY_FROM_NOTIFICATION_AREA,
        WM_GET_WINDOW_LIST,
        // Sent (not posted) by a control pipe thread with a ControlPipeExchange*
        // in LPARAM. Handled synchronously so the pane work happens on this
        // thread and the answer is ready when SendMessage returns.
        WM_CONTROL_PIPE_REQUEST,
        // Posted by a control pipe thread after every request, with a
        // heap-allocated ControlPipeCallRecord* in LPARAM that the handler
        // takes ownership of. Posted, not sent: the client already has its
        // answer, and the tab row's badge can wait for the UI thread.
        WM_CONTROL_PIPE_ACTIVITY,
        // Posted when something changed that outside control shows: a question,
        // an answer, its settings, or which window is in front.
        WM_OUTSIDE_CONTROL,
        // See SettingsProcess. Something is in _settingsMessages; the process of the Settings has
        // ended; and in that process, the one with the terminals has.
        WM_SETTINGS_MESSAGE,
        WM_SETTINGS_ENDED,
        WM_TERMINALS_ENDED,
    };

    // Used by WM_GET_WINDOW_LIST.  Callers allocate a vector on their
    // stack and pass a pointer through LPARAM; the emperor fills it in
    // synchronously via SendMessage.
    struct WindowListEntry
    {
        uint64_t Id;
        std::wstring Name;
    };

    HWND GetMainWindow() const noexcept;
    AppHost* GetWindowById(uint64_t id) const noexcept;
    AppHost* GetWindowByName(std::wstring_view name) const noexcept;
    std::vector<RECT> PoppedOutWindows() const;
    // CreateNewWindow is used for creating a new window from existing Content
    void CreateNewWindow(winrt::TerminalApp::WindowRequestedArgs args);
    void HandleCommandlineArgs(int nCmdShow);
    void FocusTabInAnyWindow(const winrt::TerminalApp::Tab& tab) const;
    // Counts again how many programs in all windows wait for the user, for the notification area icon.
    void UpdateProgramsWaiting();
    static std::wstring DescribeProgramsWaiting(uint32_t count);
    // OpenWindow is used for opening a new window or summoning an existing window by name.
    void OpenWindow(const winrt::hstring& name);
    // From any thread. Comes back to _followOutsideControl.
    void FollowOutsideControl() const;

    // This process shows the Settings and nothing else, next to another one. See SettingsProcess.h.
    bool SettingsOnly() const noexcept;
    bool StartsHidden() const noexcept;
    void SettingsAreReady();

private:
    struct SummonWindowSelectionArgs
    {
        uint64_t WindowID = 0;
        std::wstring_view WindowName;
        bool OnCurrentDesktop = false;
        winrt::TerminalApp::SummonWindowBehavior SummonBehavior;
    };

    [[nodiscard]] static LRESULT __stdcall _wndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept;

    AppHost* _mostRecentWindow() const noexcept;
    void _createWindowMaybeRestoringWorkspace(uint64_t windowId, const winrt::hstring& windowName, winrt::TerminalApp::CommandlineArgs args);
    bool _summonWindow(const SummonWindowSelectionArgs& args) const;
    void _summonAllWindows() const;
    void _dispatchSpecialKey(const MSG& msg) const;
    void _dispatchCommandline(winrt::TerminalApp::CommandlineArgs args);
    void _dispatchCommandlineCommon(winrt::array_view<const winrt::hstring> args, wil::zwstring_view currentDirectory, wil::zwstring_view envString, uint32_t showWindowCommand);
    void _openLink(const winrt::hstring& text);
    static void _registerLinks(bool enabled);
    safe_void_coroutine _dispatchCommandlineCurrentDesktop(winrt::TerminalApp::CommandlineArgs args);
    LRESULT _messageHandler(HWND window, UINT message, WPARAM wParam, LPARAM lParam) noexcept;
    void _createMessageWindow(const wchar_t* className);
    void _postQuitMessageIfNeeded() const;
    void _armNoWindowWatchdog();
    safe_void_coroutine _showMessageBox(winrt::hstring message, bool error);
    void _notificationAreaMenuRequested(WPARAM wParam);
    void _notificationAreaMenuClicked(WPARAM wParam, LPARAM lParam) const;
    void _hotkeyPressed(long hotkeyIndex);
    void _registerHotKey(int index, const winrt::Microsoft::Terminal::Control::KeyChord& hotkey) noexcept;
    void _unregisterHotKey(int index) noexcept;
    void _setupServices(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings);
    void _openSettingsOnly();
    void _fromSettings(HWND sender, const ::Mullion::SettingsProcess::Message& message);
    void _settingsEnded();
    void _fromTerminals(const ::Mullion::SettingsProcess::Message& message);
    void _followTerminals();
    void _terminalsEnded();
    HWND _findTerminals() const noexcept;
    void _persistSoon();
    void _takeBackProgramsSoon();
    void _takeBackPrograms();
    void _setupGlobalHotkeys();
    static bool _shouldPersistPeriodically(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings);
    void _setupSessionPersistence(bool enabled);
    void _persistState(const winrt::Microsoft::Terminal::Settings::Model::ApplicationState& state, bool leaving = false) const;
    void _finalizeSessionPersistence(bool signingOut = false) const;
    void _keepProgramsRunning(AppHost& host) const;
    void _rememberClosedWindow(AppHost& host);
    void _restoreWindowsClosedOnTheWayOut(const winrt::Microsoft::Terminal::Settings::Model::ApplicationState& state) const;
    std::vector<std::wstring> _writePaneBuffers(AppHost& host) const;
    void _flushActivityLog() const;
    void _recordAppExit() const;
    void _persistBuffers() const;
    int64_t _bufferBytesOnDisk(const std::filesystem::path& settingsDirectory, std::wstring_view filenamePrefix) const;
    void _recordPersistCost(uint32_t panes, int64_t bytes, int64_t elapsedMicros) const;
    void _checkWindowsForNotificationIcon();
    bool _focusWaitingProgram() const;
    void _setupAumid(const std::wstring& aumid);
    void _followOutsideControl();
    void _shareOutsideControl() const;
    struct InFront
    {
        uint64_t pane{ 0 };
        uint64_t tab{ 0 };
    };
    InFront _whatIsInFront() const;
    void _setupControlPipe(const winrt::Microsoft::Terminal::Settings::Model::GlobalAppSettings& settings);
    void _handleControlPipeRequest(ControlPipeExchange& exchange) const;
    void _inspectControlPipeRequest(ControlPipeExchange& exchange, AppHost* target, const ControlPipe::PaneAddress& address) const;
    void _broadcastControlPipeCall(const ControlPipeCallRecord& record) const;

    wil::unique_hwnd _window;
    winrt::TerminalApp::App _app{ nullptr };
    std::vector<std::shared_ptr<::AppHost>> _windows;
    std::vector<winrt::Microsoft::Terminal::Settings::Model::GlobalSummonArgs> _hotkeys;
    NOTIFYICONDATA _notificationIcon{};
    UINT WM_TASKBARCREATED = 0;
    HMENU _currentWindowMenu = nullptr;
    bool _notificationIconShown = false;
    uint32_t _programsWaiting = 0;
    HICON _notificationIconPlain = nullptr; // shared, not ours to destroy
    wil::unique_hicon _notificationIconWithCount;
    bool _skipPersistence = false;
    bool _settingsOnly = false;
    bool _startsHidden = false;
    // In the process of the Settings: the message window of the other one, and that process.
    std::wstring _terminalsClass;
    SettingsProcess::Watch _terminals;
    // ...and in the other one.
    std::unique_ptr<SettingsProcess> _settingsProcess;
    std::vector<std::pair<HWND, ::Mullion::SettingsProcess::Message>> _settingsMessages;
    winrt::Microsoft::Terminal::Control::StreamerMode::Changed_revoker _streamerModeChanged;
    // Why the message loop is ending, when something knew; the appExit row.
    std::wstring _exitReason;
    // Windows closed in this run, oldest first, and when the last one closed.
    // See _restoreWindowsClosedOnTheWayOut.
    struct ClosedWindow
    {
        std::chrono::steady_clock::time_point at;
        // What the next launch would restore: the layout itself, or for a named
        // window the action that opens its saved workspace.
        winrt::Microsoft::Terminal::Settings::Model::WindowLayout layout{ nullptr };
        winrt::hstring name;
    };
    std::vector<ClosedWindow> _closedWindows;
    std::optional<std::chrono::steady_clock::time_point> _lastWindowClosedAt;
    bool _needsPersistenceCleanup = false;
    SafeDispatcherTimer _persistStateTimer;
    SafeDispatcherTimer _persistSoonTimer;
    SafeDispatcherTimer _takeBackTimer;
    SafeDispatcherTimer _handoffTimeoutTimer;
    SafeDispatcherTimer _noWindowWatchdogTimer;
    std::optional<bool> _currentSystemThemeIsDark;
    int32_t _windowCount = 0;
    int32_t _messageBoxCount = 0;
    std::wstring _pendingAumidLnkPath;
    std::wstring _pendingAumid;
    std::shared_ptr<ControlPipeAsking> _controlPipeAsking = std::make_shared<ControlPipeAsking>();
    std::unique_ptr<ControlPipeServer> _controlPipe;
    // See _followOutsideControl.
    std::shared_ptr<std::atomic<bool>> _outsidePosted = std::make_shared<std::atomic<bool>>(false);
    winrt::Microsoft::Terminal::Settings::Model::OutsideControl::Changed_revoker _outsideChanged;
    SafeDispatcherTimer _outsideTimer;
    bool _outsideTimerIsSet = false;
    // Runs while a question waits that ends once its tab is in front.
    SafeDispatcherTimer _outsideFrontTimer;
    bool _outsideNotified = false;
    // The window that shows the questions, and the one it was chosen for.
    AppHost* _outsideLeads = nullptr;
    uint64_t _outsideQuestion = 0;
    // The newest question that was called attention to.
    uint64_t _outsideCalled = 0;
    std::unique_ptr<ResourceSampler> _resourceSampler;

#if 0 // #ifdef NDEBUG
    static constexpr void _assertIsMainThread() noexcept
    {
    }
#else
    void _assertIsMainThread() const noexcept
    {
        WI_ASSERT_MSG(_mainThreadId == GetCurrentThreadId(), "This part of WindowEmperor must be accessed from the UI thread");
    }
    DWORD _mainThreadId = GetCurrentThreadId();
#endif
};