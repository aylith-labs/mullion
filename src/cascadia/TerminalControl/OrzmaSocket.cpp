// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <WinSock2.h>
#include <afunix.h>
// Again: only after those two it has something for a socket.
#include <wil/resource.h>

#include <appmodel.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <thread>

#include "OrzmaSocket.h"
#include "../../types/inc/utils.hpp"

#pragma comment(lib, "ws2_32.lib")

using namespace ::Microsoft::Terminal::Orzma;

namespace
{
    // A program that doesn't read what it is told. It isn't told more then.
    constexpr size_t MaxWaiting = 64 * 1024 * 1024;
    constexpr int MaxConnections = 64;

    struct Panes
    {
        struct Entry
        {
            std::wstring token;
            std::weak_ptr<IPane> pane;
            bool connected = false;
        };
        std::mutex mutex;
        std::map<winrt::guid, Entry, decltype([](const auto& a, const auto& b) { return memcmp(&a, &b, sizeof(a)) < 0; })> all;

        std::shared_ptr<IPane> Find(const std::wstring_view token)
        {
            const std::lock_guard lock{ mutex };
            for (const auto& [session, entry] : all)
            {
                if (entry.token == token)
                {
                    return entry.pane.lock();
                }
            }
            return nullptr;
        }
    };

    Panes& panes()
    {
        // For the threads that outlive everything else.
        static auto& panes = *new Panes;
        return panes;
    }

    // What goes to the program, written by a thread of its own: whoever has something to say
    // may be the UI thread, and mustn't wait for a program.
    class Writer
    {
    public:
        explicit Writer(const SOCKET socket) :
            _socket{ socket }
        {
        }

        void Add(std::string line)
        {
            {
                const std::lock_guard lock{ _mutex };
                _size += line.size() + 1;
                if (_closed || _size > MaxWaiting)
                {
                    _closed = true;
                }
                else
                {
                    line.push_back('\n');
                    _lines.push_back(std::move(line));
                }
            }
            _changed.notify_one();
        }

        void Close()
        {
            {
                const std::lock_guard lock{ _mutex };
                _closed = true;
            }
            _changed.notify_one();
        }

        void Run()
        {
            std::unique_lock lock{ _mutex };
            while (true)
            {
                _changed.wait(lock, [&]() { return _closed || !_lines.empty(); });
                if (_closed)
                {
                    break;
                }
                const auto line = std::move(_lines.front());
                _lines.pop_front();
                _size -= line.size();
                lock.unlock();
                std::string_view rest{ line };
                while (!rest.empty())
                {
                    const auto sent = send(_socket, rest.data(), gsl::narrow_cast<int>(std::min<size_t>(rest.size(), 1 << 20)), 0);
                    if (sent <= 0)
                    {
                        break;
                    }
                    rest.remove_prefix(sent);
                }
                lock.lock();
                _closed |= !rest.empty();
            }
            // The other thread is reading, and finds out by this.
            shutdown(_socket, SD_BOTH);
        }

        bool Closed()
        {
            const std::lock_guard lock{ _mutex };
            return _closed;
        }

    private:
        SOCKET _socket;
        std::mutex _mutex;
        std::condition_variable _changed;
        std::deque<std::string> _lines;
        size_t _size = 0;
        bool _closed = false;
    };

