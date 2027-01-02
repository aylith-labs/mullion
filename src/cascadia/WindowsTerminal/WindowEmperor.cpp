// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "WindowEmperor.h"

#include "ControlPipeHistory.h"

#include <CoreWindow.h>
#include <ActivityLog.h>
#include <MullionLink.h>
#include <ScopedResourceLoader.h>
#include <WtExeUtils.h>
#include <til/hash.h>
#include <til/io.h>
#include <til/u8u16convert.h>
#include <wil/registry.h>
#include <wil/token_helpers.h>
#include <winrt/TerminalApp.h>
#include <winrt/Windows.ApplicationModel.Activation.h>
#include <winrt/Windows.Data.Json.h>
#include <sddl.h>
#include <propkey.h>
#include <propvarutil.h>

#include "AppHost.h"
#include "CountBadge.h"
#include "resource.h"
#include "VirtualDesktopUtils.h"
#include "../inc/RunRecord.h"
#include "../../types/inc/User32Utils.hpp"
#include "../../types/inc/utils.hpp"

using namespace winrt;
using namespace winrt::Microsoft::Terminal;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::Foundation;
using namespace ::Microsoft::Console;
using namespace std::chrono_literals;
using VirtualKeyModifiers = winrt::Windows::System::VirtualKeyModifiers;

#ifdef _WIN64
static constexpr ULONG_PTR TERMINAL_HANDOFF_MAGIC = 0x4c414e494d524554; // 'TERMINAL'
#else
static constexpr ULONG_PTR TERMINAL_HANDOFF_MAGIC = 0x4d524554; // 'TERM'
#endif

extern "C" IMAGE_DOS_HEADER __ImageBase;

// A convenience function around CommandLineToArgv.
static std::vector<winrt::hstring> commandlineToArgArray(const wchar_t* commandLine)
{
    int argc = 0;
    const wil::unique_hlocal_ptr<LPWSTR> argv{ CommandLineToArgvW(commandLine, &argc) };
    argc = std::max(argc, 0);

    std::vector<winrt::hstring> args;
    args.reserve(argc);
    for (int i = 0; i < argc; i++)
    {
        args.emplace_back(argv.get()[i]);
    }
    return args;
}

// Returns the length of a double-null encoded string *excluding* the trailing double-null character.
static wil::zwstring_view stringFromDoubleNullTerminated(const wchar_t* beg)
{
    auto end = beg;

    for (; *end; end += wcsnlen(end, SIZE_T_MAX) + 1)
    {
    }

    return { beg, gsl::narrow_cast<size_t>(end - beg) };
}

// Appends an uint32_t to a byte vector.
static void serializeUint32(std::vector<uint8_t>& out, uint32_t value)
{
    out.insert(out.end(), reinterpret_cast<const uint8_t*>(&value), reinterpret_cast<const uint8_t*>(&value) + sizeof(value));
}

// Parses an uint32_t from the input iterator. Performs bounds-checks.
// Returns an iterator that points past it.
static const uint8_t* deserializeUint32(const uint8_t* it, const uint8_t* end, uint32_t& val)
{
    if (static_cast<size_t>(end - it) < sizeof(uint32_t))
    {
        throw std::out_of_range("Not enough data for uint32_t");
    }
    val = *reinterpret_cast<const uint32_t*>(it);
    return it + sizeof(uint32_t);
}

// Writes a null-terminated string to `out`: A uint32_t length prefix,
// *including null byte*, followed by the string data, followed by the null-terminator.
static void serializeString(std::vector<uint8_t>& out, wil::zwstring_view str)
{
    const auto ptr = reinterpret_cast<const uint8_t*>(str.data());
    const auto len = str.size() + 1;
    serializeUint32(out, gsl::narrow<uint32_t>(len));
    out.insert(out.end(), ptr, ptr + len * sizeof(wchar_t));
}

// Counter-part to `serializeString`. Performs bounds-checks.
// Returns an iterator that points past it.
static const uint8_t* deserializeString(const uint8_t* it, const uint8_t* end, wil::zwstring_view& str)
{
    uint32_t len;
    it = deserializeUint32(it, end, len);

    size_t bytes{};
    if (!SUCCEEDED(SizeTMult(static_cast<size_t>(len), sizeof(wchar_t), &bytes)) || bytes == 0 || static_cast<size_t>(end - it) < bytes)
    {
        throw std::out_of_range("Not enough data for string content");
    }

    str = { reinterpret_cast<const wchar_t*>(it), len - 1 };
    return it + bytes;
}

struct Handoff
{
    wil::zwstring_view args;
    wil::zwstring_view env;
    wil::zwstring_view cwd;
    uint32_t show;
    // Windows started this process because "Launch at login" is on.
    bool signIn;
};

// Whether Windows started this process at sign-in, through the package's
// startupTask, rather than anyone asking for a window.
static bool launchedAtSignIn() noexcept
try
{
    if (!IsPackaged())
    {
        return false;
    }
    const auto args = winrt::Windows::ApplicationModel::AppInstance::GetActivatedEventArgs();
    return args && args.Kind() == winrt::Windows::ApplicationModel::Activation::ActivationKind::StartupTask;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

// Serializes all relevant parameters to a byte blob for a WM_COPYDATA message.
// This allows us to hand off an invocation to an existing instance of the Terminal.
static std::vector<uint8_t> serializeHandoffPayload(int nCmdShow)
{
    const auto args = GetCommandLineW();
    const wil::unique_environstrings_ptr envMem{ GetEnvironmentStringsW() };
    const auto env = stringFromDoubleNullTerminated(envMem.get());
    const auto cwd = wil::GetCurrentDirectoryW<std::wstring>();

    std::vector<uint8_t> out;
    serializeString(out, args);
    serializeString(out, env);
    serializeString(out, cwd);
    serializeUint32(out, static_cast<uint32_t>(nCmdShow));
    // Last, so that an older instance on the receiving end just doesn't read it.
    serializeUint32(out, launchedAtSignIn() ? 1 : 0);
    return out;
}

// Counterpart to serializeHandoffPayload.
static Handoff deserializeHandoffPayload(const uint8_t* beg, const uint8_t* end)
{
    Handoff result{};
    auto it = beg;
    it = deserializeString(it, end, result.args);
    it = deserializeString(it, end, result.env);
    it = deserializeString(it, end, result.cwd);
    it = deserializeUint32(it, end, result.show);
    // An older instance doesn't send this one.
    if (it != end)
    {
        uint32_t signIn{};
        it = deserializeUint32(it, end, signIn);
        result.signIn = signIn != 0;
    }
    return result;
}

// Either acquires unique ownership over the given `className` mutex,
// or attempts to pass the commandline to the existing instance.
static wil::unique_mutex acquireMutexOrAttemptHandoff(const wchar_t* className, int nCmdShow)
{
    // If the process that owns the mutex has not finished creating the window yet,
    // FindWindowW will return nullptr. We'll retry a few times just in case.
    // At the 1.5x growth rate, this will retry up to ~30s in total.
    for (DWORD sleep = 50; sleep < 10000; sleep += sleep / 2)
    {
        wil::unique_mutex mutex{ CreateMutexW(nullptr, TRUE, className) };
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            mutex.reset();
        }
        if (mutex)
        {
            return mutex;
        }

        // I found that FindWindow() with no other filters is substantially faster than
        // using FindWindowEx() and restricting the search to just HWND_MESSAGE windows.
        // In both cases it's quite fast though at ~1us/op vs ~3us/op (good old Win32 <3).
        if (const auto hwnd = FindWindowW(className, nullptr))
        {
            auto payload = serializeHandoffPayload(nCmdShow);
            const COPYDATASTRUCT cds{
                .dwData = TERMINAL_HANDOFF_MAGIC,
                .cbData = gsl::narrow<DWORD>(payload.size()),
                .lpData = payload.data(),
            };

            // Allow the existing instance to gain foreground rights.
            DWORD processId = 0;
            if (GetWindowThreadProcessId(hwnd, &processId) && processId)
            {
                AllowSetForegroundWindow(processId);
            }

            if (SendMessageTimeoutW(hwnd, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds), SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 5000, nullptr))
            {
                return {};
            }
        }

        Sleep(sleep);
    }

    return {};
}

static constexpr bool IsInputKey(WORD vkey) noexcept
{
    return vkey != VK_CONTROL &&
           vkey != VK_LCONTROL &&
           vkey != VK_RCONTROL &&
           vkey != VK_MENU &&
           vkey != VK_LMENU &&
           vkey != VK_RMENU &&
           vkey != VK_SHIFT &&
           vkey != VK_LSHIFT &&
           vkey != VK_RSHIFT &&
           vkey != VK_LWIN &&
           vkey != VK_RWIN &&
           vkey != VK_SNAPSHOT;
}

HWND WindowEmperor::GetMainWindow() const noexcept
{
    _assertIsMainThread();
    return _window.get();
}

AppHost* WindowEmperor::GetWindowById(uint64_t id) const noexcept
{
    _assertIsMainThread();

    for (const auto& window : _windows)
    {
        if (window->Logic().WindowProperties().WindowId() == id)
        {
            return window.get();
        }
    }
    return nullptr;
}

AppHost* WindowEmperor::GetWindowByName(std::wstring_view name) const noexcept
{
    _assertIsMainThread();

    for (const auto& window : _windows)
    {
        if (window->Logic().WindowProperties().WindowName() == name)
        {
            return window.get();
        }
    }
    return nullptr;
}

// Where the small windows of popped out panes are. See TerminalPage.PopOut.cpp.
std::vector<RECT> WindowEmperor::PoppedOutWindows() const
{
    std::vector<RECT> rects;
    for (const auto& window : _windows)
    {
        RECT rect;
        if (window->Logic().PoppedOut() && GetWindowRect(window->GetWindow()->GetHandle(), &rect))
        {
            rects.emplace_back(rect);
        }
    }
    return rects;
}

// Requests on their way to the flyout.
static constexpr uint32_t MaxControlPipeCallsPosted = 32;
static std::atomic<uint32_t> controlPipeCallsPosted{ 0 };

// The name in a saved layout that is nothing but the action to open a named window.
// TerminalPage::PersistState writes those. Empty for any other layout.
static winrt::hstring savedWorkspaceName(const WindowLayout& layout)
{
    const auto actions = layout ? layout.TabLayout() : nullptr;
    if (!actions || actions.Size() != 1)
    {
        return {};
    }
    const auto action = actions.GetAt(0);
    const auto args = action && action.Action() == ShortcutAction::OpenWorkspace ? action.Args().try_as<OpenWorkspaceArgs>() : nullptr;
    return args ? args.Name() : winrt::hstring{};
}

void WindowEmperor::CreateNewWindow(winrt::TerminalApp::WindowRequestedArgs args)
{
    _assertIsMainThread();

    uint64_t id = args.Id();
    bool needsNewId = id == 0;
    uint64_t newId = 0;

    for (const auto& host : _windows)
    {
        const auto existingId = host->Logic().WindowProperties().WindowId();
        newId = std::max(newId, existingId);
        needsNewId |= existingId == id;
    }

    if (needsNewId)
    {
        args.Id(newId + 1);
    }

    try
    {
        auto host = std::make_shared<AppHost>(this, _app.Logic(), std::move(args));
        host->Initialize();
        _windowCount += 1;
        _windows.emplace_back(std::move(host));
    }
    catch (...)
    {
        // The window we were asked for is not going to appear. Nobody up the
        // stack treats that as fatal -- a safe_void_coroutine swallows it, and
        // so does _messageHandler's catch-all -- so without this we would carry
        // on running with nothing to rule. See _armNoWindowWatchdog().
        LOG_CAUGHT_EXCEPTION();
        _armNoWindowWatchdog();
        throw;
    }

    _handoffTimeoutTimer.Stop();
    _noWindowWatchdogTimer.Stop();

    if (_windowCount == 1)
    {
        // The first CoreWindow is created implicitly by XAML and parented to the
        // first XAML island. We parent it to our initial window for 2 reasons:
        // * On Windows 10 the CoreWindow will show up as a visible window on the taskbar
        //   due to a WinUI bug, and this will hide it, because our initial window is hidden.
        // * When we DestroyWindow() the island it will destroy the CoreWindow,
        //   and it's not possible to recreate it. That's also a WinUI bug.
        //
        // Note that this must be done after the first window (= first island) is created.
        if (const auto coreWindow = winrt::Windows::UI::Core::CoreWindow::GetForCurrentThread())
        {
            if (const auto interop = coreWindow.try_as<ICoreWindowInterop>())
            {
                HWND coreHandle = nullptr;
                if (SUCCEEDED(interop->get_WindowHandle(&coreHandle)) && coreHandle)
                {
                    SetParent(coreHandle, _window.get());
                }
            }
        }
    }
}

// Public entry point used by in-process callers (e.g. AppHost reacting to a
// TerminalPage RequestOpenWindow event) to open or summon a named window -
// restoring its persisted workspace if one exists - without spawning a second
// wt.exe. Bypasses the commandline parser entirely.
void WindowEmperor::OpenWindow(const winrt::hstring& name)
{
    _assertIsMainThread();

    if (name.empty())
    {
        return;
    }

    // If a window with this name is already live, just summon it.
    // This mirrors the summon behavior in AppHost::DispatchCommandline (which is
    // what the old `wt -w <name>` ShellExecute path effectively triggered).
    if (const auto window = GetWindowByName(name))
    {
        winrt::TerminalApp::SummonWindowBehavior summon{};
        summon.MoveToCurrentDesktop(false);
        summon.DropdownDuration(0);
        summon.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
        summon.ToggleVisibility(false);
        window->HandleSummon(std::move(summon));
        return;
    }

    // Otherwise, create a new window under that name. A default-constructed
    // CommandlineArgs is supplied as the launch fallback for the case where
    // no persisted workspace exists; AppHost ignores it when PersistedLayout
    // is set.
    _createWindowMaybeRestoringWorkspace(0, name, winrt::TerminalApp::CommandlineArgs{});
}

// Shared tail used by both the commandline dispatch path and OpenWindow():
// build a WindowRequestedArgs for a new window and, if the request carries a
// name, atomically claim any persisted workspace stored under that name so
// it's restored here and no subsequent caller can pick up the same entry.
void WindowEmperor::_createWindowMaybeRestoringWorkspace(uint64_t windowId, const winrt::hstring& windowName, winrt::TerminalApp::CommandlineArgs args)
{
    winrt::TerminalApp::WindowRequestedArgs request{ windowId, std::move(args) };
    request.WindowName(windowName);

    if (!windowName.empty())
    {
        if (const auto layout = ApplicationState::SharedInstance().TakeWorkspace(windowName))
        {
            request.PersistedLayout(layout);
        }
    }

    CreateNewWindow(std::move(request));
}

AppHost* WindowEmperor::_mostRecentWindow() const noexcept
{
    int64_t max = INT64_MIN;
    AppHost* mostRecent = nullptr;

    for (const auto& w : _windows)
    {
        // A small window has room for the one pane it was made for. Its pane has a
        // place in another window, so there is always one of those.
        if (w->Logic().PoppedOut())
        {
            continue;
        }

        const auto lastActivatedTime = w->GetLastActivatedTime();
        if (lastActivatedTime > max)
        {
            max = lastActivatedTime;
            mostRecent = w.get();
        }
    }

    return mostRecent;
}

