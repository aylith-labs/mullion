/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- OutsideControl.h

Abstract:
- OutsideGate::Service for everybody in this process: the pipe in
  WindowsTerminal.exe, the windows in TerminalApp and the pages of the settings
  editor. One object, because a question asked once is answered once, whichever
  window it is answered in.
- The classes here only carry copies across. The rules, and what is safe about
  them, are in ../inc/OutsideControlGate.h and its neighbours.
--*/
#pragma once

#include "OutsideReasonBlock.g.h"
#include "OutsideReason.g.h"
#include "OutsideClient.g.h"
#include "OutsideRequest.g.h"
#include "OutsideTicket.g.h"
#include "OutsideAsk.g.h"
#include "OutsideQuestion.g.h"
#include "OutsideProgram.g.h"
#include "OutsideEntry.g.h"
#include "OutsideCandidate.g.h"
#include "OutsideControl.g.h"

#include "../inc/OutsideControlService.h"

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    struct OutsideReasonBlock : OutsideReasonBlockT<OutsideReasonBlock>
    {
        explicit OutsideReasonBlock(const ::OutsideGate::Block& block);

        Model::OutsideBlockKind Kind() const noexcept { return _kind; }
        uint32_t Number() const noexcept { return _number; }
        Windows::Foundation::Collections::IVectorView<Model::OutsideSpan> Spans() const { return _spans; }

    private:
        Model::OutsideBlockKind _kind;
        uint32_t _number;
        Windows::Foundation::Collections::IVectorView<Model::OutsideSpan> _spans{ nullptr };
    };

    struct OutsideReason : OutsideReasonT<OutsideReason>
    {
        explicit OutsideReason(const ::OutsideGate::Reason& reason);

        Windows::Foundation::Collections::IVectorView<Model::OutsideReasonBlock> Blocks() const { return _blocks; }
        uint32_t Pictures() const noexcept { return _reason.pictures; }
        uint32_t Hidden() const noexcept { return _reason.hidden; }
        uint32_t Misnamed() const noexcept { return _reason.misnamed; }
        bool Cut() const noexcept { return _reason.cut; }
        hstring Plain() const { return hstring{ ::OutsideGate::PlainReason(_reason) }; }

    private:
        ::OutsideGate::Reason _reason;
        Windows::Foundation::Collections::IVectorView<Model::OutsideReasonBlock> _blocks{ nullptr };
    };

    struct OutsideClient : OutsideClientT<OutsideClient>
    {
        explicit OutsideClient(::OutsideGate::Client client) :
            Data{ std::move(client) } {}

        Model::OutsideHost Host() const noexcept { return static_cast<Model::OutsideHost>(Data.host); }
        bool IsOwnProgram() const noexcept { return Data.IsOwnProgram(); }
        hstring Path() const { return hstring{ Data.path }; }
        hstring Publisher() const { return hstring{ Data.publisher }; }
        hstring Product() const { return hstring{ Data.product }; }
        hstring LooksLike() const { return hstring{ Data.looksLike }; }
        hstring Ancestry() const { return hstring{ Data.ancestry }; }
        uint32_t ProcessId() const noexcept { return Data.pid; }

        const ::OutsideGate::Client Data;
    };

    struct OutsideRequest : OutsideRequestT<OutsideRequest>
    {
        OutsideRequest() = default;
        explicit OutsideRequest(::OutsideGate::Request request) :
            Data{ std::move(request) } {}

#define OUTSIDE_TEXT(name, field)                       \
    hstring name() const { return hstring{ Data.field }; } \
    void name(const hstring& value) { Data.field = value; }
        OUTSIDE_TEXT(Op, op)
        OUTSIDE_TEXT(Target, target)
        OUTSIDE_TEXT(Text, text)
        OUTSIDE_TEXT(Action, action)
        OUTSIDE_TEXT(ActionName, actionName)
        OUTSIDE_TEXT(Ends, ends)
        OUTSIDE_TEXT(Closing, closing)
        OUTSIDE_TEXT(Needle, needle)
        OUTSIDE_TEXT(Session, session)
        OUTSIDE_TEXT(ReasonText, reason)
#undef OUTSIDE_TEXT
        Model::OutsideKind Kind() const noexcept { return static_cast<Model::OutsideKind>(Data.kind); }
        void Kind(Model::OutsideKind value) noexcept { Data.kind = static_cast<::OutsideGate::Kind>(value); }
        bool AlsoTypes() const noexcept { return Data.alsoTypes; }
        void AlsoTypes(bool value) noexcept { Data.alsoTypes = value; }
        bool AlsoFront() const noexcept { return Data.alsoFront; }
        void AlsoFront(bool value) noexcept { Data.alsoFront = value; }
        bool Closes() const noexcept { return Data.closes; }
        void Closes(bool value) noexcept { Data.closes = value; }
        bool AskedAgain() const noexcept { return Data.askedAgain; }
        void AskedAgain(bool value) noexcept { Data.askedAgain = value; }
        uint64_t Pane() const noexcept { return Data.pane; }
        void Pane(uint64_t value) noexcept { Data.pane = value; }
        bool InFront() const noexcept { return Data.inFront; }
        void InFront(bool value) noexcept { Data.inFront = value; }
        bool TabInFront() const noexcept { return Data.tabInFront; }
        void TabInFront(bool value) noexcept { Data.tabInFront = value; }
        bool TooLong() const noexcept { return Data.tooLong; }
        void TooLong(bool value) noexcept { Data.tooLong = value; }
        int32_t Lines() const noexcept { return Data.lines; }
        void Lines(int32_t value) noexcept { Data.lines = value; }
        uint64_t Tab() const noexcept { return Data.tab; }
        void Tab(uint64_t value) noexcept { Data.tab = value; }
        hstring TabTitle() const { return hstring{ Data.tabTitle }; }
        // A program chooses its tab's title too.
        Model::OutsideTitle Title() const;
        void TabTitle(const hstring& value) { Data.tabTitle = ::OutsideGate::CleanLine(value, ::OutsideGate::MaxTitleChars); }
        bool ReasonCut() const noexcept { return Data.reasonCut; }
        void ReasonCut(bool value) noexcept { Data.reasonCut = value; }
        hstring Caller() const { return hstring{ ::OutsideGate::CleanLine(Data.caller, ::OutsideGate::MaxCallerChars) }; }
        void Caller(const hstring& value) { Data.caller = value; }
        bool CanKeepKey() const noexcept { return Data.canKeepKey; }
        void CanKeepKey(bool value) noexcept { Data.canKeepKey = value; }
        Model::OutsideOrigin Origin() const;
        void Origin(const Model::OutsideOrigin& value);
        hstring FailsWith() const { return winrt::to_hstring(Data.failsWith); }
        void FailsWith(const hstring& value) { Data.failsWith = winrt::to_string(value); }
        void SetKey(const hstring& value) { Data.key = winrt::to_string(value); }

        Windows::Foundation::Collections::IVectorView<Model::OutsideTypedRun> Typed() const;
        Model::OutsideReason Reason() const;

        ::OutsideGate::Request Data;
    };

    struct OutsideTicket : OutsideTicketT<OutsideTicket>
    {
        OutsideTicket(std::shared_ptr<::OutsideGate::Service> service, std::shared_ptr<::OutsideGate::Ticket> ticket);

        uint64_t Event() const noexcept { return reinterpret_cast<uint64_t>(_ticket->Event()); }
        bool IsDecided() const noexcept { return _ticket->IsDecided(); }
        bool Allowed() const noexcept;
        Model::OutsideOutcome Outcome() const noexcept;
        uint64_t Ask() const noexcept;
        int64_t At() const noexcept;
        hstring Error() const;
        hstring Message() const;
        hstring TakeKey();
        void HangUp();
        void Completed(bool ok, const hstring& result);

    private:
        std::shared_ptr<::OutsideGate::Service> _service;
        std::shared_ptr<::OutsideGate::Ticket> _ticket;
        std::atomic<bool> _keyTaken{ false };
    };

    struct OutsideAsk : OutsideAskT<OutsideAsk>
    {
        OutsideAsk(const ::OutsideGate::Ask& ask, bool otherProcess);

        uint64_t Id() const noexcept { return _id; }
        int64_t When() const noexcept { return _when; }
        Model::OutsideClient Client() const { return _client; }
        Model::OutsideRequest Request() const { return _request; }
        int64_t RestsUntil() const noexcept { return _restsUntil; }
        bool OtherProcess() const noexcept { return _otherProcess; }

    private:
        uint64_t _id;
        int64_t _when;
        int64_t _restsUntil;
        bool _otherProcess;
        Model::OutsideClient _client{ nullptr };
        Model::OutsideRequest _request{ nullptr };
    };

    struct OutsideQuestion : OutsideQuestionT<OutsideQuestion>
    {
        explicit OutsideQuestion(::OutsideGate::Question question);

        uint64_t Id() const noexcept { return _question.id; }
        uint32_t Revision() const noexcept { return _question.revision; }
        int64_t RestsUntil() const noexcept { return _question.RestsUntil(); }
        int64_t Deadline() const noexcept { return _question.deadline; }
        hstring Name() const { return hstring{ _question.shown }; }
        hstring SentWith() const { return _question.shown == _question.name ? hstring{} : hstring{ _question.name }; }
        Model::OutsideOutcome EndedBy() const noexcept { return static_cast<Model::OutsideOutcome>(_question.ended); }
        Model::OutsideClient Client() const { return _asks.GetAt(0).Client(); }
        bool HasKey() const noexcept { return _question.keyed != 0; }
        bool CanKeepKey() const noexcept { return _question.CanKeepKey(); }
        bool SeveralProcesses() const noexcept { return _question.SeveralProcesses(); }
        bool CoversEnter() const noexcept;
        bool IsTest() const noexcept { return _question.asks.front().request.test; }
        Windows::Foundation::Collections::IVectorView<Model::OutsideAsk> Asks() const { return _asks; }
        bool Offers(Model::OutsideAnswer answer) const noexcept { return _question.Offers(static_cast<::OutsideGate::Answer>(answer)); }

    private:
        ::OutsideGate::Question _question;
        Windows::Foundation::Collections::IVectorView<Model::OutsideAsk> _asks{ nullptr };
    };

    struct OutsideProgram : OutsideProgramT<OutsideProgram>
    {
        explicit OutsideProgram(::OutsideGate::Program program) :
            _program{ std::move(program) } {}

        uint64_t Id() const noexcept { return _program.id; }
        Model::OutsideTie Tie() const noexcept { return static_cast<Model::OutsideTie>(_program.tie); }
        Model::OutsideHost Host() const noexcept { return static_cast<Model::OutsideHost>(_program.host); }
        hstring Name() const { return hstring{ _program.name }; }
        hstring Path() const { return hstring{ _program.path }; }
        hstring Publisher() const { return hstring{ _program.publisher }; }
        bool IsBlocked() const noexcept { return _program.IsBlocked(); }
        bool IsTemporary() const noexcept { return _program.temporary; }
        int64_t Until() const noexcept { return _program.until; }
        int64_t Since() const noexcept { return _program.since; }
        int64_t LastRequest() const noexcept { return _program.lastRequest; }
        uint64_t Requests() const noexcept { return _program.requests; }
        Windows::Foundation::Collections::IVectorView<Model::OutsideGrant> Grants() const;
        Model::OutsideRule RuleFor(Model::OutsideKind kind) const;

    private:
        ::OutsideGate::Program _program;
    };

    struct OutsideEntry : OutsideEntryT<OutsideEntry>
    {
        explicit OutsideEntry(const ::OutsideGate::Entry& entry);

        uint64_t Id() const noexcept { return _entry.id; }
        int64_t When() const noexcept { return _entry.when; }
        hstring Name() const { return hstring{ _entry.name }; }
        hstring SentWith() const { return hstring{ _entry.sentWith }; }
        uint64_t Ask() const noexcept { return _entry.decision.ask; }
        Model::OutsideClient Client() const { return _client; }
        Model::OutsideRequest Request() const { return _request; }
        Model::OutsideOutcome Outcome() const noexcept { return static_cast<Model::OutsideOutcome>(_entry.decision.outcome); }
        int64_t At() const noexcept { return _entry.decision.at; }
        int64_t WaitedMilliseconds() const noexcept { return _entry.waited; }
        uint64_t Program() const noexcept { return _entry.decision.program; }
        bool Ok() const noexcept { return _entry.ok; }
        hstring Result() const { return hstring{ _entry.result }; }
        bool CanAllowNextTime() const noexcept { return !_entry.same.empty(); }
        bool AllowedNextTime() const noexcept { return _entry.nextTime; }

    private:
        ::OutsideGate::Entry _entry;
        Model::OutsideClient _client{ nullptr };
        Model::OutsideRequest _request{ nullptr };
    };

    struct OutsideCandidate : OutsideCandidateT<OutsideCandidate>
    {
        explicit OutsideCandidate(const ::OutsideGate::Candidate& candidate);

        uint64_t Id() const noexcept { return _candidate.id; }
        hstring Name() const { return hstring{ _candidate.name }; }
        Model::OutsideClient Client() const { return _client; }
        int64_t LastRequest() const noexcept { return _candidate.last; }
        uint32_t Requests() const noexcept { return _candidate.requests; }
        bool CanKeep() const noexcept { return _candidate.canKeep; }
        bool Ticked() const noexcept { return _candidate.ticked; }
        Model::OutsideKeeps Key() const noexcept { return static_cast<Model::OutsideKeeps>(_candidate.key); }
        bool Did(Model::OutsideKind kind) const;
        Windows::Foundation::Collections::IVectorView<hstring> Actions() const;

    private:
        ::OutsideGate::Candidate _candidate;
        Model::OutsideClient _client{ nullptr };
    };

    struct OutsideControl : OutsideControlT<OutsideControl>
    {
        static Model::OutsideControl SharedInstance();

        explicit OutsideControl(const std::filesystem::path& folder);

        winrt::event_token Changed(const Windows::Foundation::TypedEventHandler<Model::OutsideControl, Model::OutsideChange>& handler) { return _changed.add(handler); }
        void Changed(const winrt::event_token& token) noexcept { _changed.remove(token); }
        int64_t Now() const { return _service->Now(); }

        Model::OutsideClient Identify(uint64_t process, uint32_t processId, uint64_t connectedAt, const hstring& ancestry);
        Model::OutsideTicket SubmitEarly(const Model::OutsideClient& client, const Model::OutsideRequest& request);
        Model::OutsideTicket Submit(const Model::OutsideClient& client, const Model::OutsideRequest& request);
        void Refused(const Model::OutsideClient& client, const Model::OutsideRequest& request, Model::OutsideOutcome outcome, const hstring& result);
        int64_t Tick();
        void TabClosed(uint64_t tab);
        void Flush();

        Windows::Foundation::Collections::IVectorView<Model::OutsideQuestion> Questions();
        Model::OutsideQuestion Over();
        void CloseOver(uint64_t question);
        bool Shown(uint64_t question, uint32_t revision);
        Model::OutsideAnswered GiveAnswer(uint64_t question, uint32_t revision, Model::OutsideAnswer answer);
        bool LeaveOut(uint64_t question, uint64_t ask);
        bool CanTakeBack(uint64_t undo);
        bool TakeBack(uint64_t undo);
        Model::OutsideTicket AskTest(uint64_t tab, const hstring& session, const hstring& tabTitle, const hstring& text, const hstring& reason, const hstring& where);

        hstring Share();
        void Fulfil(const hstring& wish);
        void Show(const hstring& shared);
        void Wishes(const Model::OutsideWishHandler& handler);

        int64_t AllowAllUntil();
        void AllowAll(uint32_t minutes);
        void StopAllowAll();

        uint32_t SaveError();
        Model::OutsideRule RuleFor(Model::OutsideKind kind);
        void SetRule(Model::OutsideKind kind, Model::OutsideRule rule);
        uint32_t NoAnswerSeconds();
        void NoAnswerSeconds(uint32_t value);
        Model::OutsideBehind Behind();
        void Behind(Model::OutsideBehind value);
        hstring BrokenFile();

        Windows::Foundation::Collections::IVectorView<Model::OutsideProgram> Programs();
        bool SetProgramRule(uint64_t program, Model::OutsideKind kind, Model::OutsideRule rule);
        bool Forget(uint64_t program);
        uint64_t AddProgram(const hstring& path);
        hstring AddKey(const hstring& name);

        Windows::Foundation::Collections::IVectorView<Model::OutsideEntry> Activity();
        Model::OutsideEntry EntryOf(uint64_t ask);
        uint32_t Unseen();
        uint32_t Missed();
        void MarkSeen();
        Windows::Foundation::Collections::IVectorView<Model::OutsideEntry> RefusedWhileAway();
        void ForgetRefusedWhileAway();
        bool AllowNextTime(uint64_t entry, bool allow);
        uint64_t AllowLike(uint64_t entry);
        uint64_t BlockLike(uint64_t entry);
        void ExpectFocus();
        bool WaitsForFront();
        void NowInFront(uint64_t pane, uint64_t tab);

        bool WantsFirstStart();
        void OfferFirstStart(const Windows::Foundation::Collections::IVectorView<Model::OutsideUsedBefore>& before);
        Windows::Foundation::Collections::IVectorView<Model::OutsideCandidate> FirstStart();
        void AnswerFirstStart(const Windows::Foundation::Collections::IVectorView<uint64_t>& keep);

    private:
        void _raise(uint32_t changes);
        void _wish(const ::OutsideGate::Wish& wish) const;

        // Not til::typed_event: this is raised on the pipe's threads while
        // windows come and go on theirs.
        winrt::event<Windows::Foundation::TypedEventHandler<Model::OutsideControl, Model::OutsideChange>> _changed;
        std::shared_ptr<::OutsideGate::Service> _service;
        // Only in the process of the Settings, and set before anything else.
        Model::OutsideWishHandler _wishes{ nullptr };
    };
}

namespace winrt::Microsoft::Terminal::Settings::Model::factory_implementation
{
    BASIC_FACTORY(OutsideRequest);
    BASIC_FACTORY(OutsideControl);
}
