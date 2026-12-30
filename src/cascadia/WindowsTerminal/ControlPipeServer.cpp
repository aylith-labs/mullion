// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ControlPipeServer.h"
#include "AgentSkill.h"
#include "../inc/OutsideControlActions.h"
#include "../../types/inc/utils.hpp"

#include <sddl.h>
#include <tlhelp32.h>

#include <unordered_map>

// A pane's screen is at most a few hundred KB of text; a client that wants the
// scrollback is asking the wrong tool.
static constexpr DWORD PipeBufferSize = 64 * 1024;

ControlPipeServer::ControlPipeServer(HWND messageWindow, UINT requestMessage, Observer observer, std::shared_ptr<ControlPipeGate> gate) noexcept :
    _messageWindow{ messageWindow },
    _requestMessage{ requestMessage },
    _observer{ std::move(observer) },
    _gate{ std::move(gate) }
{
}

static std::wstring _imagePath(DWORD pid) noexcept
try
{
    if (pid == 0)
    {
        return {};
    }

    wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
    if (!process)
    {
        return {};
    }

    // Image paths can outgrow MAX_PATH; the API takes whatever we give it.
    std::wstring path(32 * 1024, L'\0');
    auto length = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process.get(), 0, path.data(), &length))
    {
        return {};
    }
    path.resize(length);
    return path;
}
catch (...)
{
    return {};
}

// When the process was created, or 0 if it can't be asked (gone, or not ours to
// open). Used to tell a real parent from a stranger that inherited its pid.
static uint64_t _creationTime(DWORD pid) noexcept
{
    wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
    if (!process)
    {
        return 0;
    }
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(process.get(), &created, &exited, &kernel, &user))
    {
        return 0;
    }
    return (static_cast<uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
}

// Who is on the other end. Asked once per connection, before the first request,
// while the client is certainly still alive to be asked about. A client that has
// already exited by then leaves the fields empty rather than wrong.
//
// Beyond the parent, the whole chain of ancestors the snapshot still knows, as
// "wslhost.exe 20440 < wsl.exe 1234 < ...": a short-lived client's parent is
// often another short-lived wrapper, and it is the far end of the chain that
// says who started it. A pid whose process is younger than its supposed child
// was reused after the real parent exited, so the walk stops there rather than
// naming the wrong program.
ControlPipeServer::Client ControlPipeServer::_identifyClient(HANDLE pipe) noexcept
try
{
    static constexpr size_t MaxAncestors = 8;

    Client client;
    ULONG pid = 0;
    if (!GetNamedPipeClientProcessId(pipe, &pid))
    {
        return client;
    }

    client.pid = pid;
    // Asking which file a process runs takes the greater right. Without it the
    // client is one nobody can name.
    client.process.reset(OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid));
    if (!client.process)
    {
        client.process.reset(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    }
    client.exe = _imagePath(pid);

    std::unordered_map<DWORD, std::pair<DWORD, std::wstring>> table;
    if (wil::unique_hfile snapshot{ CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0) })
    {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (auto more = Process32FirstW(snapshot.get(), &entry); more; more = Process32NextW(snapshot.get(), &entry))
        {
            table.emplace(entry.th32ProcessID, std::pair{ entry.th32ParentProcessID, std::wstring{ entry.szExeFile } });
        }
    }

    auto child = pid;
    auto childCreated = _creationTime(pid);
    for (size_t depth = 0; depth < MaxAncestors; depth++)
    {
        const auto found = table.find(child);
        if (found == table.end() || found->second.first == 0 || found->second.first == child)
        {
            break;
        }
        const auto parent = found->second.first;
        const auto parentCreated = _creationTime(parent);
        if (parentCreated != 0 && childCreated != 0 && parentCreated > childCreated)
        {
            break;
        }
        const auto parentEntry = table.find(parent);
        if (parentEntry == table.end())
        {
            break;
        }

        if (depth == 0)
        {
            client.parentPid = parent;
            client.parentExe = _imagePath(parent);
        }

        // The parent leads the chain too, so the chain reads whole on its own.
        if (!client.ancestry.empty())
        {
            client.ancestry.append(L" < ");
        }
        client.ancestry.append(parentEntry->second.second);
        client.ancestry.push_back(L' ');
        client.ancestry.append(std::to_wstring(parent));

        child = parent;
        childCreated = parentCreated;
    }
    return client;
}
catch (...)
{
    return {};
}

void ControlPipeServer::_report(const Client& client, ControlPipe::CallDescription description, const Outcome& outcome) const noexcept
try
{
    if (!_observer)
    {
        return;
    }

    ControlPipeCallRecord record;
    record.description = std::move(description);
    record.ok = !outcome.error.has_value();
    if (outcome.error)
    {
        const auto code = ControlPipe::ErrorCode(*outcome.error);
        record.result.assign(code.begin(), code.end());
    }
    else
    {
        record.result = L"ok";
    }
    record.note = outcome.note;
    record.clientPid = client.pid;
    record.clientExe = client.exe;
    record.clientParentPid = client.parentPid;
    record.clientParentExe = client.parentExe;
    record.clientAncestry = client.ancestry;
    if (outcome.decision)
    {
        const auto words = OutsideGate::WordsOf(outcome.decision->outcome, outcome.decision->ask != 0);
        record.answer = words.answer;
        record.answeredBy = words.by;
        record.answerAfterMs = static_cast<int64_t>(outcome.waited);
        record.answerSince = outcome.decision->at;
    }
    record.looksLike = outcome.looksLike;
    record.tabTitle = outcome.tabTitle;
    record.actionName = outcome.actionName;

    _observer(record);
}
CATCH_LOG()