// GH#20053: The shell resolves taskbar grouping identity as: per-window AUMID >
// per-process AUMID > auto-derived from exe path. Before we started setting a
// process AUMID, both the pinned .lnk and the process used auto-derived
// identity, so they matched. Now that we set an explicit AUMID, a pinned .lnk
// that predates the AUMID change has no AUMID and still uses auto-derived
// identity, causing a mismatch and a duplicate taskbar button.
//
// To fix this, we check if a pinned taskbar shortcut (.lnk) points to our exe.
// If it already carries our AUMID (or no pin exists), we set the process AUMID
// normally. If a pin exists WITHOUT our AUMID, we skip setting the process
// AUMID for THIS launch (both sides use auto-derived identity, so they match)
// and defer stamping the shortcut to process exit. On the next launch, the pin
// has our AUMID, so we set the process AUMID to match, and both agree.
//
// NOTE: On the first launch after pinning, the process AUMID is not set. If
// toast notifications are needed in the future, use
// ToastNotificationManager::CreateToastNotifier(aumid) with the AUMID string
// directly. That API does not depend on SetCurrentProcessExplicitAppUserModelID.
// A Start Menu shortcut with the AUMID (separate from the taskbar pin) is also
// required for toast routing; see
// https://learn.microsoft.com/windows/apps/develop/notifications/app-notifications/send-local-toast-other-apps
// Bring the control pipe up or take it down to match the `controlPipe` global
// setting. Called at startup and again on every settings reload, so turning the
// pipe off takes effect without a restart - the point of a kill switch is that
// you can reach it in a hurry.
void WindowEmperor::_setupControlPipe(const winrt::Microsoft::Terminal::Settings::Model::GlobalAppSettings& settings)
{
    _assertIsMainThread();

    // Whatever comes of it, the windows have to know.
    const auto follow = wil::scope_exit([&]() { FollowOutsideControl(); });

    if (!settings.ControlPipeEnabled())
    {
        _controlPipe.reset();
        return;
    }

    // Whether a person is asked first. Before the pipe opens, so that nothing
    // slips in ahead of it.
    const auto asked = _controlPipeAsking->IsOn();
    _controlPipeAsking->TurnOn(settings.ControlPipeAsks());
    if (_controlPipeAsking->IsOn() && !_outsideChanged)
    {
        _outsideChanged = _controlPipeAsking->Control().Changed(winrt::auto_revoke, [posted = _outsidePosted, window = _window.get()](auto&&, auto&&) {
            // Any thread, and as often as programs ask: one message for all of them.
            if (!posted->exchange(true) && !PostMessageW(window, WM_OUTSIDE_CONTROL, 0, 0))
            {
                posted->store(false);
            }
        });
    }
    if (!asked && _controlPipeAsking->IsOn() && _controlPipeAsking->Control().WantsFirstStart())
    {
        [](winrt::Microsoft::Terminal::Settings::Model::OutsideControl control) -> winrt::fire_and_forget {
            try
            {
                co_await winrt::resume_background();
                ControlPipe::OfferFirstStart(control);
            }
            CATCH_LOG();
        }(_controlPipeAsking->Control());
    }

    if (_controlPipe)
    {
        return;
    }

    // Every request is recorded twice: in the activity log, from the pipe thread
    // (ActivityLog::Record is thread-safe and does no disk I/O on its caller),
    // and on each window's tab row, which has to happen on this thread.
    const auto messageWindow = _window.get();
    auto observer = [messageWindow, asking = _controlPipeAsking](const ControlPipeCallRecord& record) {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        AL::Entry entry;
        entry.kind = AL::Kind::ControlPipe;
        entry.exe = record.clientExe;
        entry.pid = record.clientPid;
        entry.parentExe = record.clientParentExe;
        entry.parentPid = record.clientParentPid;
        entry.commandLine = ControlPipe::SummarizeCall(record.description);
        entry.reason = record.description.reason;
        entry.caller = record.description.caller;
        {
            const auto& origin = record.description.origin;
            entry.origin = { std::wstring{ OutsideGate::WordOf(origin.by) }, origin.app, origin.name, origin.where, origin.folder, origin.session, origin.url };
        }
        entry.ancestry = record.clientAncestry;
        entry.op = record.description.op;
        entry.target = record.description.target;
        entry.result = record.result;
        entry.outcome = record.note.empty() ? record.result : record.result + L", " + record.note;
        entry.answer = record.answer;
        entry.answeredBy = record.answeredBy;
        entry.answerAfterMs = record.answerAfterMs;
        entry.answerSince = record.answerSince;
        entry.looksLike = record.looksLike;
        entry.title = record.tabTitle;
        entry.detail = record.actionName;
        AL::Record(entry);

        // The list on the tab row isn't there when somebody is asked: outside
        // control has its own.
        if (asking->IsOn())
        {
            return;
        }

        // The list is a glance and the log has it all, so a program that sends
        // one request after the other doesn't fill up the UI thread's queue.
        if (controlPipeCallsPosted.fetch_add(1) >= MaxControlPipeCallsPosted)
        {
            controlPipeCallsPosted--;
            return;
        }
        auto copy = std::make_unique<ControlPipeCallRecord>(record);
        if (PostMessageW(messageWindow, WM_CONTROL_PIPE_ACTIVITY, 0, reinterpret_cast<LPARAM>(copy.get())))
        {
            // The handler owns it now.
            copy.release();
        }
        else
        {
            controlPipeCallsPosted--;
        }
    };

    auto server = std::make_unique<ControlPipeServer>(_window.get(), WM_CONTROL_PIPE_REQUEST, std::move(observer), _controlPipeAsking);
    if (server->Start())
    {
        _controlPipe = std::move(server);
    }
}

void WindowEmperor::FollowOutsideControl() const
{
    if (!_outsidePosted->exchange(true) && !PostMessageW(_window.get(), WM_OUTSIDE_CONTROL, 0, 0))
    {
        _outsidePosted->store(false);
    }
}

// Tells every window what outside control has to show, and one of them that
// questions open there: the one in front, or else the one with the tab that the
// oldest question is about. Nothing here brings a window forward or moves the
// keyboard; if Mullion isn't in front, the taskbar button flashes or a
// notification leads there.
void WindowEmperor::_followOutsideControl()
{
    _assertIsMainThread();
    using winrt::Microsoft::Terminal::Settings::Model::OutsideBehind;

    // Before anything is read: what changes from here on posts again.
    _outsidePosted->store(false);

    if (_settingsOnly)
    {
        // Something was changed here and saved, or this is the echo of what the terminals said.
        // They ask nobody and raise nothing if the file is the one they know.
        SettingsProcess::SendSoon(_findTerminals(), _window.get(), { .kind = ::Mullion::SettingsProcess::Kind::OutsideControl, .argument = L"{}" });
        return;
    }

    const auto& control = _controlPipeAsking->Control();
    if (!control)
    {
        return;
    }
    const auto asks = _controlPipeAsking->IsOn();

    // Lets waiting time run out, and comes back when it does so next.
    const auto next = control.Tick();
    if (!std::exchange(_outsideTimerIsSet, true))
    {
        _outsideTimer.Tick([this](auto&&, auto&&) {
            _outsideTimer.Stop();
            FollowOutsideControl();
        });
    }
    _outsideTimer.Stop();
    if (next >= 0)
    {
        _outsideTimer.Interval(std::chrono::milliseconds{ std::clamp<int64_t>(next, 20, 60'000) });
        _outsideTimer.Start();
    }
    _shareOutsideControl();

    // Somebody goes to that tab by a click, a key, the taskbar or another
    // program's window closing. Looking a few times a second, for as long as it
    // is asked, sees all of them. The first look is before any card is drawn.
    if (control.WaitsForFront())
    {
        const auto front = _whatIsInFront();
        control.NowInFront(front.pane, front.tab);
        if (!_outsideFrontTimer)
        {
            _outsideFrontTimer.Interval(std::chrono::milliseconds{ 250 });
            _outsideFrontTimer.Tick([this](auto&&, auto&&) {
                const auto& asked = _controlPipeAsking->Control();
                if (!asked.WaitsForFront())
                {
                    _outsideFrontTimer.Stop();
                    return;
                }
                const auto now = _whatIsInFront();
                asked.NowInFront(now.pane, now.tab);
            });
        }
        _outsideFrontTimer.Start();
    }

    const auto questions = control.Questions();
    const auto oldest = questions.Size() != 0 ? questions.GetAt(0) : nullptr;
    const auto find = [&](auto&& wanted) -> AppHost* {
        for (const auto& host : _windows)
        {
            // A small window has room for the one pane it was made for.
            if (!host->Logic().PoppedOut() && wanted(*host))
            {
                return host.get();
            }
        }
        return nullptr;
    };
    const auto foreground = GetForegroundWindow();
    auto leads = find([&](AppHost& host) { return host.GetWindow()->GetHandle() == foreground; });
    const auto isInFront = leads != nullptr;
    if (!leads && oldest && oldest.Id() == _outsideQuestion)
    {
        // A question doesn't change windows while somebody is elsewhere.
        leads = find([&](AppHost& host) { return &host == _outsideLeads; });
    }
    if (!leads && oldest)
    {
        const auto tab = oldest.Asks().GetAt(0).Request().Tab();
        leads = find([&](AppHost& host) { return host.Logic().HasOutsideTab(tab); });
    }
    if (!leads)
    {
        leads = _mostRecentWindow();
    }
    _outsideLeads = leads;
    _outsideQuestion = oldest ? oldest.Id() : 0;

    for (const auto& host : _windows)
    {
        try
        {
            host->Logic().OutsideControlChanged(asks, host.get() == leads);
        }
        CATCH_LOG();
    }

    auto newest = _outsideCalled;
    for (const auto& question : questions)
    {
        newest = std::max(newest, question.Id());
    }
    const auto isNew = std::exchange(_outsideCalled, newest) != newest;
    if (!leads)
    {
        return;
    }
    if (isNew && !isInFront)
    {
        const auto behind = control.Behind();
        // A window in the notification area has no taskbar button.
        const auto hasButton = IsWindowVisible(leads->GetWindow()->GetHandle()) != FALSE;
        if (behind == OutsideBehind::Notify || (behind == OutsideBehind::Flash && !hasButton))
        {
            _outsideNotified = true;
            leads->Logic().OutsideControlNotify();
        }
        else if (behind == OutsideBehind::Flash)
        {
            leads->FlashUntilInFront();
        }
    }
    else if (!oldest && std::exchange(_outsideNotified, false))
    {
        leads->Logic().OutsideControlNotify();
    }
}

// The selected tab of the window in the foreground and the terminal pane that is
// active in it, by the numbers no others get. It stays active while the keyboard
// is in a card. 0 for what isn't there or isn't ours.
WindowEmperor::InFront WindowEmperor::_whatIsInFront() const
{
    _assertIsMainThread();

    InFront out;
    const auto foreground = GetForegroundWindow();
    for (const auto& host : _windows)
    {
        const auto window = host->GetWindow();
        if (!foreground || !window || window->GetHandle() != foreground)
        {
            continue;
        }
        const auto logic = host->Logic();
        for (const auto& pane : logic.ControlPipeListPanes({}))
        {
            if (pane.TabSelected && out.tab == 0)
            {
                out.tab = logic.ControlPipeInspect(pane.TabIndex, pane.PaneId, {}, {}, false).Tab;
            }
            if (pane.Focused)
            {
                out.pane = pane.ContentId;
            }
        }
        break;
    }
    return out;
}

// Hand one recorded request to every window's tab row. The badge counts it and
// its flyout lists it; the full record is in the activity log.
void WindowEmperor::_broadcastControlPipeCall(const ControlPipeCallRecord& record) const
{
    _assertIsMainThread();

    // The flyout is a glance, not the record: keep its rows short. The Activity
    // page has the whole text.
    static constexpr size_t MaxFlyoutDetail = 160;
    static constexpr size_t MaxFlyoutReason = 300;

    std::wstring client;
    std::wstring program;
    {
        const std::wstring_view exe{ record.clientExe };
        const auto slash = exe.find_last_of(L"\\/");
        client = slash == std::wstring_view::npos ? std::wstring{ exe } : std::wstring{ exe.substr(slash + 1) };
        if (client.empty())
        {
            client = L"?";
        }
        program = client;
        if (record.clientPid != 0)
        {
            client += L" (" + std::to_wstring(record.clientPid) + L")";
        }
    }

    auto detail = record.description.detail;
    if (detail.size() > MaxFlyoutDetail)
    {
        detail.resize(MaxFlyoutDetail);
        detail.append(L"...");
    }

    winrt::TerminalApp::ControlPipeCall call{};
    call.When = _time64(nullptr);
    call.Client = winrt::hstring{ client };
    call.Operation = winrt::hstring{ record.description.op };
    call.Target = winrt::hstring{ record.description.target };
    call.Detail = winrt::hstring{ detail };
    call.Result = winrt::hstring{ record.note.empty() ? record.result : record.result + L", " + record.note };
    call.Ok = record.ok;
    call.Program = winrt::hstring{ program };
    call.Reason = winrt::hstring{ OutsideGate::CleanLine(record.description.reason, MaxFlyoutReason) };
    call.Caller = winrt::hstring{ record.description.caller };
    call.Ancestry = winrt::hstring{ record.clientAncestry };

    for (const auto& host : _windows)
    {
        host->Logic().ControlPipeCallRecorded(call);
    }
}

// Fills in what a person has to know to decide about a request, and whether it
// could be done at all. Does nothing.
void WindowEmperor::_inspectControlPipeRequest(ControlPipeExchange& exchange, AppHost* target, const ControlPipe::PaneAddress& address) const
{
    using winrt::TerminalApp::ControlPipeStatus;

    const auto& request = *exchange.request;
    auto& facts = *exchange.facts;
    const auto failsWith = [&](const ControlPipe::Error error) {
        facts.failsWith = ControlPipe::ErrorCode(error);
    };

    // An action that can't be is one in every window, so any of them can say so
    // when the one asked for is gone.
    const auto runsAction = request.op == ControlPipe::Op::RunAction;
    const auto host = target ? target : runsAction && !_windows.empty() ? _windows.front().get() : nullptr;
    if (!host)
    {
        failsWith(ControlPipe::Error::NoSuchPane);
        return;
    }

    const auto found = host->Logic().ControlPipeInspect(target ? address.tab : UINT32_MAX,
                                                        address.pane,
                                                        winrt::hstring{ runsAction ? request.action : std::wstring{} },
                                                        winrt::hstring{ request.requireContains },
                                                        request.op == ControlPipe::Op::SendInput);
    facts.tab = found.Tab;
    if (found.Pane != 0)
    {
        facts.pane = found.Pane;
        if (request.op == ControlPipe::Op::FocusPane)
        {
            const auto front = _whatIsInFront();
            facts.inFront = found.Pane == front.pane;
            facts.tabInFront = found.Tab == front.tab;
        }
    }
    // A program chooses its tab's title too.
    facts.tabTitle = OutsideGate::CleanLine(found.TabTitle, OutsideGate::MaxTitleChars);
    if (target && runsAction)
    {
        if (const auto running = host->Logic().ControlPipeWouldEnd(address.tab, address.pane, winrt::hstring{ request.action }))
        {
            exchange.ends = [running]() { return std::wstring{ running.Describe() }; };
            facts.closing = running.Which();
        }
    }
    if (found.SessionId != winrt::guid{})
    {
        facts.session = ::Microsoft::Console::Utils::GuidToString(found.SessionId);
    }
    switch (found.Status)
    {
    case ControlPipeStatus::Ok:
        // Without a session it couldn't be told from another pane later.
        if (facts.session.empty() && request.op != ControlPipe::Op::CapturePane && request.op != ControlPipe::Op::HoverCell)
        {
            failsWith(ControlPipe::Error::NoSuchPane);
        }
        return;
    case ControlPipeStatus::BadAction:
        exchange.error = ControlPipe::Error::BadAction;
        return;
    case ControlPipeStatus::ActionNotAllowed:
        exchange.error = ControlPipe::Error::ActionNotAllowed;
        return;
    case ControlPipeStatus::NeedleGone:
        failsWith(ControlPipe::Error::NeedleGone);
        return;
    case ControlPipeStatus::Disconnected:
        failsWith(ControlPipe::Error::Disconnected);
        return;
    case ControlPipeStatus::NoSuchPane:
    default:
        failsWith(ControlPipe::Error::NoSuchPane);
        return;
    }
}

// Runs on the UI thread, synchronously inside a pipe thread's SendMessage. Keep
// it cheap: every millisecond spent here is a millisecond the user's typing
// isn't being drawn.
void WindowEmperor::_handleControlPipeRequest(ControlPipeExchange& exchange) const
{
    _assertIsMainThread();

    const auto& request = *exchange.request;

    // focus-pane and run-action name their pane by address or by session id.
    // A session id is looked up by the same walk list-panes does, so the ops
    // can never disagree about which pane carries it; nothing yields between
    // this lookup and what the op then does to the pane.
    //
    // A pane that was looked at for a question goes by its own number from then
    // on, whatever the request called it: while a person thought, its tab may
    // have moved and another one may have its address, or was given its session.
    const auto resolvePane = [&](AppHost*& target, ControlPipe::PaneAddress& address) {
        target = nullptr;
        const auto pinned = exchange.facts ? exchange.facts->pane : 0;
        auto named = request.session ? std::optional<winrt::guid>{ *request.session } : std::nullopt;
        if (pinned != 0)
        {
            named = exchange.facts->session.empty() ? winrt::guid{} : winrt::guid{ ::Microsoft::Console::Utils::GuidFromString(exchange.facts->session.c_str()) };
        }
        if (named)
        {
            const auto session = *named;
            for (const auto& host : _windows)
            {
                const auto logic = host->Logic();
                for (const auto& pane : logic.ControlPipeListPanes({}))
                {
                    if (pane.SessionId == session && (pinned == 0 || pane.ContentId == pinned))
                    {
                        // A wt command line can give a pane any session. If two
                        // have this one, it names neither.
                        if (target)
                        {
                            target = nullptr;
                            return;
                        }
                        target = host.get();
                        address = { logic.WindowProperties().WindowId(), pane.TabIndex, pane.PaneId };
                    }
                }
            }
        }
        else if (request.pane)
        {
            address = *request.pane;
            target = GetWindowById(address.window);
        }
    };

    if (exchange.inspect)
    {
        AppHost* target = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(target, address);
        _inspectControlPipeRequest(exchange, target, address);
        return;
    }

    switch (request.op)
    {
    case ControlPipe::Op::Ping:
    {
        for (const auto& host : _windows)
        {
            exchange.windows.push_back(host->Logic().WindowProperties().WindowId());
        }
        return;
    }

    case ControlPipe::Op::ListPanes:
    {
        const auto foreground = GetForegroundWindow();
        const winrt::hstring containing{ request.containing };

        for (const auto& host : _windows)
        {
            const auto logic = host->Logic();
            const auto windowId = logic.WindowProperties().WindowId();
            const auto window = host->GetWindow();
            const auto windowFocused = window != nullptr && window->GetHandle() == foreground;

            for (const auto& pane : logic.ControlPipeListPanes(containing))
            {
                ControlPipe::PaneEntry entry;
                entry.address = { windowId, pane.TabIndex, pane.PaneId };
                entry.title = std::wstring{ pane.Title };
                entry.focused = pane.Focused;
                entry.windowFocused = windowFocused;
                entry.alive = pane.Alive;
                entry.pid = pane.ProcessId;
                entry.session = ::Microsoft::Console::Utils::GuidToString(pane.SessionId);
                if (!pane.State.empty())
                {
                    auto& status = entry.status.emplace();
                    status.state = std::wstring{ pane.State };
                    status.detail = std::wstring{ pane.Reason };
                    status.message = std::wstring{ pane.Message };
                    status.app = std::wstring{ pane.App };
                    if (pane.Until)
                    {
                        status.until = pane.Until;
                    }
                    if (pane.Count >= 0)
                    {
                        status.count = gsl::narrow_cast<uint32_t>(pane.Count);
                    }
                    if (pane.Progress >= 0)
                    {
                        status.progress = gsl::narrow_cast<uint32_t>(pane.Progress);
                    }
                }
                exchange.panes.push_back(std::move(entry));
            }
        }
        return;
    }

    case ControlPipe::Op::CapturePane:
    {
        AppHost* host = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(host, address);
        if (!host)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }

        const auto result = host->Logic().ControlPipeCapturePane(address.tab, address.pane, request.lines);
        if (result.Status != winrt::TerminalApp::ControlPipeStatus::Ok)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }

        exchange.text = std::wstring{ result.Text };
        return;
    }

    case ControlPipe::Op::SendInput:
    {
        AppHost* host = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(host, address);
        if (!host)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }

        const auto status = host->Logic().ControlPipeSendInput(address.tab,
                                                               address.pane,
                                                               winrt::hstring{ request.text },
                                                               winrt::hstring{ request.requireContains });
        switch (status)
        {
        case winrt::TerminalApp::ControlPipeStatus::Ok:
            return;
        case winrt::TerminalApp::ControlPipeStatus::NeedleGone:
            exchange.error = ControlPipe::Error::NeedleGone;
            return;
        case winrt::TerminalApp::ControlPipeStatus::Disconnected:
            exchange.error = ControlPipe::Error::Disconnected;
            return;
        case winrt::TerminalApp::ControlPipeStatus::NoSuchPane:
        default:
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }
    }

    case ControlPipe::Op::FocusPane:
    {
        AppHost* target = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(target, address);

        // It was there already, and that is all that was allowed.
        if (target && exchange.facts && exchange.facts->inFront)
        {
            exchange.focused = address;
            return;
        }

        if (!target || target->Logic().ControlPipeFocusPane(address.tab, address.pane) != winrt::TerminalApp::ControlPipeStatus::Ok)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }

        // The same summon a toast click uses (FocusTabInAnyWindow).
        winrt::TerminalApp::SummonWindowBehavior summonArgs;
        summonArgs.MoveToCurrentDesktop(false);
        summonArgs.DropdownDuration(0);
        summonArgs.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
        summonArgs.ToggleVisibility(false);
        target->HandleSummon(std::move(summonArgs));

        exchange.focused = address;
        return;
    }

    case ControlPipe::Op::RunAction:
    {
        // No summon here, unlike focus-pane: the action runs in the window
        // where it is. Actions that would raise or open a window are refused
        // inside ControlPipeRunAction, before anything is done.
        AppHost* target = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(target, address);
        if (!target)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }
        // An index counts tabs, and those may have moved or gone since the
        // question named what runs in them.
        if (exchange.facts)
        {
            const auto running = target->Logic().ControlPipeWouldEnd(address.tab, address.pane, winrt::hstring{ request.action });
            if ((running ? std::wstring{ running.Which() } : std::wstring{}) != exchange.facts->closing)
            {
                exchange.error = ControlPipe::Error::Changed;
                return;
            }
        }

        const auto result = target->Logic().ControlPipeRunAction(address.tab,
                                                                 address.pane,
                                                                 winrt::hstring{ request.action },
                                                                 winrt::hstring{ request.requireContains },
                                                                 winrt::hstring{ request.caller },
                                                                 winrt::hstring{ request.reason },
                                                                 ProjectedOrigin(request.origin));
        switch (result.Status)
        {
        case winrt::TerminalApp::ControlPipeStatus::Ok:
            exchange.focused = address;
            exchange.handled = result.Handled;
            if (result.Opened)
            {
                exchange.opened = ControlPipe::PaneAddress{ address.window, result.OpenedTabIndex, result.OpenedPaneId };
                exchange.openedSession = ::Microsoft::Console::Utils::GuidToString(result.OpenedSessionId);
            }
            return;
        case winrt::TerminalApp::ControlPipeStatus::NeedleGone:
            exchange.error = ControlPipe::Error::NeedleGone;
            return;
        case winrt::TerminalApp::ControlPipeStatus::BadAction:
            exchange.error = ControlPipe::Error::BadAction;
            return;
        case winrt::TerminalApp::ControlPipeStatus::ActionNotAllowed:
            exchange.error = ControlPipe::Error::ActionNotAllowed;
            return;
        case winrt::TerminalApp::ControlPipeStatus::ActionFailed:
            exchange.error = ControlPipe::Error::ActionFailed;
            return;
        case winrt::TerminalApp::ControlPipeStatus::Disconnected:
            exchange.error = ControlPipe::Error::Disconnected;
            return;
        case winrt::TerminalApp::ControlPipeStatus::NoSuchPane:
        default:
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }
    }

    case ControlPipe::Op::HoverCell:
    {
        AppHost* host = nullptr;
        ControlPipe::PaneAddress address{};
        resolvePane(host, address);
        const auto window = host ? host->GetWindow() : nullptr;
        if (!window)
        {
            exchange.error = ControlPipe::Error::NoSuchPane;
            return;
        }

        // Behind other windows is fine. In a window that is not on screen at all
        // nothing is drawn and nothing has a place, so say that instead. A hover
        // can still be ended there.
        const auto handle = window->GetHandle();
        if (!request.leave && (!IsWindowVisible(handle) || IsIconic(handle)))
        {
            exchange.error = ControlPipe::Error::NotVisible;
            return;
        }

        const auto fail = [&](const winrt::TerminalApp::ControlPipeStatus status) {
            switch (status)
            {
            case winrt::TerminalApp::ControlPipeStatus::Ok:
                return false;
            case winrt::TerminalApp::ControlPipeStatus::NeedleGone:
                exchange.error = ControlPipe::Error::NeedleGone;
                return true;
            case winrt::TerminalApp::ControlPipeStatus::NoSuchCell:
                exchange.error = ControlPipe::Error::NoSuchCell;
                return true;
            case winrt::TerminalApp::ControlPipeStatus::NotVisible:
                exchange.error = ControlPipe::Error::NotVisible;
                return true;
            case winrt::TerminalApp::ControlPipeStatus::NoSuchPane:
            default:
                exchange.error = ControlPipe::Error::NoSuchPane;
                return true;
            }
        };

        const auto logic = host->Logic();
        if (!exchange.readHover)
        {
            fail(request.leave ? logic.ControlPipeEndHover(address.tab, address.pane, winrt::hstring{ request.requireContains }) :
                                 logic.ControlPipeHoverCell(address.tab,
                                                            address.pane,
                                                            request.row,
                                                            request.column,
                                                            winrt::hstring{ request.requireContains },
                                                            winrt::hstring{ request.caller },
                                                            winrt::hstring{ request.reason },
                                                            ProjectedOrigin(request.origin)));
            return;
        }

        const auto result = logic.ControlPipeReadHover(address.tab, address.pane);
        if (fail(result.Status))
        {
            return;
        }
        exchange.hover.kind = std::wstring{ result.Kind };
        exchange.hover.link = std::wstring{ result.Link };
        if (result.Bounds.Width > 0 && result.Bounds.Height > 0)
        {
            // From the island's own coordinates to the desktop's. The island and
            // not the window: with a custom title bar it does not start at the
            // top of the client area.
            const auto scale = window->GetCurrentDpiScale();
            POINT corners[]{
                { std::lround(result.Bounds.X * scale), std::lround(result.Bounds.Y * scale) },
                { std::lround((result.Bounds.X + result.Bounds.Width) * scale), std::lround((result.Bounds.Y + result.Bounds.Height) * scale) },
            };
            for (auto& corner : corners)
            {
                ClientToScreen(window->GetInteropHandle(), &corner);
            }
            exchange.hover.bounds = RECT{ corners[0].x, corners[0].y, corners[1].x, corners[1].y };
        }
        return;
    }

    default:
        exchange.error = ControlPipe::Error::BadRequest;
        return;
    }
}

