// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Mullion's side of mullion-reader.exe: starts it when there is something to read, gives
// it one item, and waits for the answer no longer than the item may take. A reader that
// crashes, hangs or says nonsense is ended, its item counts as unreadable, and the next
// item gets a new one.
//
// A reader may do little: it can't write to files or the registry of the user (low
// integrity), has no privileges, can't start programs, and ends with Mullion.
//
// Needs nothing but Windows and WIL, so the tests use it as it is. Call it from a
// background thread: it blocks.

#pragma once

#include <windows.h>

#include <wil/resource.h>
#include <wil/stl.h>
#include <wil/win32_helpers.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "ReaderProtocol.h"

namespace Mullion::Reader
{
    enum class Outcome
    {
        Ok,
        Unreadable,
        TooLarge,
        // The reader ended while it had the item.
        Crashed,
        // It took too long, and was ended.
        TimedOut,
        // It answered with something that can't be.
        Nonsense,
        // None could be started, or all were busy for too long.
        NoReader,
        // Nobody wants it any more.
        Cancelled,
    };

    constexpr std::wstring_view ToString(const Outcome outcome) noexcept
    {
        switch (outcome)
        {
        case Outcome::Ok:
            return L"ok";
        case Outcome::Unreadable:
            return L"unreadable";
        case Outcome::TooLarge:
            return L"too large";
        case Outcome::Crashed:
            return L"crashed";
        case Outcome::TimedOut:
            return L"timed out";
        case Outcome::Nonsense:
            return L"nonsense";
        case Outcome::Cancelled:
            return L"cancelled";
        default:
            return L"no reader";
        }
    }

    // One thing to read.
    struct Job
    {
        Op op{ Op::Ping };
        uint32_t flags{ 0 };
        std::wstring_view text;
        // What is read: a file that is open for reading, or these bytes.
        HANDLE file{ nullptr };
        std::span<const std::byte> bytes;
        uint64_t maxPixels{ 0 };
        uint32_t maxWidth{ 0 };
        uint32_t maxHeight{ 0 };
        uint32_t page{ 0 };
        std::chrono::milliseconds limit{ 10000 };
        // An event that ends the wait.
        HANDLE cancel{ nullptr };
        // A picture that a program sends to its terminal, which shows nothing else until it is
        // read. One of the readers is kept for these, whatever else there is to read.
        bool forTerminal{ false };
        // Where reply.bytes bytes go. The reply was found sensible before this is called.
        std::function<std::byte*(const Reply& reply)> place;
    };

    struct Answer
    {
        Outcome outcome{ Outcome::NoReader };
        Reply reply{};
        // How the reader ended, if it crashed.
        DWORD exitCode{ 0 };
        std::wstring_view Message() const noexcept
        {
            return { &reply.message[0], std::min<size_t>(reply.messageLength, std::size(reply.message)) };
        }
    };

    namespace details
    {
        using Clock = std::chrono::steady_clock;

