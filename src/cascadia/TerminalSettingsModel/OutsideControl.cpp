// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "OutsideControl.h"
#include "FileUtils.h"

#include "OutsideReasonBlock.g.cpp"
#include "OutsideReason.g.cpp"
#include "OutsideClient.g.cpp"
#include "OutsideRequest.g.cpp"
#include "OutsideTicket.g.cpp"
#include "OutsideAsk.g.cpp"
#include "OutsideQuestion.g.cpp"
#include "OutsideProgram.g.cpp"
#include "OutsideEntry.g.cpp"
#include "OutsideCandidate.g.cpp"
#include "OutsideControl.g.cpp"

using namespace winrt::Windows::Foundation::Collections;

namespace winrt::Microsoft::Terminal::Settings::Model::implementation
{
    namespace Gate = ::OutsideGate;

    // The two lists of names are one list in two languages.
    static_assert(static_cast<int>(OutsideKind::Front) == static_cast<int>(Gate::Kind::Front));
    static_assert(static_cast<int>(OutsideRule::Block) == static_cast<int>(Gate::Rule::Block));
    static_assert(static_cast<int>(OutsideHost::Unknown) == static_cast<int>(Gate::Host::Unknown));
    static_assert(static_cast<int>(OutsideTie::HostInTab) == static_cast<int>(Gate::Tie::HostInTab));
    static_assert(static_cast<int>(OutsideBehind::Nothing) == static_cast<int>(Gate::Behind::Nothing));
    static_assert(static_cast<int>(OutsideAnswer::Block) == static_cast<int>(Gate::Answer::Block));
    static_assert(static_cast<int>(OutsideOutcome::EnterFollowed) == static_cast<int>(Gate::Outcome::EnterFollowed));
    static_assert(static_cast<int>(OutsideOutcome::LinkFollowed) == static_cast<int>(Gate::Outcome::LinkFollowed));
    static_assert(static_cast<int>(OutsideOutcome::AlreadyInFront) == static_cast<int>(Gate::Outcome::AlreadyInFront));
    static_assert(static_cast<int>(OutsideOriginBy::Program) == static_cast<int>(Gate::OriginBy::Program));
    static_assert(static_cast<int>(OutsideKeeps::Cannot) == static_cast<int>(Gate::Keeps::Cannot));
    static_assert(static_cast<int>(OutsideOutcome::NotAsked) == static_cast<int>(Gate::Outcome::NotAsked));
    static_assert(static_cast<int>(OutsideBlockKind::Code) == static_cast<int>(Gate::BlockKind::Code));
    static_assert(static_cast<int>(OutsideSpanRole::AddressHost) == static_cast<int>(Gate::SpanRole::AddressHost));
    static_assert(static_cast<uint32_t>(OutsideChange::FirstStart) == static_cast<uint32_t>(Gate::ChangedFirstStart));
    static_assert(static_cast<uint32_t>(OutsideChange::Undo) == static_cast<uint32_t>(Gate::ChangedUndo));

    // A number from another DLL that is no kind is not an index either.
    static Gate::Kind _kind(OutsideKind kind)
    {
        const auto value = static_cast<int32_t>(kind);
        if (value < 0 || value >= static_cast<int32_t>(Gate::KindCount))
        {
            throw winrt::hresult_invalid_argument{};
        }
        return static_cast<Gate::Kind>(value);
    }

    template<typename D, typename T, typename Items>
    static IVectorView<T> _views(const Items& items)
    {
        std::vector<T> out;
        out.reserve(items.size());
        for (const auto& item : items)
        {
            out.push_back(winrt::make<D>(item));
        }
        return winrt::single_threaded_vector<T>(std::move(out)).GetView();
    }

    OutsideReasonBlock::OutsideReasonBlock(const Gate::Block& block) :
        _kind{ static_cast<Model::OutsideBlockKind>(block.kind) },
        _number{ block.number }
    {
        std::vector<Model::OutsideSpan> spans;
        for (const auto& span : block.spans)
        {
            spans.push_back({ hstring{ span.text }, span.bold, span.italic, span.code, static_cast<Model::OutsideSpanRole>(span.role) });
        }
        _spans = winrt::single_threaded_vector(std::move(spans)).GetView();
    }