void WindowEmperor::_setupAumid(const std::wstring& aumid)
{
    const auto ourExePath = wil::GetModuleFileNameW<std::wstring>(nullptr);

    bool needsDeferredStamping = false;
    std::wstring pinnedLnkPath;

    const auto taskbarGlob = wil::ExpandEnvironmentStringsW<std::wstring>(
        LR"(%APPDATA%\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar\*.lnk)");

    WIN32_FIND_DATAW findData{};
    const wil::unique_hfind findHandle{ FindFirstFileExW(taskbarGlob.c_str(), FindExInfoBasic, &findData, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH) };
    if (findHandle)
    {
        const auto lastSlash = taskbarGlob.rfind(L'\\');
        const auto taskbarDir = taskbarGlob.substr(0, lastSlash + 1);

        do
        {
            const auto lnkPath = taskbarDir + findData.cFileName;

            wil::com_ptr<IShellLinkW> shellLink;
            if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shellLink))))
            {
                continue;
            }

            const auto persistFile = shellLink.try_query<IPersistFile>();
            if (!persistFile || FAILED(persistFile->Load(lnkPath.c_str(), STGM_READ)))
            {
                continue;
            }

            wchar_t targetPath[MAX_PATH]{};
            if (FAILED(shellLink->GetPath(targetPath, MAX_PATH, nullptr, SLGP_RAWPATH)))
            {
                continue;
            }

            if (til::compare_ordinal_insensitive(targetPath, ourExePath) != 0)
            {
                continue;
            }

            // Found a pin pointing to us. Assume it needs stamping unless
            // we confirm it already has our AUMID.
            pinnedLnkPath = lnkPath;
            needsDeferredStamping = true;

            if (const auto propertyStore = shellLink.try_query<IPropertyStore>())
            {
                wil::unique_prop_variant pv;
                if (SUCCEEDED(propertyStore->GetValue(PKEY_AppUserModel_ID, &pv)) &&
                    pv.vt == VT_LPWSTR && pv.pwszVal &&
                    aumid == pv.pwszVal)
                {
                    needsDeferredStamping = false;
                }
            }

            break;
        } while (FindNextFileW(findHandle.get(), &findData));
    }

    if (needsDeferredStamping)
    {
        // The pin exists but doesn't have our AUMID yet. Don't set the process
        // AUMID or stamp the shortcut now. Writing the shortcut causes the
        // shell to re-read it immediately, changing the pin's cached identity
        // mid-launch and creating a mismatch in the opposite direction. Instead,
        // stamp it at shutdown when the taskbar association no longer matters.
        _pendingAumidLnkPath = std::move(pinnedLnkPath);
        _pendingAumid = aumid;
    }
    else
    {
        LOG_IF_FAILED(SetCurrentProcessExplicitAppUserModelID(aumid.c_str()));
    }
}

void WindowEmperor::HandleCommandlineArgs(int nCmdShow)
{
    // When running without package identity, set an explicit AppUserModelID so
    // that toast notifications (and other shell features like taskbar grouping)
    // work correctly. We include...
    // - a hash of the executable path
    // - a hash of the user SID
    // This prevents crosstalk between different portable/unpackaged installations.
    // The same isolation strategy is used for the single-instance mutex below.
    std::wstring unpackagedAumid;

    std::wstring windowClassName;
    windowClassName.reserve(64); // "Windows Terminal Preview Admin 0123456789012345 0123456789012345"
#if defined(WT_BRANDING_RELEASE)
    windowClassName.append(L"Windows Terminal");
    unpackagedAumid = L"Microsoft.WindowsTerminal";
    static constexpr auto brandingIdentifiesTheInstall = true;
#elif defined(WT_BRANDING_PREVIEW)
    windowClassName.append(L"Windows Terminal Preview");
    unpackagedAumid = L"Microsoft.WindowsTerminalPreview";
    static constexpr auto brandingIdentifiesTheInstall = true;
#elif defined(WT_BRANDING_CANARY)
    windowClassName.append(L"Windows Terminal Canary");
    unpackagedAumid = L"Microsoft.WindowsTerminalCanary";
    static constexpr auto brandingIdentifiesTheInstall = true;
#else
    windowClassName.append(L"Windows Terminal Dev");
    unpackagedAumid = L"WindowsTerminalDev";
    // Not a typo: this arm is not "the Dev build", it is "every branding we
    // don't recognise". Branding.targets:7 tests the computed token for
    // emptiness rather than the branding name, so the local Dev and Test slots
    // both land here. See the packaged-identity block below.
    static constexpr auto brandingIdentifiesTheInstall = false;
#endif
    if (Utils::IsRunningElevated())
    {
        windowClassName.append(L" Admin");
    }
    if (!IsPackaged())
    {
        const auto path = wil::QueryFullProcessImageNameW<std::wstring>();
        const auto hash = til::hash(path);
#ifdef _WIN64
        fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:016x}"), hash);
        fmt::format_to(std::back_inserter(unpackagedAumid), FMT_COMPILE(L".{:016x}"), hash);
#else
        fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:08x}"), hash);
        fmt::format_to(std::back_inserter(unpackagedAumid), FMT_COMPILE(L".{:08x}"), hash);
#endif
    }

    // The local Dev and Test slots run byte-identical binaries on purpose - see
    // BuildInfo.h - so nothing compiled in can tell them apart, and the exe-path
    // hash above is skipped because both are packaged. Left alone, the Test slot
    // computes the Dev slot's window class name; since that string is also the
    // mutex name below, `mult.exe` hands its command line to the running `muld`
    // and terminates, and you get a "Test" window that is really a Dev window
    // running Dev code. Package identity is the one thing that does differ, so
    // mix it in.
    //
    // Confined to the unrecognised-branding arm on purpose. Release, Preview and
    // Canary already have distinct class names, and changing theirs would stop a
    // freshly launched instance from finding an already-running one across an
    // upgrade - single-instance handoff would break for real users.
    if constexpr (!brandingIdentifiesTheInstall)
    {
        if (IsPackaged())
        {
            try
            {
                const std::wstring family{ winrt::Windows::ApplicationModel::Package::Current().Id().FamilyName() };
                const auto hash = til::hash(family);
#ifdef _WIN64
                fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:016x}"), hash);
#else
                fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:08x}"), hash);
#endif
            }
            CATCH_LOG();
        }
    }

    {
        wil::unique_handle processToken{ GetCurrentProcessToken() };
        const auto userTokenInfo{ wil::get_token_information<TOKEN_USER>(processToken.get()) };
        const auto sidLength{ GetLengthSid(userTokenInfo->User.Sid) };
        const auto hash{ til::hash(userTokenInfo->User.Sid, sidLength) };
#ifdef _WIN64
        fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:016x}"), hash);
#else
        fmt::format_to(std::back_inserter(windowClassName), FMT_COMPILE(L" {:08x}"), hash);