ControlPipeServer::~ControlPipeServer()
{
    Stop();
}

std::wstring ControlPipeServer::PipeNameForProcess(DWORD pid)
{
    // One pipe per Terminal process. A client enumerates \\.\pipe\wt-control-*
    // and talks to each one it finds, so several Terminals - stable, preview,
    // elevated - coexist without needing to know about each other.
    return L"\\\\.\\pipe\\wt-control-" + std::to_wstring(pid);
}

// Only this user, and only locally. Not the PIPE_ACCESS_* defaults, which would
// hand write access to anyone who can look up the name: the pipe can type into
// the user's shells, so the DACL is the whole security story.
static wil::unique_hlocal_security_descriptor _buildSecurityDescriptor()
{
    wil::unique_handle token;
    THROW_IF_WIN32_BOOL_FALSE(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));

    DWORD size = 0;
    GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
    THROW_LAST_ERROR_IF(size == 0);

    std::vector<std::byte> buffer(size);
    THROW_IF_WIN32_BOOL_FALSE(GetTokenInformation(token.get(), TokenUser, buffer.data(), size, &size));

    wil::unique_hlocal_string sid;
    THROW_IF_WIN32_BOOL_FALSE(ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid, &sid));

    // D: - discretionary ACL
    // P  - protected, so nothing is inherited in behind our back
    // A;;GA;;;<sid> - allow all access, to this user and nobody else
    const auto sddl = std::wstring{ L"D:P(A;;GA;;;" } + sid.get() + L")";

    wil::unique_hlocal_security_descriptor descriptor;
    THROW_IF_WIN32_BOOL_FALSE(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr));
    return descriptor;
}

bool ControlPipeServer::Start()
try
{
    const std::scoped_lock lock{ _threadsLock };
    if (!_threads.empty())
    {
        return true;
    }

    _name = PipeNameForProcess(GetCurrentProcessId());
    _securityDescriptor = _buildSecurityDescriptor();
    _stop.ResetEvent();

    // The first instance is created here, with FILE_FLAG_FIRST_PIPE_INSTANCE,
    // so that a name someone else already owns fails loudly instead of quietly
    // making us the second instance of somebody else's pipe.
    auto first = _createInstance(true);
    if (!first)
    {
        return false;
    }

    // Worker 0 inherits the instance we just made; the rest create their own on
    // their first time round, so all of them are listening at once and a second
    // client never has to wait for the first to finish.
    for (DWORD i = 0; i < Places; i++)
    {
        _threads.emplace_back([this, instance = std::move(first)]() mutable {
            _worker(std::move(instance));
        });
    }

    TraceLoggingWrite(
        g_hWindowsTerminalProvider,
        "ControlPipeStarted",
        TraceLoggingDescription("The control pipe is listening"),
        TraceLoggingValue(static_cast<uint32_t>(GetCurrentProcessId()), "Pid"),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance));

    return true;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    // Whatever did start is ended by Stop(), which the destructor calls.
    _stop.SetEvent();
    return false;
}

void ControlPipeServer::Stop() noexcept
{
    std::vector<std::thread> threads;
    {
        const std::scoped_lock lock{ _threadsLock };
        _stop.SetEvent();
        threads.swap(_threads);
        _finished.clear();
    }
    if (threads.empty())
    {
        return;
    }

    // A worker may be sitting inside SendMessage to the very thread that is
    // calling Stop(). join() doesn't pump, so joining first would leave that
    // SendMessage unanswered and deadlock the app. Wait with a pump instead:
    // PeekMessage dispatches pending *sent* messages, which is exactly the set
    // we're blocked behind, and PM_NOREMOVE leaves posted messages alone.
    std::vector<HANDLE> pending;
    pending.reserve(threads.size());
    for (auto& thread : threads)
    {
        if (thread.joinable())
        {
            pending.push_back(thread.native_handle());
        }
    }

    while (!pending.empty())
    {
        // As many as one wait can take, with the queue as the last.
        const auto count = std::min<DWORD>(static_cast<DWORD>(pending.size()), MAXIMUM_WAIT_OBJECTS - 1);
        const auto result = MsgWaitForMultipleObjectsEx(count, pending.data(), INFINITE, QS_SENDMESSAGE, MWMO_INPUTAVAILABLE);

        if (result >= WAIT_OBJECT_0 && result < WAIT_OBJECT_0 + count)
        {
            pending.erase(pending.begin() + (result - WAIT_OBJECT_0));
        }
        else if (result == WAIT_OBJECT_0 + count)
        {
            MSG msg;
            PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
        }
        else
        {
            LOG_LAST_ERROR();
            break;
        }
    }

    for (auto& thread : threads)
    {
        if (thread.joinable())
        {
            thread.join();
        }
    }
    _securityDescriptor.reset();
}