    OutsideReason::OutsideReason(const Gate::Reason& reason) :
        _reason{ reason },
        _blocks{ _views<OutsideReasonBlock, Model::OutsideReasonBlock>(reason.blocks) }
    {
    }

    IVectorView<Model::OutsideTypedRun> OutsideRequest::Typed() const
    {
        std::vector<Model::OutsideTypedRun> runs;
        for (const auto& run : Gate::DescribeTyped(Data.text))
        {
            runs.push_back({ hstring{ run.text }, run.named });
        }
        return winrt::single_threaded_vector(std::move(runs)).GetView();
    }

    Model::OutsideReason OutsideRequest::Reason() const
    {
        return winrt::make<OutsideReason>(Gate::ReadReason(Data.reason, Data.reasonCut));
    }

    Model::OutsideTitle OutsideRequest::Title() const
    {
        const auto parts = Gate::SplitTitle(Data.tabTitle);
        return { hstring{ parts.path }, hstring{ parts.separator }, hstring{ parts.name }, hstring{ parts.mark } };
    }

    Model::OutsideOrigin OutsideRequest::Origin() const
    {
        const auto& origin = Data.origin;
        return { static_cast<Model::OutsideOriginBy>(origin.by), hstring{ origin.app }, hstring{ origin.name }, hstring{ origin.where }, hstring{ origin.folder }, hstring{ origin.session }, hstring{ origin.url } };
    }

    void OutsideRequest::Origin(const Model::OutsideOrigin& value)
    {
        Gate::Origin raw;
        raw.by = value.By >= Model::OutsideOriginBy::None && value.By <= Model::OutsideOriginBy::Program ? static_cast<Gate::OriginBy>(value.By) : Gate::OriginBy::None;
        raw.app = value.App;
        raw.name = value.Name;
        raw.where = value.Where;
        raw.folder = value.Folder;
        raw.session = value.Session;
        raw.url = value.Url;
        Data.origin = Gate::CleanOrigin(raw);
    }

    OutsideTicket::OutsideTicket(std::shared_ptr<Gate::Service> service, std::shared_ptr<Gate::Ticket> ticket) :
        _service{ std::move(service) },
        _ticket{ std::move(ticket) }
    {
    }

    // Undecided is not allowed, and says nothing else either: the pipe's thread
    // may be writing the rest right now.
    bool OutsideTicket::Allowed() const noexcept
    {
        return IsDecided() && _ticket->Result().verdict == Gate::Verdict::Allowed;
    }

    Model::OutsideOutcome OutsideTicket::Outcome() const noexcept
    {
        return IsDecided() ? static_cast<Model::OutsideOutcome>(_ticket->Result().outcome) : Model::OutsideOutcome::NotAsked;
    }

    uint64_t OutsideTicket::Ask() const noexcept
    {
        return IsDecided() ? _ticket->Result().ask : 0;
    }

    int64_t OutsideTicket::At() const noexcept
    {
        return IsDecided() ? _ticket->Result().at : 0;
    }

    hstring OutsideTicket::Error() const
    {
        return IsDecided() && !Allowed() ? winrt::to_hstring(Gate::Service::ReplyTo(*_ticket).error) : hstring{};
    }

    hstring OutsideTicket::Message() const
    {
        return IsDecided() && !Allowed() ? winrt::to_hstring(Gate::Service::ReplyTo(*_ticket).message) : hstring{};
    }

    hstring OutsideTicket::TakeKey()
    {
        return Allowed() && !_keyTaken.exchange(true) ? winrt::to_hstring(_ticket->Result().key) : hstring{};
    }

    void OutsideTicket::HangUp()
    {
        _service->HangUp(_ticket);
    }

    void OutsideTicket::Completed(bool ok, const hstring& result)
    {
        if (IsDecided())
        {
            _service->Completed(*_ticket, ok, std::wstring{ result });
        }
    }