#endif
        if (!IsPackaged())
        {
#ifdef _WIN64
            fmt::format_to(std::back_inserter(unpackagedAumid), FMT_COMPILE(L".{:016x}"), hash);
#else
            fmt::format_to(std::back_inserter(unpackagedAumid), FMT_COMPILE(L".{:08x}"), hash);
#endif
            _setupAumid(unpackagedAumid);
        }
    }

    // The Settings on their own are another application, as far as this is concerned.
    {
        const auto args = commandlineToArgArray(GetCommandLineW());
        _startsHidden = args.size() == 3 && std::wstring_view{ args[2] } == ::Mullion::SettingsProcess::HiddenArgument;
        _settingsOnly = (args.size() == 2 || _startsHidden) && std::wstring_view{ args[1] } == ::Mullion::SettingsProcess::Argument;
        _startsHidden = _startsHidden && _settingsOnly;
        if (_settingsOnly)
        {
            _terminalsClass = windowClassName;
            windowClassName.append(::Mullion::SettingsProcess::ClassSuffix);
        }
    }

    // Windows Terminal is a single-instance application. Either acquire ownership
    // over the mutex, or hand off the command line to the existing instance.
    const auto mutex = acquireMutexOrAttemptHandoff(windowClassName.c_str(), nCmdShow);
    if (!mutex)
    {
        // The command line has been handed off. We can now exit.
        // We do it with TerminateProcess() primarily to avoid WinUI shutdown issues.
        TerminateProcess(GetCurrentProcess(), gsl::narrow_cast<UINT>(0));
        __assume(false);
    }

    // !! LOAD BEARING !!
    // This prevents loader lock contention with some versions of the nvidia
    // driver, which calls SHGetKnownFolderPath triggering a delay load while
    // under lock during application startup. See GH#20348.
    {
        wil::unique_cotaskmem_string localAppDataFolder;
        SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppDataFolder);
    }

    _app = winrt::TerminalApp::App{};
    if (_settingsOnly)
    {
        // Before the settings are loaded, because that already writes the state. From any thread.
        _app.Logic().SettingsOnly([this](const winrt::hstring& json) {
            return SettingsProcess::Send(_findTerminals(), _window.get(), { .kind = ::Mullion::SettingsProcess::Kind::State, .argument = std::wstring{ json } });
        });
    }
    _app.Logic().ReloadSettings();

    _createMessageWindow(windowClassName.c_str());
    if (!_settingsOnly)
    {
        _settingsProcess = std::make_unique<SettingsProcess>(_window.get(), windowClassName + std::wstring{ ::Mullion::SettingsProcess::ClassSuffix }, WM_SETTINGS_ENDED);
        _app.Logic().SettingsRequested([this](auto&&, const winrt::TerminalApp::SettingsRequest& request) {
            _assertIsMainThread();
            request.Handled(_settingsProcess->Show({
                .on = winrt::Microsoft::Terminal::Control::StreamerMode::On(),
                .index = request.Index(),
                .window = request.Window(),
                .page = std::wstring{ request.Page() },
                .argument = std::wstring{ request.Argument() },
            }));
        });
    }
    _setupServices(_app.Logic().Settings());

    // When the settings change, we'll want to update our global hotkeys
    // and our notification icon based on the new settings.
    _app.Logic().SettingsChanged([this](auto&&, const TerminalApp::SettingsLoadEventArgs& args) {
        if (SUCCEEDED(args.Result()))
        {
            _assertIsMainThread();
            _setupServices(args.NewSettings());
        }
    });

    // It's the same on both sides, whichever of them the user changes it in.
    _streamerModeChanged = winrt::Microsoft::Terminal::Control::StreamerMode::Changed(winrt::auto_revoke, [this](auto&&, const bool on) {
        const ::Mullion::SettingsProcess::Message message{ .kind = ::Mullion::SettingsProcess::Kind::StreamerMode, .on = on };
        if (_settingsProcess)
        {
            _settingsProcess->Tell(message);
        }
        else
        {
            SettingsProcess::SendSoon(_findTerminals(), _window.get(), message);
        }
    });

    // For every pane, in case of a crash. See _keepProgramsRunning for why not when elevated.
    // Before the first pane is restored: its program may be one that is still running. The Settings
    // list those that have no window.
    if (!Utils::IsRunningElevated())
    {
        const std::filesystem::path settingsDirectory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
        TerminalConnection::ConptyConnection::SetKeeperDirectory(winrt::hstring{ (settingsDirectory / L"KeepRunning").native() });
    }

    if (_settingsOnly)
    {
        _openSettingsOnly();
    }
    else
    {
        const wil::unique_environstrings_ptr envMem{ GetEnvironmentStringsW() };
        const auto env = stringFromDoubleNullTerminated(envMem.get());
        const auto cwd = wil::GetCurrentDirectoryW<std::wstring>();
        const auto showCmd = gsl::narrow_cast<uint32_t>(nCmdShow);

        // Also before that: it decides what is left out after a crash.
        _app.Logic().StartRun();
        _app.Logic().LayoutChanged([this](auto&&, auto&&) {
            _persistSoon();
        });

        // Restore persisted windows.
        const auto state = ApplicationState::SharedInstance();
        const auto layouts = state.PersistedWindowLayouts();

        // What this process costs, once a minute, for the Activity page.
        try
        {
            _resourceSampler = std::make_unique<ResourceSampler>([]() {
                return winrt::Microsoft::Terminal::TerminalConnection::ConptyConnection::OutputBytes();
            });
        }
        CATCH_LOG();

        // The process starting, before any window: every paneOpen and
        // layoutRestore row after this one belongs to this run (loggerPid).
        try
        {
            namespace AL = ::Microsoft::Terminal::ActivityLog;
            const auto restoring = layouts ? layouts.Size() : 0u;
            AL::Record({
                .kind = AL::Kind::AppStart,
                .exe = wil::GetModuleFileNameW<std::wstring>(nullptr),
                .commandLine = GetCommandLineW(),
                .pid = GetCurrentProcessId(),
                .detail = restoring ? fmt::format(FMT_COMPILE(L"restoring {} persisted window(s)"), restoring) : std::wstring{},
            });
        }
        CATCH_LOG();
        if (layouts && layouts.Size() > 0)
        {
            _needsPersistenceCleanup = true;
        }
        // They are also saved for those who start with one new tab, and then only used if the
        // programs in them are still running.
        if (layouts && (_app.Logic().Settings().GlobalSettings().ShouldUsePersistedLayout() || _app.Logic().RestoresWindows()))
        {
            uint32_t startIdx = 0;
            for (const auto layout : layouts)
            {
                // A named window is saved under its name, and here is only the action
                // that opens it. Running that in a window made for it alone builds the
                // named one in the middle of the other's first layout, where it has no
                // size yet, and loses its splits. So it is opened right here. A name with
                // nothing saved under it still goes the long way, for an empty window.
                if (const auto name = savedWorkspaceName(layout); !name.empty())
                {
                    const auto saved = state.AllPersistedWorkspaces();
                    const auto open = GetWindowByName(name) != nullptr;
                    if (open || (saved && saved.HasKey(name)))
                    {
                        if (!open)
                        {
                            OpenWindow(name);
                        }
                        startIdx += 1;
                        continue;
                    }
                }

                hstring args[] = { L"wt", L"-w", L"new", L"-s", winrt::to_hstring(startIdx) };
                _dispatchCommandlineCommon(args, cwd, env, showCmd);
                startIdx += 1;
            }
        }

        const auto args = commandlineToArgArray(GetCommandLineW());

        if (args.size() == 2 && args[1] == L"-Embedding")
        {
            // We were launched for ConPTY handoff. We have no windows and also don't want to exit.
            // But if we don't receive any handoff within a reasonable timeout, we should exit.
            _handoffTimeoutTimer.Interval(5s);
            _handoffTimeoutTimer.Tick([this](auto&&, auto&&) {
                _postQuitMessageIfNeeded();
            });
            _handoffTimeoutTimer.Start();
        }
        else
        {
            // Create another window if needed: There aren't any yet, OR we got an explicit command line.
            if (_windows.empty() || args.size() != 1)
            {
                _dispatchCommandlineCommon(args, cwd, env, showCmd);
            }

            // If we created no windows, e.g. because the args are "/?" we can just exit now.
            _postQuitMessageIfNeeded();
        }

        _takeBackProgramsSoon();
    }

    // ALWAYS change the _real_ CWD of the Terminal to system32,
    // so that we don't lock the directory we were spawned in.
    if (std::wstring system32; SUCCEEDED_LOG(wil::GetSystemDirectoryW(system32)))
    {
        LOG_IF_WIN32_BOOL_FALSE(SetCurrentDirectoryW(system32.c_str()));
    }

    if (!_settingsOnly)
    {
        TerminalConnection::ConptyConnection::NewConnection([this](TerminalConnection::ConptyConnection conn) {
            TerminalApp::CommandlineArgs args;
            args.ShowWindowCommand(conn.ShowWindow());
            args.Connection(std::move(conn));
            _dispatchCommandline(std::move(args));
            _summonWindow(SummonWindowSelectionArgs{
                .SummonBehavior = nullptr,
            });
        });
        TerminalConnection::ConptyConnection::StartInboundListener();
    }

    // Main message loop. It pumps all windows.
    bool loggedInteraction = false;
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        // This is `if (WM_KEYDOWN || WM_KEYUP || WM_SYSKEYDOWN || WM_SYSKEYUP)`.
        // It really doesn't need to be written that obtuse, but it at
        // least nicely mirrors our `keyDown = msg.message & 1` logic.
        // FYI: For the key-down/up messages the lowest bit indicates if it's up.
        if ((msg.message & ~1) == WM_KEYDOWN || (msg.message & ~1) == WM_SYSKEYDOWN)
        {
            if (!loggedInteraction)
            {
#if defined(WT_BRANDING_RELEASE)
                constexpr uint8_t branding = 3;
#elif defined(WT_BRANDING_PREVIEW)
                constexpr uint8_t branding = 2;
#elif defined(WT_BRANDING_CANARY)
                constexpr uint8_t branding = 1;
#else
                constexpr uint8_t branding = 0;
#endif
                const uint8_t distribution = IsPackaged()                             ? 2 :
                                             _app.Logic().Settings().IsPortableMode() ? 1 :
                                                                                        0;
                TraceLoggingWrite(
                    g_hWindowsTerminalProvider,
                    "SessionBecameInteractive",
                    TraceLoggingDescription("Event emitted when the session was interacted with"),
                    TraceLoggingValue(branding, "Branding"),
                    TraceLoggingValue(distribution, "Distribution"),
                    TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
                    TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
                loggedInteraction = true;
            }

            const bool keyDown = (msg.message & 1) == 0;
            if (
                // GH#638: The Xaml input stack doesn't allow an application to suppress the "caret browsing"
                // dialog experience triggered when you press F7. Official recommendation from the Xaml
                // team is to catch F7 before we hand it off.
                (msg.wParam == VK_F7 && keyDown) ||
                // GH#6421: System XAML will never send an Alt KeyUp event. Same thing here.
                (msg.wParam == VK_MENU && !keyDown) ||
                // GH#7125: System XAML will show a system dialog on Alt Space.
                // We want to handle it ourselves and there's no way to suppress it.
                // It almost seems like there's a pattern here...
                (msg.wParam == VK_SPACE && msg.message == WM_SYSKEYDOWN))
            {
                _dispatchSpecialKey(msg);
                continue;
            }

            if (msg.message == WM_KEYDOWN)
            {
                const auto vkey = static_cast<WORD>(msg.wParam);

                // Hide the cursor only when the key pressed is an input key (ignore modifier keys).
                if (IsInputKey(vkey))
                {
                    IslandWindow::HideCursor();
                }
            }
        }

        if (IslandWindow::IsCursorHidden())
        {
            IslandWindow::ShowCursorMaybe(msg.message);
        }

        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    _resourceSampler.reset();
    if (_settingsOnly)
    {
        for (const auto& w : _windows)
        {
            w->PersistWindowGeometry();
        }
        ApplicationState::SharedInstance().Flush();
    }
    else
    {
        _app.Logic().LeaveRun();
        _recordAppExit();
        _finalizeSessionPersistence();
    }
    // TerminateProcess below drops whatever is still queued, in every module.
    _flushActivityLog();
    if (const auto& control = _controlPipeAsking->Control())
    {
        try
        {
            control.Flush();
        }
        CATCH_LOG();
    }

    if (_notificationIconShown)
    {
        Shell_NotifyIconW(NIM_DELETE, &_notificationIcon);
    }

    // GH#20053: Deferred shortcut stamping. See _setupAumid() for context.
    if (!_pendingAumidLnkPath.empty())
    {
        wil::com_ptr<IShellLinkW> shellLink;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&shellLink))))
        {
            if (const auto persistFile = shellLink.try_query<IPersistFile>();
                persistFile && SUCCEEDED(persistFile->Load(_pendingAumidLnkPath.c_str(), STGM_READWRITE)))
            {
                if (const auto propertyStore = shellLink.try_query<IPropertyStore>())
                {
                    wil::unique_prop_variant pv;
                    if (SUCCEEDED(InitPropVariantFromString(_pendingAumid.c_str(), &pv)) &&
                        SUCCEEDED(propertyStore->SetValue(PKEY_AppUserModel_ID, pv)) &&
                        SUCCEEDED(propertyStore->Commit()))
                    {
                        persistFile->Save(_pendingAumidLnkPath.c_str(), TRUE);
                    }
                }
            }
        }
    }

    _app.Logic().EndRun();

    // There's a mysterious crash in XAML on Windows 10 if you just let _app get destroyed (GH#15410).
    // We also need to ensure that all UI threads exit before WindowEmperor leaves the scope on the main thread (MSFT:46744208).
    // Both problems can be solved and the shutdown accelerated by using TerminateProcess.
    // std::exit(), etc., cannot be used here, because those use ExitProcess for unpackaged applications.
    TerminateProcess(GetCurrentProcess(), gsl::narrow_cast<UINT>(0));
    __assume(false);
}

void WindowEmperor::_dispatchSpecialKey(const MSG& msg) const
{
    // Each CoreInput window is a child of our IslandWindow.
    // We can figure out the IslandWindow HWND via GetAncestor().
    const auto hwnd = GetAncestor(msg.hwnd, GA_ROOT);
    AppHost* window = nullptr;

    for (const auto& h : _windows)
    {
        const auto w = h->GetWindow();
        if (w && w->GetHandle() == hwnd)
        {
            window = h.get();
            break;
        }
    }

    // Fallback.
    if (!window)
    {
        window = _mostRecentWindow();
        if (!window)
        {
            return;
        }
    }

    const auto vkey = gsl::narrow_cast<uint32_t>(msg.wParam);
    const auto scanCode = gsl::narrow_cast<uint8_t>(msg.lParam >> 16);
    // Bit 24 of lParam indicates an extended key (e.g. RightAlt/RightCtrl).
    // We need to forward it, so that the key event can be translated to an
    // INPUT_RECORD with the ENHANCED_KEY flag set (GH#18120).
    const bool extended = (msg.lParam & 0x01000000) != 0;
    const bool keyDown = (msg.message & 1) == 0;
    window->OnDirectKeyEvent(vkey, scanCode, extended, keyDown);
}

void WindowEmperor::_dispatchCommandline(winrt::TerminalApp::CommandlineArgs args)
{
    _assertIsMainThread();

    const auto exitCode = args.ExitCode();

    if (const auto msg = args.ExitMessage(); !msg.empty())
    {
        _showMessageBox(msg, exitCode != 0);
        return;
    }

    if (exitCode != 0)
    {
        return;
    }

    const auto parsedTarget = args.TargetWindow();
    WindowingMode windowingBehavior = WindowingMode::UseNew;
    uint64_t windowId = 0;
    winrt::hstring windowName;

    // Figure out the windowing behavior the caller wants
    // and get the sanitized window ID (if any) and window name (if any).
    if (parsedTarget.empty())
    {
        windowingBehavior = _app.Logic().Settings().GlobalSettings().WindowingBehavior();
    }
    else if (const auto opt = til::parse_signed<int64_t>(parsedTarget, 10))
    {
        // Negative window IDs map to WindowingMode::UseNew.
        if (*opt > 0)
        {
            windowId = gsl::narrow_cast<uint64_t>(*opt);
        }
        else if (*opt == 0)
        {
            windowingBehavior = WindowingMode::UseExisting;
        }
    }
    else if (parsedTarget == L"last")
    {
        windowingBehavior = WindowingMode::UseExisting;
    }
    // A window name of "new" maps to WindowingMode::UseNew.
    else if (parsedTarget != L"new")
    {
        windowName = parsedTarget;
    }

    AppHost* window = nullptr;

    // Map from the windowing behavior, ID, and name to a window.
    if (windowId)
    {
        window = GetWindowById(windowId);
    }
    else if (!windowName.empty())
    {
        window = GetWindowByName(windowName);
    }
    else
    {
        switch (windowingBehavior)
        {
        case WindowingMode::UseAnyExisting:
            window = _mostRecentWindow();
            break;
        case WindowingMode::UseExisting:
            _dispatchCommandlineCurrentDesktop(std::move(args));
            return;
        default:
            break;
        }
    }

    if (window)
    {
        window->DispatchCommandline(std::move(args));
    }
    else
    {
        _createWindowMaybeRestoringWorkspace(windowId, windowName, std::move(args));
    }
}

void WindowEmperor::_dispatchCommandlineCommon(winrt::array_view<const winrt::hstring> args, wil::zwstring_view currentDirectory, wil::zwstring_view envString, uint32_t showWindowCommand)
{
    // Windows puts a link between quotes, but a quote inside the link ends them.
    // What follows is then an argument like any other, and must never be read.
    if (args.size() > 1 && MullionLink::IsLink(args[1]))
    {
        _openLink(args.size() == 2 ? args[1] : winrt::hstring{ MullionLink::Scheme });
        return;
    }

    winrt::TerminalApp::CommandlineArgs c;
    c.Commandline(args);
    c.CurrentDirectory(currentDirectory);
    c.CurrentEnvironment(envString);
    c.ShowWindowCommand(showWindowCommand);
    _dispatchCommandline(std::move(c));
}