    // Whoever is at the other end.
    std::wstring fileOf(const SOCKET client)
    {
        ULONG id = 0;
        DWORD size = 0;
        if (WSAIoctl(client, SIO_AF_UNIX_GETPEERPID, nullptr, 0, &id, sizeof(id), &size, nullptr, nullptr) != 0)
        {
            LOG_WIN32(WSAGetLastError());
            return {};
        }
        const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id) };
        std::wstring path;
        if (!process || FAILED_LOG(wil::QueryFullProcessImageNameW(process.get(), 0, path)))
        {
            return {};
        }
        return path;
    }

    void serve(const wil::unique_socket client)
    try
    {
        const auto writer = std::make_shared<Writer>(client.get());
        std::thread writing{ [&]() { writer->Run(); } };
        const auto program = std::make_shared<Program>([](const std::wstring& token) { return panes().Find(token); },
                                                       [writer](std::string line) { writer->Add(std::move(line)); },
                                                       fileOf(client.get()));
        try
        {
            std::string buffer(64 * 1024, '\0');
            while (true)
            {
                // A read that is waiting while the other end closes can miss it, and then it waits
                // forever. This one doesn't, but it misses that the writer has closed this end.
                fd_set readable{ 1, { client.get() } };
                const timeval again{ 0, 500'000 };
                const auto some = select(0, &readable, nullptr, nullptr, &again);
                if (some == 0 && !writer->Closed())
                {
                    continue;
                }
                const auto got = some > 0 ? recv(client.get(), buffer.data(), gsl::narrow_cast<int>(buffer.size()), 0) : 0;
                if (got <= 0 || !program->Receive({ buffer.data(), gsl::narrow_cast<size_t>(got) }))
                {
                    break;
                }
            }
        }
        CATCH_LOG()
        program->Close();
        writer->Close();
        writing.join();
    }
    CATCH_LOG()

    // Short, because the whole path may have 107 bytes. What is in AppData isn't there for
    // others when a packaged app writes it, except in the folders of the package.
    std::filesystem::path folder()
    {
        UINT32 length = 0;
        if (GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE)
        {
            return std::filesystem::path{ std::wstring_view{ winrt::Windows::Storage::ApplicationData::Current().TemporaryFolder().Path() } };
        }
        return std::filesystem::temp_directory_path();
    }

    // The sockets of those that ended without taking theirs away.
    void tidy(const std::filesystem::path& folder)
    {
        WIN32_FIND_DATAW found{};
        const wil::unique_hfind search{ FindFirstFileExW((folder / L"mulo*").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr, 0) };
        for (auto more = search.is_valid(); more; more = FindNextFileW(search.get(), &found))
        {
            if (const auto id = wcstoul(&found.cFileName[4], nullptr, 10); id && id != GetCurrentProcessId())
            {
                const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id) };
                if (!process && GetLastError() == ERROR_INVALID_PARAMETER)
                {
                    LOG_IF_WIN32_BOOL_FALSE(DeleteFileW((folder / &found.cFileName[0]).c_str()));
                }
            }
        }
    }

    std::wstring start()
    try
    {
        // Every program of the same user can connect, and would get its pages from one with more rights.
        if (::Microsoft::Console::Utils::IsRunningElevated())
        {
            return {};
        }
        const auto where = folder();
        tidy(where);
        const auto path = where / fmt::format(FMT_COMPILE(L"mulo{}"), GetCurrentProcessId());
        DeleteFileW(path.c_str());

        sockaddr_un address{ .sun_family = AF_UNIX };
        const auto bytes = til::u16u8(path.native());
        THROW_HR_IF(HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE), bytes.size() >= sizeof(address.sun_path));
        std::ranges::copy(bytes, address.sun_path);

        WSADATA data{};
        THROW_IF_WIN32_ERROR(WSAStartup(MAKEWORD(2, 2), &data));
        wil::unique_socket listener{ WSASocketW(AF_UNIX, SOCK_STREAM, 0, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT) };
        THROW_LAST_ERROR_IF(!listener);
        THROW_LAST_ERROR_IF(bind(listener.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0);
        THROW_LAST_ERROR_IF(listen(listener.get(), SOMAXCONN) != 0);

        std::thread{ [listener = std::move(listener)]() {
            static std::atomic<int> connections;
            while (true)
            {
                wil::unique_socket client{ accept(listener.get(), nullptr, nullptr) };
                if (!client)
                {
                    // One that gave up before it was its turn.
                    Sleep(10);
                    continue;
                }
                if (++connections > MaxConnections)
                {
                    --connections;
                    continue;
                }
                try
                {
                    std::thread{ [client = std::move(client)]() mutable {
                        serve(std::move(client));
                        --connections;
                    } }.detach();
                }
                catch (...)
                {
                    --connections;
                    LOG_CAUGHT_EXCEPTION();
                }
            }
        } }.detach();
        return path.native();
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return {};
    }
}

std::optional<Address> Microsoft::Terminal::Orzma::AddressFor(const winrt::guid& session)
{
    static const auto path = start();
    if (path.empty())
    {
        return std::nullopt;
    }
    auto token = L"orzma:" + details::base32(details::random());
    auto& all = panes();
    const std::lock_guard lock{ all.mutex };
    std::erase_if(all.all, [](const auto& entry) { return entry.second.connected && entry.second.pane.expired(); });
    all.all[session] = { .token = token };
    return Address{ path, std::move(token) };
}

void Microsoft::Terminal::Orzma::Connect(const winrt::guid& session, std::weak_ptr<IPane> pane)
{
    auto& all = panes();
    const std::lock_guard lock{ all.mutex };
    if (const auto it = all.all.find(session); it != all.all.end())
    {
        it->second.pane = std::move(pane);
        it->second.connected = true;
    }
}
