// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Holds on to sessions while no window shows them, and starts Mullion again after a crash. See
// KeeperProtocol.h and ../inc/KeeperRules.h.
//
// There is one for all panes, and not one for each. That's no single point of failure, because
// both sides have all handles: if the keeper crashes, every window still has its programs, and
// starts another keeper that gets the handles anew.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <gsl/gsl>

#include "KeeperProtocol.h"
#include "../inc/KeeperRules.h"
#include "../inc/KeptScreen.h"
#include "../inc/RunRecord.h"

using namespace Mullion::Keeper;
namespace Rules = Mullion::KeeperRules;
namespace KeptScreen = Mullion::KeptScreen;
namespace RunRecord = Mullion::RunRecord;

namespace
{
    // What a session printed while nobody looked. Beyond this, the oldest of it goes.
    constexpr size_t maxOutput = 32 * 1024 * 1024;
    // How long the keeper waits for the first Mullion to say something. After that it ends with the
    // last one, unless there is something to hold on to.
    constexpr DWORD idleMilliseconds = 10'000;
    // How long a console host may take to print its screen.
    constexpr DWORD screenMilliseconds = 3'000;
    constexpr size_t maxOwners = MAXIMUM_WAIT_OBJECTS - 1;

    // Seconds, without those in which the PC was asleep.
    uint64_t now() noexcept
    {
        ULONGLONG time = 0;
        QueryUnbiasedInterruptTime(&time);
        return time / 10'000'000;
    }

    class Session
    {
    public:
        // With an owner, that process reads what the session prints until it ends.
        Session(const Message& message, std::wstring text, std::string data, const DWORD owner) :
            Id{ message.session },
            Text{ std::move(text) },
            Since{ message.since },
            Owner{ owner },
            Stays{ owner == 0 || message.running != 0 },
            _pipe{ reinterpret_cast<HANDLE>(message.handles.pipe) },
            _signal{ reinterpret_cast<HANDLE>(message.handles.signal) },
            _host{ reinterpret_cast<HANDLE>(message.handles.host) },
            _client{ reinterpret_cast<HANDLE>(message.handles.client) },
            _describes{ message.count != 0 },
            _output{ std::move(data) },
            // Dropping output must not drop this: it's how the screen looked.
            _fixed{ _output.size() }
        {
            if (!owner)
            {
                _startReading();
            }
        }

        ~Session()
        {
            _stopReading();
        }

        bool IsRunning() const noexcept
        {
            return WaitForSingleObject(_client.get(), 0) == WAIT_TIMEOUT;
        }

        Rules::State State() const
        {
            return Owner == 0 ? Rules::State::Free : _reader.joinable() ? Rules::State::Claimed : Rules::State::Held;
        }

        uint32_t Flags() const
        {
            return (State() == Rules::State::Claimed ? Flags::Claimed : 0) | (Stays ? Flags::Stays : 0);
        }

        // Nobody has a window for it anymore.
        void Free()
        {
            Owner = 0;
            FreeSince = now();
        }

        // Its owner has crashed. What was on its screen is gone with it, so the console host has to
        // print it again. That happens in the order of everything else it prints.
        void TakeOver()
        {
            Free();
            Since = RunRecord::Now();
            _startReading();
            if (_describes)
            {
                DWORD written;
                _asked = WriteFile(_signal.get(), &KeptScreen::Signal, sizeof(KeptScreen::Signal), &written, nullptr) != FALSE;
            }
        }

        // From now on its output waits in the pipe.
        const std::string& Stop()
        {
            if (_asked)
            {
                const HANDLE handles[]{ _described.get(), _reader.native_handle() };
                WaitForMultipleObjects(2, &handles[0], FALSE, screenMilliseconds);
            }
            _stopReading();
            return _output;
        }

        // After Stop, if nobody got it.
        void GoOn()
        {
            _stop.ResetEvent();
            _startReading();
        }

        // After Stop. Somebody else reads it now, until that one crashes.
        void HoldFor(const DWORD owner)
        {
            Owner = owner;
            _output = {};
            _fixed = 0;
            _asked = false;
            _described.ResetEvent();
            _stop.ResetEvent();
        }