// Method Description:
// - Follows a mullion:// link. A workspace or a pane may be in any window, so
//   those are found here. The rest, and every refusal, is for the window the user
//   had last: see TerminalPage.Links.cpp.
void WindowEmperor::_openLink(const winrt::hstring& text)
{
    _assertIsMainThread();

    const auto summon = [](AppHost* window) {
        winrt::TerminalApp::SummonWindowBehavior behavior{};
        behavior.MoveToCurrentDesktop(false);
        behavior.DropdownDuration(0);
        behavior.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
        behavior.ToggleVisibility(false);
        window->HandleSummon(std::move(behavior));
    };

    const auto link = _app.Logic().Settings().GlobalSettings().MullionLinks() ? MullionLink::Parse(text) : std::nullopt;

    if (link && link->Kind == MullionLink::Kind::Workspace)
    {
        const winrt::hstring name{ link->Name };
        const auto saved = ApplicationState::SharedInstance().AllPersistedWorkspaces();
        if (GetWindowByName(name) || (saved && saved.HasKey(name)))
        {
            OpenWindow(name);
            return;
        }
    }
    else if (link && link->Kind == MullionLink::Kind::Session)
    {
        const winrt::guid session{ Utils::GuidFromString((L"{" + link->Name + L"}").c_str()) };
        for (const auto& host : _windows)
        {
            const auto logic = host->Logic();
            for (const auto& pane : logic.ControlPipeListPanes({}))
            {
                if (pane.SessionId == session && logic.ControlPipeFocusPane(pane.TabIndex, pane.PaneId) == winrt::TerminalApp::ControlPipeStatus::Ok)
                {
                    summon(host.get());
                    return;
                }
            }
        }
    }

    auto window = _mostRecentWindow();
    if (!window)
    {
        CreateNewWindow(winrt::TerminalApp::WindowRequestedArgs{ 0, winrt::TerminalApp::CommandlineArgs{} });
        window = _mostRecentWindow();
    }
    if (window)
    {
        window->Logic().OpenLink(text);
        summon(window);
    }
}

// Method Description:
// - Tells Windows that this program opens mullion:// links, or takes that back.
//   For this user only. Another build may have them; then they stay its own.
void WindowEmperor::_registerLinks(const bool enabled)
try
{
    // The package's manifest declares them, and Windows would keep what is
    // written here to the package.
    if (IsPackaged())
    {
        return;
    }

    const auto& scheme = IsTestBuild() ? MullionLink::TestScheme : MullionLink::Scheme;
    const auto key = L"Software\\Classes\\" + std::wstring{ scheme.substr(0, scheme.size() - 1) };
    const auto commandKey = key + L"\\shell\\open\\command";
    const auto command = L"\"" + GetWtExePath() + L"\" \"%1\"";
    const auto registered = wil::reg::try_get_value_string(HKEY_CURRENT_USER, commandKey.c_str(), nullptr);
    const auto ours = registered && *registered == command;

    if (enabled && !ours)
    {
        wil::reg::set_value_string(HKEY_CURRENT_USER, key.c_str(), nullptr, L"URL:Mullion");
        wil::reg::set_value_string(HKEY_CURRENT_USER, key.c_str(), L"URL Protocol", L"");
        wil::reg::set_value_string(HKEY_CURRENT_USER, commandKey.c_str(), nullptr, command.c_str());
    }
    else if (!enabled && ours)
    {
        THROW_IF_WIN32_ERROR(RegDeleteTreeW(HKEY_CURRENT_USER, key.c_str()));
    }
}
CATCH_LOG()

// This is an implementation-detail of _dispatchCommandline().
safe_void_coroutine WindowEmperor::_dispatchCommandlineCurrentDesktop(winrt::TerminalApp::CommandlineArgs args)
{
    std::shared_ptr<AppHost> mostRecent;
    AppHost* window = nullptr;

    if (winrt::guid currentDesktop; VirtualDesktopUtils::GetCurrentVirtualDesktopId(reinterpret_cast<GUID*>(&currentDesktop)))
    {
        int64_t max = INT64_MIN;
        // A copy, because this waits for Explorer once per window, and a window that closes meanwhile leaves the list.
        const auto windows = _windows;
        for (const auto& w : windows)
        {
            const auto lastActivatedTime = w->GetLastActivatedTime();
            const auto desktopId = co_await w->GetVirtualDesktopId();
            if (desktopId == currentDesktop && lastActivatedTime > max && !w->Logic().PoppedOut())
            {
                max = lastActivatedTime;
                mostRecent = w;
            }
        }

        // GetVirtualDesktopId(), as current implemented, should always return on the main thread.
        _assertIsMainThread();
        window = mostRecent.get();
    }
    else
    {
        // If virtual desktops have never been used, and in turn Explorer never set them up,
        // GetCurrentVirtualDesktopId will return false. In this case just use the current (only) desktop.
        window = _mostRecentWindow();
    }

    if (window)
    {
        window->DispatchCommandline(std::move(args));
    }
    else
    {
        CreateNewWindow(winrt::TerminalApp::WindowRequestedArgs{ 0, std::move(args) });
    }
}

bool WindowEmperor::_summonWindow(const SummonWindowSelectionArgs& args) const
{
    _assertIsMainThread();

    AppHost* window = nullptr;

    if (args.WindowID)
    {
        for (const auto& w : _windows)
        {
            if (w->Logic().WindowProperties().WindowId() == args.WindowID)
            {
                window = w.get();
                break;
            }
        }
    }
    else if (!args.WindowName.empty())
    {
        for (const auto& w : _windows)
        {
            if (w->Logic().WindowProperties().WindowName() == args.WindowName)
            {
                window = w.get();
                break;
            }
        }
    }
    else
    {
        window = _mostRecentWindow();
    }

    if (!window)
    {
        return false;
    }

    window->HandleSummon(args.SummonBehavior);
    return true;
}

void WindowEmperor::FocusTabInAnyWindow(const winrt::TerminalApp::Tab& tab) const
{
    _assertIsMainThread();

    for (const auto& w : _windows)
    {
        if (w->Logic().FocusTab(tab))
        {
            winrt::TerminalApp::SummonWindowBehavior summonArgs;
            summonArgs.MoveToCurrentDesktop(false);
            summonArgs.DropdownDuration(0);
            summonArgs.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
            summonArgs.ToggleVisibility(false);
            w->HandleSummon(std::move(summonArgs));
            return;
        }
    }
}

std::wstring WindowEmperor::DescribeProgramsWaiting(const uint32_t count)
{
    switch (count)
    {
    case 0:
        return {};
    case 1:
        return std::wstring{ RS_(L"ProgramsWaiting_One") };
    default:
        return std::wstring{ RS_fmt(L"ProgramsWaiting_Several", count) };
    }
}

void WindowEmperor::UpdateProgramsWaiting()
{
    _assertIsMainThread();

    uint32_t count = 0;
    for (const auto& w : _windows)
    {
        count += w->Logic().ProgramsWaiting();
    }
    if (count == _programsWaiting)
    {
        return;
    }
    _programsWaiting = count;

    auto icon = CountBadge::Create(count, GetSystemMetrics(SM_CXSMICON), _notificationIconPlain);
    _notificationIcon.hIcon = icon ? icon.get() : _notificationIconPlain;

    const ScopedResourceLoader loader{ L"TerminalApp/ContextMenu" };
    std::wstring tip{ loader.GetLocalizedString(L"AppName") };
    if (count)
    {
        tip += L'\n';
        tip += DescribeProgramsWaiting(count);
    }
    StringCchCopy(_notificationIcon.szTip, ARRAYSIZE(_notificationIcon.szTip), tip.c_str());

    if (_notificationIconShown)
    {
        Shell_NotifyIconW(NIM_MODIFY, &_notificationIcon);
    }
    // Only now is the previous icon out of use.
    _notificationIconWithCount = std::move(icon);
}

// Method Description:
// - Goes to a pane whose program waits for the user.
// Return Value:
// - false when there is none
bool WindowEmperor::_focusWaitingProgram() const
{
    for (const auto& w : _windows)
    {
        if (w->Logic().FocusWaitingProgram())
        {
            winrt::TerminalApp::SummonWindowBehavior summonArgs;
            summonArgs.MoveToCurrentDesktop(false);
            summonArgs.DropdownDuration(0);
            summonArgs.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
            summonArgs.ToggleVisibility(false);
            w->HandleSummon(std::move(summonArgs));
            return true;
        }
    }
    return false;
}

void WindowEmperor::_summonAllWindows() const
{
    _assertIsMainThread();

    TerminalApp::SummonWindowBehavior args;
    args.ToggleVisibility(false);

    for (const auto& window : _windows)
    {
        window->HandleSummon(args);
    }
}

#pragma region WindowProc

static WindowEmperor* GetThisFromHandle(HWND const window) noexcept
{
    const auto data = GetWindowLongPtrW(window, GWLP_USERDATA);
    return reinterpret_cast<WindowEmperor*>(data);
}

[[nodiscard]] LRESULT __stdcall WindowEmperor::_wndProc(HWND const window, UINT const message, WPARAM const wparam, LPARAM const lparam) noexcept
{
    if (const auto that = GetThisFromHandle(window))
    {
        return that->_messageHandler(window, message, wparam, lparam);
    }

    if (WM_NCCREATE == message)
    {
        const auto cs = reinterpret_cast<CREATESTRUCT*>(lparam);
        const auto that = static_cast<WindowEmperor*>(cs->lpCreateParams);
        that->_window.reset(window);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(that));
    }

    return DefWindowProcW(window, message, wparam, lparam);
}

void WindowEmperor::_createMessageWindow(const wchar_t* className)
{
    const auto instance = reinterpret_cast<HINSTANCE>(&__ImageBase);
    const auto icon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APPICON));

    const WNDCLASS wc{
        .lpfnWndProc = &_wndProc,
        .hInstance = instance,
        .hIcon = icon,
        .lpszClassName = className,
    };
    RegisterClassW(&wc);

    WM_TASKBARCREATED = RegisterWindowMessageW(L"TaskbarCreated");

    // NOTE: This cannot be a HWND_MESSAGE window as otherwise we don't
    // receive any HWND_BROADCAST messages, like WM_QUERYENDSESSION.
    // NOTE: Before CreateWindowExW() returns it invokes our WM_NCCREATE
    // message handler, which then stores the HWND in this->_window.
    // The WS_EX_NOREDIRECTIONBITMAP flag is used to disable the GDI
    // redirection surface for reduced memory usage, because this window
    // is never shown and never paints anything.
    WINRT_VERIFY(CreateWindowExW(
        /* dwExStyle    */ WS_EX_NOREDIRECTIONBITMAP,
        /* lpClassName  */ className,
        /* lpWindowName */ L"Windows Terminal",
        /* dwStyle      */ 0,
        /* X            */ 0,
        /* Y            */ 0,
        /* nWidth       */ 0,
        /* nHeight      */ 0,
        /* hWndParent   */ nullptr,
        /* hMenu        */ nullptr,
        /* hInstance    */ instance,
        /* lpParam      */ this));

    _notificationIcon.cbSize = sizeof(NOTIFYICONDATA);
    _notificationIcon.hWnd = _window.get();
    _notificationIcon.uID = 1;
    _notificationIcon.uFlags = NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP | NIF_ICON;
    _notificationIcon.uCallbackMessage = WM_NOTIFY_FROM_NOTIFICATION_AREA;
    _notificationIcon.hIcon = icon;
    _notificationIconPlain = icon;
    _notificationIcon.uVersion = NOTIFYICON_VERSION_4;

    // AppName happens to be in the ContextMenu's Resources, see GH#12264
    const ScopedResourceLoader loader{ L"TerminalApp/ContextMenu" };
    const auto appNameLoc = loader.GetLocalizedString(L"AppName");
    StringCchCopy(_notificationIcon.szTip, ARRAYSIZE(_notificationIcon.szTip), appNameLoc.c_str());
}

// Posts a WM_QUIT as soon as we have no reason to exist anymore.
// That basically means no windows and no message boxes.
void WindowEmperor::_postQuitMessageIfNeeded() const
{
    if (
        _messageBoxCount <= 0 &&
        _windowCount <= 0 &&
        (_settingsOnly || !_app.Logic().Settings().GlobalSettings().AllowHeadless()))
    {
        PostQuitMessage(0);
    }
}

// A window that never materialises must not leave this process running.
//
// The emperor owns the single-instance identity for its package, so a process
// sitting here with no windows still answers for the whole app: every later
// `wt` invocation finds it, hands its commandline over via WM_COPYDATA and
// exits. If we cannot produce a window, that repeats forever -- the terminal
// silently stops opening, with no window, no error and no crash to point at,
// until someone finds the process and kills it by hand.
//
// _postQuitMessageIfNeeded() already covers the ordinary routes to zero windows
// (the last one closed, or startup deliberately created none). It does not
// cover a creation that *failed*, because that exception is swallowed by
// safe_void_coroutine or by _messageHandler's catch-all, and it does not cover
// a handoff that produced nothing. This is the backstop for both: give anything
// still in flight a few seconds to put a window up, then quit if none did, so
// the next launch gets a fresh process instead of talking to a broken one.
void WindowEmperor::_armNoWindowWatchdog()
{
    _assertIsMainThread();

    // Windows exist, so there is nothing to recover from. This also means an
    // unrelated failure while other windows are open never risks the session.
    if (_windowCount > 0)
    {
        return;
    }

    _noWindowWatchdogTimer.Interval(5s);
    _noWindowWatchdogTimer.Tick([this](auto&&, auto&&) {
        _noWindowWatchdogTimer.Stop();
        // Re-checked inside: a window may well have arrived while we waited.
        _postQuitMessageIfNeeded();
    });
    _noWindowWatchdogTimer.Start();
}

safe_void_coroutine WindowEmperor::_showMessageBox(winrt::hstring message, bool error)
{
    // Prevent the main loop from exiting until the message box is closed.
    // Once the loop exits, the app exits, and the message box will be closed.
    _messageBoxCount += 1;
    const auto decrement = wil::scope_exit([hwnd = _window.get()]() noexcept {
        PostMessageW(hwnd, WM_MESSAGE_BOX_CLOSED, 0, 0);
    });

    // We must yield to a background thread, because MessageBoxW() is a blocking call, and we can't
    // block the main thread. That would prevent us from servicing WM_COPYDATA messages and similar.
    //
    // NOTE: All remaining code of this function doesn't touch `this`, so we don't need weak/strong_ref.
    // NOTE NOTE: Don't touch `this` when you make changes here.
    co_await winrt::resume_background();

    const auto messageTitle = error ? IDS_ERROR_DIALOG_TITLE : IDS_HELP_DIALOG_TITLE;
    const auto messageIcon = error ? MB_ICONERROR : MB_ICONWARNING;
    // The dialog cannot have our _window as the parent, because that one is always hidden/invisible.
    // TODO:GH#4134: polish this dialog more, to make the text more like msiexec /?
    MessageBoxW(nullptr, message.c_str(), GetStringResource(messageTitle).c_str(), MB_OK | messageIcon);
}