wil::unique_hfile ControlPipeServer::_createInstance(bool first) const noexcept
{
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = _securityDescriptor.get();
    attributes.bInheritHandle = FALSE;

    DWORD openMode = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED;
    WI_SetFlagIf(openMode, FILE_FLAG_FIRST_PIPE_INSTANCE, first);

    wil::unique_hfile pipe{ CreateNamedPipeW(
        _name.c_str(),
        openMode,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        MaxInstances,
        PipeBufferSize,
        PipeBufferSize,
        0,
        &attributes) };

    if (!pipe)
    {
        LOG_LAST_ERROR();
    }
    return pipe;
}

ControlPipeServer::Connection::Connection(HANDLE handle) :
    pipe{ handle }
{
}

ControlPipeServer::Connection::~Connection()
{
    // A read still in flight writes into this object.
    if (isReading)
    {
        CancelIoEx(pipe, &reading);
        DWORD read = 0;
        GetOverlappedResult(pipe, &reading, &read, TRUE);
    }
}

static uint64_t _now() noexcept
{
    FILETIME time{};
    GetSystemTimePreciseAsFileTime(&time);
    return (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

// Wait for a client on this instance. False if there won't be one.
bool ControlPipeServer::_connect(HANDLE pipe) const noexcept
try
{
    const wil::unique_event connected{ wil::EventOptions::ManualReset };
    OVERLAPPED overlapped{};
    overlapped.hEvent = connected.get();
    if (ConnectNamedPipe(pipe, &overlapped))
    {
        return true;
    }
    switch (GetLastError())
    {
    // A client that connected between CreateNamedPipe and here is success
    // wearing a failure's clothes.
    case ERROR_PIPE_CONNECTED:
        return true;
    case ERROR_IO_PENDING:
        break;
    default:
        return false;
    }

    const std::array handles{ connected.get(), _stop.get() };
    const auto result = WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, INFINITE);
    if (result != WAIT_OBJECT_0)
    {
        CancelIoEx(pipe, &overlapped);
    }
    DWORD ignored = 0;
    return GetOverlappedResult(pipe, &overlapped, &ignored, TRUE) && result == WAIT_OBJECT_0;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

void ControlPipeServer::_worker(wil::unique_hfile firstInstance) noexcept
{
    auto instance = std::move(firstInstance);
    auto away = false;

    while (!away && !_stop.is_signaled())
    {
        if (!instance)
        {
            instance = _createInstance(false);
            if (!instance)
            {
                // Out of instances or the name went away. Either way there is
                // nothing useful to retry against.
                break;
            }
        }

        if (_connect(instance.get()))
        {
            _serve(instance.get(), _now(), away);
        }

        DisconnectNamedPipe(instance.get());
        instance.reset();
    }

    const std::scoped_lock lock{ _threadsLock };
    if (away)
    {
        _away--;
    }
    // Whoever starts the next thread joins this one. If _stop is set, Stop()
    // has it.
    if (!_stop.is_signaled())
    {
        try
        {
            _finished.push_back(std::this_thread::get_id());
        }
        CATCH_LOG();
    }
}

// Lets another thread listen where this one did, because this one is going to
// wait for a person. False if too many are away already.
bool ControlPipeServer::_leavePlace(Connection& connection) noexcept
try
{
    if (connection.away)
    {
        return true;
    }

    const std::scoped_lock lock{ _threadsLock };
    if (_stop.is_signaled() || _away >= MaxAway)
    {
        return false;
    }
    std::erase_if(_threads, [&](std::thread& thread) {
        const auto finished = std::find(_finished.begin(), _finished.end(), thread.get_id());
        if (finished == _finished.end())
        {
            return false;
        }
        // It has let go of the lock and has nothing left to do.
        _finished.erase(finished);
        thread.join();
        return true;
    });
    _threads.emplace_back([this]() { _worker({}); });
    _away++;
    connection.away = true;
    return true;
}
catch (...)
{
    LOG_CAUGHT_EXCEPTION();
    return false;
}

// What the request says about itself, before anybody has looked at the pane.
// `error`: it is an action that can't be, or never from outside.
static OutsideGate::Request _factsOf(const ControlPipe::Request& request, const ControlPipe::CallDescription& description, std::optional<ControlPipe::Error>& error)
{
    OutsideGate::Request facts;
    facts.op = description.op;
    facts.target = description.target;
    facts.text = request.text;
    facts.needle = request.op == ControlPipe::Op::ListPanes ? request.containing : request.requireContains;
    facts.lines = request.lines;
    facts.reason = request.reason;
    facts.reasonCut = request.reasonCut;
    facts.caller = request.caller;
    facts.origin = request.origin;
    facts.key = request.key;
    facts.canKeepKey = request.canKeepKey;
    switch (request.op)
    {
    case ControlPipe::Op::SendInput:
        facts.kind = OutsideGate::Kind::Type;
        break;
    case ControlPipe::Op::FocusPane:
        facts.kind = OutsideGate::Kind::Front;
        break;
    case ControlPipe::Op::RunAction:
        facts.kind = OutsideGate::Kind::Act;
        facts.action = ControlPipe::CanonicalAction(request.action);
        {
            auto action = OutsideGate::ReadAction(facts.action);
            switch (action.status)
            {
            case OutsideGate::ReadActionResult::Status::Ok:
                break;
            case OutsideGate::ReadActionResult::Status::TooLong:
                facts.tooLong = true;
                break;
            case OutsideGate::ReadActionResult::Status::Refused:
                error = ControlPipe::Error::ActionNotAllowed;
                break;
            case OutsideGate::ReadActionResult::Status::Bad:
            default:
                error = ControlPipe::Error::BadAction;
                break;
            }
            facts.actionName = std::move(action.name);
            facts.text = std::move(action.types);
            facts.kind = action.onlyTypes ? OutsideGate::Kind::Type : OutsideGate::Kind::Act;
            facts.alsoTypes = !action.onlyTypes && !facts.text.empty();
            facts.alsoFront = action.comesToFront;
            facts.closes = action.closes;
        }
        break;
    case ControlPipe::Op::InstallSkill:
        // Not an action settings.json knows, and not quoted like one, so it
        // can't be taken for one either.
        facts.kind = OutsideGate::Kind::Act;
        facts.action = L"install-skill";
        facts.actionName = L"Install the Mullion skill";
        break;
    case ControlPipe::Op::HoverCell:
        // Shows what the mouse would, and says which link is there. Nothing is
        // typed, followed or brought to the front.
    case ControlPipe::Op::ListPanes:
    case ControlPipe::Op::CapturePane:
    case ControlPipe::Op::Ping:
    case ControlPipe::Op::Skill:
        facts.kind = OutsideGate::Kind::See;
        break;
    default:
        // Whatever is added later asks until somebody has said what it is.
        facts.kind = OutsideGate::Kind::Act;
        facts.action = description.op;
        facts.actionName = description.op;
        break;
    }
    return facts;
}

// Read one request, answer it, repeat until the client goes away. A client may
// keep the connection for many requests or open one per request; both are fine.
void ControlPipeServer::_serve(HANDLE pipe, uint64_t connectedAt, bool& away) noexcept
try
{
    TraceLoggingWrite(
        g_hWindowsTerminalProvider,
        "ControlPipeClientConnected",
        TraceLoggingDescription("A control pipe client connected"),
        TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
        TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance));

    Connection connection{ pipe };
    const auto gone = wil::scope_exit([&]() { away = connection.away; });
    connection.connectedAt = connectedAt;
    connection.client = _identifyClient(pipe);
    const auto& client = connection.client;

    std::string line;
    while (!_stop.is_signaled())
    {
        if (!_readLine(connection, line))
        {
            return;
        }

        // The response never contains what the client asked us to type, and we
        // never trace it: that text is session titles and command lines. It does
        // go into the activity log through _report - a file local to this user,
        // which is the record of what was typed into their shells and by whom.
        std::string response;
        Outcome outcome;
        ControlPipe::CallDescription description;
        if (line.size() > ControlPipe::MaxRequestBytes)
        {
            outcome.error = ControlPipe::Error::BadRequest;
            response = ControlPipe::ErrorResponse(*outcome.error);
            description = ControlPipe::DescribeUnparsed(line);
        }
        else if (const auto request = ControlPipe::ParseRequest(line))
        {
            description = ControlPipe::DescribeRequest(*request);
            // Refused before the UI thread sees it: nothing is done for a request
            // that will not say why it wants it done, or who wants it.
            if (ControlPipe::HasAttribution(*request))
            {
                response = _ask(connection, *request, description, outcome);
                if (response.empty())
                {
                    // It hung up, or we are stopping, while a person was asked.
                    _report(client, std::move(description), outcome);
                    return;
                }
            }
            else
            {
                outcome.error = ControlPipe::Error::MissingReason;
                response = ControlPipe::ErrorResponse(*outcome.error);
                if (_gate && _gate->IsOn())
                {
                    outcome.decision = OutsideGate::Decision{ .outcome = OutsideGate::Outcome::NoReason };
                    std::optional<ControlPipe::Error> ignored;
                    _note(connection, _factsOf(*request, description, ignored), OutsideGate::Outcome::NoReason, L"missing-reason");
                }
            }
        }
        else
        {
            outcome.error = ControlPipe::Error::BadRequest;
            response = ControlPipe::ErrorResponse(*outcome.error);
            description = ControlPipe::DescribeUnparsed(line);
        }
        if (outcome.error == ControlPipe::Error::BadRequest && _gate && _gate->IsOn())
        {
            OutsideGate::Request facts;
            facts.kind = OutsideGate::Kind::See;
            facts.op = description.op;
            facts.text = description.detail;
            _note(connection, std::move(facts), OutsideGate::Outcome::NotAsked, L"bad-request");
        }

        response.push_back('\n');
        const auto written = _write(connection, response);

        // Recorded whether or not the client stayed to read the answer: what it
        // asked for has already happened.
        _report(client, std::move(description), outcome);

        if (!written)
        {
            return;
        }

        // An over-long line means we've lost sync with whatever the client
        // thinks it is sending; answering and hanging up beats guessing.
        // Closing the pipe would take the answer away unread, so give it a
        // moment to be read first.
        if (line.size() > ControlPipe::MaxRequestBytes)
        {
            const auto until = GetTickCount64() + 2000;
            while (_startRead(connection))
            {
                const auto now = GetTickCount64();
                const std::array handles{ connection.readDone.get(), _stop.get() };
                if (now >= until || WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, static_cast<DWORD>(until - now)) != WAIT_OBJECT_0)
                {
                    break;
                }
                connection.buffer.clear();
                if (!_finishRead(connection))
                {
                    break;
                }
            }
            return;
        }
    }
}
CATCH_LOG()