        Handles CopyTo(const HANDLE process) const
        {
            const auto copy = [&](const HANDLE handle) {
                HANDLE result = nullptr;
                THROW_IF_WIN32_BOOL_FALSE(DuplicateHandle(GetCurrentProcess(), handle, process, &result, 0, FALSE, DUPLICATE_SAME_ACCESS));
                return reinterpret_cast<uint64_t>(result);
            };
            return { copy(_pipe.get()), copy(_signal.get()), copy(_host.get()), copy(_client.get()) };
        }

        const GUID Id;
        const std::wstring Text;
        int64_t Since;
        DWORD Owner; // 0 once it's ours alone
        bool Stays;
        uint64_t FreeSince = now();

    private:
        void _startReading()
        {
            _reader = std::thread{ [this]() noexcept { _read(); } };
        }

        void _stopReading()
        {
            if (_reader.joinable())
            {
                _stop.SetEvent();
                _reader.join();
            }
        }

        void _read() noexcept
        try
        {
            const wil::unique_event event{ wil::EventOptions::ManualReset };
            const auto buffer = std::make_unique<std::array<char, 128 * 1024>>();
            for (;;)
            {
                OVERLAPPED overlapped{ .hEvent = event.get() };
                if (!ReadFile(_pipe.get(), buffer->data(), gsl::narrow_cast<DWORD>(buffer->size()), nullptr, &overlapped) && GetLastError() != ERROR_IO_PENDING)
                {
                    return;
                }
                const HANDLE handles[]{ event.get(), _stop.get() };
                const auto stopping = WaitForMultipleObjects(2, &handles[0], FALSE, INFINITE) != WAIT_OBJECT_0;
                if (stopping)
                {
                    CancelIoEx(_pipe.get(), &overlapped);
                }
                // What arrived before it was canceled still counts.
                DWORD read = 0;
                if (GetOverlappedResult(_pipe.get(), &overlapped, &read, TRUE))
                {
                    const auto before = _output.size();
                    _output.append(buffer->data(), read);
                    if (_asked && !_described.is_signaled())
                    {
                        const auto end = _output.find(KeptScreen::End, before - std::min(before, KeptScreen::End.size()));
                        if (end != std::string::npos)
                        {
                            _fixed = end + KeptScreen::End.size();
                            _described.SetEvent();
                        }
                    }
                    if (_output.size() - _fixed > maxOutput)
                    {
                        // More than it has to be, so that this doesn't happen on every read.
                        const auto end = _output.find('\n', _fixed + maxOutput / 4);
                        _output.erase(_fixed, end == std::string::npos ? maxOutput / 4 : end + 1 - _fixed);
                    }
                }
                else if (GetLastError() != ERROR_OPERATION_ABORTED)
                {
                    return;
                }
                if (stopping)
                {
                    return;
                }
            }
        }
        CATCH_LOG()

        wil::unique_handle _pipe;
        wil::unique_handle _signal;
        wil::unique_handle _host;
        wil::unique_handle _client;
        wil::unique_event _stop{ wil::EventOptions::ManualReset };
        wil::unique_event _described{ wil::EventOptions::ManualReset };
        bool _describes; // Its console host can print the screen
        std::atomic<bool> _asked{ false }; // ...and was asked to
        std::string _output; // Only the reader touches it, while there is one.
        size_t _fixed;
        std::thread _reader;
    };

    // A Mullion that runs, and has sessions here in case it crashes.
    struct Owner
    {
        DWORD processId;
        wil::unique_handle process;
        std::wstring record;
        std::wstring program;
    };

    using Sessions = std::list<std::unique_ptr<Session>>;
    using Owners = std::list<Owner>;

