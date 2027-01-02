// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "SettingsProcess.h"
#include "../inc/RunRecord.h"

#include <til/string.h>

using namespace std::chrono_literals;
namespace Protocol = ::Mullion::SettingsProcess;

// Long enough that it isn't in the way of a start, or of closing the window before.
static constexpr auto delay = 4s;
// One that isn't ready by then never will be.
static constexpr uint64_t startMilliseconds = 30'000;

SettingsProcess::SettingsProcess(const HWND window, std::wstring className, const UINT ended) :
    _own{ window },
    _className{ std::move(className) },
    _endedMessage{ ended }
{
    // They have outlived a crash of the one before us, or somebody has started them by hand.
    if (const auto theirs = FindWindowW(_className.c_str(), nullptr))
    {
        if (auto process = OpenProcessOf(theirs))
        {
            _follow(std::move(process));
            SendSoon(theirs, _own, { .kind = Protocol::Kind::Hello });
        }
    }
}

SettingsProcess::~SettingsProcess() = default;

void SettingsProcess::KeepReady(const bool wanted)
{
    if (_wanted == wanted)
    {
        return;
    }
    _wanted = wanted;
    if (wanted)
    {
        _startSoon();
    }
    else
    {
        _timer.Stop();
        Tell({ .kind = Protocol::Kind::Leave });
    }
}

bool SettingsProcess::Show(Protocol::Message request)
try
{
    request.kind = Protocol::Kind::Show;
    _request = std::move(request);
    _askedFrom = _request->window;
    _triedAgain = false;
    if (!_watch.process)
    {
        _start(true);
    }
    else if (!_window)
    {
        if (GetTickCount64() - _since > startMilliseconds)
        {
            // OnEnded starts another one.
            LOG_IF_WIN32_BOOL_FALSE(TerminateProcess(_watch.process.get(), 1));
        }
        else
        {
            LOG_IF_WIN32_BOOL_FALSE(SetPriorityClass(_watch.process.get(), NORMAL_PRIORITY_CLASS));
        }
    }
    // Otherwise it couldn't come to the front.
    AllowSetForegroundWindow(_watch.processId);
    Tell(*_request);
    return true;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    _request.reset();
    return false;
}

void SettingsProcess::Receive(const HWND sender, const Protocol::Message& message)
{
    if (message.kind != Protocol::Kind::Ready)
    {
        return;
    }

    if (DWORD processId = 0; GetWindowThreadProcessId(sender, &processId) && processId != _watch.processId)
    {
        auto process = OpenProcessOf(sender);
        if (!process)
        {
            return;
        }
        _follow(std::move(process));
    }
    const auto isFirst = std::exchange(_window, sender) != sender;
    _visible = message.on;
    if (isFirst && _request)
    {
        Tell(*_request);
    }
    else if (_visible)
    {
        _request.reset();
    }
}

void SettingsProcess::Tell(const Protocol::Message& message) const
{
    if (_window)
    {
        // If nobody has seen it yet, then nothing is lost, and OnEnded starts another one.
        SendSoon(_window, _own, message, message.kind == Protocol::Kind::Show && !_visible);
    }
}

bool SettingsProcess::IsVisible() const noexcept
{
    return _visible;
}

std::optional<SettingsProcess::Ended> SettingsProcess::OnEnded()
{
    DWORD exitCode = 0;
    if (!_watch.process || !GetExitCodeProcess(_watch.process.get(), &exitCode) || exitCode == STILL_ACTIVE)
    {
        // A message about the one before this one.
        return std::nullopt;
    }

    Ended ended{ .processId = _watch.processId, .exitCode = exitCode, .crashed = ::Mullion::RunRecord::IsCrash(exitCode) };
    const auto seen = _visible || _request;
    if (ended.crashed && seen)
    {
        ended.askedFrom = _askedFrom;
    }
    const auto wasReady = _window != nullptr;
    _watch.wait.reset();
    _watch = {};
    _window = nullptr;
    _visible = false;

    if (_request && !ended.crashed && !_triedAgain)
    {
        // They were on their way out when the user asked for them.
        _triedAgain = true;
        try
        {
            _start(true);
            AllowSetForegroundWindow(_watch.processId);
            return ended;
        }
        CATCH_LOG()
    }
    _request.reset();
    if (Protocol::KeepsReady(_wanted, ended.crashed || !wasReady, seen))
    {
        _startSoon();
    }
    return ended;
}