// Tells the gate's list about a request no rule was needed for.
void ControlPipeServer::_note(Connection& connection, OutsideGate::Request facts, OutsideGate::Outcome outcome, const std::wstring& result) const noexcept
try
{
    if (!connection.identity)
    {
        const auto& client = connection.client;
        connection.identity = _gate->Identify(client.process.get(), client.pid, connection.connectedAt, client.ancestry);
    }
    _gate->Refused(connection.identity, std::move(facts), outcome, result);
}
CATCH_LOG()

// Do the request if it may be done, after asking a person if it has to be.
// Empty if there is nobody to answer any more.
std::string ControlPipeServer::_ask(Connection& connection, const ControlPipe::Request& request, const ControlPipe::CallDescription& description, Outcome& outcome)
{
    // These two show nothing of this user's and change nothing.
    const auto free = request.op == ControlPipe::Op::Ping || request.op == ControlPipe::Op::Skill;
    if (free || !_gate || !_gate->IsOn())
    {
        return _dispatch(request, nullptr, outcome);
    }

    if (!connection.identity)
    {
        const auto& client = connection.client;
        connection.identity = _gate->Identify(client.process.get(), client.pid, connection.connectedAt, client.ancestry);
    }

    outcome.looksLike = _gate->LooksLike(connection.identity);

    const auto refuse = [&](ControlPipeGate::Pending& decided) {
        const auto [error, message] = decided.Refusal();
        outcome.error = error;
        const auto code = ControlPipe::ErrorCode(error);
        decided.Completed(false, { code.begin(), code.end() });
        return ControlPipe::ErrorResponse(error, message);
    };
    const auto impossible = [&](OutsideGate::Request facts, ControlPipe::Error error) {
        outcome.error = error;
        const auto code = ControlPipe::ErrorCode(error);
        _note(connection, std::move(facts), OutsideGate::Outcome::NotAsked, { code.begin(), code.end() });
        return ControlPipe::ErrorResponse(error);
    };

    // Whatever can be said without a window is said first. A program that is
    // blocked, or sends more than a question can show, doesn't get to keep the
    // UI thread busy with it.
    std::optional<ControlPipe::Error> error;
    const auto asked = _factsOf(request, description, error);
    outcome.actionName = asked.actionName;
    if (const auto early = _gate->Early(connection.identity, asked))
    {
        outcome.decision = early->Result();
        return refuse(*early);
    }
    if (error)
    {
        return impossible(asked, *error);
    }

    // The key goes back with whatever the last answer is.
    std::string key;
    const auto answer = [&](std::string response) {
        return ControlPipe::WithKey(std::move(response), OutsideGate::KeyFrom(std::exchange(key, {}), OutsideGate::ThisIssuer()));
    };
    auto facts = asked;
    for (auto question = 1;; question++)
    {
        ControlPipeExchange look;
        if (request.op != ControlPipe::Op::ListPanes && request.op != ControlPipe::Op::InstallSkill)
        {
            look.request = &request;
            look.inspect = true;
            look.facts = &facts;
            if (!_send(look))
            {
                outcome.error = ControlPipe::Error::NoSuchPane;
                return ControlPipe::ErrorResponse(*outcome.error);
            }
            outcome.tabTitle = facts.tabTitle;
            // Never possible, whoever asks: not an action, or one that is refused
            // from outside.
            if (look.error)
            {
                return impossible(std::move(facts), *look.error);
            }
            if (look.ends)
            {
                facts.ends = look.ends();
            }
        }

        const auto started = GetTickCount64();
        uint64_t waited = 0;
        const auto pending = _gate->Submit(connection.identity, facts);
        if (!pending->IsDecided())
        {
            auto there = false;
            auto room = false;
            try
            {
                room = _leavePlace(connection);
                there = room && _wait(connection, *pending);
            }
            CATCH_LOG();
            if (!there)
            {
                pending->HangUp();
            }
            waited = GetTickCount64() - started;
            outcome.waited += waited;
            if (!there)
            {
                outcome.decision = pending->Result();
                outcome.error = room ? ControlPipe::Error::NoAnswer : ControlPipe::Error::Busy;
                const auto code = ControlPipe::ErrorCode(*outcome.error);
                pending->Completed(false, { code.begin(), code.end() });
                return room ? std::string{} : ControlPipe::ErrorResponse(*outcome.error, "Too many requests are waiting.");
            }
        }

        outcome.decision = pending->Result();
        if (outcome.decision->verdict != OutsideGate::Verdict::Allowed)
        {
            return answer(refuse(*pending));
        }

        if (!outcome.decision->key.empty())
        {
            key = std::exchange(outcome.decision->key, {});
        }

        // While a person thought about it, something else may have been started in
        // the panes it closes. That those are the same tabs and panes is checked
        // where it is done, and so are requireContains and whether the pane is still
        // there.
        // Nothing is done for a tab that is in front. By now it may be somewhere
        // else, and nobody said that it may be brought back.
        facts.inFront = outcome.decision->outcome == OutsideGate::Outcome::AlreadyInFront;
        std::string response;
        if (waited != 0 && look.ends && look.ends() != facts.ends)
        {
            outcome.error = ControlPipe::Error::Changed;
        }
        else
        {
            response = _dispatch(request, &facts, outcome);
        }
        auto result = std::wstring{ L"ok" };
        if (outcome.error)
        {
            const auto code = ControlPipe::ErrorCode(*outcome.error);
            result.assign(code.begin(), code.end());
        }
        else if (!outcome.note.empty())
        {
            result += L", " + outcome.note;
        }
        pending->Completed(!outcome.error, result);
        if (outcome.error != ControlPipe::Error::Changed)
        {
            return answer(std::move(response));
        }
        if (question == MaxQuestions)
        {
            return answer(ControlPipe::ErrorResponse(*outcome.error, "What this would end changed each time it was allowed."));
        }

        // The yes was to something else, so nothing was done. This is a new request
        // about the same pane, and every rule holds for it as for the first.
        outcome.error.reset();
        auto again = asked;
        again.pane = facts.pane;
        again.session = std::move(facts.session);
        again.askedAgain = true;
        facts = std::move(again);
    }
}