LRESULT WindowEmperor::_messageHandler(HWND window, UINT const message, WPARAM const wParam, LPARAM const lParam) noexcept
{
    try
    {
        switch (message)
        {
        case WM_CLOSE_TERMINAL_WINDOW:
        {
            const auto closedAt = std::chrono::steady_clock::now();
            const auto globalSettings = _app.Logic().Settings().GlobalSettings();
            // Keep the last window in the array so that we can persist it on exit.
            // We check for AllowHeadless(), as that being true prevents us from ever quitting in the first place.
            // (= If we avoided closing the last window you wouldn't be able to reach a headless state.)
            const auto shouldKeepWindow =
                !_settingsOnly &&
                _windows.size() == 1 &&
                globalSettings.ShouldUsePersistedLayout() &&
                !globalSettings.AllowHeadless();

            if (shouldKeepWindow)
            {
                _lastWindowClosedAt = closedAt;
            }
            else
            {
                // Did the window counter get out of sync? It shouldn't.
                assert(_windowCount == gsl::narrow_cast<int32_t>(_windows.size()));

                // !!! NOTE !!!
                // At least theoretically the lParam pointer may be invalid.
                // We should only access it if we find it in our _windows array.
                const auto host = reinterpret_cast<AppHost*>(lParam);
                auto it = _windows.begin();
                const auto end = _windows.end();

                for (; it != end; ++it)
                {
                    if (host == it->get())
                    {
                        // NOTE: AppHost::Close is highly non-trivial.
                        //
                        // It _may_ call into XAML, which _may_ pump the message loop, which would then recursively
                        // re-enter this function, which _may_ then handle another WM_CLOSE_TERMINAL_WINDOW,
                        // which would change the _windows array, and invalidate our iterator and crash.
                        //
                        // We can prevent this by deferring Close() until after the erase() call.
                        //
                        // Wrapping it in an exception handler will prevent us from losing track of the window count, at
                        // the perceived cost of leaking all the resources. However, the resources were being leaked
                        // anyway (since we threw and exited this message handler) so this at least gives back our
                        // deterministic window count management.
                        const auto strong = *it;

                        // GH#12633: Remember where this window was, so the next
                        // one opened under this name lands in the same place.
                        // This is independent of tab persistence - it happens
                        // even when we're not keeping the layout at all.
                        strong->PersistWindowGeometry();

                        // Before destroying a named window, persist its full
                        // tab/buffer state as a workspace so it can be restored later.
                        try
                        {
                            const auto windowName = strong->Logic().WindowProperties().WindowName();
                            if (!windowName.empty())
                            {
                                if (const auto layout = strong->Logic().GetWindowLayout())
                                {
                                    ApplicationState::SharedInstance().SaveWorkspace(windowName, layout);
                                }
                            }
                        }
                        CATCH_LOG();

                        _windows.erase(it);
                        // After the erase for the same reason as Close(): this
                        // reads the panes, which may call into XAML.
                        if (!_settingsOnly)
                        {
                            _rememberClosedWindow(*strong);
                        }
                        try
                        {
                            strong->Close();
                        }
                        CATCH_LOG();
                        UpdateProgramsWaiting();
                        _persistSoon();
                        break;
                    }
                }
            }

            // Counterpart specific to CreateNewWindow().
            _windowCount -= 1;
            _postQuitMessageIfNeeded();
            return 0;
        }
        case WM_MESSAGE_BOX_CLOSED:
            // Counterpart specific to _showMessageBox().
            _messageBoxCount -= 1;
            _postQuitMessageIfNeeded();
            return 0;
        case WM_IDENTIFY_ALL_WINDOWS:
            for (const auto& host : _windows)
            {
                host->Logic().IdentifyWindow();
            }
            return 0;
        case WM_GET_WINDOW_LIST:
        {
            auto* result = reinterpret_cast<std::vector<WindowListEntry>*>(lParam);
            if (result)
            {
                for (const auto& host : _windows)
                {
                    const auto props = host->Logic().WindowProperties();
                    result->emplace_back(WindowListEntry{ props.WindowId(), std::wstring{ props.WindowName() } });
                }
            }
            return 0;
        }
        case WM_CONTROL_PIPE_REQUEST:
        {
            if (auto* exchange = reinterpret_cast<ControlPipeExchange*>(lParam))
            {
                _handleControlPipeRequest(*exchange);
            }
            return 0;
        }
        case WM_CONTROL_PIPE_ACTIVITY:
        {
            // Owned from here, whatever happens below.
            const std::unique_ptr<ControlPipeCallRecord> record{ reinterpret_cast<ControlPipeCallRecord*>(lParam) };
            if (record)
            {
                controlPipeCallsPosted--;
                try
                {
                    _broadcastControlPipeCall(*record);
                }
                CATCH_LOG();
            }
            return 0;
        }
        case WM_OUTSIDE_CONTROL:
        {
            try
            {
                _followOutsideControl();
            }
            CATCH_LOG();
            return 0;
        }
        case WM_NOTIFY_FROM_NOTIFICATION_AREA:
            switch (LOWORD(lParam))
            {
            case NIN_SELECT:
            case NIN_KEYSELECT:
            {
                if (_programsWaiting && _focusWaitingProgram())
                {
                    break;
                }
                SummonWindowSelectionArgs args;
                args.SummonBehavior.MoveToCurrentDesktop(false);
                args.SummonBehavior.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
                args.SummonBehavior.ToggleVisibility(false);
                std::ignore = _summonWindow(std::move(args));
                break;
            }
            case WM_CONTEXTMENU:
                _notificationAreaMenuRequested(wParam);
                break;
            default:
                break;
            }
            return 0;
        case WM_WINDOWPOSCHANGING:
        {
            // No, we really don't want this window to be visible. It hides the buggy CoreWindow that XAML creates.
            // We can't make it a HWND_MESSAGE window, because then we don't get WM_QUERYENDSESSION messages.
            const auto wp = reinterpret_cast<WINDOWPOS*>(lParam);
            wp->flags &= ~SWP_SHOWWINDOW;
            return 0;
        }
        case WM_MENUCOMMAND:
            _notificationAreaMenuClicked(wParam, lParam);
            return 0;
        case WM_SETTINGCHANGE:
            // Currently, we only support checking when the OS theme changes. In that case, wParam is 0.
            // GH#15102: Re-evaluate when we decide to reload env vars.
            //
            // ImmersiveColorSet seems to be the notification that the OS theme
            // changed. If that happens, let the app know, so it can hot-reload
            // themes, color schemes that might depend on the OS theme
            if (wParam == 0 && lParam != 0 && wcscmp(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet") == 0)
            {
                // GH#15732: Don't update the settings, unless the theme
                // _actually_ changed. ImmersiveColorSet gets sent more often
                // than just on a theme change. It notably gets sent when the PC
                // is locked, or the UAC prompt opens.
                const auto isCurrentlyDark = Theme::IsSystemInDarkTheme();
                if (isCurrentlyDark != _currentSystemThemeIsDark)
                {
                    _currentSystemThemeIsDark = isCurrentlyDark;

                    // GH#19505: WM_SETTINGCHANGE gets sent out with a SendMessage() call, which means
                    // that COM methods marked as [input_sync] cannot be called. Well, our CascadiaSettings
                    // loader does call such methods. This results in RPC_E_CANTCALLOUT_ININPUTSYNCCALL, aka:
                    // "An outgoing call cannot be made since the application is dispatching an input-synchronous call."
                    // The solution is to simply do it in another tick.
                    _app.Logic().ReloadSettingsThrottled();
                }
            }
            return 0;
        case WM_COPYDATA:
            if (const auto cds = reinterpret_cast<COPYDATASTRUCT*>(lParam); cds->dwData == TERMINAL_HANDOFF_MAGIC)
            {
                const auto handoff = deserializeHandoffPayload(static_cast<const uint8_t*>(cds->lpData), static_cast<const uint8_t*>(cds->lpData) + cds->cbData);
                if (_settingsOnly)
                {
                    // Somebody has started them once more. If that was the process with the
                    // terminals, then it doesn't know of us, and will show us if it wants to.
                    const auto argv = commandlineToArgArray(handoff.args.c_str());
                    _settingsMessages.emplace_back(nullptr, ::Mullion::SettingsProcess::Message{
                                                                .kind = argv.size() > 2 ? ::Mullion::SettingsProcess::Kind::Hello : ::Mullion::SettingsProcess::Kind::Show,
                                                                .on = winrt::Microsoft::Terminal::Control::StreamerMode::On(),
                                                            });
                    PostMessageW(window, WM_SETTINGS_MESSAGE, 0, 0);
                    return 0;
                }
                // "Launch at login" is there so that the Terminal is up after
                // signing in. Windows can take ten minutes to get to it, and by
                // then the user may well have opened it themselves; one more
                // window with the default profile is nothing anyone asked for.
                if (handoff.signIn && !_windows.empty())
                {
                    return 0;
                }
                const auto argv = commandlineToArgArray(handoff.args.c_str());
                // When a toast notification is clicked, Windows launches a new
                // wt.exe with "--from-toast". That instance hands off here via
                // WM_COPYDATA. We already handle activation in-process via the
                // toast's Activated event, so just ignore this handoff.
                if (argv.size() != 2 || argv[1] != L"--from-toast")
                {
                    _dispatchCommandlineCommon(argv, handoff.cwd, handoff.env, handoff.show);
                    // Someone just asked us for a window because we are the
                    // process holding this package's single-instance identity.
                    // If we still have none once that settles, we are no use to
                    // them and must get out of the way. See
                    // _armNoWindowWatchdog().
                    _armNoWindowWatchdog();
                }
            }
            else if (auto received = SettingsProcess::Read(reinterpret_cast<HWND>(wParam), *cds))
            {
                // Not right here, for the same reason as above, and because they wait for it.
                _settingsMessages.emplace_back(reinterpret_cast<HWND>(wParam), std::move(*received));
                PostMessageW(window, WM_SETTINGS_MESSAGE, 0, 0);
            }
            return 0;
        case WM_SETTINGS_MESSAGE:
            for (const auto& [sender, received] : std::exchange(_settingsMessages, {}))
            {
                if (_settingsOnly)
                {
                    _fromTerminals(received);
                }
                else
                {
                    _fromSettings(sender, received);
                }
            }
            return 0;
        case WM_SETTINGS_ENDED:
            _settingsEnded();
            return 0;
        case WM_TERMINALS_ENDED:
            _terminalsEnded();
            return 0;
        case WM_HOTKEY:
            _hotkeyPressed(static_cast<long>(wParam));
            return 0;
        case WM_QUERYENDSESSION:
            // For WM_QUERYENDSESSION and WM_ENDSESSION, refer to:
            // https://docs.microsoft.com/en-us/windows/win32/rstmgr/guidelines-for-applications
            // ENDSESSION_CLOSEAPP: The application is using a file that must be replaced,
            // the system is being serviced, or system resources are exhausted.
            RegisterApplicationRestart(nullptr, RESTART_NO_CRASH | RESTART_NO_HANG);
            return TRUE;
        case WM_ENDSESSION:
            _exitReason = L"Windows is shutting down or signing out (WM_ENDSESSION)";
            if (!_settingsOnly)
            {
                _app.Logic().LeaveRun();
                // An update closes us the same way. After that the programs go on.
                _finalizeSessionPersistence(WI_IsFlagClear(lParam, ENDSESSION_CLOSEAPP));
            }
            _skipPersistence = true;
            PostQuitMessage(0);
            return 0;
        default:
            // We'll want to receive this message when explorer.exe restarts
            // so that we can re-add our icon to the notification area.
            // This unfortunately isn't a switch case because we register the
            // message at runtime.
            if (message == WM_TASKBARCREATED)
            {
                _notificationIconShown = false;
                if (!_settingsOnly)
                {
                    _checkWindowsForNotificationIcon();
                }
                return 0;
            }
        }
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
    }

    return DefWindowProcW(window, message, wParam, lParam);
}

// The periodic save exists so a crash or a forced shutdown doesn't lose what we
// would have written on the way out. That's worth doing for remembered window
// geometry too, not just for persisted layouts.
bool WindowEmperor::_shouldPersistPeriodically(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings)
{
    // rememberWindowGeometry is a window setting, so it lives on
    // WindowSettings rather than on GlobalAppSettings.
    return settings.GlobalSettings().ShouldUsePersistedLayout() ||
           settings.WindowSettingsDefaults().RememberWindowGeometry();
}

void WindowEmperor::_setupSessionPersistence(bool enabled)
{
    if (!enabled)
    {
        _persistStateTimer.Stop();
        return;
    }

    // Configurable, because what this costs depends entirely on how much
    // scrollback the panes are holding: the buffer capture below writes the
    // whole of it, uncapped.
    // Seconds, because a minute of lost scrollback is a lot when the whole point
    // of the setting is choosing how much you are prepared to lose. The floor is
    // 5s rather than 1s: a pass costs a fraction of a millisecond at median but
    // walks every pane, and a once-a-second walk is a cost with no matching
    // benefit. The ceiling is the old 240 minutes.
    auto seconds = _app.Logic().Settings().GlobalSettings().BufferPersistIntervalSeconds();
    seconds = std::clamp(seconds, 5, 240 * 60);

    _persistStateTimer.Interval(std::chrono::seconds(seconds));
    _persistStateTimer.Tick([&](auto&&, auto&&) {
        // Kicked off first and deliberately not waited on. Each window hands
        // the process walking to a background thread and updates its panes
        // when that finishes, so this round persists what the previous round
        // learned -- at most one interval stale, and costing the UI nothing.
        for (const auto& w : _windows)
        {
            w->Logic().RefreshResumeCommands();
        }

        _persistState(ApplicationState::SharedInstance());
        _persistBuffers();
        // ...unless this does it first.
        _persistSoon();
    });
    _persistStateTimer.Start();
}

// What runs besides the windows, as the settings have it.
void WindowEmperor::_setupServices(const CascadiaSettings& settings)
{
    // All of it belongs to the process with the terminals.
    if (_settingsOnly)
    {
        return;
    }

    _setupGlobalHotkeys();
    _checkWindowsForNotificationIcon();
    _setupSessionPersistence(_shouldPersistPeriodically(settings));
    _setupControlPipe(settings.GlobalSettings());
    _registerLinks(settings.GlobalSettings().MullionLinks());
    _settingsProcess->KeepReady(settings.WindowSettingsDefaults().SettingsUIHost() == SettingsUIHost::Window);
}

// The page in the process of the Settings shows more than what is in the file.
void WindowEmperor::_shareOutsideControl() const
{
    if (const auto& control = _controlPipeAsking->Control(); control && _settingsProcess && _settingsProcess->IsVisible())
    {
        _settingsProcess->Tell({ .kind = ::Mullion::SettingsProcess::Kind::OutsideControl, .argument = std::wstring{ control.Share() } });
    }
}

void WindowEmperor::_fromSettings(const HWND sender, const ::Mullion::SettingsProcess::Message& message)
{
    using Kind = ::Mullion::SettingsProcess::Kind;
    switch (message.kind)
    {
    case Kind::Ready:
        _settingsProcess->Receive(sender, message);
        _shareOutsideControl();
        break;
    case Kind::OutsideControl:
        if (const auto& control = _controlPipeAsking->Control())
        {
            control.Fulfil(winrt::hstring{ message.argument });
        }
        break;
    case Kind::State:
        ApplicationState::SharedInstance().MergeSettingsState(winrt::hstring{ message.argument });
        break;
    case Kind::StreamerMode:
        winrt::Microsoft::Terminal::Control::StreamerMode::On(message.on);
        break;
    case Kind::OutsideTest:
        if (const auto window = _mostRecentWindow())
        {
            window->Logic().OutsideTest();
        }
        break;
    default:
        break;
    }
}

void WindowEmperor::_settingsEnded()
{
    const auto ended = _settingsProcess ? _settingsProcess->OnEnded() : std::nullopt;
    if (!ended || !ended->crashed)
    {
        return;
    }
    _app.Logic().SettingsCrashed(ended->processId, ended->exitCode);
    if (!ended->askedFrom)
    {
        return;
    }
    auto target = _mostRecentWindow();
    for (const auto& host : _windows)
    {
        if (const auto window = host->GetWindow(); window && reinterpret_cast<uint64_t>(window->GetHandle()) == ended->askedFrom)
        {
            target = host.get();
        }
    }
    if (target)
    {
        target->Logic().SettingsEnded();
    }
}

bool WindowEmperor::SettingsOnly() const noexcept
{
    return _settingsOnly;
}

bool WindowEmperor::StartsHidden() const noexcept
{
    return _startsHidden;
}

HWND WindowEmperor::_findTerminals() const noexcept
{
    return _terminalsClass.empty() ? nullptr : FindWindowW(_terminalsClass.c_str(), nullptr);
}

void WindowEmperor::_followTerminals()
{
    if (auto process = SettingsProcess::OpenProcessOf(_findTerminals()))
    {
        _terminals.wait.reset();
        _terminals = SettingsProcess::WatchProcess(std::move(process), _window.get(), WM_TERMINALS_ENDED);
    }
}

void WindowEmperor::SettingsAreReady()
{
    if (_startsHidden && !_terminals.process)
    {
        // Nobody is there to show us.
        PostQuitMessage(0);
        return;
    }
    SettingsProcess::SendSoon(_findTerminals(), _window.get(), { .kind = ::Mullion::SettingsProcess::Kind::Ready, .on = !_startsHidden });
    if (_startsHidden)
    {
        // It may be hours until somebody wants to see them.
        SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
    }
}

void WindowEmperor::_fromTerminals(const ::Mullion::SettingsProcess::Message& message)
{
    using Kind = ::Mullion::SettingsProcess::Kind;
    const auto host = _mostRecentWindow();
    switch (message.kind)
    {
    case Kind::Hello:
        _followTerminals();
        // Otherwise it's told once there is something to show.
        if (host)
        {
            SettingsAreReady();
        }
        break;
    case Kind::Show:
        if (!host)
        {
            break;
        }
        if (_startsHidden)
        {
            SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
            ApplicationState::SharedInstance().Reload();
        }
        winrt::Microsoft::Terminal::Control::StreamerMode::On(message.on);
        host->Logic().ShowSettings(winrt::hstring{ message.page }, winrt::hstring{ message.argument }, message.index);
        host->ShowBeside(reinterpret_cast<HWND>(message.window));
        _startsHidden = false;
        SettingsAreReady();
        break;
    case Kind::Leave:
        if (_startsHidden)
        {
            PostQuitMessage(0);
        }
        break;
    case Kind::StreamerMode:
        winrt::Microsoft::Terminal::Control::StreamerMode::On(message.on);
        break;
    case Kind::OutsideControl:
        winrt::Microsoft::Terminal::Settings::Model::OutsideControl::SharedInstance().Show(winrt::hstring{ message.argument });
        break;
    default:
        break;
    }
}

void WindowEmperor::_terminalsEnded()
{
    DWORD exitCode = 0;
    if (!_terminals.process || !GetExitCodeProcess(_terminals.process.get(), &exitCode) || exitCode == STILL_ACTIVE)
    {
        return;
    }
    _terminals.wait.reset();
    _terminals = {};

    using Then = ::Mullion::SettingsProcess::Then;
    switch (::Mullion::SettingsProcess::WhenTerminalsEnd(!::Mullion::RunRecord::IsCrash(exitCode), !_startsHidden))
    {
    case Then::Leave:
        PostQuitMessage(0);
        break;
    case Then::Ask:
        if (const auto host = _mostRecentWindow())
        {
            host->Logic().CloseWindow();
        }
        break;
    case Then::Stay:
        break;
    }
}

void WindowEmperor::_openSettingsOnly()
{
    _followTerminals();
    _app.Logic().OutsideTestRequested([this](auto&&, auto&&) {
        SettingsProcess::SendSoon(_findTerminals(), _window.get(), { .kind = ::Mullion::SettingsProcess::Kind::OutsideTest });
    });
    const auto outside = winrt::Microsoft::Terminal::Settings::Model::OutsideControl::SharedInstance();
    outside.Wishes([this](const winrt::hstring& wish) {
        SettingsProcess::SendSoon(_findTerminals(), _window.get(), { .kind = ::Mullion::SettingsProcess::Kind::OutsideControl, .argument = std::wstring{ wish } });
    });
    _outsideChanged = outside.Changed(winrt::auto_revoke, [this](auto&&, auto&&) {
        FollowOutsideControl();
    });

    // SettingsUITab, and not SettingsUI, which can ask for another window.
    ActionAndArgs action;
    action.Action(ShortcutAction::OpenSettings);
    action.Args(OpenSettingsArgs{ SettingsTarget::SettingsUITab });

    winrt::TerminalApp::WindowRequestedArgs request{ 0, winrt::TerminalApp::CommandlineArgs{} };
    request.StartupActions(winrt::single_threaded_vector<ActionAndArgs>({ std::move(action) }));
    CreateNewWindow(std::move(request));
}

// Saves the windows a moment after the last change to their tabs and panes, so that a crash
// doesn't bring back those of a few minutes ago. The text in them can wait for the other timer.
void WindowEmperor::_persistSoon()
{
    if (_settingsOnly)
    {
        return;
    }

    _persistSoonTimer.Stop();
    _persistSoonTimer.Interval(3s);
    _persistSoonTimer.Tick([this](auto&&, auto&&) {
        _persistSoonTimer.Stop();
        for (const auto& w : _windows)
        {
            // Not while one is still being restored. What was saved before would be lost.
            if (!w->Logic().GetWindowLayout())
            {
                _persistSoonTimer.Start();
                return;
            }
        }
        if (!_windows.empty())
        {
            _persistState(ApplicationState::SharedInstance());
        }
    });
    _persistSoonTimer.Start();
}

// Programs that were opened in the last moments before a crash are in no saved window. They get
// a tab each, once those windows are back.
void WindowEmperor::_takeBackProgramsSoon()
{
    _takeBackTimer.Interval(500ms);
    _takeBackTimer.Tick([this](auto&&, auto&&) {
        for (const auto& w : _windows)
        {
            if (!w->Logic().GetWindowLayout())
            {
                return;
            }
        }
        _takeBackTimer.Stop();
        if (!_windows.empty())
        {
            _takeBackPrograms();
        }
    });
    _takeBackTimer.Start();
}

void WindowEmperor::_takeBackPrograms()
{
    const auto logic = _app.Logic();
    for (const auto& session : TerminalConnection::ConptyConnection::KeptSessions())
    {
        // Those that were running without a window before have their place in the settings.
        const auto isFromCrash = !session.Stays || (logic.RestoresWindows() && session.Since + 5 >= logic.LastRunEnded());
        if (session.HasPane || !session.IsRunning || !isFromCrash)
        {
            continue;
        }
        // See _keepProgramsRunning.
        const std::wstring_view description{ session.Description };
        const winrt::hstring profile{ description.substr(0, description.find(L'\n')) };
        const auto id = winrt::hstring{ fmt::format(FMT_COMPILE(L"{}"), session.Id) };
        winrt::hstring args[] = { L"wt", L"-w", L"0", L"new-tab", L"--sessionId", id, L"-p", profile };
        const auto count = profile == winrt::to_hstring(winrt::guid{}) ? std::size(args) - 2 : std::size(args);
        _dispatchCommandlineCommon({ &args[0], gsl::narrow_cast<uint32_t>(count) }, {}, {}, SW_SHOWNORMAL);
    }
}

void WindowEmperor::_persistState(const ApplicationState& state, const bool leaving) const
{
    // GH#12633: Window geometry is remembered independently of the layout, so
    // this runs whatever `firstWindowPreference` says. Each window checks its
    // own `rememberWindowGeometry` setting before writing anything.
    for (const auto& w : _windows)
    {
        w->PersistWindowGeometry();
    }

    // Calling an `ApplicationState` setter triggers a write to state.json.
    // With this if condition we avoid an unnecessary write when persistence is disabled.
    if (state.PersistedWindowLayouts())
    {
        state.PersistedWindowLayouts(nullptr);
    }

    // While it runs this is for a crash as well, whatever the next normal start is to restore.
    if (!leaving || _app.Logic().Settings().GlobalSettings().FirstWindowPreference() != FirstWindowPreference::DefaultProfile)
    {
        for (const auto& w : _windows)
        {
            w->Logic().PersistState();
        }
    }

    // Ensure to write the state.json
    state.Flush();

    // The activity log batches on a short timer, so the last launch before
    // a close -- often the interesting one -- would otherwise be dropped when
    // the timer is torn down with records still queued.
    _flushActivityLog();
}

// Each module links its own copy of the activity log's queue (ActivityLog.h,
// on Configure), so flushing this one alone left TerminalApp's pane and tab
// rows and TerminalConnection's launch and exit rows to die with the process.
void WindowEmperor::_flushActivityLog() const
{
    try
    {
        _app.Logic().FlushActivityLog();
    }
    CATCH_LOG();
    try
    {
        winrt::Microsoft::Terminal::TerminalConnection::ConptyConnection::FlushActivityLog();
    }
    CATCH_LOG();
    ::Microsoft::Terminal::ActivityLog::Flush();
}

// The process is leaving its message loop. Every window still open goes with
// it, without each closing on its own, so this row names every terminal
// session that ends here -- a quit, the last window closing, Windows ending
// the session, or nothing left to do after a handoff.
void WindowEmperor::_recordAppExit() const
{
    try
    {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        if (!AL::Enabled())
        {
            return;
        }

        AL::Entry entry;
        entry.kind = AL::Kind::AppExit;
        entry.pid = GetCurrentProcessId();
        // _windowCount, not _windows: with a persisted layout the last window
        // is kept in _windows after it closes, so that it can be saved.
        entry.reason = !_exitReason.empty() ? _exitReason :
                       _windowCount <= 0    ? std::wstring{ L"the last window closed" } :
                                              std::wstring{ L"quit: every window closes at once" };
        uint32_t panes{ 0 };
        for (const auto& host : _windows)
        {
            try
            {
                for (const auto& pane : host->Logic().ControlPipeListPanes({}))
                {
                    panes++;
                    if (pane.SessionId != winrt::guid{})
                    {
                        if (!entry.sessions.empty())
                        {
                            entry.sessions += L',';
                        }
                        entry.sessions += ::Microsoft::Console::Utils::GuidToString(pane.SessionId);
                    }
                }
            }
            CATCH_LOG();
        }
        entry.paneCount = panes;
        entry.detail = fmt::format(FMT_COMPILE(L"{} window(s) still open"), _windows.size());
        AL::Record(entry);
    }
    CATCH_LOG();
}

// The periodic half of buffer persistence. Upstream only ever writes buffers
// on the way out, so a crash, a BSOD or an End Task loses every pane's
// scrollback while the layout -- saved on this same timer -- survives.
//
// Each control does its own write on a background thread (see
// TermControl::PersistToPathInBackground). Serializing a pane writes its whole
// scrollback with no cap, so doing this inline every few minutes would be a
// hitch the user can feel. A pane without new text writes nothing. Nothing waits for the results: whatever is still
// in flight when the next round comes is skipped by the control's own guard.
void WindowEmperor::_persistBuffers() const
{
    using namespace std::string_view_literals;

    const auto globals = _app.Logic().Settings().GlobalSettings();
    if (!globals.PersistBufferPeriodically() ||
        globals.FirstWindowPreference() != FirstWindowPreference::PersistedLayoutAndContent)
    {
        return;
    }

    const std::filesystem::path settingsDirectory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
    const auto admin = _app.Logic().IsRunningElevated();
    const auto filenamePrefix = admin ? L"elevated_"sv : L"buffer_"sv;

    uint32_t paneCount = 0;

    for (const auto& w : _windows)
    {
        for (const auto pane : w->Logic().Panes())
        {
            try
            {
                const auto term = pane.try_as<winrt::TerminalApp::ITerminalPaneContent>();
                if (!term)
                {
                    continue;
                }
                const auto control = term.GetTermControl();
                if (!control)
                {
                    continue;
                }
                const auto connection = control.Connection();
                if (!connection)
                {
                    continue;
                }
                const auto sessionId = connection.SessionId();
                if (sessionId == winrt::guid{})
                {
                    continue;
                }

                const auto path = settingsDirectory / fmt::format(FMT_COMPILE(L"{}{}.txt"), filenamePrefix, sessionId);
                control.PersistToPathInBackground(winrt::hstring{ path.native() }, admin);
                ++paneCount;
            }
            CATCH_LOG();
        }
    }

    // Both numbers describe the PREVIOUS pass, and deliberately so: this one's
    // writes are still running on their own threads. Timing this loop instead
    // would report ~0 forever, since all it does is hand the work off.
    const auto micros = winrt::Microsoft::Terminal::Control::TermControl::TakePersistMicroseconds();
    _recordPersistCost(paneCount, _bufferBytesOnDisk(settingsDirectory, filenamePrefix), micros);
}

// Total size of the buffer files currently on disk. Sampled at the START of a
// pass, so it reports what the PREVIOUS pass wrote -- this pass's writes are
// still running on their own threads. That is the honest number to show
// anyway: it's what persistence is costing in storage right now.
int64_t WindowEmperor::_bufferBytesOnDisk(const std::filesystem::path& settingsDirectory, std::wstring_view filenamePrefix) const
{
    int64_t total = 0;
    const auto filter = fmt::format(FMT_COMPILE(L"{}\\{}*"), settingsDirectory.native(), filenamePrefix);

    WIN32_FIND_DATAW ffd;
    const wil::unique_hfind handle{ FindFirstFileExW(filter.c_str(), FindExInfoBasic, &ffd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH) };
    if (!handle)
    {
        return 0;
    }
    do
    {
        total += (static_cast<int64_t>(ffd.nFileSizeHigh) << 32) | ffd.nFileSizeLow;
    } while (FindNextFileW(handle.get(), &ffd));

    return total;
}

// A rolling week of what persistence has cost, so the Settings page can draw
// it rather than leave the user guessing. Its own file, not part of
// state.json: this is a log, and a log that fails to parse must never be able
// to take the app's real state down with it.
void WindowEmperor::_recordPersistCost(uint32_t panes, int64_t bytes, int64_t elapsedMicros) const
try
{
    const std::filesystem::path path{ std::filesystem::path{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } } / L"persistence-timings.json" };

    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto oldest = now - (7 * 24 * 60 * 60);

    winrt::Windows::Data::Json::JsonArray kept;
    if (const auto contents = til::io::read_file_as_utf8_string_if_exists(path); !contents.empty())
    {
        winrt::Windows::Data::Json::JsonArray parsed{ nullptr };
        if (winrt::Windows::Data::Json::JsonArray::TryParse(winrt::hstring{ til::u8u16(contents) }, parsed))
        {
            for (const auto& item : parsed)
            {
                if (item.ValueType() == winrt::Windows::Data::Json::JsonValueType::Object &&
                    static_cast<int64_t>(item.GetObject().GetNamedNumber(L"t", 0)) >= oldest)
                {
                    kept.Append(item);
                }
            }
        }
    }

    winrt::Windows::Data::Json::JsonObject entry;
    entry.SetNamedValue(L"t", winrt::Windows::Data::Json::JsonValue::CreateNumberValue(static_cast<double>(now)));
    entry.SetNamedValue(L"us", winrt::Windows::Data::Json::JsonValue::CreateNumberValue(static_cast<double>(elapsedMicros)));
    entry.SetNamedValue(L"bytes", winrt::Windows::Data::Json::JsonValue::CreateNumberValue(static_cast<double>(bytes)));
    entry.SetNamedValue(L"panes", winrt::Windows::Data::Json::JsonValue::CreateNumberValue(panes));
    kept.Append(entry);

    til::io::write_utf8_string_to_file_atomic(path, til::u16u8(std::wstring_view{ kept.Stringify() }));
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
}

// Writes the scrollback of every pane in a window to "buffer_{guid}.txt", for
// TerminalPage::_MakeTerminalPane to read back. Returns the names of the files.
std::vector<std::wstring> WindowEmperor::_writePaneBuffers(AppHost& host) const
{
    using namespace std::string_view_literals;

    const std::filesystem::path settingsDirectory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
    const auto admin = _app.Logic().IsRunningElevated();
    const auto filenamePrefix = admin ? L"elevated_"sv : L"buffer_"sv;
    std::vector<std::wstring> filenames;

    for (const auto pane : host.Logic().Panes())
    {
        try
        {
            const auto term = pane.try_as<winrt::TerminalApp::ITerminalPaneContent>();
            if (!term)
            {
                continue;
            }
            const auto control = term.GetTermControl();
            if (!control)
            {
                continue;
            }
            const auto connection = control.Connection();
            if (!connection)
            {
                continue;
            }
            const auto sessionId = connection.SessionId();
            if (sessionId == winrt::guid{})
            {
                continue;
            }

            auto filename = fmt::format(FMT_COMPILE(L"{}{}.txt"), filenamePrefix, sessionId);
            const auto path = settingsDirectory / filename;

            // Also if there's nothing new to write, because then the file from before is still good.
            filenames.emplace_back(std::move(filename));
            control.PersistToPath(winrt::hstring{ path.native() }, admin);
        }
        CATCH_LOG();
    }

    return filenames;
}

// For panes whose profile says that their program goes on when the window is closed. The
// handover also writes the pane's text, whether or not windows are restored with their content:
// it belongs to the program as much as its screen does.
void WindowEmperor::_keepProgramsRunning(AppHost& host) const
{
    // Their console host would have to run from a folder that the user can write to without being
    // an administrator.
    if (_app.Logic().IsRunningElevated())
    {
        return;
    }

    const std::filesystem::path settingsDirectory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
    for (const auto pane : host.Logic().Panes())
    {
        try
        {
            const auto term = pane.try_as<winrt::TerminalApp::ITerminalPaneContent>();
            const auto control = term ? term.GetTermControl() : nullptr;
            const auto connection = control ? control.Connection() : nullptr;
            if (!connection)
            {
                continue;
            }

            const auto path = settingsDirectory / fmt::format(FMT_COMPILE(L"buffer_{}.txt"), connection.SessionId());
            const auto profile = term.GetProfile();
            const auto description = fmt::format(FMT_COMPILE(L"{}\n{}"), profile ? profile.Guid() : winrt::guid{}, control.Title());
            control.KeepRunning(winrt::hstring{ path.native() }, winrt::hstring{ description });
        }
        CATCH_LOG();
    }
}

// Called for a window that is closing while the app stays up, before its panes
// are torn down. Only the last window used to be saved, so closing a full one
// first and a forgotten one second lost everything in the full one.
void WindowEmperor::_rememberClosedWindow(AppHost& host)
try
{
    const auto logic = host.Logic();
    const auto name = logic.WindowProperties().WindowName();

    // No layout means the window's last tab closed, and no newTab action that
    // it held nothing but Settings. Neither is worth offering again.
    const auto layoutWithTabs = [&]() -> WindowLayout {
        if (const auto layout = logic.GetWindowLayout())
        {
            for (const auto& action : layout.TabLayout())
            {
                if (action.Action() == ShortcutAction::NewTab)
                {
                    return layout;
                }
            }
        }
        return nullptr;
    };
    if (!layoutWithTabs())
    {
        return;
    }

    // Out of sight first: what follows takes a moment, and this window was told
    // to close.
    ::ShowWindow(host.GetWindow()->GetHandle(), SW_HIDE);

    // The other windows wait for this, so not as long as on the way out. Panes
    // that don't answer keep the command that was last captured for them.
    logic.CaptureResumeCommandsNow(1500);
    const auto layout = layoutWithTabs();
    if (!layout)
    {
        return;
    }

    _keepProgramsRunning(host);

    const auto state = ApplicationState::SharedInstance();
    if (_app.Logic().Settings().GlobalSettings().FirstWindowPreference() == FirstWindowPreference::PersistedLayoutAndContent)
    {
        _writePaneBuffers(host);
    }

    ClosedWindow closed{ .at = std::chrono::steady_clock::now(), .layout = layout, .name = name };
    if (name.empty())
    {
        layout.Title(logic.Title());
        state.AddRecentlyClosedWindow(layout);
    }
    else
    {
        // A named window has a place of its own to be saved in. Saved a second
        // time, now that the resume commands are in.
        state.SaveWorkspace(name, layout);

        ActionAndArgs action;
        action.Action(ShortcutAction::OpenWorkspace);
        action.Args(OpenWorkspaceArgs{ name });
        WindowLayout stub;
        stub.TabLayout(winrt::single_threaded_vector<ActionAndArgs>({ action }));
        closed.layout = stub;
    }
    _closedWindows.emplace_back(std::move(closed));
}
CATCH_LOG()

// Closing every window one after another is how people quit, and what the
// promotion of a new build asks for. Those windows are one session, whichever
// of them happened to be last, so the next launch restores all of them: every
// window that closed no more than half a minute before the one after it.
void WindowEmperor::_restoreWindowsClosedOnTheWayOut(const ApplicationState& state) const
try
{
    static constexpr auto maxGap = 30s;

    // Not set unless the app is exiting because its last window closed. On a
    // quit, or when Windows ends the session, the windows that count are the
    // ones still open.
    if (!_lastWindowClosedAt || _windowCount > 0)
    {
        return;
    }

    std::set<winrt::hstring> openNames;
    for (const auto& w : _windows)
    {
        openNames.emplace(w->Logic().WindowProperties().WindowName());
    }

    auto next = *_lastWindowClosedAt;
    auto restored = false;
    for (auto it = _closedWindows.rbegin(); it != _closedWindows.rend() && next - it->at <= maxGap; ++it)
    {
        next = it->at;

        // Skip the ones that were opened again since. An unnamed window left the
        // list when that happened; a named one is open, or closed once more.
        const auto wanted = it->name.empty() ? state.RemoveRecentlyClosedWindow(it->layout) : openNames.emplace(it->name).second;
        if (wanted)
        {
            state.AppendPersistedWindowLayout(it->layout);
            restored = true;
        }
    }

    if (restored)
    {
        state.Flush();
    }
}
CATCH_LOG()

void WindowEmperor::_finalizeSessionPersistence(const bool signingOut) const
{
    using namespace std::string_view_literals;

    if (_skipPersistence)
    {
        // We received WM_ENDSESSION and persisted the state.
        // We don't need to persist it again.
        return;
    }

    const auto state = ApplicationState::SharedInstance();

    const auto firstWindowPreference = _app.Logic().Settings().GlobalSettings().FirstWindowPreference();
    const auto wantsPersistence = firstWindowPreference != FirstWindowPreference::DefaultProfile;

    // Work out what each pane is running BEFORE the layout is written, so the
    // resume command rides along in the same action the pane is restored from.
    // Only worth anything when a layout is actually being kept -- and this is
    // the last moment the windows still exist to be asked.
    if (wantsPersistence)
    {
        for (const auto& w : _windows)
        {
            w->Logic().CaptureResumeCommandsNow(5000);
        }
    }

    _persistState(state, true);

    if (wantsPersistence)
    {
        _restoreWindowsClosedOnTheWayOut(state);
    }

    // Windows ends every program when the user signs out, so there is nothing to keep.
    if (!signingOut)
    {
        for (const auto& w : _windows)
        {
            _keepProgramsRunning(*w);
        }
    }

    // If we neither need a cleanup nor want to persist, we can exit early.
    if (!_needsPersistenceCleanup && !wantsPersistence)
    {
        return;
    }

    const std::filesystem::path settingsDirectory{ std::wstring_view{ CascadiaSettings::SettingsDirectory() } };
    const auto admin = _app.Logic().IsRunningElevated();
    const auto filenamePrefix = admin ? L"elevated_"sv : L"buffer_"sv;
    const auto persistBuffers = firstWindowPreference == FirstWindowPreference::PersistedLayoutAndContent;
    const auto unsentPrefix = admin ? L"unsent-elevated_"sv : L"unsent_"sv;
    std::unordered_set<std::wstring, til::transparent_hstring_hash, til::transparent_hstring_equal_to> bufferFilenames;
    // Text typed into an agent and not sent (TerminalPage.UnsentText.cpp). Goes with the layout,
    // whether or not what is on the screen is kept.
    std::unordered_set<std::wstring, til::transparent_hstring_hash, til::transparent_hstring_equal_to> unsentFilenames;

    if (persistBuffers)
    {
        // Persist all terminal buffers to "buffer_{guid}.txt" files.
        // We remember the filenames so that we can clean up old ones later.
        for (const auto& w : _windows)
        {
            for (auto& filename : _writePaneBuffers(*w))
            {
                bufferFilenames.emplace(std::move(filename));
            }
        }
    }

    if (wantsPersistence)
    {
        // Windows that closed earlier wrote theirs then, and need them when they
        // are opened again: recently closed ones, saved workspaces, and those that
        // _restoreWindowsClosedOnTheWayOut just queued for the next launch.
        const auto keep = [&](const WindowLayout& layout) {
            const auto actions = layout ? layout.TabLayout() : nullptr;
            if (!actions)
            {
                return;
            }
            for (const auto& action : actions)
            {
                INewContentArgs content{ nullptr };
                if (const auto newTab = action.Args().try_as<NewTabArgs>())
                {
                    content = newTab.ContentArgs();
                }
                else if (const auto splitPane = action.Args().try_as<SplitPaneArgs>())
                {
                    content = splitPane.ContentArgs();
                }
                if (const auto terminal = content ? content.try_as<NewTerminalArgs>() : nullptr)
                {
                    if (const auto sessionId = terminal.SessionId(); sessionId != winrt::guid{})
                    {
                        if (persistBuffers)
                        {
                            bufferFilenames.emplace(fmt::format(FMT_COMPILE(L"{}{}.txt"), filenamePrefix, sessionId));
                        }
                        unsentFilenames.emplace(fmt::format(FMT_COMPILE(L"{}{}.txt"), unsentPrefix, sessionId));
                    }
                }
            }
        };
        for (const auto& layouts : { state.RecentlyClosedWindows(), state.PersistedWindowLayouts() })
        {
            if (layouts)
            {
                for (const auto& layout : layouts)
                {
                    keep(layout);
                }
            }
        }
        if (const auto workspaces = state.AllPersistedWorkspaces())
        {
            for (const auto& workspace : workspaces)
            {
                keep(workspace.Value());
            }
        }
    }

    // Now remove the "buffer_{guid}.txt" files that shouldn't be there.
    for (const auto& session : winrt::Microsoft::Terminal::TerminalConnection::ConptyConnection::KeptSessions())
    {
        bufferFilenames.emplace(fmt::format(FMT_COMPILE(L"{}{}.txt"), filenamePrefix, session.Id));
        unsentFilenames.emplace(fmt::format(FMT_COMPILE(L"{}{}.txt"), unsentPrefix, session.Id));
    }

    const auto removeOthers = [&](const std::wstring_view prefix, const auto& filenames) {
        const auto filter = fmt::format(FMT_COMPILE(L"{}\\{}*"), settingsDirectory.native(), prefix);

        // This could also use std::filesystem::directory_iterator.
        // I was just slightly bothered by how it doesn't have a O(1) .filename()
        // function, even though the underlying Win32 APIs provide it for free.
        // Both work fine.
        WIN32_FIND_DATAW ffd;
        const wil::unique_hfind handle{ FindFirstFileExW(filter.c_str(), FindExInfoBasic, &ffd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH) };
        if (!handle)
        {
            return;
        }

        do
        {
            const auto nameLen = wcsnlen_s(&ffd.cFileName[0], ARRAYSIZE(ffd.cFileName));
            const std::wstring_view filename{ &ffd.cFileName[0], nameLen };
            if (!filenames.contains(filename))
            {
                std::filesystem::remove(settingsDirectory / filename);
            }
        } while (FindNextFileW(handle.get(), &ffd));
    };
    if (_needsPersistenceCleanup)
    {
        removeOthers(filenamePrefix, bufferFilenames);
    }
    // What somebody typed is not left lying around for a pane that will not come back.
    removeOthers(unsentPrefix, unsentFilenames);
}

void WindowEmperor::_notificationAreaMenuRequested(const WPARAM wParam)
{
    const auto menu = CreatePopupMenu();
    if (!menu)
    {
        assert(false);
        return;
    }

    static constexpr MENUINFO mi{
        .cbSize = sizeof(MENUINFO),
        .fMask = MIM_STYLE | MIM_APPLYTOSUBMENUS | MIM_MENUDATA,
        .dwStyle = MNS_NOTIFYBYPOS,
    };
    SetMenuInfo(menu, &mi);

    // The "Focus Terminal" menu item.
    AppendMenuW(menu, MF_STRING, 0, RS_(L"NotificationIconFocusTerminal").c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, L"");

    // A submenu to focus a specific window. Lists all windows that we manage.
    if (const auto submenu = CreatePopupMenu())
    {
        static constexpr MENUINFO submenuInfo{
            .cbSize = sizeof(MENUINFO),
            .fMask = MIM_MENUDATA,
            .dwStyle = MNS_NOTIFYBYPOS,
        };
        SetMenuInfo(submenu, &submenuInfo);

        std::wstring displayText;
        displayText.reserve(64);

        for (const auto& host : _windows)
        {
            const auto logic = host->Logic();
            const auto props = logic.WindowProperties();
            const auto id = props.WindowId();

            displayText.clear();
            fmt::format_to(std::back_inserter(displayText), L"#{}", id);
            if (const auto title = logic.Title(); !title.empty())
            {
                fmt::format_to(std::back_inserter(displayText), L": {}", title);
            }
            if (const auto name = props.WindowName(); !name.empty())
            {
                fmt::format_to(std::back_inserter(displayText), L" [{}]", name);
            }

            AppendMenuW(submenu, MF_STRING, gsl::narrow_cast<UINT_PTR>(id), displayText.c_str());
        }

        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(submenu), RS_(L"NotificationIconWindowSubmenu").c_str());
    }

    // We'll need to set our window to the foreground before calling
    // TrackPopupMenuEx or else the menu won't dismiss when clicking away.
    SetForegroundWindow(_window.get());

    // User can select menu items with the left and right buttons.
    const auto rightAlign = GetSystemMetrics(SM_MENUDROPALIGNMENT) != 0;
    const UINT uFlags = TPM_RIGHTBUTTON | (rightAlign ? TPM_RIGHTALIGN : TPM_LEFTALIGN);
    TrackPopupMenuEx(menu, uFlags, GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam), _window.get(), nullptr);

    if (_currentWindowMenu)
    {
        // This will recursively destroy the submenu(s) as well.
        DestroyMenu(_currentWindowMenu);
    }
    _currentWindowMenu = menu;
}