    // What a window gets to see of a request has no key in it.
    static Model::OutsideRequest _shown(Gate::Request request)
    {
        request.key.clear();
        return winrt::make<OutsideRequest>(std::move(request));
    }

    OutsideAsk::OutsideAsk(const Gate::Ask& ask, bool otherProcess) :
        _id{ ask.id },
        _when{ ask.at },
        _restsUntil{ ask.RestsUntil() },
        _otherProcess{ otherProcess },
        _client{ winrt::make<OutsideClient>(ask.client) },
        _request{ _shown(ask.request) }
    {
    }

    OutsideQuestion::OutsideQuestion(Gate::Question question) :
        _question{ std::move(question) }
    {
        std::vector<Model::OutsideAsk> asks;
        for (const auto& ask : _question.asks)
        {
            asks.push_back(winrt::make<OutsideAsk>(ask, !_question.IsProven() && _question.IsFromAnother(ask)));
        }
        _asks = winrt::single_threaded_vector(std::move(asks)).GetView();
    }

    bool OutsideQuestion::CoversEnter() const noexcept
    {
        return std::any_of(_question.asks.begin(), _question.asks.end(), [](const Gate::Ask& ask) {
            return Gate::Gate::CoversEnter(ask.request);
        });
    }

    IVectorView<Model::OutsideGrant> OutsideProgram::Grants() const
    {
        std::vector<Model::OutsideGrant> grants;
        for (const auto& grant : _program.grants)
        {
            grants.push_back({ static_cast<Model::OutsideKind>(grant.kind), hstring{ grant.action }, hstring{ grant.actionName }, grant.tab, hstring{ grant.tabTitle } });
        }
        return winrt::single_threaded_vector(std::move(grants)).GetView();
    }

    Model::OutsideRule OutsideProgram::RuleFor(Model::OutsideKind kind) const
    {
        return static_cast<Model::OutsideRule>(_program.kinds[Gate::Gate::Index(_kind(kind))]);
    }

    OutsideEntry::OutsideEntry(const Gate::Entry& entry) :
        _entry{ entry },
        _client{ winrt::make<OutsideClient>(entry.client) },
        _request{ _shown(entry.request) }
    {
    }

    OutsideCandidate::OutsideCandidate(const Gate::Candidate& candidate) :
        _candidate{ candidate },
        _client{ winrt::make<OutsideClient>(candidate.client) }
    {
    }

    bool OutsideCandidate::Did(Model::OutsideKind kind) const
    {
        return _candidate.kinds[Gate::Gate::Index(_kind(kind))] || (kind == Model::OutsideKind::Act && !_candidate.actions.empty());
    }

    IVectorView<hstring> OutsideCandidate::Actions() const
    {
        std::vector<hstring> names;
        for (const auto& action : _candidate.actions)
        {
            names.emplace_back(action.second);
        }
        return winrt::single_threaded_vector(std::move(names)).GetView();
    }

    // Never destroyed, like the threads that may still be in it when this DLL
    // goes. WindowEmperor calls Flush when the pipe stops.
    Model::OutsideControl OutsideControl::SharedInstance()
    {
        static void* const instance = winrt::detach_abi(winrt::make<OutsideControl>(GetBaseSettingsPath()));
        Model::OutsideControl out{ nullptr };
        winrt::copy_from_abi(out, instance);
        return out;
    }

    OutsideControl::OutsideControl(const std::filesystem::path& folder) :
        _service{ std::make_shared<Gate::Service>(folder / L"outside-control.json", [this](uint32_t changes) { _raise(changes); }) }
    {
    }

    void OutsideControl::_raise(uint32_t changes)
    try
    {
        _changed(*this, static_cast<Model::OutsideChange>(changes));
    }
    CATCH_LOG()

    Model::OutsideClient OutsideControl::Identify(uint64_t process, uint32_t processId, uint64_t connectedAt, const hstring& ancestry)
    {
        return winrt::make<OutsideClient>(_service->Identify(reinterpret_cast<HANDLE>(process), processId, connectedAt, ancestry));
    }