    void start(const std::wstring& program)
    {
        if (!program.starts_with(L"shell:"))
        {
            // The alias of a package is in a folder where nobody works.
            const auto isAlias = program.find(L"\\Microsoft\\WindowsApps\\") != std::wstring::npos;
            wchar_t home[MAX_PATH]{};
            const auto length = isAlias ? GetEnvironmentVariableW(L"USERPROFILE", &home[0], MAX_PATH) : 0;
            const auto directory = length && length < MAX_PATH ? std::wstring{ &home[0] } : program.substr(0, program.find_last_of(L'\\'));
            auto commandline = L"\"" + program + L"\"";
            STARTUPINFOW startup{ .cb = sizeof(startup) };
            wil::unique_process_information process;
            THROW_IF_WIN32_BOOL_FALSE(CreateProcessW(program.c_str(), commandline.data(), nullptr, nullptr, FALSE, 0, nullptr, directory.c_str(), &startup, &process));
            return;
        }

        // A package without an alias can only be started by its name. Nothing else here needs the shell.
        const wil::unique_hmodule shell{ LoadLibraryExW(L"shell32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32) };
        THROW_LAST_ERROR_IF(!shell);
        const auto execute = reinterpret_cast<decltype(&ShellExecuteExW)>(GetProcAddress(shell.get(), "ShellExecuteExW"));
        THROW_LAST_ERROR_IF(!execute);
        LOG_IF_FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        SHELLEXECUTEINFOW info{ .cbSize = sizeof(info) };
        info.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        info.lpFile = program.c_str();
        info.nShow = SW_SHOWNORMAL;
        THROW_IF_WIN32_BOOL_FALSE(execute(&info));
    }

    // For the next start of Mullion, which tells the user what was ended.
    std::wstring recordPath;

    // It's gone.
    void ownerEnded(const Owner& owner, Sessions& sessions)
    {
        DWORD exitCode = 0;
        LOG_IF_WIN32_BOOL_FALSE(GetExitCodeProcess(owner.process.get(), &exitCode));
        auto run = owner.record.empty() ? std::nullopt : RunRecord::Read(owner.record);
        if (run && run->processId != owner.processId)
        {
            run.reset();
        }
        const auto how = exitCode == 0 ? Rules::Exit::Cleanly : run && run->leaving ? Rules::Exit::Leaving : Rules::Exit::Crashed;

        std::erase_if(sessions, [&](const auto& session) {
            if (session->Owner != owner.processId)
            {
                return false;
            }
            switch (Rules::OwnerEnded(session->State(), session->Stays, session->IsRunning(), how))
            {
            case Rules::After::TakeOver:
                session->TakeOver();
                return false;
            case Rules::After::Free:
                session->Free();
                return false;
            default:
                return true;
            }
        });

        if (!run)
        {
            return;
        }
        recordPath = owner.record;
        if (!run->exitCode)
        {
            run->exitCode = exitCode;
            run->ended = RunRecord::Now();
            RunRecord::Write(owner.record, *run);
            if (RunRecord::MayStartAgain(*run))
            {
                start(owner.program);
            }
        }
    }

    // Nobody has taken them back. Returns how long to wait until the next one is due.
    DWORD endForgotten(Sessions& sessions)
    {
        const auto time = now();
        uint64_t left = INFINITE / 1000;
        std::vector<std::wstring> ended;
        std::erase_if(sessions, [&](const auto& session) {
            const auto end = Rules::EndsAt(session->State(), session->Stays, session->FreeSince);
            if (!end)
            {
                return false;
            }
            if (*end > time)
            {
                left = std::min(left, *end - time);
                return false;
            }
            if (session->IsRunning())
            {
                ended.push_back(session->Text.substr(session->Text.find(L'\n') + 1));
            }
            return true;
        });
        if (!ended.empty() && !recordPath.empty())
        {
            if (auto run = RunRecord::Read(recordPath))
            {
                for (const auto& name : ended)
                {
                    run->AddEnded(name);
                }
                RunRecord::Write(recordPath, *run);
            }
        }
        // A PC that was asleep makes it later, and then this is asked once more.
        return left < INFINITE / 1000 ? gsl::narrow_cast<DWORD>(left * 1000) + 1000 : INFINITE;
    }

    void checkOwners(Owners& owners, Sessions& sessions)
    {
        for (auto it = owners.begin(); it != owners.end();)
        {
            if (WaitForSingleObject(it->process.get(), 0) == WAIT_TIMEOUT)
            {
                ++it;
                continue;
            }
            try
            {
                ownerEnded(*it, sessions);
            }
            CATCH_LOG()
            it = owners.erase(it);
        }
    }

    Owner& findOwner(Owners& owners, const DWORD processId)
    {
        const auto found = std::ranges::find(owners, processId, &Owner::processId);
        if (found != owners.end())
        {
            return *found;
        }
        THROW_HR_IF(HRESULT_FROM_WIN32(ERROR_TOO_MANY_OPEN_FILES), owners.size() >= maxOwners);
        wil::unique_handle process{ OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId) };
        THROW_LAST_ERROR_IF(!process);
        return owners.emplace_back(Owner{ .processId = processId, .process = std::move(process) });
    }

    wil::unique_hfile createPipe(const wchar_t* const name)
    {
        // Only this user, nobody with fewer rights, and only from this machine.
        const auto token = wil::open_current_access_token(TOKEN_QUERY);
        const auto user = wil::get_token_information<TOKEN_USER>(token.get());
        wil::unique_hlocal_string sid;
        THROW_IF_WIN32_BOOL_FALSE(ConvertSidToStringSidW(user->User.Sid, &sid));
        std::wstring sddl{ L"D:P(A;;GA;;;" };
        sddl.append(sid.get()).append(L")S:(ML;;NRNW;;;").append(IntegrityOf(token.get()) >= SECURITY_MANDATORY_HIGH_RID ? L"HI)" : L"ME)");
        wil::unique_hlocal_security_descriptor descriptor;
        THROW_IF_WIN32_BOOL_FALSE(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr));

        SECURITY_ATTRIBUTES attributes{ .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = descriptor.get() };
        wil::unique_hfile pipe{ CreateNamedPipeW(name,
                                                 PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                                 PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                                 1,
                                                 64 * 1024,
                                                 64 * 1024,
                                                 0,
                                                 &attributes) };
        THROW_LAST_ERROR_IF(!pipe);
        return pipe;
    }

