// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Holds on to sessions while no window shows them. See KeeperProtocol.h.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <algorithm>
#include <list>
#include <memory>
#include <mutex>
#include <thread>

#include <gsl/gsl>

#include "KeeperProtocol.h"

using namespace Mullion::Keeper;

namespace
{
    // What a session printed while nobody looked. Beyond this, the oldest of it goes.
    constexpr size_t maxOutput = 32 * 1024 * 1024;
    // With nothing to hold on to, the keeper ends.
    constexpr DWORD idleMilliseconds = 10'000;

    class Session
    {
    public:
        Session(const Message& message, std::wstring text, std::string data) :
            Id{ message.session },
            Since{ message.since },
            Text{ std::move(text) },
            _pipe{ reinterpret_cast<HANDLE>(message.handles.pipe) },
            _signal{ reinterpret_cast<HANDLE>(message.handles.signal) },
            _host{ reinterpret_cast<HANDLE>(message.handles.host) },
            _client{ reinterpret_cast<HANDLE>(message.handles.client) },
            _output{ std::move(data) },
            // Dropping output must not drop this: it's how the screen looked.
            _fixed{ _output.size() }
        {
            _reader = std::thread{ [this]() noexcept { _read(); } };
        }

        ~Session()
        {
            _stopReading();
        }

        bool IsRunning() const noexcept
        {
            return WaitForSingleObject(_client.get(), 0) == WAIT_TIMEOUT;
        }

        // From now on its output waits in the pipe.
        const std::string& Stop()
        {
            _stopReading();
            return _output;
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
        const int64_t Since;
        const std::wstring Text;

    private:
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
                    _output.append(buffer->data(), read);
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
        std::string _output; // Only the reader touches it, while there is one.
        size_t _fixed;
        std::thread _reader;
    };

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

    void answer(Channel& channel, const HANDLE pipe, std::list<std::unique_ptr<Session>>& sessions)
    {
        ULONG processId = 0;
        THROW_IF_WIN32_BOOL_FALSE(GetNamedPipeClientProcessId(pipe, &processId));
        THROW_HR_IF(E_ACCESSDENIED, !IsTrusted(processId));

        std::wstring text;
        std::string data;
        const auto request = channel.Receive(text, data);
        const auto found = std::ranges::find_if(sessions, [&](const auto& session) { return IsEqualGUID(session->Id, request.session); });

        switch (request.op)
        {
        case Op::Put:
        {
            // The handles are ours in any case. This closes them if there's something wrong.
            auto session = std::make_unique<Session>(request, std::move(text), std::move(data));
            if (found != sessions.end())
            {
                break;
            }
            sessions.push_back(std::move(session));
            channel.Send({ .op = Op::Ok });
            return;
        }
        case Op::Take:
        {
            if (found == sessions.end())
            {
                break;
            }
            const wil::unique_handle client{ OpenProcess(PROCESS_DUP_HANDLE, FALSE, processId) };
            THROW_LAST_ERROR_IF(!client);
            auto& session = **found;
            const auto& output = session.Stop();
            channel.Send({ .op = Op::Ok, .session = session.Id, .handles = session.CopyTo(client.get()), .since = session.Since, .running = session.IsRunning() }, session.Text, output);
            sessions.erase(found);
            return;
        }
        case Op::List:
            channel.Send({ .op = Op::Ok, .count = gsl::narrow<uint32_t>(sessions.size()) });
            for (const auto& session : sessions)
            {
                channel.Send({ .op = Op::Ok, .session = session->Id, .since = session->Since, .running = session->IsRunning() }, session->Text);
            }
            return;
        case Op::End:
            if (found == sessions.end())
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
    std::list<std::unique_ptr<Session>> sessions;
    Channel channel{ pipe.get() };

    for (;;)
    {
        OVERLAPPED overlapped{ .hEvent = connected.get() };
        if (!ConnectNamedPipe(pipe.get(), &overlapped))
        {
            const auto error = GetLastError();
            if (error == ERROR_IO_PENDING)
            {
                while (WaitForSingleObject(connected.get(), idleMilliseconds) != WAIT_OBJECT_0)
                {
                    if (sessions.empty())
                    {
                        return 0;
                    }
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
            answer(channel, pipe.get(), sessions);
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
