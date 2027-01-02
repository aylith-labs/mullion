// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The rules of OutsideControlGate.h with a file, a clock and threads around
// them (doc/control-pipe.md, "Asking first"). The pipe's threads hand requests
// in and wait on an event; windows read what is there and answer. Every call
// may come from any thread, takes a lock for as long as it computes, and never
// waits for a person.

#pragma once

#include "OutsideControlIdentity.h"
#include "OutsideControlShare.h"
#include "OutsideControlStore.h"

#include <map>
#include <memory>

namespace OutsideGate
{
    // One request on its way through. The pipe's thread waits for `Event`.
    class Ticket
    {
    public:
        Ticket() :
            _event{ CreateEventW(nullptr, TRUE, FALSE, nullptr) } {}

        // Signalled once it is decided, from the start if nobody is asked.
        HANDLE Event() const noexcept { return _event.Get(); }

        bool IsDecided() const noexcept { return WaitForSingleObject(_event.Get(), 0) == WAIT_OBJECT_0; }

        // Only once it is decided.
        const Decision& Result() const noexcept { return _decision; }

        const Request& Asked() const noexcept { return _request; }

    private:
        friend class Service;

        details::Handle _event;
        Client _client;
        Request _request;
        Decision _decision;
        Time _started{ 0 };
        uint32_t _seconds{ 0 };
    };

    struct Reply
    {
        std::string error;
        std::string message;
    };

    class Service
    {
    public:
        // What a test puts in place of the clock and the person.
        struct World
        {
            std::function<Time()> now;
            std::function<bool()> away{ IsAway };
            std::function<Time()> untilMidnight;
            // How long after a save that failed the next try is.
            uint32_t retryMilliseconds{ 5000 };
            // How often it is told that nothing but the list has grown. A
            // program that is refused again and again must not keep a window
            // busy with that.
            uint32_t tellMilliseconds{ 1000 };
        };