// Until a person has answered. False if the client left first, or we stop.
bool ControlPipeServer::_wait(Connection& connection, ControlPipeGate::Pending& pending)
{
    for (;;)
    {
        const auto next = _gate->Tick();
        if (pending.IsDecided())
        {
            return true;
        }
        // A client that sends its next request already is not in the way of
        // this one. One that sends more than a request can be is.
        if (connection.buffer.size() > ControlPipe::MaxRequestBytes || !_startRead(connection))
        {
            return false;
        }

        const std::array handles{ pending.Event(), connection.readDone.get(), _stop.get() };
        const auto timeout = next < 0 ? 60'000 : static_cast<DWORD>(std::min<int64_t>(next + 1, 60'000));
        switch (WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, timeout))
        {
        case WAIT_OBJECT_0:
            return true;
        case WAIT_OBJECT_0 + 1:
            if (!_finishRead(connection))
            {
                return false;
            }
            break;
        case WAIT_TIMEOUT:
            break;
        default:
            return false;
        }
    }
}

// Hand an exchange to the UI thread. False if it is gone.
bool ControlPipeServer::_send(ControlPipeExchange& exchange) const noexcept
{
    // Deliberately SendMessage and not SendMessageTimeout. A timeout here would
    // be a lie in the one case that matters: the message stays queued after the
    // timeout expires, so we'd tell the client nothing was written while the UI
    // thread went on to write it - and it would be writing through a pointer to
    // a stack frame we'd already left. Waiting is the honest answer; Stop()
    // pumps, so this can't deadlock against our own shutdown, and the only way
    // to wait forever is a UI thread that is already gone. Never for a person,
    // though: that wait is in _wait, on this thread alone.
    SetLastError(ERROR_SUCCESS);
    SendMessageW(_messageWindow, _requestMessage, 0, reinterpret_cast<LPARAM>(&exchange));
    if (const auto error = GetLastError(); error != ERROR_SUCCESS)
    {
        // An invalid window: we're shutting down. Nothing was done.
        LOG_WIN32(error);
        return false;
    }
    return true;
}