    Model::OutsideTicket OutsideControl::SubmitEarly(const Model::OutsideClient& client, const Model::OutsideRequest& request)
    {
        auto data = winrt::get_self<OutsideRequest>(request)->Data;
        data.test = false;
        auto ticket = _service->SubmitEarly(winrt::get_self<OutsideClient>(client)->Data, data);
        return ticket ? winrt::make<OutsideTicket>(_service, std::move(ticket)) : nullptr;
    }

    Model::OutsideTicket OutsideControl::Submit(const Model::OutsideClient& client, const Model::OutsideRequest& request)
    {
        auto data = winrt::get_self<OutsideRequest>(request)->Data;
        data.test = false;
        return winrt::make<OutsideTicket>(_service, _service->Submit(winrt::get_self<OutsideClient>(client)->Data, std::move(data)));
    }

    void OutsideControl::Refused(const Model::OutsideClient& client, const Model::OutsideRequest& request, Model::OutsideOutcome outcome, const hstring& result)
    {
        _service->Refused(winrt::get_self<OutsideClient>(client)->Data, winrt::get_self<OutsideRequest>(request)->Data, static_cast<Gate::Outcome>(outcome), std::wstring{ result });
    }

    int64_t OutsideControl::Tick()
    {
        return _service->Tick();
    }

    void OutsideControl::TabClosed(uint64_t tab)
    {
        _service->TabClosed(tab);
    }

    void OutsideControl::Flush()
    {
        _service->Flush();
    }

    IVectorView<Model::OutsideQuestion> OutsideControl::Questions()
    {
        const auto questions = _service->Look([](const Gate::Gate& gate) { return gate.Questions(); });
        return _views<OutsideQuestion, Model::OutsideQuestion>(questions);
    }

    Model::OutsideQuestion OutsideControl::Over()
    {
        auto over = _service->Look([](const Gate::Gate& gate) { return gate.Over(); });
        return over ? winrt::make<OutsideQuestion>(std::move(*over)) : nullptr;
    }

    void OutsideControl::CloseOver(uint64_t question)
    {
        _service->CloseOver(question);
    }

    bool OutsideControl::Shown(uint64_t question, uint32_t revision)
    {
        return _service->Shown(question, revision);
    }

    Model::OutsideAnswered OutsideControl::GiveAnswer(uint64_t question, uint32_t revision, Model::OutsideAnswer answer)
    {
        if (answer < Model::OutsideAnswer::AllowOnce || answer > Model::OutsideAnswer::Block)
        {
            throw winrt::hresult_invalid_argument{};
        }
        const auto given = _service->Give(question, revision, static_cast<Gate::Answer>(answer));
        return { given.done, given.requests, given.program, given.keyGiven, given.until, given.undo };
    }

    bool OutsideControl::LeaveOut(uint64_t question, uint64_t ask)
    {
        return _service->LeaveOut(question, ask);
    }

    bool OutsideControl::CanTakeBack(uint64_t undo)
    {
        return _service->CanTakeBack(undo);
    }

    bool OutsideControl::TakeBack(uint64_t undo)
    {
        return _service->TakeBack(undo);
    }

    Model::OutsideTicket OutsideControl::AskTest(uint64_t tab, const hstring& session, const hstring& tabTitle, const hstring& text, const hstring& reason, const hstring& where)
    {
        Gate::Request request;
        request.kind = Gate::Kind::Type;
        request.op = L"send-input";
        request.text = text;
        request.session = session;
        request.tab = tab;
        request.tabTitle = Gate::CleanLine(tabTitle, Gate::MaxTitleChars);
        request.reason = reason;
        request.caller = L"Mullion";
        request.origin.by = Gate::OriginBy::Person;
        request.origin.where = where;
        request.origin = Gate::CleanOrigin(request.origin);
        request.test = true;
        return winrt::make<OutsideTicket>(_service, _service->Submit(_service->IdentifyThis(), std::move(request)));
    }

    int64_t OutsideControl::AllowAllUntil()
    {
        return _service->Look([](const Gate::Gate& gate) { return gate.AllowAllUntil(); });
    }

    void OutsideControl::AllowAll(uint32_t minutes)
    {
        _service->AllowAll(minutes);
        _wish({ .what = Gate::Wish::What::AllowAll, .minutes = minutes });
    }

