/*++
Copyright (c) Microsoft Corporation Licensed under the MIT license.

Class Name:
- ControlPipeServer.h

Abstract:
- Serves the control pipe, \\.\pipe\wt-control-<pid>, so that a local process
  running as this user can enumerate this Terminal's panes, read what is on a
  pane's screen, and write text into a pane's connection.
- All of the pipe I/O happens on the threads owned by this class. Anything that
  needs to touch a pane is handed to WindowEmperor's message window with
  SendMessage and runs on the UI thread; a client that stops reading, or
  dies mid-request, blocks nothing but its own thread here.
- With a ControlPipeGate that is on, a request is looked up on the UI thread,
  put to the gate, and only then done. A request a person has to answer waits
  on its thread, and another thread takes over that one's place at the pipe.
- See doc/control-pipe.md for the wire format and the reasoning.

--*/

#pragma once

#include "ControlPipeProtocol.h"
#include "../inc/OutsideControlGate.h"

#include <functional>
#include <memory>
#include <thread>

// What decides whether a request may be done ("Asking first" in
// doc/control-pipe.md). An interface, because the rules live in the settings
// model where every window reaches them, and so that this server can be tested
// without either. Every call comes from a pipe thread and must not wait.
class ControlPipeGate
{
public:
    // One request put to the gate.
    class Pending
    {
    public:
        virtual ~Pending() = default;
        // Signalled once it is decided.
        virtual HANDLE Event() const = 0;
        virtual bool IsDecided() const = 0;
        // Once decided: how, with the key to hand over if there is one.
        virtual OutsideGate::Decision Result() const = 0;
        // What to answer when it was not allowed.
        virtual std::pair<ControlPipe::Error, std::string> Refusal() const = 0;
        // The program is gone, or there is nobody left to do it for.
        virtual void HangUp() = 0;
        // How it ended. The last thing said about it.
        virtual void Completed(bool ok, const std::wstring& result) = 0;
    };

    using Identity = std::shared_ptr<void>;

    virtual ~ControlPipeGate() = default;
    // Off: every request is done as it comes, and nothing below is called.
    virtual bool IsOn() const noexcept = 0;
    // Asked once per connection. `process` was opened when it connected.
    virtual Identity Identify(HANDLE process, uint32_t pid, uint64_t connectedAt, const std::wstring& ancestry) = 0;
    // For the record: "pwsh.exe running deploy.ps1, started by Code.exe".
    virtual std::wstring LooksLike(const Identity& client) const = 0;
    // For a request no window has looked at yet: how it is refused, if it is
    // whatever a window would say. Null if that can't be said yet.
    virtual std::unique_ptr<Pending> Early(const Identity& client, const OutsideGate::Request& request) = 0;
    virtual std::unique_ptr<Pending> Submit(const Identity& client, OutsideGate::Request request) = 0;
    // For the list: a request that never got as far as Submit.
    virtual void Refused(const Identity& client, OutsideGate::Request request, OutsideGate::Outcome outcome, const std::wstring& result) = 0;
    // Lets waiting time run out. Milliseconds until the next that does, or -1.
    virtual int64_t Tick() = 0;
};

// One request as it is recorded: who asked, what they asked for, and how it
// ended. Built on the pipe thread once the response is known, and handed to the
// observer the server was constructed with. Every request produces one,
// including a line that would not parse, because a client sending garbage into
// the pipe is exactly the one worth knowing about.
struct ControlPipeCallRecord
{
    ControlPipe::CallDescription description;
    bool ok{};
    // "ok", or the error code the client was answered with.
    std::wstring result;
    // What came back, where that says something: "3 panes", "812 chars",
    // the pane focus-pane landed on.
    std::wstring note;

    // The process on the other end of the pipe, and its parent - the client is
    // often a short-lived powershell.exe, and its parent is what started it.
    DWORD clientPid{};
    std::wstring clientExe;
    DWORD clientParentPid{};
    std::wstring clientParentExe;
    // The parent and its ancestors, nearest first: "wslhost.exe 20440 <
    // wsl.exe 1234". What the Windows side can trace on its own; past
    // wslhost.exe only the request's own `caller` can say.
    std::wstring clientAncestry;

    // How it was decided and by whom (OutsideGate::WordsOf), after how long,
    // and since when or until when that answer holds. Empty with no gate.
    std::wstring answer;
    std::wstring answeredBy;
    int64_t answerAfterMs{};
    int64_t answerSince{};
    // What the question said about the program, the tab and the action.
    std::wstring looksLike;
    std::wstring tabTitle;
    std::wstring actionName;
};

// One of these crosses to the UI thread per request. The pipe thread owns it
// for the duration of the SendMessage and reads the results afterwards; the
// emperor only writes the out-fields.
struct ControlPipeExchange
{
    // In.
    const ControlPipe::Request* request{ nullptr };
    // Only look: whether the pane is there, which tab it is in, and
    // everything else the gate wants to know. Fills `facts` and does nothing.
    bool inspect{ false };
    // Out when inspecting. In otherwise: the pane that was looked at, wherever
    // its tab has moved since, and what the action would close there. It isn't
    // done if it would close something else by now.
    OutsideGate::Request* facts{ nullptr };
    // Out when inspecting: says which programs the action would end. For the
    // pipe thread, because it takes a while. Empty if it ends none.
    std::function<std::wstring()> ends;
    // hover-cell crosses twice, with its wait on the pipe thread in between:
    // first to hover, then with this set to look at what is shown.
    bool readHover{};