        // The token of this process without its privileges and without being an
        // administrator, at low integrity.
        inline wil::unique_handle RestrictedToken() noexcept
        {
            wil::unique_handle own;
            wil::unique_handle token;
            BYTE admins[SECURITY_MAX_SID_SIZE];
            BYTE low[SECURITY_MAX_SID_SIZE];
            DWORD adminsSize = sizeof(admins);
            DWORD lowSize = sizeof(low);
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT, own.put()) ||
                !CreateWellKnownSid(WinBuiltinAdministratorsSid, nullptr, &admins[0], &adminsSize) ||
                !CreateWellKnownSid(WinLowLabelSid, nullptr, &low[0], &lowSize))
            {
                return {};
            }
            SID_AND_ATTRIBUTES deny{ &admins[0], 0 };
            if (!CreateRestrictedToken(own.get(), DISABLE_MAX_PRIVILEGE, 1, &deny, 0, nullptr, 0, nullptr, token.put()))
            {
                return {};
            }
            TOKEN_MANDATORY_LABEL label{ { &low[0], SE_GROUP_INTEGRITY } };
            if (!SetTokenInformation(token.get(), TokenIntegrityLevel, &label, sizeof(label) + lowSize))
            {
                return {};
            }
            return token;
        }

        // Only what Windows itself needs. What else is in there may be secret.
        inline std::wstring Environment()
        {
            std::wstring block;
            for (const auto name : { L"ALLUSERSPROFILE", L"LOCALAPPDATA", L"MULLION_READER_TEST", L"Path", L"ProgramData", L"SystemDrive", L"SystemRoot", L"TEMP", L"TMP", L"USERPROFILE", L"windir" })
            {
                const auto length = GetEnvironmentVariableW(name, nullptr, 0);
                if (!length)
                {
                    continue;
                }
                std::wstring value(length, L'\0');
                value.resize(GetEnvironmentVariableW(name, value.data(), length));
                block.append(name).append(1, L'=').append(value).append(1, L'\0');
            }
            block.append(1, L'\0');
            return block;
        }

        // A reader that runs.
        class Process
        {
        public:
            Process(const Process&) = delete;
            Process& operator=(const Process&) = delete;

            ~Process()
            {
                if (_process)
                {
                    TerminateProcess(_process.get(), 0);
                }
            }

            static std::unique_ptr<Process> Start(const std::filesystem::path& exe)
            {
                std::unique_ptr<Process> self{ new Process };
                wil::unique_hfile theirs;
                if (!self->_connect(theirs) || !self->_launch(exe, theirs.get()))
                {
                    return nullptr;
                }
                return self;
            }

            bool Alive() const noexcept
            {
                return WaitForSingleObject(_process.get(), 0) == WAIT_TIMEOUT;
            }

            Answer Ask(const Job& job)
            {
                const auto deadline = Clock::now() + job.limit;
                _cancel = job.cancel;

                Request request;
                request.op = job.op;
                request.flags = job.flags & ~Flags::InputIsFile;
                request.textLength = static_cast<uint32_t>(job.text.size());
                request.maxPixels = job.maxPixels;
                request.maxWidth = job.maxWidth;
                request.maxHeight = job.maxHeight;
                request.page = job.page;
                if (job.text.size() > MaxText || !_giveInput(job, request))
                {
                    return { .outcome = Outcome::TooLarge };
                }

                Answer answer;
                auto io = _send(&request, sizeof(request), deadline);
                if (io == Io::Ok && !job.text.empty())
                {
                    io = _send(job.text.data(), job.text.size() * sizeof(wchar_t), deadline);
                }
                if (io == Io::Ok)
                {
                    io = _receive(&answer.reply, sizeof(answer.reply), deadline);
                }
                if (io != Io::Ok)
                {
                    return _ended(io);
                }
                if (!IsSensible(request, answer.reply))
                {
                    return { .outcome = Outcome::Nonsense };
                }
                answer.outcome = answer.reply.status == Status::Ok         ? Outcome::Ok :
                                 answer.reply.status == Status::Unreadable ? Outcome::Unreadable :
                                                                             Outcome::TooLarge;
                if (answer.reply.bytes == 0)
                {
                    return answer;
                }

                const auto place = job.place ? job.place(answer.reply) : nullptr;
                Delivery delivery;
                wil::unique_handle section;
                if (place)
                {
                    section = _share(answer.reply.bytes);
                    HANDLE remote = nullptr;
                    if (section && DuplicateHandle(GetCurrentProcess(), section.get(), _process.get(), &remote, FILE_MAP_WRITE, FALSE, 0))
                    {
                        delivery.section = reinterpret_cast<uintptr_t>(remote);
                    }
                }
                Done done;
                io = _send(&delivery, sizeof(delivery), deadline);
                if (io == Io::Ok)
                {
                    io = _receive(&done, sizeof(done), deadline);
                }
                if (io != Io::Ok)
                {
                    return _ended(io);
                }
                if (done.magic != Magic)
                {
                    return { .outcome = Outcome::Nonsense };
                }
                if (!delivery.section)
                {
                    answer.outcome = Outcome::TooLarge;
                    return answer;
                }
                if (!done.written)
                {
                    // Only the beginning of the file was good.
                    answer.outcome = Outcome::Unreadable;
                    return answer;
                }
                const wil::unique_mapview_ptr<std::byte> view{ static_cast<std::byte*>(MapViewOfFile(section.get(), FILE_MAP_READ, 0, 0, static_cast<size_t>(answer.reply.bytes))) };
                if (!view)
                {
                    answer.outcome = Outcome::TooLarge;
                    return answer;
                }
                memcpy(place, view.get(), static_cast<size_t>(answer.reply.bytes));
                return answer;
            }

            DWORD Id() const noexcept
            {
                return GetProcessId(_process.get());
            }

            Clock::time_point lastUse{ Clock::now() };
            // Why it may do as much as Mullion itself. 0 if it may not.
            DWORD unrestricted{ ERROR_SUCCESS };

        private:
            enum class Io
            {
                Ok,
                Ended,
                Late,
                Cancelled
            };

            Process() = default;

            bool _connect(wil::unique_hfile& theirs)
            {
                static std::atomic<uint32_t> count{ 0 };
                LARGE_INTEGER now{};
                QueryPerformanceCounter(&now);
                const auto name = L"\\\\.\\pipe\\mullion-reader-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(reinterpret_cast<uintptr_t>(&count)) + L"-" + std::to_wstring(++count) + L"-" + std::to_wstring(now.QuadPart);
                _pipe.reset(CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_BYTE | PIPE_REJECT_REMOTE_CLIENTS, 1, 0x10000, 0x10000, 0, nullptr));
                _event.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
                if (!_pipe || !_event)
                {
                    return false;
                }
                SECURITY_ATTRIBUTES inherit{ sizeof(inherit), nullptr, TRUE };
                theirs.reset(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, &inherit, OPEN_EXISTING, 0, nullptr));
                return theirs.is_valid();
            }

            bool _launch(const std::filesystem::path& exe, HANDLE theirs)
            {
                _job.reset(CreateJobObjectW(nullptr, nullptr));
                JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
                limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
                limits.BasicLimitInformation.ActiveProcessLimit = 1;
                // The largest picture a terminal takes is 400 MB of pixels, and turning it needs them twice.
                limits.ProcessMemoryLimit = static_cast<SIZE_T>(sizeof(void*) == 8 ? 1280ull * 1024 * 1024 : 1024ull * 1024 * 1024);
                if (!_job || !SetInformationJobObject(_job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
                {
                    return false;
                }

                SIZE_T size = 0;
                InitializeProcThreadAttributeList(nullptr, 4, 0, &size);
                const auto memory = std::make_unique<std::byte[]>(size);
                STARTUPINFOEXW startup{};
                startup.StartupInfo.cb = sizeof(startup);
                // No "busy" pointer because a picture is read.
                startup.StartupInfo.dwFlags = STARTF_FORCEOFFFEEDBACK;
                startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.get());
                if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 4, 0, &size))
                {
                    return false;
                }
                const auto cleanup = wil::scope_exit([&]() noexcept { DeleteProcThreadAttributeList(startup.lpAttributeList); });

                HANDLE jobs[]{ _job.get() };
                HANDLE handles[]{ theirs };
                DWORD64 mitigations = PROCESS_CREATION_MITIGATION_POLICY_EXTENSION_POINT_DISABLE_ALWAYS_ON |
                                      PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_NO_LOW_LABEL_ALWAYS_ON |
                                      PROCESS_CREATION_MITIGATION_POLICY_IMAGE_LOAD_PREFER_SYSTEM32_ALWAYS_ON;
                DWORD children = PROCESS_CREATION_CHILD_PROCESS_RESTRICTED;
                if (!UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &jobs[0], sizeof(jobs), nullptr, nullptr) ||
                    !UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &handles[0], sizeof(handles), nullptr, nullptr) ||
                    !UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_MITIGATION_POLICY, &mitigations, sizeof(mitigations), nullptr, nullptr) ||
                    !UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_CHILD_PROCESS_POLICY, &children, sizeof(children), nullptr, nullptr))
                {
                    return false;
                }

                auto commandLine = L"\"" + exe.native() + L"\" " + std::to_wstring(reinterpret_cast<uintptr_t>(theirs));
                auto environment = Environment();
                wchar_t folder[MAX_PATH]{};
                GetSystemDirectoryW(&folder[0], MAX_PATH);
                static constexpr auto flags = EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW;
                wil::unique_process_information info;
                const auto token = RestrictedToken();
                if (!token || !CreateProcessAsUserW(token.get(), exe.c_str(), commandLine.data(), nullptr, nullptr, TRUE, flags, environment.data(), &folder[0], &startup.StartupInfo, info.addressof()))
                {
                    // Without the token it is still a process of its own, which matters most.
                    unrestricted = std::max<DWORD>(GetLastError(), 1);
                    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, TRUE, flags, environment.data(), &folder[0], &startup.StartupInfo, info.reset_and_addressof()))
                    {
                        return false;
                    }
                }
                _process.reset(std::exchange(info.hProcess, nullptr));
                return true;
            }

            static wil::unique_handle _share(const uint64_t size) noexcept
            {
                return wil::unique_handle{ CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, static_cast<DWORD>(size >> 32), static_cast<DWORD>(size), nullptr) };
            }

            bool _giveInput(const Job& job, Request& request)
            {
                HANDLE remote = nullptr;
                if (job.file)
                {
                    LARGE_INTEGER size{};
                    if (!GetFileSizeEx(job.file, &size) || static_cast<uint64_t>(size.QuadPart) > MaxInput ||
                        !DuplicateHandle(GetCurrentProcess(), job.file, _process.get(), &remote, FILE_GENERIC_READ, FALSE, 0))
                    {
                        return false;
                    }
                    request.flags |= Flags::InputIsFile;
                    request.inputSize = static_cast<uint64_t>(size.QuadPart);
                }
                else if (!job.bytes.empty())
                {
                    if (job.bytes.size() > MaxInput)
                    {
                        return false;
                    }
                    const auto section = _share(job.bytes.size());
                    if (!section)
                    {
                        return false;
                    }
                    {
                        const wil::unique_mapview_ptr<std::byte> view{ static_cast<std::byte*>(MapViewOfFile(section.get(), FILE_MAP_WRITE, 0, 0, job.bytes.size())) };
                        if (!view)
                        {
                            return false;
                        }
                        memcpy(view.get(), job.bytes.data(), job.bytes.size());
                    }
                    if (!DuplicateHandle(GetCurrentProcess(), section.get(), _process.get(), &remote, FILE_MAP_READ, FALSE, 0))
                    {
                        return false;
                    }
                    request.inputSize = job.bytes.size();
                }
                request.input = reinterpret_cast<uintptr_t>(remote);
                return true;
            }

            Io _send(const void* data, const size_t size, const Clock::time_point deadline)
            {
                return _transfer(true, const_cast<void*>(data), size, deadline);
            }

            Io _receive(void* data, const size_t size, const Clock::time_point deadline)
            {
                return _transfer(false, data, size, deadline);
            }

            Io _transfer(const bool write, void* data, size_t size, const Clock::time_point deadline)
            {
                auto at = static_cast<std::byte*>(data);
                while (size)
                {
                    OVERLAPPED overlapped{};
                    overlapped.hEvent = _event.get();
                    ResetEvent(_event.get());
                    const auto part = static_cast<DWORD>(std::min<size_t>(size, 0x10000));
                    const auto started = write ? WriteFile(_pipe.get(), at, part, nullptr, &overlapped) : ReadFile(_pipe.get(), at, part, nullptr, &overlapped);
                    if (!started && GetLastError() != ERROR_IO_PENDING)
                    {
                        return Io::Ended;
                    }
                    const HANDLE handles[]{ _event.get(), _process.get(), _cancel };
                    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
                    const auto wait = WaitForMultipleObjects(_cancel ? 3 : 2, &handles[0], FALSE, static_cast<DWORD>(std::clamp<int64_t>(left, 0, 600000)));
                    if (wait != WAIT_OBJECT_0)
                    {
                        // Windows still has our memory until this is over.
                        CancelIoEx(_pipe.get(), &overlapped);
                    }
                    DWORD done = 0;
                    if (!GetOverlappedResult(_pipe.get(), &overlapped, &done, TRUE) || !done)
                    {
                        return wait == WAIT_TIMEOUT      ? Io::Late :
                               wait == WAIT_OBJECT_0 + 2 ? Io::Cancelled :
                                                           Io::Ended;
                    }
                    at += done;
                    size -= done;
                }
                return Io::Ok;
            }

            Answer _ended(const Io io)
            {
                if (io != Io::Ended)
                {
                    return { .outcome = io == Io::Late ? Outcome::TimedOut : Outcome::Cancelled };
                }
                Answer answer{ .outcome = Outcome::Crashed };
                // It closes the pipe a moment before it is gone.
                if (WaitForSingleObject(_process.get(), 1000) == WAIT_OBJECT_0)
                {
                    GetExitCodeProcess(_process.get(), &answer.exitCode);
                }
                return answer;
            }

            wil::unique_hfile _pipe;
            wil::unique_event_nothrow _event;
            wil::unique_handle _job;
            wil::unique_handle _process;
            HANDLE _cancel{ nullptr };
        };
    }

    // How many readers there are, and how long things take.
    struct Limits
    {
        size_t most{ 3 };
        // With nothing to read.
        std::chrono::milliseconds rest{ std::chrono::seconds{ 30 } };
        // Until a new one says that it is there.
        std::chrono::milliseconds start{ std::chrono::seconds{ 15 } };
        // Before the next one is started when several in a row didn't say so.
        std::chrono::milliseconds pause{ std::chrono::minutes{ 1 } };
    };

    // The readers of one part of Mullion. There are as many as there is to read at the same
    // time, up to a few, and after a while with nothing to read there is none.
    class Client
    {
    public:
        explicit Client(std::filesystem::path exe, const Limits limits = {}) :
            _exe{ std::move(exe) },
            _limits{ limits },
            _timer{ CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, void* context, PTP_TIMER) noexcept { static_cast<Client*>(context)->_endResting(); }, this, nullptr) }
        {
            // So that none of them is ever lost for want of memory.
            _resting.reserve(_limits.most);
        }

        Client(const Client&) = delete;
        Client& operator=(const Client&) = delete;

        // Called with what went wrong, other than with the item itself.
        std::function<void(const Job&, const Answer&)> report;
        // Called with the error when a reader had to be started without restrictions.
        std::function<void(DWORD)> unrestricted;

        Answer Run(const Job& job) noexcept
        {
            Answer answer;
            try
            {
                answer = _run(job);
            }
            catch (...)
            {
                // No memory for the pixels.
                answer = { .outcome = Outcome::TooLarge };
            }
            try
            {
                if (report && answer.outcome > Outcome::TooLarge && answer.outcome != Outcome::Cancelled)
                {
                    report(job, answer);
                }
            }
            catch (...)
            {
            }
            return answer;
        }

        // For tests and measurements.
        std::vector<DWORD> Resting()
        {
            const std::lock_guard lock{ _mutex };
            std::vector<DWORD> ids;
            for (const auto& reader : _resting)
            {
                ids.push_back(reader->Id());
            }
            return ids;
        }

    private:
        Answer _run(const Job& job)
        {
            auto reader = _take(job);
            if (!reader)
            {
                return { .outcome = _cancelled(job) ? Outcome::Cancelled : Outcome::NoReader };
            }
            auto gone = wil::scope_exit([&]() noexcept {
                // First the process, so that there are never more of them than we say.
                reader.reset();
                _giveBack(job, nullptr);
            });
            auto answer = reader->Ask(job);
            if (answer.outcome <= Outcome::TooLarge && reader->Alive())
            {
                gone.release();
                _giveBack(job, std::move(reader));
            }
            return answer;
        }

        // With the reader, if it can be used again.
        void _giveBack(const Job& job, std::unique_ptr<details::Process> reader) noexcept
        {
            {
                const std::lock_guard lock{ _mutex };
                _others -= job.forTerminal ? 0 : 1;
                if (reader)
                {
                    reader->lastUse = details::Clock::now();
                    _resting.push_back(std::move(reader));
                    _wakeIn(_limits.rest);
                }
                else
                {
                    --_running;
                }
            }
            // All of them: not everyone may have it.
            _freed.notify_all();
        }

        static bool _cancelled(const Job& job) noexcept
        {
            return job.cancel && WaitForSingleObject(job.cancel, 0) == WAIT_OBJECT_0;
        }

        std::unique_ptr<details::Process> _take(const Job& job)
        {
            const auto deadline = details::Clock::now() + job.limit;
            const auto mostOthers = std::max<size_t>(_limits.most, 2) - 1;
            {
                std::unique_lock lock{ _mutex };
                for (;;)
                {
                    const auto may = job.forTerminal || _others < mostOthers;
                    while (may && !_resting.empty())
                    {
                        auto reader = std::move(_resting.back());
                        _resting.pop_back();
                        if (reader->Alive())
                        {
                            _others += job.forTerminal ? 0 : 1;
                            return reader;
                        }
                        --_running;
                    }
                    const auto now = details::Clock::now();
                    if (may && _running < _limits.most)
                    {
                        if (now < _noStartBefore)
                        {
                            return nullptr;
                        }
                        break;
                    }
                    if (now >= deadline || _cancelled(job))
                    {
                        return nullptr;
                    }
                    _freed.wait_until(lock, job.cancel ? std::min(deadline, now + std::chrono::milliseconds{ 50 }) : deadline);
                }
                ++_running;
                _others += job.forTerminal ? 0 : 1;
            }
            std::unique_ptr<details::Process> reader;
            auto failed = wil::scope_exit([&]() noexcept {
                reader.reset();
                _giveBack(job, nullptr);
            });
            reader = details::Process::Start(_exe);
            // The time a PC needs to start a program isn't the item's.
            const auto outcome = reader ? reader->Ask({ .op = Op::Ping, .limit = _limits.start, .cancel = job.cancel }).outcome : Outcome::NoReader;
            if (outcome != Outcome::Cancelled)
            {
                // When something on this PC keeps them from starting, each item would wait for it.
                const std::lock_guard lock{ _mutex };
                _failedStarts = outcome == Outcome::Ok ? 0 : _failedStarts + 1;
                if (_failedStarts >= 3)
                {
                    _noStartBefore = details::Clock::now() + _limits.pause;
                }
            }
            if (outcome != Outcome::Ok)
            {
                return nullptr;
            }
            if (reader->unrestricted && unrestricted)
            {
                unrestricted(reader->unrestricted);
            }
            failed.release();
            return reader;
        }

        void _wakeIn(const std::chrono::milliseconds time) noexcept
        {
            if (_timer)
            {
                // Negative is from now on.
                ULARGE_INTEGER due{ .QuadPart = static_cast<ULONGLONG>(-(time.count() * 10000)) };
                FILETIME at{ due.LowPart, due.HighPart };
                SetThreadpoolTimer(_timer.get(), &at, 0, 1000);
            }
        }

        void _endResting() noexcept
        {
            const std::lock_guard lock{ _mutex };
            const auto now = details::Clock::now();
            // The one that rests the longest is in front.
            while (!_resting.empty() && now - _resting.front()->lastUse >= _limits.rest)
            {
                _resting.erase(_resting.begin());
                --_running;
            }
            if (!_resting.empty())
            {
                _wakeIn(std::chrono::duration_cast<std::chrono::milliseconds>(_resting.front()->lastUse + _limits.rest - now) + std::chrono::milliseconds{ 1 });
            }
        }

        std::filesystem::path _exe;
        Limits _limits;
        std::mutex _mutex;
        std::condition_variable _freed;
        std::vector<std::unique_ptr<details::Process>> _resting;
        size_t _running{ 0 };
        // Items that aren't for a terminal, and have a reader.
        size_t _others{ 0 };
        size_t _failedStarts{ 0 };
        details::Clock::time_point _noStartBefore{};
        // The last, so that it is the first to go.
        wil::unique_threadpool_timer _timer;
    };