void WindowEmperor::_notificationAreaMenuClicked(const WPARAM wParam, const LPARAM lParam) const
{
    const auto menu = reinterpret_cast<HMENU>(lParam);
    const auto menuItemIndex = LOWORD(wParam);
    const auto windowId = GetMenuItemID(menu, menuItemIndex);

    // _notificationAreaMenuRequested constructs each menu item with an ID
    // that is either 0 for "Focus Terminal" or >0 for a specific window ID.
    // This works well for us because valid window IDs are always >0.
    SummonWindowSelectionArgs args;
    args.WindowID = windowId;
    args.SummonBehavior.ToggleVisibility(false);
    args.SummonBehavior.MoveToCurrentDesktop(false);
    args.SummonBehavior.ToMonitor(winrt::TerminalApp::MonitorBehavior::InPlace);
    std::ignore = _summonWindow(std::move(args));
}

#pragma endregion
#pragma region GlobalHotkeys

void WindowEmperor::_hotkeyPressed(const long hotkeyIndex)
{
    if (hotkeyIndex < 0 || static_cast<size_t>(hotkeyIndex) > _hotkeys.size())
    {
        return;
    }

    const auto& summonArgs = til::at(_hotkeys, hotkeyIndex);

    // desktop:any - MoveToCurrentDesktop=false, OnCurrentDesktop=false
    // desktop:toCurrent - MoveToCurrentDesktop=true, OnCurrentDesktop=false
    // desktop:onCurrent - MoveToCurrentDesktop=false, OnCurrentDesktop=true
    SummonWindowSelectionArgs args;
    args.WindowName = summonArgs.Name();
    args.OnCurrentDesktop = summonArgs.Desktop() == DesktopBehavior::OnCurrent;
    args.SummonBehavior.MoveToCurrentDesktop(summonArgs.Desktop() == DesktopBehavior::ToCurrent);
    args.SummonBehavior.ToggleVisibility(summonArgs.ToggleVisibility());
    args.SummonBehavior.DropdownDuration(summonArgs.DropdownDuration());

    switch (summonArgs.Monitor())
    {
    case MonitorBehavior::Any:
        args.SummonBehavior.ToMonitor(TerminalApp::MonitorBehavior::InPlace);
        break;
    case MonitorBehavior::ToCurrent:
        args.SummonBehavior.ToMonitor(TerminalApp::MonitorBehavior::ToCurrent);
        break;
    case MonitorBehavior::ToMouse:
        args.SummonBehavior.ToMonitor(TerminalApp::MonitorBehavior::ToMouse);
        break;
    }

    if (_summonWindow(args))
    {
        return;
    }

    hstring argv[] = { L"wt", L"-w", summonArgs.Name() };
    if (argv[2].empty())
    {
        argv[2] = L"new";
    }

    const wil::unique_environstrings_ptr envMem{ GetEnvironmentStringsW() };
    const auto env = stringFromDoubleNullTerminated(envMem.get());
    const auto cwd = wil::GetCurrentDirectoryW<std::wstring>();
    _dispatchCommandlineCommon(argv, cwd, env, SW_SHOWDEFAULT);
}