    void OutsideControl::StopAllowAll()
    {
        _service->StopAllowAll();
        _wish({ .what = Gate::Wish::What::StopAllowAll });
    }

    hstring OutsideControl::Share()
    {
        return winrt::to_hstring(Gate::WriteShared(_service->Share()));
    }

    void OutsideControl::Fulfil(const hstring& wish)
    {
        if (const auto read = Gate::ReadWish(winrt::to_string(wish)))
        {
            _service->Fulfil(*read);
        }
    }

    void OutsideControl::Show(const hstring& shared)
    {
        if (auto read = Gate::ReadShared(winrt::to_string(shared)))
        {
            _service->Show(std::move(*read));
        }
    }

    void OutsideControl::Wishes(const Model::OutsideWishHandler& handler)
    {
        _wishes = handler;
    }

    void OutsideControl::_wish(const Gate::Wish& wish) const
    {
        if (_wishes)
        {
            _wishes(winrt::to_hstring(Gate::WriteWish(wish)));
        }
    }

    uint32_t OutsideControl::SaveError()
    {
        return _service->SaveError();
    }

    Model::OutsideRule OutsideControl::RuleFor(Model::OutsideKind kind)
    {
        const auto index = Gate::Gate::Index(_kind(kind));
        return _service->Look([&](const Gate::Gate& gate) { return static_cast<Model::OutsideRule>(gate.GetSettings().kinds[index]); });
    }

    void OutsideControl::SetRule(Model::OutsideKind kind, Model::OutsideRule rule)
    {
        if (rule <= Model::OutsideRule::Unset || rule > Model::OutsideRule::Block)
        {
            throw winrt::hresult_invalid_argument{};
        }
        _service->SetKind(_kind(kind), static_cast<Gate::Rule>(rule));
    }

    uint32_t OutsideControl::NoAnswerSeconds()
    {
        return _service->Look([](const Gate::Gate& gate) { return gate.GetSettings().noAnswerSeconds; });
    }

    void OutsideControl::NoAnswerSeconds(uint32_t value)
    {
        _service->SetNoAnswerSeconds(value);
    }

    Model::OutsideBehind OutsideControl::Behind()
    {
        return _service->Look([](const Gate::Gate& gate) { return static_cast<Model::OutsideBehind>(gate.GetSettings().behind); });
    }

    void OutsideControl::Behind(Model::OutsideBehind value)
    {
        if (value < Model::OutsideBehind::Flash || value > Model::OutsideBehind::Nothing)
        {
            throw winrt::hresult_invalid_argument{};
        }
        _service->SetBehind(static_cast<Gate::Behind>(value));
    }

    hstring OutsideControl::BrokenFile()
    {
        return hstring{ _service->BrokenFile().native() };
    }

    IVectorView<Model::OutsideProgram> OutsideControl::Programs()
    {
        const auto programs = _service->Look([](const Gate::Gate& gate) { return gate.Programs(); });
        return _views<OutsideProgram, Model::OutsideProgram>(programs);
    }

    bool OutsideControl::SetProgramRule(uint64_t program, Model::OutsideKind kind, Model::OutsideRule rule)
    {
        if (rule < Model::OutsideRule::Unset || rule > Model::OutsideRule::Block)
        {
            throw winrt::hresult_invalid_argument{};
        }
        const auto like = _service->Look([&](const Gate::Gate& gate) { return gate.TemporaryLike(program); });
        const auto done = _service->SetProgramKind(program, _kind(kind), static_cast<Gate::Rule>(rule));
        if (done && std::find(like.begin(), like.end(), program) != like.end())
        {
            _wish({ .what = Gate::Wish::What::SetRule, .program = program, .kind = _kind(kind), .rule = static_cast<Gate::Rule>(rule) });
        }
        return done;
    }

    bool OutsideControl::Forget(uint64_t program)
    {
        const auto like = _service->Look([&](const Gate::Gate& gate) { return gate.TemporaryLike(program); });
        const auto done = _service->Forget(program);
        for (const auto temporary : like)
        {
            _wish({ .what = Gate::Wish::What::Forget, .program = temporary });
        }
        return done;
    }

