/*++
Copyright (c) Microsoft Corporation Licensed under the MIT license.

Class Name:
- ControlPipeAsking.h

Abstract:
- Puts control pipe requests to the settings model's OutsideControl, which asks
  the person at the PC ("Asking first" in doc/control-pipe.md). Off until
  TurnOn, and until then OutsideControl isn't even made, so its file is neither
  read nor written.
- Only a translation: every rule is in ../inc/OutsideControlGate.h.

--*/

#pragma once

#include "ControlPipeServer.h"

#include <winrt/Microsoft.Terminal.Settings.Model.h>

#include <atomic>

// Who started a request, for a call into another DLL.
inline winrt::Microsoft::Terminal::Settings::Model::OutsideOrigin ProjectedOrigin(const OutsideGate::Origin& origin)
{
    using winrt::Microsoft::Terminal::Settings::Model::OutsideOriginBy;
    return {
        static_cast<OutsideOriginBy>(origin.by),
        winrt::hstring{ origin.app },
        winrt::hstring{ origin.name },
        winrt::hstring{ origin.where },
        winrt::hstring{ origin.folder },
        winrt::hstring{ origin.session },
        winrt::hstring{ origin.url },
    };
}

class ControlPipeAsking final : public ControlPipeGate
{
    using OutsideControl = winrt::Microsoft::Terminal::Settings::Model::OutsideControl;
    using OutsideClient = winrt::Microsoft::Terminal::Settings::Model::OutsideClient;
    using OutsideRequest = winrt::Microsoft::Terminal::Settings::Model::OutsideRequest;
    using OutsideTicket = winrt::Microsoft::Terminal::Settings::Model::OutsideTicket;
    using OutsideKind = winrt::Microsoft::Terminal::Settings::Model::OutsideKind;
    using OutsideOutcome = winrt::Microsoft::Terminal::Settings::Model::OutsideOutcome;

public:
    ControlPipeAsking() = default;
    explicit ControlPipeAsking(OutsideControl control) :
        _control{ std::move(control) } {}

    // From the UI thread. A request already waiting goes on waiting.
    void TurnOn(bool on)
    {
        if (on && !_control)
        {
            _control = OutsideControl::SharedInstance();
        }
        _on.store(on, std::memory_order_release);
    }

    // Null as long as it was never on.
    const OutsideControl& Control() const noexcept
    {
        return _control;
    }

    bool IsOn() const noexcept override
    {
        return _on.load(std::memory_order_acquire);
    }

    Identity Identify(HANDLE process, uint32_t pid, uint64_t connectedAt, const std::wstring& ancestry) override
    {
        return std::make_shared<OutsideClient>(_control.Identify(reinterpret_cast<uint64_t>(process), pid, connectedAt, ancestry));
    }

    std::wstring LooksLike(const Identity& client) const override
    {
        return std::wstring{ _clientOf(client).LooksLike() };
    }

    std::unique_ptr<Pending> Early(const Identity& client, const OutsideGate::Request& request) override
    {
        auto ticket = _control.SubmitEarly(_clientOf(client), _requestOf(request));
        return ticket ? std::make_unique<Asked>(std::move(ticket)) : nullptr;
    }

    std::unique_ptr<Pending> Submit(const Identity& client, OutsideGate::Request request) override
    {
        return std::make_unique<Asked>(_control.Submit(_clientOf(client), _requestOf(request)));
    }

    void Refused(const Identity& client, OutsideGate::Request request, OutsideGate::Outcome outcome, const std::wstring& result) override
    {
        _control.Refused(_clientOf(client), _requestOf(request), static_cast<OutsideOutcome>(outcome), result);
    }

    int64_t Tick() override
    {
        return _control.Tick();
    }

private:
    class Asked final : public Pending
    {
    public:
        explicit Asked(OutsideTicket ticket) :
            _ticket{ std::move(ticket) } {}

        HANDLE Event() const override
        {
            return reinterpret_cast<HANDLE>(_ticket.Event());
        }

        bool IsDecided() const override
        {
            return _ticket.IsDecided();
        }

        OutsideGate::Decision Result() const override
        {
            OutsideGate::Decision decision;
            decision.verdict = !_ticket.IsDecided() ? OutsideGate::Verdict::Waiting :
                               _ticket.Allowed()    ? OutsideGate::Verdict::Allowed :
                                                      OutsideGate::Verdict::Refused;
            decision.outcome = static_cast<OutsideGate::Outcome>(_ticket.Outcome());
            decision.ask = _ticket.Ask();
            decision.at = _ticket.At();
            decision.key = winrt::to_string(_ticket.TakeKey());
            return decision;
        }

        std::pair<ControlPipe::Error, std::string> Refusal() const override
        {
            const auto error = winrt::to_string(_ticket.Error());
            return { ControlPipe::ErrorFromCode(error), winrt::to_string(_ticket.Message()) };
        }

        void HangUp() override
        {
            _ticket.HangUp();
        }

        void Completed(bool ok, const std::wstring& result) override
        {
            _ticket.Completed(ok, result);
        }

    private:
        OutsideTicket _ticket;
    };

    static const OutsideClient& _clientOf(const Identity& client) noexcept
    {
        return *static_cast<const OutsideClient*>(client.get());
    }

    static OutsideRequest _requestOf(const OutsideGate::Request& request)
    {
        OutsideRequest out;
        out.Kind(static_cast<OutsideKind>(request.kind));
        out.Op(request.op);
        out.Target(request.target);
        out.Text(request.text);
        out.Action(request.action);
        out.ActionName(request.actionName);
        out.AlsoTypes(request.alsoTypes);
        out.AlsoFront(request.alsoFront);
        out.Closes(request.closes);
        out.Closing(request.closing);
        out.AskedAgain(request.askedAgain);
        out.TooLong(request.tooLong);
        out.Ends(request.ends);
        out.Needle(request.needle);
        out.Lines(request.lines);
        out.Pane(request.pane);
        out.Session(request.session);
        out.Tab(request.tab);
        out.InFront(request.inFront);
        out.TabInFront(request.tabInFront);
        out.TabTitle(request.tabTitle);
        out.ReasonText(request.reason);
        out.ReasonCut(request.reasonCut);
        out.Caller(request.caller);
        out.Origin(ProjectedOrigin(request.origin));
        out.CanKeepKey(request.canKeepKey);
        out.FailsWith(winrt::to_hstring(request.failsWith));
        out.SetKey(winrt::to_hstring(request.key));
        return out;
    }

    OutsideControl _control{ nullptr };
    std::atomic<bool> _on{ false };
};
