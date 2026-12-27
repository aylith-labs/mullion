// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ResourceSampler.h
//
// Once a minute, writes what this process cost to resources.jsonl; see
// ../inc/ResourceLog.h for the file and why it exists.
//
// It must not become the idle cost it measures. One threadpool timer with a wide
// window, so Windows can fold the wakeup into another one; no work on the UI
// thread; and nothing measured or written while the activity log is off.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>

class ResourceSampler
{
public:
    // Create it on the UI thread: that is the thread it reports as such.
    // `outputBytes` is asked from a threadpool thread for how much every tab has
    // printed since the process started.
    explicit ResourceSampler(std::function<uint64_t()> outputBytes);

    ResourceSampler(const ResourceSampler&) = delete;
    ResourceSampler& operator=(const ResourceSampler&) = delete;

private:
    struct Thread
    {
        uint64_t created{ 0 };
        uint64_t cpu{ 0 }; // 100ns units
        std::wstring name;
    };

    struct Reading
    {
        uint64_t time{ 0 }; // 100ns units, not counting sleep
        uint64_t cpu{ 0 }; // 100ns units
        uint64_t outputBytes{ 0 };
        std::unordered_map<DWORD, Thread> threads;
    };

    void _tick() noexcept;
    Reading _read() const;
    std::wstring _threadName(HANDLE thread, DWORD id) const;

    std::function<uint64_t()> _outputBytes;
    DWORD _uiThreadId{ GetCurrentThreadId() };
    std::optional<Reading> _previous;
    // Last, so that it is destroyed first: that waits for a running tick.
    wil::unique_threadpool_timer _timer;
};