// Runs one exchange on the UI thread. False when it ended in an error, which is
// then in `outcome`.
bool ControlPipeServer::_askWindow(ControlPipeExchange& exchange, Outcome& outcome) const noexcept
{
    if (!_send(exchange))
    {
        outcome.error = ControlPipe::Error::NoSuchPane;
        return false;
    }
    outcome.error = exchange.error;
    return !exchange.error;
}

// Hand the request to the UI thread and turn what comes back into a response
// line. Everything expensive - JSON, UTF-8, process names - stays out here.
// `facts` is what was looked up for the gate, if there is one.
std::string ControlPipeServer::_dispatch(const ControlPipe::Request& request, OutsideGate::Request* facts, Outcome& outcome) const
{
    // Files, not panes: served right here, so a slow WSL share never holds up
    // the UI thread.
    if (request.op == ControlPipe::Op::Skill || request.op == ControlPipe::Op::InstallSkill)
    {
        return _agentSkill(request, outcome);
    }

    ControlPipeExchange exchange;
    exchange.request = &request;
    exchange.facts = facts;

    if (!_askWindow(exchange, outcome))
    {
        return ControlPipe::ErrorResponse(*outcome.error);
    }

    switch (request.op)
    {
    case ControlPipe::Op::Ping:
        return ControlPipe::PingResponse(GetCurrentProcessId(), exchange.windows, _gate && _gate->IsOn());

    case ControlPipe::Op::ListPanes:
    {
        // Resolving an image name is a couple of syscalls per pane, so it
        // happens here rather than on the UI thread the user is typing into.
        for (auto& pane : exchange.panes)
        {
            if (pane.pid == 0)
            {
                continue;
            }

            wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pane.pid) };
            if (!process)
            {
                continue;
            }

            wchar_t path[MAX_PATH]{};
            DWORD length = ARRAYSIZE(path);
            if (QueryFullProcessImageNameW(process.get(), 0, path, &length))
            {
                const std::wstring_view full{ path, length };
                const auto slash = full.find_last_of(L'\\');
                pane.process = slash == std::wstring_view::npos ? std::wstring{ full } : std::wstring{ full.substr(slash + 1) };
            }
        }
        outcome.note = std::to_wstring(exchange.panes.size()) + (exchange.panes.size() == 1 ? L" pane" : L" panes");
        return ControlPipe::ListPanesResponse(exchange.panes);
    }

    case ControlPipe::Op::CapturePane:
        outcome.note = std::to_wstring(exchange.text.size()) + L" chars";
        return ControlPipe::CapturePaneResponse(exchange.text);

    case ControlPipe::Op::FocusPane:
    {
        const auto focused = ControlPipe::FormatPaneAddress(exchange.focused);
        outcome.note.assign(focused.begin(), focused.end());
        return ControlPipe::FocusPaneResponse(exchange.focused);
    }

    case ControlPipe::Op::RunAction:
    {
        const auto ran = ControlPipe::FormatPaneAddress(exchange.focused);
        outcome.note.assign(ran.begin(), ran.end());
        outcome.note += exchange.handled ? L" handled" : L" not handled";
        if (exchange.opened)
        {
            const auto opened = ControlPipe::FormatPaneAddress(*exchange.opened);
            outcome.note += L", opened ";
            outcome.note.append(opened.begin(), opened.end());
        }
        return ControlPipe::RunActionResponse(exchange.focused, exchange.handled, exchange.opened, exchange.openedSession);
    }

    case ControlPipe::Op::HoverCell:
    {
        // The wait is out here, so the card's own delay, its request and its
        // drawing go on in the window meanwhile. Cut short when the pipe is
        // being taken down; what is shown by then is still a true answer.
        _stop.wait(request.dwellMs);

        exchange.readHover = true;
        if (!_askWindow(exchange, outcome))
        {
            return ControlPipe::ErrorResponse(*outcome.error);
        }
        outcome.note = exchange.hover.kind;
        return ControlPipe::HoverCellResponse(*request.pane, exchange.hover);
    }

    case ControlPipe::Op::SendInput:
    default:
        return ControlPipe::OkResponse();
    }
}