#pragma region What Mullion asks for

    // Pixels, premultiplied BGRA.
    struct Pixels
    {
        uint32_t width{ 0 };
        uint32_t height{ 0 };
        // What the file has.
        uint32_t fullWidth{ 0 };
        uint32_t fullHeight{ 0 };
        uint32_t count{ 0 };
        std::vector<std::byte> bytes;
    };

    // With an outcome other than Ok there are no pixels.
    inline Answer ReadPixels(Client& client, Job job, Pixels& pixels)
    {
        job.place = [&](const Reply& reply) {
            pixels.bytes.resize(static_cast<size_t>(reply.bytes));
            return pixels.bytes.data();
        };
        const auto answer = client.Run(job);
        if (answer.outcome != Outcome::Ok)
        {
            pixels = {};
            return answer;
        }
        pixels.width = answer.reply.width;
        pixels.height = answer.reply.height;
        pixels.fullWidth = answer.reply.fullWidth;
        pixels.fullHeight = answer.reply.fullHeight;
        pixels.count = answer.reply.count;
        return answer;
    }

    inline Answer ReadBytes(Client& client, Job job, std::vector<std::byte>& bytes)
    {
        job.place = [&](const Reply& reply) {
            bytes.resize(static_cast<size_t>(reply.bytes));
            return bytes.data();
        };
        const auto answer = client.Run(job);
        if (answer.outcome != Outcome::Ok)
        {
            bytes.clear();
        }
        return answer;
    }

    inline Answer ReadStrings(Client& client, const Job& job, std::vector<std::wstring>& strings)
    {
        std::vector<std::byte> bytes;
        auto answer = ReadBytes(client, job, bytes);
        if (answer.outcome == Outcome::Ok)
        {
            try
            {
                if (auto unpacked = Unpack(bytes))
                {
                    strings = std::move(*unpacked);
                }
                else
                {
                    answer.outcome = Outcome::Nonsense;
                }
            }
            catch (...)
            {
                // No memory for them a second time.
                answer.outcome = Outcome::TooLarge;
            }
        }
        return answer;
    }

    inline wil::unique_hfile OpenForReading(const wchar_t* const path) noexcept
    {
        return wil::unique_hfile{ CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr) };
    }

#pragma endregion
}