    void answer(Channel& channel, const HANDLE pipe, Sessions& sessions, Owners& owners)
    {
        ULONG processId = 0;
        THROW_IF_WIN32_BOOL_FALSE(GetNamedPipeClientProcessId(pipe, &processId));
        THROW_HR_IF(E_ACCESSDENIED, !IsTrusted(processId));

        std::wstring text;
        std::string data;
        const auto request = channel.Receive(text, data);
        // A Mullion that was started after a crash may be quicker than we noticed it.
        checkOwners(owners, sessions);
        const auto found = std::ranges::find_if(sessions, [&](const auto& session) { return IsEqualGUID(session->Id, request.session); });
        const auto state = found != sessions.end() ? (*found)->State() : Rules::State::Free;
        const auto isTheirs = state != Rules::State::Free && (*found)->Owner == processId;
        const auto mayTake = found != sessions.end() && Rules::MayTake(state, (*found)->Owner, processId);

        switch (request.op)
        {
        case Op::Put:
        case Op::Hold:
        {
            // The handles are ours in any case. This closes them if there's something wrong.
            auto session = std::make_unique<Session>(request, std::move(text), std::move(data), request.op == Op::Hold ? processId : 0);
            if (found != sessions.end() && !isTheirs)
            {
                break;
            }
            if (request.op == Op::Hold)
            {
                findOwner(owners, processId);
            }
            if (isTheirs)
            {
                sessions.erase(found);
            }
            sessions.push_back(std::move(session));
            channel.Send({ .op = Op::Ok });
            return;
        }
        case Op::Watch:
        {
            const auto lineBreak = text.find(L'\n');
            if (lineBreak == std::wstring::npos)
            {
                break;
            }
            auto& owner = findOwner(owners, processId);
            owner.record = text.substr(0, lineBreak);
            owner.program = text.substr(lineBreak + 1);
            channel.Send({ .op = Op::Ok });
            return;
        }
        case Op::Claim:
        {
            if (!mayTake)
            {
                break;
            }
            findOwner(owners, processId);
            (*found)->Owner = processId;
            channel.Send({ .op = Op::Ok, .running = (*found)->IsRunning(), .count = (*found)->Flags() });
            return;
        }
        case Op::Release:
            if (state != Rules::State::Claimed || !isTheirs)
            {
                break;
            }
            (*found)->Free();
            channel.Send({ .op = Op::Ok });
            return;
        case Op::Take:
        {
            if (!mayTake)
            {
                break;
            }
            const wil::unique_handle client{ OpenProcess(PROCESS_DUP_HANDLE, FALSE, processId) };
            THROW_LAST_ERROR_IF(!client);
            auto& session = **found;
            const auto isRunning = session.IsRunning();
            const auto hold = request.count != 0 && isRunning;
            if (hold)
            {
                findOwner(owners, processId);
            }
            const auto flags = session.Flags() | (hold ? Flags::Held : 0);
            const auto& output = session.Stop();
            try
            {
                channel.Send({ .op = Op::Ok, .session = session.Id, .handles = session.CopyTo(client.get()), .since = session.Since, .running = isRunning, .count = flags }, session.Text, output);
            }
            catch (...)
            {
                session.GoOn();
                throw;
            }
            if (hold)
            {
                session.HoldFor(processId);
            }
            else
            {
                sessions.erase(found);
            }
            return;
        }
        case Op::List:
            channel.Send({ .op = Op::Ok, .count = gsl::narrow<uint32_t>(std::ranges::count_if(sessions, [](const auto& session) { return session->State() != Rules::State::Held; })) });
            for (const auto& session : sessions)
            {
                if (session->State() != Rules::State::Held)
                {
                    channel.Send({ .op = Op::Ok, .session = session->Id, .since = session->Since, .running = session->IsRunning(), .count = session->Flags() }, session->Text);
                }
            }
            return;
        case Op::End:
            if (found == sessions.end() || (state != Rules::State::Free && !isTheirs))
            {
                break;
            }
            sessions.erase(found);
            channel.Send({ .op = Op::Ok });
            return;
        default:
            break;
        }
        channel.Send({ .op = Op::Failed });
    }
}

