// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "Keeper.h"

#include "../SessionKeeper/KeeperProtocol.h"

using namespace Mullion::Keeper;

static constexpr std::wstring_view consoleHostName{ L"OpenConsole.exe" };

static std::filesystem::path s_directory;

void Mullion::Keeper::SetDirectory(std::filesystem::path directory)
{
    s_directory = std::move(directory);
}

// Windows can't replace or move a program that runs. If the programs that outlive Mullion ran
// from where it's installed, it couldn't be updated while they do. So they run from a copy.
// They have to be the same build, hence a folder for each.
static std::filesystem::path _copyPrograms()
{
    const auto installed = std::filesystem::path{ wil::GetModuleFileNameW<std::wstring>(wil::GetModuleInstanceHandle()) }.parent_path();

    std::wstring version;
    for (const std::wstring_view name : { consoleHostName, std::wstring_view{ ProgramName } })
    {
        const auto path = installed / name;
        fmt::format_to(std::back_inserter(version), FMT_COMPILE(L"{:x}-{:x}-"), std::filesystem::file_size(path), std::filesystem::last_write_time(path).time_since_epoch().count());
    }
    version.pop_back();

    const auto directory = s_directory / version;
    std::filesystem::create_directories(directory);
    for (const std::wstring_view name : { consoleHostName, std::wstring_view{ ProgramName } })
    {
        const auto to = directory / name;
        std::error_code ignored;
        if (std::filesystem::exists(to) && std::filesystem::file_size(to, ignored) == std::filesystem::file_size(installed / name))
        {
            continue;
        }
        // Another Mullion may be doing the same.
        auto temporary = to;
        temporary += fmt::format(FMT_COMPILE(L".{}.tmp"), GetCurrentProcessId());
        std::filesystem::copy_file(installed / name, temporary, std::filesystem::copy_options::overwrite_existing);
        if (!MoveFileExW(temporary.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING))
        {
            const auto error = GetLastError();
            std::filesystem::remove(temporary, ignored);
            THROW_HR_IF(HRESULT_FROM_WIN32(error), !std::filesystem::exists(to));
        }
    }

    // Those of earlier versions, unless something still runs from there.
    for (const auto& entry : std::filesystem::directory_iterator{ s_directory })
    {
        if (entry.path() != directory)
        {
            std::error_code ignored;
            if (std::filesystem::remove(entry.path() / ProgramName, ignored) || !std::filesystem::exists(entry.path() / ProgramName, ignored))
            {
                std::filesystem::remove(entry.path() / consoleHostName, ignored);
                std::filesystem::remove(entry.path(), ignored);
            }
        }
    }

    return directory;
}

static const std::filesystem::path& _programs() noexcept
{
    static const auto programs = []() noexcept -> std::filesystem::path {
        try
        {
            if (!s_directory.empty())
            {
                return _copyPrograms();
            }
        }
        CATCH_LOG()
        return {};
    }();
    return programs;
}

std::wstring Mullion::Keeper::ConsoleHost()
{
    const auto& programs = _programs();
    return programs.empty() ? std::wstring{} : (programs / consoleHostName).native();
}

static std::wstring _instance()
{
    // A pipe's name can't have a backslash, and each settings folder gets a keeper of its own.
    // This is FNV-1a. It has to stay the same, or an update couldn't find the running keeper.
    uint64_t hash = 14695981039346656037ull;
    for (const auto ch : s_directory.native())
    {
        hash = (hash ^ ch) * 1099511628211ull;
    }
    return fmt::format(FMT_COMPILE(L"{:016x}"), hash);
}

static void _start(const std::wstring& instance)
{
    const auto& programs = _programs();
    THROW_HR_IF(E_FAIL, programs.empty());
    const auto program = programs / ProgramName;
    auto commandline = fmt::format(FMT_COMPILE(L"\"{}\" {}"), program.native(), instance);
    STARTUPINFOW startup{ .cb = sizeof(startup) };
    wil::unique_process_information process;
    // It must not keep the folder busy that we were started in.
    THROW_IF_WIN32_BOOL_FALSE(CreateProcessW(program.c_str(), commandline.data(), nullptr, nullptr, FALSE, 0, nullptr, programs.c_str(), &startup, &process));
}

namespace
{
    struct Connection
    {
        wil::unique_hfile pipe;
        wil::unique_handle process;
    };
}

// Without a keeper, and without having to start one, this returns nothing.
static std::optional<Connection> _connect(const bool start, const Generation generation = Generation::WithHold)
{
    if (s_directory.empty())
    {
        return std::nullopt;
    }

    const auto instance = _instance();
    const auto name = PipeName(instance, generation);
    auto started = false;
    const auto deadline = GetTickCount64() + 5'000;
    for (;;)
    {
        // Whoever has the pipe may learn who we are, but not act as us.
        wil::unique_hfile pipe{ CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr) };
        if (pipe)
        {
            ULONG processId = 0;
            THROW_IF_WIN32_BOOL_FALSE(GetNamedPipeServerProcessId(pipe.get(), &processId));
            THROW_HR_IF(E_ACCESSDENIED, !IsTrusted(processId));
            wil::unique_handle process{ OpenProcess(PROCESS_DUP_HANDLE, FALSE, processId) };
            THROW_LAST_ERROR_IF(!process);
            return Connection{ std::move(pipe), std::move(process) };
        }

        const auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND)
        {
            if (!start)
            {
                return std::nullopt;
            }
            if (!std::exchange(started, true))
            {
                _start(instance);
            }
        }
        else
        {
            THROW_HR_IF(HRESULT_FROM_WIN32(error), error != ERROR_PIPE_BUSY);
        }
        THROW_HR_IF(HRESULT_FROM_WIN32(ERROR_TIMEOUT), GetTickCount64() > deadline);
        if (error != ERROR_PIPE_BUSY || !WaitNamedPipeW(name.c_str(), 500))
        {
            Sleep(10);
        }
    }
}