void WindowEmperor::_registerHotKey(const int index, const winrt::Microsoft::Terminal::Control::KeyChord& hotkey) noexcept
{
    const auto vkey = hotkey.Vkey();
    auto hotkeyFlags = MOD_NOREPEAT;
    {
        const auto modifiers = hotkey.Modifiers();
        WI_SetFlagIf(hotkeyFlags, MOD_WIN, WI_IsFlagSet(modifiers, VirtualKeyModifiers::Windows));
        WI_SetFlagIf(hotkeyFlags, MOD_ALT, WI_IsFlagSet(modifiers, VirtualKeyModifiers::Menu));
        WI_SetFlagIf(hotkeyFlags, MOD_CONTROL, WI_IsFlagSet(modifiers, VirtualKeyModifiers::Control));
        WI_SetFlagIf(hotkeyFlags, MOD_SHIFT, WI_IsFlagSet(modifiers, VirtualKeyModifiers::Shift));
    }

    // TODO GH#8888: We should display a warning of some kind if this fails.
    // This can fail if something else already bound this hotkey.
    LOG_IF_WIN32_BOOL_FALSE(::RegisterHotKey(_window.get(), index, hotkeyFlags, vkey));
}

// Method Description:
// - Call UnregisterHotKey once for each previously registered hotkey.
// Return Value:
// - <none>
void WindowEmperor::_unregisterHotKey(const int index) noexcept
{
    LOG_IF_WIN32_BOOL_FALSE(::UnregisterHotKey(_window.get(), index));
}

void WindowEmperor::_setupGlobalHotkeys()
{
    // Unregister all previously registered hotkeys.
    //
    // RegisterHotKey(), will not unregister hotkeys automatically.
    // If a hotkey with a given HWND and ID combination already exists
    // then a duplicate one will be added, which we don't want.
    // (Additionally we want to remove hotkeys that were removed from the settings.)
    for (auto i = 0, count = gsl::narrow_cast<int>(_hotkeys.size()); i < count; ++i)
    {
        _unregisterHotKey(i);
    }

    _hotkeys.clear();

    // Re-register all current hotkeys.
    for (const auto& [keyChord, cmd] : _app.Logic().GlobalHotkeys())
    {
        if (auto summonArgs = cmd.ActionAndArgs().Args().try_as<Settings::Model::GlobalSummonArgs>())
        {
            const auto index = gsl::narrow_cast<int>(_hotkeys.size());
            _registerHotKey(index, keyChord);
            _hotkeys.emplace_back(summonArgs);
        }
    }
}

#pragma endregion

#pragma region NotificationIcon

void WindowEmperor::_checkWindowsForNotificationIcon()
{
    // We need to check some conditions to show the notification icon.
    //
    // * If there's a Quake window somewhere, we'll want to keep the
    //   notification icon.
    // * There's two settings - MinimizeToNotificationArea and
    //   AlwaysShowNotificationIcon. If either one of them are true, we want to
    //   make sure there's a notification icon.
    //
    // If both are false, we want to remove our icon from the notification area.
    // When we remove our icon from the notification area, we'll also want to
    // re-summon any hidden windows, but right now we're not keeping track of
    // who's hidden, so just summon them all. Tracking the work to do a "summon
    // all minimized" in GH#10448
    //
    // To avoid races between us thinking the settings updated, and the windows
    // themselves getting the new settings, only ask the app logic for the
    // RequestsTrayIcon setting value, and combine that with the result of each
    // window (which won't change during a settings reload).
    const auto settings = _app.Logic().Settings();
    const auto globals = settings.GlobalSettings();
    auto needsIcon = globals.AlwaysShowNotificationIcon() || settings.WindowSettingsDefaults().MinimizeToNotificationArea();
    if (!needsIcon)
    {
        for (const auto& host : _windows)
        {
            needsIcon |= host->Logic().IsQuakeWindow();
        }
    }

    if (_notificationIconShown == needsIcon)
    {
        return;
    }

    if (needsIcon)
    {
        Shell_NotifyIconW(NIM_ADD, &_notificationIcon);
        Shell_NotifyIconW(NIM_SETVERSION, &_notificationIcon);
    }
    else
    {
        Shell_NotifyIconW(NIM_DELETE, &_notificationIcon);
        // If we no longer want the tray icon, but we did have one, then quick
        // re-summon all our windows, so they don't get lost when the icon
        // disappears forever.
        _summonAllWindows();
    }

    _notificationIconShown = needsIcon;
}

#pragma endregion
