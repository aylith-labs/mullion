// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ResourceSampler.h"
#include "../inc/ResourceLog.h"

#include <psapi.h>
#include <tlhelp32.h>

namespace AL = ::Microsoft::Terminal::ActivityLog;
namespace RL = ::Microsoft::Terminal::ResourceLog;

static constexpr DWORD IntervalMs = 60 * 1000;
static constexpr DWORD WindowMs = 10 * 1000;

static uint64_t _ticks(const FILETIME& time) noexcept
{
    return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

static double _milliseconds(uint64_t ticks) noexcept
{
    return static_cast<double>(ticks) / 10000.0;
}

static std::wstring _timestamp()
{
    SYSTEMTIME st{};
    GetSystemTime(&st);
    return fmt::format(FMT_COMPILE(L"{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z"), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

static void _append(const std::string& line)
{
    const auto path{ RL::Path() };
    if (path.empty())
    {
        return;
    }

    std::error_code ec;
    if (const auto size{ std::filesystem::file_size(path, ec) }; !ec && size > RL::MaxFileBytes)
    {
        std::filesystem::rename(path, RL::Path(RL::RotatedFilename), ec);
    }

    // One append-only write per line, so two Terminals sharing the file cannot
    // tear each other's lines. Same reasoning as ActivityLog.cpp.
    const wil::unique_hfile file{ CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) };
    if (file)
    {
        DWORD written{ 0 };
        LOG_IF_WIN32_BOOL_FALSE(WriteFile(file.get(), line.data(), gsl::narrow_cast<DWORD>(line.size()), &written, nullptr));
    }
}

ResourceSampler::ResourceSampler(std::function<uint64_t()> outputBytes) :
    _outputBytes{ std::move(outputBytes) }
{
    _timer.reset(CreateThreadpoolTimer(
        [](PTP_CALLBACK_INSTANCE, PVOID context, PTP_TIMER) noexcept {
            static_cast<ResourceSampler*>(context)->_tick();
        },
        this,
        nullptr));
    THROW_LAST_ERROR_IF_NULL(_timer);

    // Negative is relative to now. The first tick only takes the starting point.
    ULARGE_INTEGER due{};
    due.QuadPart = static_cast<ULONGLONG>(-static_cast<int64_t>(IntervalMs) * 10000);
    FILETIME dueTime{ due.LowPart, due.HighPart };
    SetThreadpoolTimer(_timer.get(), &dueTime, IntervalMs, WindowMs);
}

// The thread's own name, or the module its code started in: a driver's worker
// threads have no name, but "nvwgf2umx.dll" says whose they are.
std::wstring ResourceSampler::_threadName(HANDLE thread, DWORD id) const
{
    if (id == _uiThreadId)
    {
        return std::wstring{ RL::UIThread };
    }

    wil::unique_hlocal_string description;
    if (SUCCEEDED(GetThreadDescription(thread, &description)) && description && *description.get())
    {
        return description.get();
    }

    using NtQueryInformationThreadFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static const auto query = reinterpret_cast<NtQueryInformationThreadFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    static constexpr ULONG ThreadQuerySetWin32StartAddress = 9;
    void* start{ nullptr };
    HMODULE module{ nullptr };
    if (query && query(thread, ThreadQuerySetWin32StartAddress, &start, sizeof(start), nullptr) >= 0 && start &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(start), &module))
    {
        return std::filesystem::path{ wil::GetModuleFileNameW<std::wstring>(module) }.filename().wstring();
    }
    return L"unknown";
}

ResourceSampler::Reading ResourceSampler::_read() const
{
    Reading reading;
    reading.outputBytes = _outputBytes();

    const auto pid{ GetCurrentProcessId() };
    const wil::unique_hfile snapshot{ CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0) };
    THROW_LAST_ERROR_IF(!snapshot);
    THREADENTRY32 entry{ .dwSize = sizeof(entry) };
    for (auto more = Thread32First(snapshot.get(), &entry); more; more = Thread32Next(snapshot.get(), &entry))
    {
        if (entry.th32OwnerProcessID != pid)
        {
            continue;
        }
        const wil::unique_handle thread{ OpenThread(THREAD_QUERY_INFORMATION, FALSE, entry.th32ThreadID) };
        FILETIME created{}, exited{}, kernel{}, user{};
        // A thread can end between the snapshot and here; its time shows up
        // under EndedThreads.
        if (thread && GetThreadTimes(thread.get(), &created, &exited, &kernel, &user))
        {
            reading.threads.emplace(entry.th32ThreadID, Thread{ _ticks(created), _ticks(kernel) + _ticks(user), _threadName(thread.get(), entry.th32ThreadID) });
        }
    }

    // After the threads, so the process total covers at least what they add up to.
    FILETIME created{}, exited{}, kernel{}, user{};
    THROW_IF_WIN32_BOOL_FALSE(GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user));
    reading.cpu = _ticks(kernel) + _ticks(user);
    ULONGLONG now{ 0 };
    QueryUnbiasedInterruptTime(&now);
    reading.time = now;
    return reading;
}

void ResourceSampler::_tick() noexcept
try
{
    if (!AL::Enabled())
    {
        // Turning it back on starts a new interval rather than one long line
        // covering the time nobody wanted recorded.
        _previous.reset();
        return;
    }

    auto current{ _read() };
    if (!_previous)
    {
        _previous = std::move(current);
        return;
    }
    const auto previous{ std::exchange(_previous, std::move(current)) };
    const auto& now{ *_previous };

    RL::Sample sample;
    sample.timestamp = _timestamp();
    sample.pid = GetCurrentProcessId();
    sample.seconds = _milliseconds(now.time - previous->time) / 1000.0;
    sample.cpuMs = _milliseconds(now.cpu - previous->cpu);
    sample.outputBytes = now.outputBytes - previous->outputBytes;
    sample.threads = gsl::narrow_cast<uint32_t>(now.threads.size());

    auto unaccounted{ sample.cpuMs };
    for (const auto& [id, thread] : now.threads)
    {
        // Windows reuses thread ids, so the creation time decides whether this
        // is the thread the last reading saw.
        const auto before{ previous->threads.find(id) };
        const auto known{ before != previous->threads.end() && before->second.created == thread.created };
        const auto ms{ _milliseconds(thread.cpu - (known ? before->second.cpu : 0)) };
        if (ms > 0)
        {
            sample.threadMs[thread.name] += ms;
            unaccounted -= ms;
        }
    }
    if (unaccounted > 0)
    {
        sample.threadMs[std::wstring{ RL::EndedThreads }] = unaccounted;
    }

    PROCESS_MEMORY_COUNTERS_EX memory{ .cb = sizeof(memory) };
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), sizeof(memory)))
    {
        sample.privateBytes = memory.PrivateUsage;
        sample.workingSetBytes = memory.WorkingSetSize;
    }
    DWORD handles{ 0 };
    if (GetProcessHandleCount(GetCurrentProcess(), &handles))
    {
        sample.handles = handles;
    }

    _append(RL::FormatLine(sample));
}
CATCH_LOG()