// skill prints the packaged SKILL.md; install-skill copies the packaged skill
// into every Claude Code config folder on this machine: the Windows profile's,
// CLAUDE_CONFIG_DIR's, and each WSL distribution's default user's. Reaching a
// distribution's home over \\wsl.localhost starts it if it was stopped, which
// is acceptable for an install someone asked for and is why nothing else here
// does it. Docker Desktop's distributions have no user to install for.
std::string ControlPipeServer::_agentSkill(const ControlPipe::Request& request, Outcome& outcome) const
{
    std::filesystem::path binaries{ wil::GetModuleFileNameW<std::wstring>(nullptr) };
    binaries.remove_filename();
    const auto source = AgentSkill::PackagedDir(binaries);

    const auto skill = AgentSkill::ReadBytes(source / L"SKILL.md");
    if (!skill)
    {
        outcome.error = ControlPipe::Error::SkillMissing;
        return ControlPipe::ErrorResponse(*outcome.error);
    }
    if (request.op == ControlPipe::Op::Skill)
    {
        outcome.note = std::to_wstring(skill->size()) + L" bytes";
        return ControlPipe::SkillResponse(*skill);
    }

    std::vector<std::filesystem::path> homes;
    homes.emplace_back(::Microsoft::Console::Utils::WindowsHomeDirectory());
    for (const auto& distro : ::Microsoft::Console::Utils::RegisteredWslDistros())
    {
        if (_wcsnicmp(distro.c_str(), L"docker-desktop", 14) == 0)
        {
            continue;
        }
        auto home = ::Microsoft::Console::Utils::WslHomeDirectory(distro, true);
        if (!home.empty())
        {
            std::replace(home.begin(), home.end(), L'/', L'\\');
            homes.emplace_back(L"\\\\wsl.localhost\\" + distro + home);
        }
    }

    std::vector<std::filesystem::path> skillsDirs;
    std::error_code configDirError;
    if (const auto configDir = wil::TryGetEnvironmentVariableW<std::wstring>(L"CLAUDE_CONFIG_DIR"); !configDir.empty() && std::filesystem::is_directory(configDir, configDirError))
    {
        skillsDirs.push_back(std::filesystem::path{ configDir } / L"skills");
    }
    for (const auto& home : homes)
    {
        for (auto& dir : AgentSkill::ClaudeSkillsDirs(home))
        {
            if (std::find(skillsDirs.begin(), skillsDirs.end(), dir) == skillsDirs.end())
            {
                skillsDirs.push_back(std::move(dir));
            }
        }
    }

    std::vector<ControlPipe::SkillInstallEntry> entries;
    size_t installed = 0;
    for (const auto& dir : skillsDirs)
    {
        const auto result = AgentSkill::Install(source, dir);
        installed += result.ok ? 1 : 0;
        entries.push_back({ result.path.wstring(), result.ok, result.why });
    }
    outcome.note = std::to_wstring(installed) + L" of " + std::to_wstring(entries.size()) + L" installed";
    return ControlPipe::InstallSkillResponse(entries);
}