        // `changed` is told what changed, on whichever thread changed it, and
        // may call back in here.
        Service(std::filesystem::path file, std::function<void(uint32_t)> changed, World world = {}) :
            _file{ std::move(file) },
            _changed{ std::move(changed) },
            _world{ std::move(world) },
            _gate{ [this](const Decision& decision) { _decided(decision); } }
        {
            if (!_world.now)
            {
                // Time that only goes forward, so that setting the clock back
                // can't make an hour longer.
                FILETIME started{};
                GetSystemTimePreciseAsFileTime(&started);
                const auto wall = static_cast<Time>(((static_cast<uint64_t>(started.dwHighDateTime) << 32) | started.dwLowDateTime) / 10000) - 11'644'473'600'000;
                _world.now = [wall, from = GetTickCount64()]() { return wall + static_cast<Time>(GetTickCount64() - from); };
            }
            if (!_world.untilMidnight)
            {
                _world.untilMidnight = []() {
                    SYSTEMTIME time{};
                    GetLocalTime(&time);
                    return Day - (time.wHour * Hour + time.wMinute * 60 * Second + time.wSecond * Second + time.wMilliseconds);
                };
            }
            _mutexName = L"Local\\mullion-outside-control-";
            const auto path = details::LowerInvariant(_file.Path().native());
            if (const auto hash = HashKey({ reinterpret_cast<const char*>(path.data()), path.size() * sizeof(wchar_t) }))
            {
                const auto hex = ToHex(*hash);
                _mutexName.append(hex.begin(), hex.end());
            }
            _retry = CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, void* self, PTP_TIMER) noexcept { static_cast<Service*>(self)->_again(); }, this, nullptr);
            _tell = CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE, void* self, PTP_TIMER) noexcept { static_cast<Service*>(self)->_tellLate(); }, this, nullptr);
            const std::scoped_lock lock{ _lock };
            _sync();
            _savedAt = _world.now();
            _gate.TakeChanges();
        }

        ~Service()
        {
            // Either of them can set the other one, so first neither is set
            // any more.
            {
                const std::scoped_lock lock{ _lock };
                _isClosing = true;
            }
            for (const auto timer : { _tell, _retry })
            {
                if (timer)
                {
                    SetThreadpoolTimer(timer, nullptr, 0, 0);
                    WaitForThreadpoolTimerCallbacks(timer, TRUE);
                    CloseThreadpoolTimer(timer);
                }
            }
            Flush();
        }

        // Saves what isn't saved at once: when a program last asked, and how
        // often. This is the last chance, so it waits a moment for a scanner or
        // a sync program to let go of the file.
        void Flush()
        {
            const std::scoped_lock lock{ _lock };
            for (auto i = 0; i < 4; i++)
            {
                if (i != 0)
                {
                    Sleep(100);
                }
                _locked([&]() {
                    _sync();
                    _save();
                });
                if (_saveError == ERROR_SUCCESS)
                {
                    break;
                }
            }
        }

        // Why the last save failed, or 0. What wasn't saved holds as long as
        // this process runs, and is tried again until it is.
        uint32_t SaveError()
        {
            const std::scoped_lock lock{ _lock };
            return _saveError;
        }

        Service(const Service&) = delete;
        Service& operator=(const Service&) = delete;

        // ---- the pipe --------------------------------------------------------

        // Reads and may hash a file, so not under the lock.
        Client Identify(HANDLE process, uint32_t pid, uint64_t connectedAt, std::wstring_view ancestry)
        {
            return _files.IdentifyProcess(process, pid, connectedAt, ancestry);
        }

        // Mullion itself, for the test question.
        Client IdentifyThis()
        {
            wchar_t path[MAX_PATH]{};
            GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
            auto client = _files.IdentifyFile(path);
            client.pid = GetCurrentProcessId();
            return client;
        }

        // For a request nobody has looked at a pane for: decided if it is
        // refused whatever the pane is, and otherwise nothing.
        std::shared_ptr<Ticket> SubmitEarly(const Client& client, const Request& request)
        {
            std::shared_ptr<Ticket> ticket;
            _do([&]() {
                _sync();
                const auto now = _world.now();
                if (auto decision = _gate.Early(client, request, now))
                {
                    ticket = std::make_shared<Ticket>();
                    ticket->_client = client;
                    ticket->_request = request;
                    ticket->_started = now;
                    ticket->_decision = std::move(*decision);
                    SetEvent(ticket->Event());
                }
            });
            return ticket;
        }

        std::shared_ptr<Ticket> Submit(Client client, Request request)
        {
            auto ticket = std::make_shared<Ticket>();
            ticket->_client = client;
            ticket->_request = request;
            const auto away = _world.away();
            _do([&]() {
                _sync();
                const auto now = _world.now();
                ticket->_started = now;
                ticket->_seconds = _gate.GetSettings().noAnswerSeconds;
                auto decision = ticket->Event() ? _gate.Submit(client, std::move(request), now, away) : Decision{};
                if (decision.verdict == Verdict::Waiting)
                {
                    _waiting.emplace(decision.ask, ticket);
                    return;
                }
                ticket->_decision = std::move(decision);
                SetEvent(ticket->Event());
            });
            return ticket;
        }

        // Refuses what has waited too long. Returns the milliseconds until
        // there is more of that, or -1.
        Time Tick()
        {
            Time next = -1;
            _do([&]() {
                const auto now = _world.now();
                _gate.Tick(now);
                next = _gate.UntilNextTick(now);
            });
            return next;
        }

        void HangUp(const std::shared_ptr<Ticket>& ticket)
        {
            _do([&]() {
                for (const auto& [ask, waiting] : _waiting)
                {
                    if (waiting == ticket)
                    {
                        _gate.HangUp(ask, _world.now());
                        break;
                    }
                }
            });
        }

        // What to answer a program whose request was not allowed.
        static Reply ReplyTo(const Ticket& ticket)
        {
            const auto& decision = ticket.Result();
            switch (decision.outcome)
            {
            case Outcome::Blocked:
                return { "blocked", "This program is blocked in Mullion." };
            case Outcome::RefusedBySetting:
                return { "blocked", "This kind of request is blocked in Mullion." };
            case Outcome::NoAnswer:
                return { "no-answer", "Nobody answered within " + std::to_string(ticket._seconds) + " seconds." };
            case Outcome::Away:
                return { "no-answer", "Nobody is at the PC." };
            case Outcome::HungUp:
                return { "no-answer", "The program hung up." };
            case Outcome::Busy:
                return { "busy", "Too many requests are waiting." };
            case Outcome::TooLong:
                return { "denied", ticket._request.tooLong ? std::string{ "This action is too long to show in a question." } : "This is too long to show in a question. Send at most " + std::to_string(MaxAskedText) + " characters at a time." };
            case Outcome::NotAsked:
                return { decision.error.empty() ? "failed" : decision.error, {} };
            default:
                return { "denied", "The person said no this time." };
            }
        }

        // How it ended, for the list.
        void Completed(const Ticket& ticket, bool ok, std::wstring result)
        {
            _do([&]() {
                _gate.Finished(ticket._client, ticket._request, ticket._decision, ok, std::move(result), ticket._started, _world.now());
            });
        }

        // A request that was refused before any rule was looked at.
        void Refused(Client client, Request request, Outcome outcome, std::wstring result)
        {
            _do([&]() {
                Decision decision;
                decision.outcome = outcome;
                const auto now = _world.now();
                _gate.Finished(client, request, decision, false, std::move(result), now, now);
            });
        }

        void TabClosed(uint64_t tab)
        {
            _do([&]() { _gate.TabClosed(tab, _world.now()); });
        }

        // ---- what a window shows ---------------------------------------------

        template<typename F>
        auto Look(F&& look)
        {
            const std::scoped_lock lock{ _lock };
            return look(static_cast<const Gate&>(_gate));
        }

        Time Now() const { return _world.now(); }

        // The file that could not be read and where it is now, for the page.
        std::filesystem::path BrokenFile()
        {
            const std::scoped_lock lock{ _lock };
            return _broken;
        }

        // ---- what a person does ----------------------------------------------

        // Drawn, and in front of the person. Until then no yes counts.
        bool Shown(uint64_t question, uint32_t revision)
        {
            auto out = false;
            _do([&]() { out = _gate.Shown(question, revision, _world.now()); });
            return out;
        }

        Answered Give(uint64_t question, uint32_t revision, Answer answer)
        {
            Answered out;
            _change([&]() { out = _gate.Give(question, revision, answer, _world.now()); });
            return out;
        }

        bool LeaveOut(uint64_t question, uint64_t ask)
        {
            auto out = false;
            _do([&]() { out = _gate.LeaveOut(question, ask, _world.now()); });
            return out;
        }

        bool CanTakeBack(uint64_t undo)
        {
            auto out = false;
            _do([&]() { out = _gate.CanTakeBack(undo); });
            return out;
        }

        bool TakeBack(uint64_t undo)
        {
            auto out = false;
            _change([&]() { out = _gate.TakeBack(undo); });
            return out;
        }

        void AllowAll(uint32_t minutes)
        {
            _do([&]() { _gate.AllowAll(static_cast<Time>(minutes) * 60 * Second, _world.now()); });
        }

        void StopAllowAll()
        {
            _do([&]() { _gate.StopAllowAll(); });
        }

        // ---- the Settings, in a process of their own ---------------------------

        // In the one with the terminals: what isn't in the file.
        Shared Share()
        {
            const std::scoped_lock lock{ _lock };
            Shared out;
            out.allowAllUntil = _gate.AllowAllUntil();
            for (const auto& program : _gate.Programs())
            {
                if (program.temporary)
                {
                    out.temporary.push_back(program);
                }
            }
            for (const auto& entry : _gate.Activity())
            {
                const auto& client = entry.client;
                if (out.asked.size() == MaxShared)
                {
                    break;
                }
                if (client.IsOwnProgram() && std::none_of(out.asked.begin(), out.asked.end(), [&](const Entry& other) { return other.client.path == client.path; }))
                {
                    Entry asked;
                    asked.when = entry.when;
                    asked.name = entry.name;
                    asked.client.host = client.host;
                    asked.client.path = client.path;
                    asked.client.publisher = client.publisher;
                    asked.client.hash = client.hash;
                    out.asked.push_back(std::move(asked));
                }
            }
            return out;
        }

        void Fulfil(const Wish& wish)
        {
            switch (wish.what)
            {
            case Wish::What::AllowAll:
                AllowAll(wish.minutes);
                break;
            case Wish::What::StopAllowAll:
                StopAllowAll();
                break;
            case Wish::What::Forget:
                Forget(wish.program);
                break;
            case Wish::What::SetRule:
                SetProgramKind(wish.program, wish.kind, wish.rule);
                break;
            default:
                _do([&]() { _locked([&]() { _sync(); }); });
                break;
            }
        }

        // In the one with the Settings.
        void Show(Shared shared)
        {
            _do([&]() {
                _locked([&]() { _sync(); });
                _gate.Show(shared.allowAllUntil, std::move(shared.temporary), std::move(shared.asked));
            });
        }

        void SetKind(Kind kind, Rule rule)
        {
            _change([&]() { _gate.SetKind(kind, rule); });
        }

        void SetNoAnswerSeconds(uint32_t seconds)
        {
            _change([&]() { _gate.SetNoAnswerSeconds(seconds); });
        }

        void SetBehind(Behind behind)
        {
            _change([&]() { _gate.SetBehind(behind); });
        }

        bool SetProgramKind(uint64_t program, Kind kind, Rule rule)
        {
            auto out = false;
            _change([&]() { out = _gate.SetProgramKind(program, kind, rule); });
            return out;
        }

        bool Forget(uint64_t program)
        {
            auto out = false;
            _change([&]() { out = _gate.Forget(program); });
            return out;
        }

        // 0 for a host or a file that can't be read.
        uint64_t AddProgram(const std::wstring& path)
        {
            const auto client = _files.IdentifyFile(path);
            uint64_t out = 0;
            _change([&]() { out = _gate.AddProgram(client, std::nullopt, {}, {}, _world.now()); });
            return out;
        }

        std::string AddKey(std::wstring_view name, uint64_t& program)
        {
            std::string out;
            _change([&]() { out = _gate.AddKey(name, _world.now(), program); });
            return out;
        }

        // "Always allow" and "Block" on a request in the list.
        uint64_t AllowLike(uint64_t entry)
        {
            uint64_t out = 0;
            _change([&]() {
                // Not for one the list doesn't show whole, and not for what
                // would end other programs the next time.
                if (const auto found = _entry(entry); found && !found->client.path.empty() && !found->request.closes && !(found->cut && found->request.kind == Kind::Act))
                {
                    out = _gate.AddProgram(found->client, found->request.kind, found->request.action, found->request.actionName, _world.now());
                }
            });
            return out;
        }

        uint64_t BlockLike(uint64_t entry)
        {
            uint64_t out = 0;
            _change([&]() {
                if (const auto found = _entry(entry))
                {
                    // The caller as sent gives the name; the list may have cut it.
                    out = _gate.BlockProgram(found->client, found->request.caller, _world.now());
                }
            });
            return out;
        }

        bool AllowNextTime(uint64_t entry, bool allow)
        {
            auto out = false;
            _do([&]() { out = _gate.AllowNextTime(entry, allow, _world.now() + _world.untilMidnight()); });
            return out;
        }

        void ForgetRefusedWhileAway()
        {
            _do([&]() { _gate.ForgetRefusedWhileAway(); });
        }

        void MarkSeen()
        {
            _do([&]() { _gate.MarkSeen(); });
        }

        void CloseOver(uint64_t question)
        {
            _do([&]() { _gate.CloseOver(question); });
        }

        void ExpectFocus()
        {
            _do([&]() { _gate.ExpectFocus(_world.now()); });
        }

        bool WaitsForFront()
        {
            return Look([](const Gate& gate) { return gate.WaitsForFront(); });
        }

        void NowInFront(uint64_t pane, uint64_t tab)
        {
            _do([&]() { _gate.NowInFront(pane, tab, _world.now()); });
        }

        // Who used the pipe before, from the log. `path` instead of a client:
        // the file is looked at as it is today.
        struct UsedBefore
        {
            Time when{ 0 };
            std::wstring path;
            std::wstring caller;
            std::wstring ancestry;
            Kind kind{ Kind::Type };
            std::wstring action;
            std::wstring actionName;
        };

        bool WantsFirstStart()
        {
            const std::scoped_lock lock{ _lock };
            return !_gate.GetSettings().firstStartDone;
        }

        void OfferFirstStart(const std::vector<UsedBefore>& before)
        {
            std::map<std::wstring, Client> known;
            std::vector<Used> used;
            for (const auto& one : before)
            {
                auto found = known.find(one.path);
                if (found == known.end())
                {
                    found = known.emplace(one.path, _files.IdentifyFileHere(one.path)).first;
                }
                auto client = found->second;
                if (IsUnderWsl(one.ancestry))
                {
                    client.host = Host::Wsl;
                }
                used.push_back({ one.when, ShownName(client, one.caller), client, one.kind, one.action, one.actionName });
            }
            _change([&]() { _gate.OfferFirstStart(used, _world.now()); });
        }

        void AnswerFirstStart(const std::vector<uint64_t>& keep)
        {
            _change([&]() { _gate.AnswerFirstStart(keep, _world.now()); });
        }

    private:
        static constexpr Time SaveUseEvery = 5 * 60 * Second;

        // Runs it under the lock, and tells about it afterwards.
        // `save`: and try to save what isn't.
        template<typename F>
        void _do(F&& what, bool save = false)
        {
            uint32_t changes = 0;
            {
                const std::scoped_lock lock{ _lock };
                const auto errorBefore = _saveError;
                what();
                const auto now = _world.now();
                if (save || now - _savedAt > SaveUseEvery)
                {
                    _savedAt = now;
                    _locked([&]() {
                        _sync();
                        _save();
                    });
                }
                _untold |= _gate.TakeChanges() | (errorBefore != _saveError ? ChangedSettings : 0u);
                changes = _toTell();
            }
            if (changes != 0 && _changed)
            {
                _changed(changes);
            }
        }

        // What to tell now. Something new in the list alone waits for the next
        // time, and a timer makes sure that there is one.
        uint32_t _toTell() noexcept
        {
            const auto now = GetTickCount64();
            if (_untold == ChangedActivity && _tell && !_isClosing && now - _toldAt < _world.tellMilliseconds)
            {
                if (!std::exchange(_tellIsSet, true))
                {
                    const auto due = -static_cast<int64_t>(_world.tellMilliseconds - (now - _toldAt)) * 10000;
                    FILETIME time{ static_cast<DWORD>(due), static_cast<DWORD>(due >> 32) };
                    SetThreadpoolTimer(_tell, &time, 0, 0);
                }
                return 0;
            }
            if (_untold != 0)
            {
                _toldAt = now;
            }
            return std::exchange(_untold, 0);
        }

        void _tellLate() noexcept
        try
        {
            uint32_t changes = 0;
            {
                const std::scoped_lock lock{ _lock };
                _tellIsSet = false;
                changes = std::exchange(_untold, 0);
                _toldAt = GetTickCount64();
            }
            if (changes != 0 && _changed)
            {
                _changed(changes);
            }
        }
        catch (...)
        {
        }

        // The same for what is to be kept: with the newest file, and saved.
        template<typename F>
        void _change(F&& what)
        {
            _do([&]() {
                _locked([&]() {
                    _sync();
                    what();
                    _save();
                });
            });
        }

        // One Mullion at a time between reading the file and writing it. A
        // Mullion that hangs with it doesn't stop this one.
        template<typename F>
        void _locked(F&& what)
        {
            const details::Handle mutex{ CreateMutexW(nullptr, FALSE, _mutexName.c_str()) };
            const auto wait = mutex ? WaitForSingleObject(mutex.Get(), 500) : WAIT_FAILED;
            what();
            if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
            {
                ReleaseMutex(mutex.Get());
            }
        }

        // Another Mullion or a person may have written the file.
        void _sync()
        {
            Saved saved;
            switch (_file.Read(saved))
            {
            case SavedFile::State::Read:
                if (_saveError != ERROR_SUCCESS)
                {
                    // Somebody else could write, and this process has something
                    // it couldn't.
                    auto merged = MergeSaved(_base, _gate.Export(), saved);
                    _base = std::move(saved);
                    _gate.Load(std::move(merged));
                    _gate.ForgetUndo();
                    _written.clear();
                }
                else
                {
                    _gate.Load(std::move(saved));
                    _base = _gate.Export();
                    _written = WriteSaved(_base);
                }
                _known = true;
                _isBroken = false;
                break;
            case SavedFile::State::Missing:
                // Gone while this runs: what it said still holds, or deleting
                // it would be a way out of being blocked.
                if (_known)
                {
                    _written.clear();
                    _save();
                }
                _known = true;
                break;
            case SavedFile::State::Broken:
                _gate.LoadBroken();
                _base = _gate.Export();
                _known = false;
                _isBroken = true;
                _broken = _file.Path();
                // So that the next start asks for everything too.
                _written.clear();
                _save();
                break;
            case SavedFile::State::Busy:
                if (!_known && !_isUnread)
                {
                    _isUnread = true;
                    _gate.LoadBroken();
                    _base = _gate.Export();
                }
                break;
            case SavedFile::State::Same:
            default:
                break;
            }
        }

        // Never over a file that hasn't been read.
        void _save()
        {
            if (!_known && _isBroken && _file.KeepAside())
            {
                _known = true;
                _broken = _file.Aside();
            }
            if (!_known)
            {
                _failed();
                return;
            }
            _isBroken = false;
            auto saved = _gate.Export();
            auto text = WriteSaved(saved);
            if (text != _written)
            {
                if (!_file.Write(saved))
                {
                    _failed();
                    return;
                }
                _written = std::move(text);
                _base = std::move(saved);
            }
            _saveError = ERROR_SUCCESS;
        }

        // Tries once more what couldn't be saved.
        void _again() noexcept
        try
        {
            _do([]() {}, true);
        }
        catch (...)
        {
        }

        void _failed() noexcept
        {
            _saveError = _file.Error();
            if (_retry && !_isClosing)
            {
                auto due = -static_cast<int64_t>(_world.retryMilliseconds) * 10000;
                FILETIME time{ static_cast<DWORD>(due), static_cast<DWORD>(due >> 32) };
                SetThreadpoolTimer(_retry, &time, 0, 500);
            }
        }

        void _decided(const Decision& decision)
        {
            if (const auto found = _waiting.find(decision.ask); found != _waiting.end())
            {
                found->second->_decision = decision;
                SetEvent(found->second->Event());
                _waiting.erase(found);
            }
        }

        const Entry* _entry(uint64_t id) const
        {
            const auto& entries = _gate.Activity();
            const auto found = std::find_if(entries.begin(), entries.end(), [&](const Entry& entry) { return entry.id == id; });
            return found == entries.end() ? nullptr : &*found;
        }

        std::mutex _lock;
        SavedFile _file;
        FileReader _files;
        std::function<void(uint32_t)> _changed;
        World _world;
        Gate _gate;
        std::map<uint64_t, std::shared_ptr<Ticket>> _waiting;
        std::wstring _mutexName;
        std::filesystem::path _broken;
        std::string _written;
        // What was in the file when this process last read or wrote it.
        Saved _base;
        DWORD _saveError{ ERROR_SUCCESS };
        PTP_TIMER _retry{ nullptr };
        // What changed since `_changed` was last called, and when that was.
        PTP_TIMER _tell{ nullptr };
        uint32_t _untold{ 0 };
        uint64_t _toldAt{ 0 };
        bool _tellIsSet{ false };
        bool _isClosing{ false };
        Time _savedAt{ 0 };
        // Whether what is in the file, or that there is none, is known.
        bool _known{ false };
        // There, unreadable, and still in the way.
        bool _isBroken{ false };
        bool _isUnread{ false };
    };
}