    // Out. When set, everything else is ignored and this becomes the response.
    std::optional<ControlPipe::Error> error;
    // ping
    std::vector<uint64_t> windows;
    // list-panes. `process` is left empty here and filled in off the UI thread.
    std::vector<ControlPipe::PaneEntry> panes;
    // capture-pane
    std::wstring text;
    // focus-pane: the pane that was focused. run-action: the pane it ran in.
    ControlPipe::PaneAddress focused;
    // run-action: whether anything handled the action.
    bool handled{};
    // run-action: the terminal pane the action opened (newTab, splitPane), and
    // its connection session as list-panes spells it.
    std::optional<ControlPipe::PaneAddress> opened;
    std::wstring openedSession;
    // hover-cell, second crossing
    ControlPipe::HoverShown hover;
};

class ControlPipeServer
{
public:
    // Called on a pipe thread after every request, response already sent. It
    // must not block for long and must not touch XAML; post to the UI thread.
    using Observer = std::function<void(const ControlPipeCallRecord&)>;

    ControlPipeServer(HWND messageWindow, UINT requestMessage, Observer observer = {}, std::shared_ptr<ControlPipeGate> gate = {}) noexcept;
    ~ControlPipeServer();

    ControlPipeServer(const ControlPipeServer&) = delete;
    ControlPipeServer& operator=(const ControlPipeServer&) = delete;

    // Returns false (and logs) if the pipe couldn't be created. The Terminal
    // carries on regardless: a control pipe that won't open is a missing
    // convenience, not a reason to fail startup.
    bool Start();
    void Stop() noexcept;

    static std::wstring PipeNameForProcess(DWORD pid);

private:
    // Threads that listen. A request that waits for a person is not one of
    // them any more; its connection lives on beside these.
    static constexpr DWORD Places = 4;
    static constexpr DWORD MaxAway = 40;
    static constexpr DWORD MaxInstances = 64;
    // How long a connection that left its place may stay quiet, and how long a
    // client may take to read an answer.
    static constexpr DWORD QuietTime = 30 * 1000;
    static constexpr DWORD WriteTime = 30 * 1000;
    // How often one request is asked about, if what it would end is something
    // else each time it was allowed.
    static constexpr int MaxQuestions = 3;

    struct Client
    {
        DWORD pid{};
        std::wstring exe;
        DWORD parentPid{};
        std::wstring parentExe;
        std::wstring ancestry;
        // Open for as long as the connection, so its pid stays its own.
        wil::unique_handle process;
    };

    // One client's connection. Its pipe is read with overlapped I/O, so that
    // its thread can wait for a person and still notice the client leaving.
    struct Connection
    {
        explicit Connection(HANDLE pipe);
        ~Connection();
        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;

        HANDLE pipe{ nullptr };
        uint64_t connectedAt{ 0 };
        Client client;
        ControlPipeGate::Identity identity;
        std::string buffer;
        // Its place was given to another thread.
        bool away{ false };

        // The read in flight, if any.
        OVERLAPPED reading{};
        wil::unique_event readDone{ wil::EventOptions::ManualReset };
        wil::unique_event written{ wil::EventOptions::ManualReset };
        bool isReading{ false };
        std::array<char, 4096> chunk{};
    };

    // How a dispatched request ended, for the record.
    struct Outcome
    {
        std::optional<ControlPipe::Error> error;
        std::wstring note;
        // Set if a gate decided it.
        std::optional<OutsideGate::Decision> decision;
        uint64_t waited{ 0 };
        std::wstring looksLike;
        std::wstring tabTitle;
        std::wstring actionName;
    };

    void _worker(wil::unique_hfile firstInstance) noexcept;
    wil::unique_hfile _createInstance(bool first) const noexcept;
    bool _connect(HANDLE pipe) const noexcept;
    void _serve(HANDLE pipe, uint64_t connectedAt, bool& away) noexcept;
    std::string _ask(Connection& connection, const ControlPipe::Request& request, const ControlPipe::CallDescription& description, Outcome& outcome);
    bool _wait(Connection& connection, ControlPipeGate::Pending& pending);
    bool _leavePlace(Connection& connection) noexcept;
    bool _send(ControlPipeExchange& exchange) const noexcept;
    bool _askWindow(ControlPipeExchange& exchange, Outcome& outcome) const noexcept;
    void _note(Connection& connection, OutsideGate::Request facts, OutsideGate::Outcome outcome, const std::wstring& result) const noexcept;
    std::string _dispatch(const ControlPipe::Request& request, OutsideGate::Request* facts, Outcome& outcome) const;
    std::string _agentSkill(const ControlPipe::Request& request, Outcome& outcome) const;
    static Client _identifyClient(HANDLE pipe) noexcept;
    void _report(const Client& client, ControlPipe::CallDescription description, const Outcome& outcome) const noexcept;

    bool _startRead(Connection& connection) const noexcept;
    bool _finishRead(Connection& connection) const;
    bool _readLine(Connection& connection, std::string& line) const;
    bool _write(Connection& connection, std::string_view bytes) const noexcept;

    HWND _messageWindow{ nullptr };
    UINT _requestMessage{ 0 };
    Observer _observer;
    std::shared_ptr<ControlPipeGate> _gate;
    std::wstring _name;
    wil::unique_hlocal_security_descriptor _securityDescriptor;
    wil::unique_event _stop{ wil::EventOptions::ManualReset };
    // Every wait of a pipe thread includes _stop, so setting it is all it takes
    // to end them; a thread is only ever started under this lock, and never
    // once _stop is set.
    std::mutex _threadsLock;
    std::vector<std::thread> _threads;
    std::vector<std::thread::id> _finished;
    DWORD _away{ 0 };
};