// Its only argument says which copy of Mullion it is for.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR instance, int)
try
{
    // Fails if there is a keeper already. Then that one is used.
    const auto pipe = createPipe(PipeName(instance).c_str());
    const wil::unique_event connected{ wil::EventOptions::ManualReset };
    Sessions sessions;
    Owners owners;
    auto hadOwner = false;
    Channel channel{ pipe.get() };

    for (;;)
    {
        OVERLAPPED overlapped{ .hEvent = connected.get() };
        if (!ConnectNamedPipe(pipe.get(), &overlapped))
        {
            const auto error = GetLastError();
            if (error == ERROR_IO_PENDING)
            {
                for (;;)
                {
                    std::vector<HANDLE> handles{ connected.get() };
                    for (const auto& owner : owners)
                    {
                        handles.push_back(owner.process.get());
                    }
                    const auto wait = endForgotten(sessions);
                    const auto isIdle = sessions.empty() && owners.empty();
                    hadOwner = hadOwner || !owners.empty();
                    const auto idle = hadOwner ? 0 : idleMilliseconds;
                    const auto result = WaitForMultipleObjects(gsl::narrow<DWORD>(handles.size()), handles.data(), FALSE, isIdle ? idle : wait);
                    if (result == WAIT_OBJECT_0)
                    {
                        break;
                    }
                    if (result == WAIT_TIMEOUT)
                    {
                        if (isIdle)
                        {
                            return 0;
                        }
                        continue;
                    }
                    THROW_LAST_ERROR_IF(result == WAIT_FAILED);
                    checkOwners(owners, sessions);
                }
            }
            else if (error != ERROR_PIPE_CONNECTED)
            {
                DisconnectNamedPipe(pipe.get());
                continue;
            }
        }

        try
        {
            answer(channel, pipe.get(), sessions, owners);
            // Until the other side has read everything, or is gone.
            char end;
            OVERLAPPED last{ .hEvent = connected.get() };
            if (ReadFile(pipe.get(), &end, 1, nullptr, &last) || GetLastError() == ERROR_IO_PENDING)
            {
                if (WaitForSingleObject(connected.get(), 5'000) != WAIT_OBJECT_0)
                {
                    CancelIoEx(pipe.get(), &last);
                }
                DWORD read = 0;
                GetOverlappedResult(pipe.get(), &last, &read, TRUE);
            }
        }
        CATCH_LOG();
        DisconnectNamedPipe(pipe.get());
    }
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return 1;
}