void SettingsProcess::_start(const bool somebodyWaits)
{
    _timer.Stop();
    const auto path = wil::GetModuleFileNameW<std::wstring>(nullptr);
    auto commandline = fmt::format(FMT_COMPILE(L"\"{}\" {} {}"), path, Protocol::Argument, Protocol::HiddenArgument);
    STARTUPINFOW startup{ .cb = sizeof(startup) };
    wil::unique_process_information process;
    THROW_IF_WIN32_BOOL_FALSE(CreateProcessW(path.c_str(), commandline.data(), nullptr, nullptr, FALSE, somebodyWaits ? 0 : BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &startup, &process));
    _follow(wil::unique_handle{ std::exchange(process.hProcess, nullptr) });
}

void SettingsProcess::_startSoon()
{
    _timer.Stop();
    _timer.Interval(delay);
    _timer.Tick([this](auto&&, auto&&) {
        _timer.Stop();
        if (_wanted && !_watch.process)
        {
            try
            {
                _start(false);
            }
            CATCH_LOG()
        }
    });
    _timer.Start();
}

void SettingsProcess::_follow(wil::unique_handle process)
{
    _window = nullptr;
    _visible = false;
    _watch.wait.reset();
    _watch = WatchProcess(std::move(process), _own, _endedMessage);
    _since = GetTickCount64();
}

// In the background, because the other side may be busy, and nothing here has to wait for it.
safe_void_coroutine SettingsProcess::SendSoon(const HWND to, const HWND from, Protocol::Message message, const bool endIfItHangs)
{
    co_await winrt::resume_background();
    if (!Send(to, from, message) && endIfItHangs && IsHungAppWindow(to))
    {
        DWORD processId = 0;
        GetWindowThreadProcessId(to, &processId);
        if (const wil::unique_handle process{ OpenProcess(PROCESS_TERMINATE, FALSE, processId) })
        {
            LOG_IF_WIN32_BOOL_FALSE(TerminateProcess(process.get(), 1));
        }
    }
}

bool SettingsProcess::Send(const HWND to, const HWND from, const Protocol::Message& message) noexcept
try
{
    const auto text = Protocol::Serialize(message);
    const COPYDATASTRUCT data{
        .dwData = Protocol::Magic,
        .cbData = gsl::narrow<DWORD>(text.size() * sizeof(wchar_t)),
        .lpData = const_cast<wchar_t*>(text.data()),
    };
    return to && SendMessageTimeoutW(to, WM_COPYDATA, reinterpret_cast<WPARAM>(from), reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 5000, nullptr);
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

std::optional<Protocol::Message> SettingsProcess::Read(const HWND sender, const COPYDATASTRUCT& data) noexcept
try
{
    if (data.dwData != Protocol::Magic || !data.lpData || data.cbData % sizeof(wchar_t) || !OpenProcessOf(sender))
    {
        return std::nullopt;
    }
    return Protocol::Parse({ static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t) });
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return std::nullopt;
}

SettingsProcess::Watch SettingsProcess::WatchProcess(wil::unique_handle process, const HWND window, const UINT message)
{
    struct Context
    {
        HWND window;
        UINT message;
    };

    Watch watch{ .process = std::move(process) };
    watch.processId = GetProcessId(watch.process.get());
    auto context = std::make_unique<Context>(Context{ window, message });
    watch.wait.reset(CreateThreadpoolWait(
        [](PTP_CALLBACK_INSTANCE, void* parameter, PTP_WAIT, TP_WAIT_RESULT) noexcept {
            const auto context = static_cast<Context*>(parameter);
            PostMessageW(context->window, context->message, 0, 0);
        },
        context.get(),
        nullptr));
    THROW_LAST_ERROR_IF(!watch.wait);
    // One for each process that is started. It's not worth keeping track of them.
    context.release();
    SetThreadpoolWait(watch.wait.get(), watch.process.get(), nullptr);
    return watch;
}

// Only if it's the same program. Whoever can pretend to be that could also write the files that the
// two of them share.
wil::unique_handle SettingsProcess::OpenProcessOf(const HWND window)
{
    DWORD processId = 0;
    if (!window || !GetWindowThreadProcessId(window, &processId))
    {
        return {};
    }
    wil::unique_handle process{ OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId) };
    if (!process || !til::equals_insensitive_ascii(wil::QueryFullProcessImageNameW<std::wstring>(process.get()), wil::GetModuleFileNameW<std::wstring>(nullptr)))
    {
        return {};
    }
    return process;
}