    uint64_t OutsideControl::AddProgram(const hstring& path)
    {
        return _service->AddProgram(std::wstring{ path });
    }

    hstring OutsideControl::AddKey(const hstring& name)
    {
        uint64_t program = 0;
        return winrt::to_hstring(Gate::KeyFrom(_service->AddKey(name, program), Gate::ThisIssuer()));
    }

    IVectorView<Model::OutsideEntry> OutsideControl::Activity()
    {
        const auto entries = _service->Look([](const Gate::Gate& gate) { return gate.Activity(); });
        return _views<OutsideEntry, Model::OutsideEntry>(entries);
    }

    uint32_t OutsideControl::Unseen()
    {
        return static_cast<uint32_t>(_service->Look([](const Gate::Gate& gate) { return gate.Unseen(); }));
    }

    uint32_t OutsideControl::Missed()
    {
        return static_cast<uint32_t>(_service->Look([](const Gate::Gate& gate) { return gate.Missed(); }));
    }

    Model::OutsideEntry OutsideControl::EntryOf(uint64_t ask)
    {
        const auto entry = _service->Look([&](const Gate::Gate& gate) -> std::optional<Gate::Entry> {
            const auto& entries = gate.Activity();
            const auto found = std::find_if(entries.begin(), entries.end(), [&](const Gate::Entry& one) { return ask != 0 && one.decision.ask == ask; });
            return found == entries.end() ? std::nullopt : std::optional{ *found };
        });
        return entry ? winrt::make<OutsideEntry>(*entry) : nullptr;
    }

    void OutsideControl::MarkSeen()
    {
        _service->MarkSeen();
    }

    IVectorView<Model::OutsideEntry> OutsideControl::RefusedWhileAway()
    {
        const auto entries = _service->Look([](const Gate::Gate& gate) {
            std::vector<Gate::Entry> out;
            for (const auto entry : gate.RefusedWhileAway())
            {
                out.push_back(*entry);
            }
            return out;
        });
        return _views<OutsideEntry, Model::OutsideEntry>(entries);
    }

    void OutsideControl::ForgetRefusedWhileAway()
    {
        _service->ForgetRefusedWhileAway();
    }

    bool OutsideControl::AllowNextTime(uint64_t entry, bool allow)
    {
        return _service->AllowNextTime(entry, allow);
    }

    uint64_t OutsideControl::AllowLike(uint64_t entry)
    {
        return _service->AllowLike(entry);
    }

    uint64_t OutsideControl::BlockLike(uint64_t entry)
    {
        return _service->BlockLike(entry);
    }

    void OutsideControl::ExpectFocus()
    {
        _service->ExpectFocus();
    }

    bool OutsideControl::WaitsForFront()
    {
        return _service->WaitsForFront();
    }

    void OutsideControl::NowInFront(uint64_t pane, uint64_t tab)
    {
        _service->NowInFront(pane, tab);
    }

    bool OutsideControl::WantsFirstStart()
    {
        return _service->WantsFirstStart();
    }

    void OutsideControl::OfferFirstStart(const IVectorView<Model::OutsideUsedBefore>& before)
    {
        std::vector<Gate::Service::UsedBefore> used;
        for (const auto& one : before)
        {
            used.push_back({ one.When, std::wstring{ one.Path }, std::wstring{ one.Caller }, std::wstring{ one.Ancestry }, _kind(one.Kind), std::wstring{ one.Action }, std::wstring{ one.ActionName } });
        }
        _service->OfferFirstStart(used);
    }

    IVectorView<Model::OutsideCandidate> OutsideControl::FirstStart()
    {
        const auto candidates = _service->Look([](const Gate::Gate& gate) { return gate.FirstStart(); });
        return _views<OutsideCandidate, Model::OutsideCandidate>(candidates);
    }

    void OutsideControl::AnswerFirstStart(const IVectorView<uint64_t>& keep)
    {
        _service->AnswerFirstStart({ begin(keep), end(keep) });
    }
}