// The keeper that was left by an earlier version still has the sessions it was given.
static constexpr std::array generations{ Generation::WithHold, Generation::First };

static bool _give(const Op op, const winrt::guid& id, const HANDLE pipe, const HANDLE signal, const HANDLE host, const HANDLE client, const std::wstring_view text, const std::string_view output)
{
    const auto connection = _connect(true);
    if (!connection)
    {
        return false;
    }

    std::vector<HANDLE> copies;
    // The keeper closes them once it has our message.
    auto undo = wil::scope_exit([&]() noexcept {
        for (const auto copy : copies)
        {
            DuplicateHandle(connection->process.get(), copy, nullptr, nullptr, 0, FALSE, DUPLICATE_CLOSE_SOURCE);
        }
    });
    const auto copy = [&](const HANDLE handle) {
        HANDLE result = nullptr;
        THROW_IF_WIN32_BOOL_FALSE(DuplicateHandle(GetCurrentProcess(), handle, connection->process.get(), &result, 0, FALSE, DUPLICATE_SAME_ACCESS));
        copies.push_back(result);
        return reinterpret_cast<uint64_t>(result);
    };

    Message message{ .op = op, .session = id };
    message.handles.pipe = copy(pipe);
    message.handles.signal = copy(signal);
    message.handles.host = copy(host);
    message.handles.client = copy(client);
    message.since = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    if (op == Op::Hold)
    {
        // The console host that we start can print its screen again. One that was started by an
        // earlier version may not, and ends if it's asked to.
        const auto version = [](const std::filesystem::path& program) { return program.parent_path().filename(); };
        message.count = version(wil::QueryFullProcessImageNameW<std::wstring>(host)) == version(ConsoleHost()) ? 1 : 0;
    }

    Channel channel{ connection->pipe.get() };
    channel.Send(message, text.substr(0, MaxText), output);
    undo.release();
    std::wstring answerText;
    std::string answerData;
    return channel.Receive(answerText, answerData).op == Op::Ok;
}

bool Mullion::Keeper::Put(const winrt::guid& id, const HANDLE pipe, const HANDLE signal, const HANDLE host, const HANDLE client, const std::wstring_view text, const std::string_view output) noexcept
try
{
    return _give(Op::Put, id, pipe, signal, host, client, text, output);
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

bool Mullion::Keeper::Hold(const winrt::guid& id, const HANDLE pipe, const HANDLE signal, const HANDLE host, const HANDLE client, const std::wstring_view text) noexcept
try
{
    return _give(Op::Hold, id, pipe, signal, host, client, text, {});
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

bool Mullion::Keeper::Watch(const std::wstring& record, const std::wstring& program) noexcept
try
{
    const auto connection = _connect(true);
    if (!connection)
    {
        return false;
    }

    Channel channel{ connection->pipe.get() };
    channel.Send({ .op = Op::Watch }, record + L"\n" + program);
    std::wstring text;
    std::string data;
    return channel.Receive(text, data).op == Op::Ok;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

std::optional<Session> Mullion::Keeper::Take(const winrt::guid& id) noexcept
try
{
    for (const auto generation : generations)
    {
        const auto connection = _connect(false, generation);
        if (!connection)
        {
            continue;
        }

        Channel channel{ connection->pipe.get() };
        channel.Send({ .op = Op::Take, .session = id });
        Session session;
        std::wstring text;
        const auto message = channel.Receive(text, session.output);
        if (message.op != Op::Ok)
        {
            continue;
        }
        session.pipe.reset(reinterpret_cast<HANDLE>(message.handles.pipe));
        session.signal.reset(reinterpret_cast<HANDLE>(message.handles.signal));
        session.host.reset(reinterpret_cast<HANDLE>(message.handles.host));
        session.client.reset(reinterpret_cast<HANDLE>(message.handles.client));
        session.running = message.running != 0;
        return session;
    }
    return std::nullopt;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return std::nullopt;
}

std::vector<Description> Mullion::Keeper::List() noexcept
try
{
    std::vector<Description> sessions;
    for (const auto generation : generations)
    {
        const auto connection = _connect(false, generation);
        if (!connection)
        {
            continue;
        }

        Channel channel{ connection->pipe.get() };
        channel.Send({ .op = Op::List });
        std::wstring text;
        std::string data;
        const auto count = channel.Receive(text, data).count;
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto message = channel.Receive(text, data);
            sessions.push_back({ message.session, text, message.since, message.running != 0 });
        }
    }
    return sessions;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return {};
}

void Mullion::Keeper::End(const winrt::guid& id) noexcept
try
{
    for (const auto generation : generations)
    {
        if (const auto connection = _connect(false, generation))
        {
            Channel channel{ connection->pipe.get() };
            channel.Send({ .op = Op::End, .session = id });
            std::wstring text;
            std::string data;
            if (channel.Receive(text, data).op == Op::Ok)
            {
                return;
            }
        }
    }
}
CATCH_LOG()