// Starts reading unless a read is in flight. False if the client is gone.
bool ControlPipeServer::_startRead(Connection& connection) const noexcept
{
    if (connection.isReading)
    {
        return true;
    }
    connection.readDone.ResetEvent();
    connection.reading = {};
    connection.reading.hEvent = connection.readDone.get();
    if (!ReadFile(connection.pipe, connection.chunk.data(), static_cast<DWORD>(connection.chunk.size()), nullptr, &connection.reading) &&
        GetLastError() != ERROR_IO_PENDING)
    {
        return false;
    }
    connection.isReading = true;
    return true;
}

// Takes what a finished read brought. Once a line is over the limit we stop
// accumulating and just drain to the newline, so a client can't make us hold a
// gigabyte of its mistake in memory.
bool ControlPipeServer::_finishRead(Connection& connection) const
{
    DWORD read = 0;
    const auto good = GetOverlappedResult(connection.pipe, &connection.reading, &read, TRUE);
    const auto error = good ? ERROR_SUCCESS : GetLastError();
    connection.isReading = false;
    if (!good || read == 0)
    {
        if (error != ERROR_SUCCESS && error != ERROR_BROKEN_PIPE && error != ERROR_PIPE_NOT_CONNECTED && error != ERROR_NO_DATA && error != ERROR_OPERATION_ABORTED)
        {
            LOG_WIN32(error);
        }
        return false;
    }

    auto& buffer = connection.buffer;
    const std::string_view view{ connection.chunk.data(), read };
    if (buffer.size() <= ControlPipe::MaxRequestBytes)
    {
        buffer.append(view);
    }
    else if (const auto newline = view.find('\n'); newline != std::string_view::npos)
    {
        // Already oversize: only the end of the line is of interest.
        buffer.append(view.substr(0, newline + 1));
    }
    return true;
}

// Pull bytes until we have a whole line.
bool ControlPipeServer::_readLine(Connection& connection, std::string& line) const
{
    auto& buffer = connection.buffer;
    for (;;)
    {
        if (const auto newline = buffer.find('\n'); newline != std::string::npos)
        {
            line.assign(buffer, 0, newline);
            buffer.erase(0, newline + 1);
            // Be forgiving about CRLF; a client on the Windows side of things
            // is very likely to send one.
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            return true;
        }

        if (buffer.size() > ControlPipe::MaxRequestBytes)
        {
            // Keep the oversize marker but stop growing.
            buffer.resize(ControlPipe::MaxRequestBytes + 1);
        }

        if (!_startRead(connection))
        {
            return false;
        }
        // Whoever has a place may keep it as long as they like, as ever. A
        // connection beside them is there for one answer, not to stay.
        const std::array handles{ connection.readDone.get(), _stop.get() };
        if (WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, connection.away ? QuietTime : INFINITE) != WAIT_OBJECT_0 ||
            !_finishRead(connection))
        {
            return false;
        }
    }
}

bool ControlPipeServer::_write(Connection& connection, std::string_view bytes) const noexcept
{
    while (!bytes.empty())
    {
        connection.written.ResetEvent();
        OVERLAPPED overlapped{};
        overlapped.hEvent = connection.written.get();
        const auto size = static_cast<DWORD>(std::min<size_t>(bytes.size(), PipeBufferSize));
        if (!WriteFile(connection.pipe, bytes.data(), size, nullptr, &overlapped))
        {
            if (GetLastError() != ERROR_IO_PENDING)
            {
                // The client hung up mid-response. Perfectly normal; not our
                // problem, and definitely not the Terminal's.
                return false;
            }
            const std::array handles{ connection.written.get(), _stop.get() };
            if (WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), FALSE, WriteTime) != WAIT_OBJECT_0)
            {
                CancelIoEx(connection.pipe, &overlapped);
            }
        }
        DWORD written = 0;
        if (!GetOverlappedResult(connection.pipe, &overlapped, &written, TRUE) || written == 0)
        {
            return false;
        }
        bytes.remove_prefix(written);
    }
    return true;
}
