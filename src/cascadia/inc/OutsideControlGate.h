// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Who may do what over the control pipe, and what has to be asked first
// (doc/control-pipe.md, "Asking first"). This is the rules and nothing else: no
// pipe, no window, no file, no clock. Whoever calls it says what time it is,
// whether anybody is at the PC and what Windows confirms about the program, so
// every rule can be tested on its own. OutsideControlService.h puts the rest
// around it.
//
// What holds everywhere in here:
//
// * What isn't known is asked about. No path ends in "allowed" because
//   something was missing, unreadable or new.
// * A saved "allow" is tied to something its holder has: a file with its
//   publisher, the hash of a file, or a key. Never to a name, a command line or
//   a parent process, which anybody can make up. A name can only be blocked.
// * An answer covers what was shown when it was given, and the kind of request
//   it was given for. What was cut wasn't shown, and can't be allowed.
// * Saying no works at once. Only saying yes has to wait until it can't be a
//   click that was meant for something else.

#pragma once

#include "OutsideControlKeys.h"
#include "OutsideControlOrigin.h"
#include "OutsideControlText.h"

#include <deque>
#include <functional>
#include <limits>

namespace OutsideGate
{
    // In milliseconds since 1970.
    using Time = int64_t;

    inline constexpr Time Second = 1000;
    inline constexpr Time Hour = 60 * 60 * Second;
    inline constexpr Time Day = 24 * Hour;

    inline constexpr size_t MaxWaitingPerProgram = 8;
    inline constexpr size_t MaxWaiting = 20;
    inline constexpr size_t MaxActivity = 500;
    // How long a request has to have been on screen in its place before it can
    // be allowed, so that a click meant for something else can't do it.
    inline constexpr Time RestTime = 700;
    // Until when something rests that no card has shown yet.
    inline constexpr Time NotShown = std::numeric_limits<Time>::max();
    inline constexpr Time EnterTime = 10 * Second;
    // How long after somebody followed a link a program may come to answer it.
    inline constexpr Time LinkTime = 10 * Second;
    inline constexpr Time FirstStartTicked = 7 * Day;
    inline constexpr Time FirstStartShown = 30 * Day;
    // A question shows the text to type whole. More than this nobody reads, and
    // the end of it is where something would be hidden.
    inline constexpr size_t MaxAskedText = 16 * 1024;
    // The list keeps the start of a text; the activity log has as much of it.
    inline constexpr size_t MaxListedText = 4096;

    enum class Kind : uint8_t
    {
        See,
        Type,
        Act,
        Front,
    };
    inline constexpr size_t KindCount = 4;

    enum class Rule : uint8_t
    {
        Unset,
        Allow,
        Ask,
        Block,
    };

    // A program that runs other people's scripts, so that knowing its file says
    // nothing about who is asking.
    enum class Host : uint8_t
    {
        // Its own program.
        None,
        PowerShell,
        CommandPrompt,
        Python,
        Node,
        WindowsScript,
        VSCode,
        Wsl,
        Other,
        // Windows could not say which file this is. Never allowed for longer
        // than once, not even with a key: whoever asks may be hiding.
        Unknown,
    };

    enum class Tie : uint8_t
    {
        // A file path and the publisher that signed the file.
        Publisher,
        // The hash of a file without a signature.
        File,
        Key,
        // Only ever to block.
        Name,
        // Every program of one host, in one tab, for an hour: what is left for
        // a script that can't keep a key. Never saved.
        HostInTab,
    };

    enum class Behind : uint8_t
    {
        Flash,
        Notify,
        Nothing,
    };

    // What Windows says about the program on the pipe. `looksLike` and
    // `ancestry` are for show: a program chooses its own command line, and can
    // choose its parent.
    struct Client
    {
        Host host{ Host::Unknown };
        std::wstring path;
        std::wstring publisher;
        // Hex SHA-256, for a file without a publisher.
        std::string hash;
        std::wstring product;
        std::wstring looksLike;
        std::wstring ancestry;
        uint32_t pid{ 0 };
        uint64_t started{ 0 };

        bool IsOwnProgram() const noexcept
        {
            return host == Host::None && !path.empty() && (!publisher.empty() || !hash.empty());
        }

        bool SameProcess(const Client& other) const noexcept
        {
            return pid != 0 && pid == other.pid && started != 0 && started == other.started;
        }
    };

    struct Request
    {
        Kind kind{ Kind::Type };
        // The op and target as sent, for the record.
        std::wstring op;
        std::wstring target;
        // Type: the text, exactly.
        std::wstring text;
        // Act: the action as settings.json would write it, with its arguments,
        // and its name in words. One that also types, or can put the window
        // above others, needs a yes to both; `text` is what it types.
        std::wstring action;
        std::wstring actionName;
        bool alsoTypes{ false };
        bool alsoFront{ false };
        // Act: it ends whatever runs where it lands, so no answer covers it for
        // longer than once.
        bool closes{ false };
        // Which tabs and panes that is, in a form only good for comparing.
        std::wstring closing;
        // Something of it would have to be cut to be shown.
        bool tooLong{ false };
        // Act: the running programs it would end, if it does.
        std::wstring ends;
        // It was allowed a moment ago, and would have ended something else by
        // then.
        bool askedAgain{ false };
        std::wstring needle;
        int32_t lines{ 0 };
        // The pane, by a number no other pane ever gets, its session, which
        // whoever starts it can choose, its tab (also a number of its own) and
        // that tab's title.
        uint64_t pane{ 0 };
        std::wstring session;
        uint64_t tab{ 0 };
        std::wstring tabTitle;
        std::wstring reason;
        bool reasonCut{ false };
        std::wstring caller;
        std::string key;
        bool canKeepKey{ false };
        // The error this would end in whatever anybody answers (the pane is
        // gone, the text to look for isn't there), so nobody is asked.
        std::string failsWith;
        // The test question from Settings: always asked.
        bool test{ false };
        // focus-pane: that pane was the one in front when it was looked up.
        bool inFront{ false };
        // And its tab: that one may have been, with another pane active in it.
        bool tabInFront{ false };
        // Who started it, as the program tells it. For show, and for nothing
        // that is decided in here (OutsideControlOrigin.h).
        Origin origin;
    };

    // Something a program may do beyond its four rules: one action, or
    // something in one tab.
    struct Grant
    {
        Kind kind{ Kind::Type };
        // Empty: any.
        std::wstring action;
        std::wstring actionName;
        // 0: any.
        uint64_t tab{ 0 };
        std::wstring tabTitle;

        bool operator==(const Grant&) const = default;
    };

    struct Program
    {
        uint64_t id{ 0 };
        Tie tie{ Tie::Name };
        Host host{ Host::None };
        std::wstring name;
        std::wstring path;
        std::wstring publisher;
        std::string hash;
        Hash keyHash{};
        std::array<Rule, KindCount> kinds{};
        std::vector<Grant> grants;
        Time since{ 0 };
        Time lastRequest{ 0 };
        uint64_t requests{ 0 };
        // Gone when Mullion closes. `until` 0: no end but that one.
        bool temporary{ false };
        Time until{ 0 };

        bool IsBlocked() const noexcept
        {
            return std::all_of(kinds.begin(), kinds.end(), [](Rule rule) { return rule == Rule::Block; });
        }

        bool IsEmpty() const noexcept
        {
            return grants.empty() && std::all_of(kinds.begin(), kinds.end(), [](Rule rule) { return rule == Rule::Unset; });
        }
    };

    struct Settings
    {
        std::array<Rule, KindCount> kinds{ Rule::Allow, Rule::Ask, Rule::Ask, Rule::Ask };
        uint32_t noAnswerSeconds{ 60 };
        Behind behind{ Behind::Flash };
        bool firstStartDone{ false };
    };

    inline bool IsNoAnswerTime(uint32_t seconds) noexcept
    {
        return seconds == 30 || seconds == 60 || seconds == 120 || seconds == 300;
    }

    // What outlives this process.
    struct Saved
    {
        Settings settings;
        std::vector<Program> programs;
    };

    enum class Verdict : uint8_t
    {
        Allowed,
        Refused,
        Waiting,
    };

    // How a request was decided, as the list and the log tell it.
    enum class Outcome : uint8_t
    {
        AllowedByYou,
        // A saved answer, since `at`.
        AlwaysAllowed,
        // A saved answer that ends, at `at` or with a tab (0).
        AllowedForNow,
        AllowedBySetting,
        // Every program, until `at`.
        AllAllowed,
        // "Allow next time" on a request that nobody answered.
        AllowedNextTime,
        // The Enter after a text that was allowed.
        EnterFollowed,
        // The way back from a link that somebody had just followed.
        LinkFollowed,
        // The tab was in front already, or came there while the question was
        // open: a yes would change nothing.
        AlreadyInFront,
        Blocked,
        RefusedBySetting,
        RefusedByYou,
        NoAnswer,
        Away,
        HungUp,
        Busy,
        TooLong,
        NoReason,
        // Never got as far as a rule: see `result`.
        NotAsked,
    };

    // Refused, and nobody said no to it.
    inline bool IsUnanswered(Outcome outcome) noexcept
    {
        return outcome == Outcome::NoAnswer || outcome == Outcome::Away || outcome == Outcome::HungUp;
    }

    // For the activity log, which is read by scripts and outlives the names
    // in this file.
    struct OutcomeWords
    {
        std::wstring_view answer;
        std::wstring_view by;
    };

    inline OutcomeWords WordsOf(Outcome outcome, bool asked) noexcept
    {
        switch (outcome)
        {
        case Outcome::AllowedByYou:
            return { L"allowed", L"person" };
        case Outcome::AlwaysAllowed:
        case Outcome::AllowedForNow:
            return { L"allowed", L"saved" };
        case Outcome::AllowedBySetting:
            return { L"allowed", L"setting" };
        case Outcome::AllAllowed:
            return { L"allowed", L"allowAll" };
        case Outcome::AllowedNextTime:
            return { L"allowed", L"nextTime" };
        case Outcome::EnterFollowed:
            return { L"allowed", L"textBefore" };
        case Outcome::LinkFollowed:
            return { L"allowed", L"link" };
        case Outcome::AlreadyInFront:
            return { L"allowed", L"inFront" };
        case Outcome::Blocked:
            return { L"blocked", asked ? L"person" : L"saved" };
        case Outcome::RefusedBySetting:
            return { L"blocked", L"setting" };
        case Outcome::RefusedByYou:
            return { L"refused", L"person" };
        case Outcome::NoAnswer:
            return { L"noAnswer", L"timeout" };
        case Outcome::Away:
            return { L"noAnswer", L"away" };
        case Outcome::HungUp:
            return { L"noAnswer", L"hungUp" };
        case Outcome::Busy:
            return { L"refused", L"limit" };
        case Outcome::TooLong:
            return { L"refused", L"tooLong" };
        case Outcome::NoReason:
            return { L"refused", L"noReason" };
        case Outcome::NotAsked:
        default:
            return {};
        }
    }

    struct Decision
    {
        Verdict verdict{ Verdict::Refused };
        Outcome outcome{ Outcome::NotAsked };
        // Set while the request waits, and afterwards the name it is known by.
        uint64_t ask{ 0 };
        // Since when, or until when; see Outcome.
        Time at{ 0 };
        // The saved answer behind it, if there is one.
        uint64_t program{ 0 };
        // To hand over in the answer. Mullion has already forgotten it.
        std::string key;
        // NotAsked: the error to answer.
        std::string error;
    };

    struct Ask
    {
        uint64_t id{ 0 };
        // The question's revision that first had it, and the one since when it
        // has the place it has now.
        uint32_t revision{ 0 };
        uint32_t placed{ 0 };
        Time at{ 0 };
        // Since when a card has shown it in that place. 0: none has.
        Time shownAt{ 0 };
        // Whether its tab has been in front all the time since it was asked.
        bool tabStayed{ false };
        Client client;
        Request request;

        Time RestsUntil() const noexcept { return shownAt == 0 ? NotShown : shownAt + RestTime; }
    };

    enum class Answer : uint8_t
    {
        AllowOnce,
        // A host gets a key, and has to be able to keep it.
        Always,
        AlwaysInThisTab,
        // For a host without a key: every program of that host, in this tab.
        OneHour,
        EverythingOneHour,
        RefuseOnce,
        Block,
    };

    struct Question
    {
        uint64_t id{ 0 };
        uint32_t revision{ 0 };
        Time deadline{ 0 };
        std::wstring who;
        // What it is known by. `shown` is what a card calls it.
        std::wstring name;
        std::wstring shown;
        // The program whose key came with it. 0: none.
        uint64_t keyed{ 0 };
        std::vector<Ask> asks;
        // Only for the last one that ended without an answer: how.
        Outcome ended{ Outcome::NotAsked };

        const Client& Asker() const noexcept { return asks.front().client; }

        // Whether it can be given a key: only the program that asked first is,
        // so only that one has to be able to keep it.
        bool CanKeepKey() const noexcept
        {
            return std::any_of(asks.begin(), asks.end(), [&](const Ask& ask) {
                return ask.client.SameProcess(Asker()) && (ask.request.canKeepKey || !ask.request.key.empty());
            });
        }

        // Whether an answer can be given at all, for the buttons and for Give.
        bool Offers(Answer answer) const noexcept;

        // Requests with the same name from another process. The name is all
        // that says they belong together.
        bool SeveralProcesses() const noexcept
        {
            return std::any_of(asks.begin(), asks.end(), [&](const Ask& ask) { return IsFromAnother(ask); });
        }

        bool IsFromAnother(const Ask& ask) const noexcept
        {
            return !ask.client.SameProcess(Asker());
        }

        // Whether its file or its key says who it is, so that another process
        // with the same one is the same program.
        bool IsProven() const noexcept
        {
            return Asker().host != Host::Unknown && (Asker().IsOwnProgram() || keyed != 0);
        }

        // From when on something in it can be allowed: what has been there
        // longest.
        Time RestsUntil() const noexcept
        {
            auto first = NotShown;
            for (const auto& ask : asks)
            {
                first = std::min(first, ask.RestsUntil());
            }
            return first;
        }
    };

    // Whether an answer allows anything.
    inline bool IsYes(Answer answer) noexcept
    {
        return answer != Answer::RefuseOnce && answer != Answer::Block;
    }

    inline bool Question::Offers(Answer answer) const noexcept
    {
        const auto& client = Asker();
        const auto known = client.host != Host::Unknown && (client.IsOwnProgram() || keyed != 0 || CanKeepKey());
        const auto inATab = std::any_of(asks.begin(), asks.end(), [&](const Ask& ask) { return ask.request.tab != 0 && (IsProven() || !IsFromAnother(ask)); });
        // What it would end the next time, nobody has seen.
        const auto once = std::any_of(asks.begin(), asks.end(), [&](const Ask& ask) { return ask.request.closes && (IsProven() || !IsFromAnother(ask)); });
        switch (answer)
        {
        case Answer::Always:
            return known && !once;
        case Answer::AlwaysInThisTab:
            return known && inATab && !once;
        case Answer::OneHour:
            return !once && (known || (inATab && client.host != Host::Unknown && client.host != Host::None));
        case Answer::Block:
            // Without a file, a key or a name there is nothing to block.
            return client.IsOwnProgram() || keyed != 0 || !name.empty();
        default:
            return true;
        }
    }

    struct Answered
    {
        // False: nothing happened. The question had just changed, is gone, or
        // doesn't offer this answer.
        bool done{ false };
        uint32_t requests{ 0 };
        // For the line that follows.
        uint64_t program{ 0 };
        bool keyGiven{ false };
        Time until{ 0 };
        // For Undo. 0: nothing to undo.
        uint64_t undo{ 0 };
    };

    // One request as the list shows it. Keys are already out of it.
    struct Entry
    {
        uint64_t id{ 0 };
        Time when{ 0 };
        Request request;
        Client client;
        // As a question would have shown it, and what it is known by if that is
        // something else.
        std::wstring name;
        std::wstring sentWith;
        Decision decision;
        // How long it waited for an answer.
        Time waited{ 0 };
        bool ok{ false };
        // "ok", or the error, with what came back.
        std::wstring result;
        // The list doesn't show all of it, so nothing here can allow it.
        bool cut{ false };
        bool nextTime{ false };
        // What makes two requests the same one, for "Allow next time".
        std::wstring same;
    };

    // Somebody who used the pipe before Mullion asked, from the activity log.
    struct Used
    {
        Time when{ 0 };
        std::wstring name;
        Client client;
        Kind kind{ Kind::Type };
        std::wstring action;
        std::wstring actionName;
    };

    // Whether a program could be given a key, as far as it has said so.
    enum class Keeps : uint8_t
    {
        NotKnown,
        Can,
        Cannot,
    };

    struct Candidate
    {
        uint64_t id{ 0 };
        std::wstring name;
        // Every name this row stands for. One row, and still that many programs.
        std::vector<std::wstring> names;
        Client client;
        std::array<bool, KindCount> kinds{};
        // Each with its name in words.
        std::vector<std::pair<std::wstring, std::wstring>> actions;
        Time last{ 0 };
        uint32_t requests{ 0 };
        // Its own program, so it can be kept. Hosts can only be allowed when
        // they ask, and for longer than once only if they can keep a key.
        bool canKeep{ false };
        bool ticked{ false };
        Keeps key{ Keeps::NotKnown };
    };

    enum Changed : uint32_t
    {
        ChangedQuestions = 1,
        ChangedPrograms = 2,
        ChangedSettings = 4,
        ChangedActivity = 8,
        ChangedAllowAll = 16,
        ChangedFirstStart = 32,
        // The last answer can't be taken back any more.
        ChangedUndo = 64,
    };

    namespace details
    {
        inline std::wstring LowerInvariant(std::wstring_view text)
        {
            std::wstring out{ text };
            if (!text.empty())
            {
                LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, text.data(), static_cast<int>(text.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr, 0);
            }
            return out;
        }

        inline bool SameNoCase(std::wstring_view a, std::wstring_view b) noexcept
        {
            return a.size() == b.size() && CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
        }

        inline std::wstring_view Leaf(std::wstring_view path) noexcept
        {
            const auto slash = path.find_last_of(L"\\/");
            return slash == std::wstring_view::npos ? path : path.substr(slash + 1);
        }

        // Whether two entries are the answer about one program.
        inline bool SameProgram(const Program& a, const Program& b) noexcept
        {
            if (a.tie != b.tie)
            {
                return false;
            }
            switch (a.tie)
            {
            case Tie::Publisher:
                return a.publisher == b.publisher && SameNoCase(a.path, b.path);
            case Tie::File:
                return a.hash == b.hash && SameNoCase(a.path, b.path);
            case Tie::Key:
                return SameHash(a.keyHash, b.keyHash);
            case Tie::Name:
                return SameNoCase(a.name, b.name);
            case Tie::HostInTab:
                return a.host == b.host;
            default:
                return false;
            }
        }
    }

    // The name a program is known by. For its own program, what Windows confirms;
    // otherwise what it calls itself, which goes in quotes.
    inline std::wstring ShownName(const Client& client, std::wstring_view caller)
    {
        if (client.IsOwnProgram())
        {
            auto name = client.publisher.empty() ? std::wstring{} : CleanLine(client.product, MaxNameChars);
            return name.empty() ? CleanLine(details::Leaf(client.path), MaxNameChars) : name;
        }
        return NameFromCaller(caller);
    }

    // What a card, the list and the log call it: an agent rather than the script
    // it sends with. `proven`: its file or its key says who it is, and what it
    // says of itself changes nothing about that.
    inline std::wstring NameToShow(std::wstring_view name, const Origin& origin, bool proven)
    {
        return std::wstring{ !proven && origin.by == OriginBy::Agent && !origin.app.empty() ? std::wstring_view{ origin.app } : name };
    }

    // Whether two names may well be two of one program: one is the start of the
    // other and a new word begins there, as with "deck" and "deck-server main.js".
    inline bool IsSameFamily(std::wstring_view a, std::wstring_view b) noexcept
    {
        const auto& start = a.size() < b.size() ? a : b;
        const auto& whole = a.size() < b.size() ? b : a;
        return start.size() >= 3 && details::StartsWithNoCase(whole, start) && (whole.size() == start.size() || !details::IsWord(whole[start.size()]));
    }

    class Gate
    {
    public:
        // Called for a waiting request once it is decided, on the way out of
        // whichever call decided it.
        using DecidedCallback = std::function<void(const Decision&)>;

        explicit Gate(DecidedCallback decided = {}, std::function<std::string()> makeKey = MakeKey) :
            _decided{ std::move(decided) }, _makeKey{ std::move(makeKey) } {}

        // What changed since the last call; a combination of Changed.
        uint32_t TakeChanges() noexcept
        {
            return std::exchange(_changes, 0);
        }

        // ---- what is saved ---------------------------------------------------

        // Replaces what was loaded before, and leaves alone what only this
        // process knows. A program keeps the number it has here, and no other
        // one gets that: a question and the settings page go by it, and another
        // Mullion counts for itself.
        void Load(Saved saved)
        {
            ForgetUndo();
            _settings = saved.settings;
            std::vector<Program> before;
            std::copy_if(_programs.begin(), _programs.end(), std::back_inserter(before), [](const Program& program) { return !program.temporary; });
            std::erase_if(_programs, [](const Program& program) { return !program.temporary; });
            const auto known = _nextProgram;
            for (const auto& program : saved.programs)
            {
                _nextProgram = std::max(_nextProgram, program.id + 1);
            }
            for (auto& program : saved.programs)
            {
                program.temporary = false;
                const auto same = std::find_if(before.begin(), before.end(), [&](const Program& one) { return details::SameProgram(one, program); });
                if (same != before.end())
                {
                    program.id = same->id;
                }
                else if (program.id < known)
                {
                    program.id = _nextProgram++;
                }
                _programs.push_back(std::move(program));
            }
            _refuseBlocked();
            _changes |= ChangedPrograms | ChangedSettings;
        }

        // The file was there and could not be read. Everything asks, reading
        // included, and nobody is offered "allow what you used before".
        // Who is blocked stays blocked: breaking the file is no way out.
        void LoadBroken()
        {
            Saved saved;
            saved.settings.kinds.fill(Rule::Ask);
            saved.settings.firstStartDone = true;
            for (const auto& program : _programs)
            {
                if (!program.temporary && std::find(program.kinds.begin(), program.kinds.end(), Rule::Block) != program.kinds.end())
                {
                    auto blocked = program;
                    blocked.grants.clear();
                    std::replace(blocked.kinds.begin(), blocked.kinds.end(), Rule::Allow, Rule::Ask);
                    saved.programs.push_back(std::move(blocked));
                }
            }
            Load(std::move(saved));
            _candidates.clear();
        }

        Saved Export() const
        {
            Saved out;
            out.settings = _settings;
            for (const auto& program : _programs)
            {
                if (!program.temporary)
                {
                    out.programs.push_back(program);
                }
            }
            return out;
        }

        const Settings& GetSettings() const noexcept { return _settings; }

        void SetKind(Kind kind, Rule rule)
        {
            if (rule != Rule::Unset)
            {
                _settings.kinds[Index(kind)] = rule;
                _changes |= ChangedSettings;
            }
        }

        void SetNoAnswerSeconds(uint32_t seconds)
        {
            if (IsNoAnswerTime(seconds))
            {
                _settings.noAnswerSeconds = seconds;
                _changes |= ChangedSettings;
            }
        }

        void SetBehind(Behind behind)
        {
            _settings.behind = behind;
            _changes |= ChangedSettings;
        }

        // ---- a request -------------------------------------------------------

        // What can be said before anybody has looked at the pane, so that a
        // program that is blocked, or sends more than a question can show,
        // costs a window nothing. Nothing if that is not for here to say.
        std::optional<Decision> Early(const Client& client, const Request& request, Time now)
        {
            Tick(now);
            if (request.test)
            {
                return std::nullopt;
            }
            const auto keyHash = _keyOf(request);
            const auto matches = _matching(client, ShownName(client, request.caller), keyHash);
            // In a tab nobody has looked up, any tab's permission may do.
            auto decision = IsTooLong(request) ? std::optional{ Decision{ .outcome = Outcome::TooLong } } : _rule(client, request, matches, now, true);
            if (!decision || decision->verdict == Verdict::Allowed)
            {
                return std::nullopt;
            }
            _count(matches, now);
            return decision;
        }

        // More than a question can show whole. That is refused before any rule,
        // whoever sends it: what it would do hasn't been read to the end, so no
        // rule can be about all of it.
        static bool IsTooLong(const Request& request) noexcept
        {
            return request.tooLong || request.text.size() > MaxAskedText || request.action.size() > MaxAskedText || request.needle.size() > MaxAskedText;
        }

        // The rules in their order. `away`: nobody is at the PC.
        Decision Submit(const Client& client, Request request, Time now, bool away)
        {
            Tick(now);
            const auto name = ShownName(client, request.caller);
            if (request.test)
            {
                return _ask(client, std::move(request), L"Mullion", nullptr, now);
            }

            const auto keyHash = _keyOf(request);
            const auto matches = _matching(client, name, keyHash);
            // Before anything is counted or used up: nothing is done for it.
            if (request.inFront && _changesNothing(client, request, matches) && !IsTooLong(request) && !_rule(client, request, matches, now, false))
            {
                // It has come, if that was the way back.
                if (client.host != Host::Unknown)
                {
                    _linkUntil = 0;
                }
                return Decision{ .verdict = Verdict::Allowed, .outcome = Outcome::AlreadyInFront };
            }
            _learnKey(client, name, request);
            _count(matches, now);
            if (IsTooLong(request))
            {
                return Decision{ .outcome = Outcome::TooLong };
            }
            const auto isWayBack = request.op == L"focus-pane" && request.failsWith.empty() && client.host != Host::Unknown;
            if (auto decision = _rule(client, request, matches, now, false))
            {
                // It has come, so nobody else is waited for.
                if (isWayBack && decision->verdict == Verdict::Allowed)
                {
                    _linkUntil = 0;
                }
                return *decision;
            }

            Decision decision;
            const auto say = [&](Verdict verdict, Outcome outcome, const Program* program = nullptr, Time at = 0) {
                decision.verdict = verdict;
                decision.outcome = outcome;
                decision.program = program ? program->id : 0;
                decision.at = at;
                return decision;
            };

            const auto who = _who(client, name, matches, keyHash);
            // Both are used up by this, so not on a request that fails anyway.
            if (request.failsWith.empty())
            {
                if (_takeNextTime(_sameAs(client, name, request), now))
                {
                    return say(Verdict::Allowed, Outcome::AllowedNextTime);
                }
                if (_takeEnter(client, who, request, now))
                {
                    return say(Verdict::Allowed, Outcome::EnterFollowed);
                }
                if (isWayBack && std::exchange(_linkUntil, 0) > now)
                {
                    return say(Verdict::Allowed, Outcome::LinkFollowed);
                }
            }

            if (!request.failsWith.empty())
            {
                // "That text isn't on the screen" is an answer about the
                // screen, so only somebody who may read it gets it for free.
                // The rest are asked, and find out after a yes.
                auto tell = true;
                if (request.failsWith == "needle-gone")
                {
                    tell = _maySee(client, request, matches);
                }
                if (tell)
                {
                    decision.error = request.failsWith;
                    return say(Verdict::Refused, Outcome::NotAsked);
                }
            }
            if (away)
            {
                return say(Verdict::Refused, Outcome::Away);
            }
            const auto keyed = client.host == Host::Unknown ? nullptr : _programWithKey(keyHash);
            return _ask(client, std::move(request), name, keyed, now, who);
        }

        // Somebody followed a link out of Mullion that leads back into it: the
        // program behind it will ask for a tab. That one request needs no
        // question, because this was the answer.
        void ExpectFocus(Time now)
        {
            Tick(now);
            _linkUntil = now + LinkTime;
        }

        // Whether a question is open that ends by itself once its tab is in front.
        bool WaitsForFront() const noexcept
        {
            return std::any_of(_questions.begin(), _questions.end(), [](const Question& question) {
                return std::any_of(question.asks.begin(), question.asks.end(), [](const Ask& ask) { return _isToFront(ask.request); });
            });
        }

        // This pane and this tab are in front now. Whoever waits to bring one there
        // has nothing to wait for any more. 0: none of ours is, or for the pane,
        // it is no terminal.
        // For somebody who has come to the tab, that is enough. If they were there
        // before with another pane active, that other pane is what it is about.
        void NowInFront(uint64_t pane, uint64_t tab, Time now)
        {
            Tick(now);
            std::vector<uint64_t> there;
            for (auto& question : _questions)
            {
                for (auto& ask : question.asks)
                {
                    const auto isTab = tab != 0 && ask.request.tab == tab;
                    ask.tabStayed = ask.tabStayed && isTab;
                    const auto isPane = pane != 0 && ask.request.pane == pane;
                    if ((isPane || (isTab && !ask.tabStayed)) && _changesNothing(ask.client, ask.request, _matching(ask.client, ShownName(ask.client, ask.request.caller), _keyOf(ask.request))))
                    {
                        there.push_back(ask.id);
                    }
                }
            }
            for (const auto ask : there)
            {
                _decide(ask, Outcome::AlreadyInFront);
            }
        }

        // The program let go of the pipe while it waited.
        void HangUp(uint64_t ask, Time now)
        {
            Tick(now);
            _decide(ask, Outcome::HungUp);
        }

        // Refuses every question whose time is over, and forgets what has
        // ended. Every other call does this first.
        void Tick(Time now)
        {
            for (size_t i = 0; i < _questions.size();)
            {
                if (_questions[i].deadline > now)
                {
                    i++;
                    continue;
                }
                auto question = std::move(_questions[i]);
                _questions.erase(_questions.begin() + i);
                _changes |= ChangedQuestions;
                for (const auto& ask : question.asks)
                {
                    _tell(ask.id, Outcome::NoAnswer);
                }
                _keepOver(std::move(question), Outcome::NoAnswer);
            }
            if (std::erase_if(_programs, [&](const Program& program) { return program.temporary && program.until != 0 && program.until <= now; }))
            {
                ForgetUndo();
                _changes |= ChangedPrograms;
            }
            if (_allowAllUntil != 0 && _allowAllUntil <= now)
            {
                _allowAllUntil = 0;
                _changes |= ChangedAllowAll;
            }
            std::erase_if(_enters, [&](const Enter& enter) { return enter.until <= now; });
            std::erase_if(_nextTime, [&](const NextTime& next) { return next.until <= now; });
        }

        // How long until the next question runs out, or -1.
        Time UntilNextTick(Time now) const noexcept
        {
            Time next = -1;
            for (const auto& question : _questions)
            {
                const auto left = std::max<Time>(0, question.deadline - now);
                next = next < 0 ? left : std::min(next, left);
            }
            return next;
        }

        const std::vector<Question>& Questions() const noexcept { return _questions; }

        // The last question that ended without an answer, so that a card can say
        // so. Nothing about it can be answered any more, and the next question
        // takes its place.
        const std::optional<Question>& Over() const noexcept { return _over; }

        void CloseOver(uint64_t id) noexcept
        {
            if (_over && _over->id == id)
            {
                _over.reset();
                _changes |= ChangedQuestions;
            }
        }

        // ---- an answer -------------------------------------------------------

        // A card stands on the screen with this revision of the question on it.
        // The time to read what it shows starts here, and nothing it hasn't
        // shown can be allowed. Returns whether anything of it was new.
        bool Shown(uint64_t id, uint32_t revision, Time now)
        {
            Tick(now);
            const auto question = _find(id);
            if (!question || revision > question->revision)
            {
                return false;
            }
            auto isNew = false;
            for (auto& ask : question->asks)
            {
                if (ask.shownAt == 0 && ask.placed <= revision)
                {
                    ask.shownAt = now;
                    isNew = true;
                }
            }
            if (isNew)
            {
                _changes |= ChangedQuestions;
            }
            return isNew;
        }

        // `revision` is the question as it was on screen. What joined later
        // stays unanswered. A yes covers what has been shown long enough, in one
        // place, to be read, and leaves the rest; a no needs no time at all.
        Answered Give(uint64_t id, uint32_t revision, Answer answer, Time now)
        {
            Tick(now);
            Answered out;
            const auto question = _find(id);
            if (!question || revision > question->revision)
            {
                return out;
            }
            std::vector<Ask> asks;
            std::copy_if(question->asks.begin(), question->asks.end(), std::back_inserter(asks), [&](const Ask& ask) {
                return IsYes(answer) ? ask.placed <= revision && now >= ask.RestsUntil() : ask.revision <= revision;
            });
            // A program can be blocked by the card of a request it has already
            // given up; anything else is about what is there.
            const auto isTest = question->asks.front().request.test;
            if (asks.empty() && (answer != Answer::Block || isTest))
            {
                return out;
            }

            const auto client = question->Asker();
            const auto own = client.IsOwnProgram();
            const auto name = question->name;
            const auto keyed = _byId(question->keyed);
            // The test question shows every button and saves nothing.
            if (isTest)
            {
                answer = answer == Answer::Block || answer == Answer::RefuseOnce ? Answer::RefuseOnce : Answer::AllowOnce;
            }
            if (!question->Offers(answer))
            {
                return out;
            }
            std::string key;
            Undo undo;
            undo.allowAll = _allowAllUntil;

            switch (answer)
            {
            case Answer::AllowOnce:
            case Answer::RefuseOnce:
                break;

            case Answer::Always:
            case Answer::AlwaysInThisTab:
            case Answer::OneHour:
            {
                Program rule;
                rule.since = now;
                rule.lastRequest = now;
                rule.requests = asks.size();
                rule.name = name;
                rule.host = client.host;
                rule.path = client.path;
                if (own)
                {
                    rule.tie = client.publisher.empty() ? Tie::File : Tie::Publisher;
                    rule.publisher = client.publisher;
                    rule.hash = client.hash;
                }
                else if (keyed)
                {
                    rule.tie = Tie::Key;
                    rule.keyHash = keyed->keyHash;
                }
                else if (question->CanKeepKey())
                {
                    key = _makeKey();
                    const auto hash = key.empty() ? std::nullopt : HashKey(key);
                    if (!hash)
                    {
                        return out;
                    }
                    rule.tie = Tie::Key;
                    rule.keyHash = *hash;
                    out.keyGiven = true;
                }
                else if (answer == Answer::OneHour)
                {
                    rule.tie = Tie::HostInTab;
                    rule.path.clear();
                }
                else
                {
                    return out;
                }

                rule.temporary = answer != Answer::Always;
                rule.until = answer == Answer::OneHour ? now + Hour : 0;
                const auto inTab = answer == Answer::AlwaysInThisTab || rule.tie == Tie::HostInTab;
                for (const auto& ask : asks)
                {
                    const auto& request = ask.request;
                    if (!question->IsProven() && question->IsFromAnother(ask))
                    {
                        // It only used the same name. It is allowed this once.
                        continue;
                    }
                    if (inTab && request.tab == 0)
                    {
                        // Listing the tabs is not something one tab can allow.
                        continue;
                    }
                    if (!inTab && request.kind != Kind::Act)
                    {
                        rule.kinds[Index(request.kind)] = Rule::Allow;
                        continue;
                    }
                    Grant grant;
                    grant.kind = request.kind;
                    grant.action = request.action;
                    grant.actionName = request.actionName;
                    grant.tab = inTab ? request.tab : 0;
                    grant.tabTitle = inTab ? request.tabTitle : std::wstring{};
                    if (std::find(rule.grants.begin(), rule.grants.end(), grant) == rule.grants.end())
                    {
                        rule.grants.push_back(std::move(grant));
                    }
                }
                if (rule.IsEmpty())
                {
                    return out;
                }
                out.until = rule.until;
                out.program = _merge(std::move(rule), undo);
                break;
            }

            case Answer::EverythingOneHour:
                _allowAllUntil = now + Hour;
                out.until = _allowAllUntil;
                _changes |= ChangedAllowAll;
                break;

            case Answer::Block:
            {
                Program rule;
                rule.since = now;
                rule.lastRequest = now;
                rule.requests = asks.size();
                rule.name = name;
                rule.host = client.host;
                rule.path = client.path;
                rule.kinds.fill(Rule::Block);
                if (own)
                {
                    rule.tie = client.publisher.empty() ? Tie::File : Tie::Publisher;
                    rule.publisher = client.publisher;
                    rule.hash = client.hash;
                    out.program = _merge(std::move(rule), undo);
                }
                else
                {
                    if (name.empty())
                    {
                        if (!keyed)
                        {
                            // Its key was taken back while it waited.
                            return out;
                        }
                        rule.tie = Tie::Key;
                        rule.keyHash = keyed->keyHash;
                    }
                    else if (keyed)
                    {
                        // Its key goes too, or it would only need a new name.
                        const auto hash = keyed->keyHash;
                        std::erase_if(_programs, [&](const Program& program) {
                            const auto same = program.tie == Tie::Key && SameHash(program.keyHash, hash);
                            if (same)
                            {
                                undo.programs.emplace_back(program.id, program);
                            }
                            return same;
                        });
                    }
                    out.program = _merge(std::move(rule), undo);
                }
                break;
            }
            }

            if (!undo.programs.empty() || answer == Answer::EverythingOneHour)
            {
                undo.id = ++_nextUndo;
                out.undo = undo.id;
                ForgetUndo();
                _undo = std::move(undo);
            }
            out.done = true;
            out.requests = static_cast<uint32_t>(asks.size());

            const auto outcome = answer == Answer::Block      ? Outcome::Blocked :
                                 answer == Answer::RefuseOnce ? Outcome::RefusedByYou :
                                                                Outcome::AllowedByYou;
            // The key goes to the program that asked first, once. Another one
            // that used the same name is allowed this time and has none.
            auto giveKey = !key.empty();
            for (const auto& ask : asks)
            {
                const auto takesKey = giveKey && ask.client.SameProcess(client);
                giveKey = giveKey && !takesKey;
                _decide(ask.id, outcome, out.program, takesKey ? key : std::string{});
            }
            if (answer == Answer::Block)
            {
                _refuseBlocked();
            }
            else if (answer == Answer::EverythingOneHour)
            {
                while (!_questions.empty())
                {
                    _decide(_questions.front().asks.front().id, Outcome::AllAllowed);
                }
            }
            return out;
        }

        // × on one of several requests.
        bool LeaveOut(uint64_t id, uint64_t ask, Time now)
        {
            Tick(now);
            const auto question = _find(id);
            if (!question ||
                std::none_of(question->asks.begin(), question->asks.end(), [&](const Ask& a) { return a.id == ask; }))
            {
                return false;
            }
            _decide(ask, Outcome::RefusedByYou);
            return true;
        }

        // Undo puts everything back as it was before the last answer. Once
        // somebody has decided something else, or the programs may have other
        // numbers, that would bring back what is gone for a reason.
        void ForgetUndo() noexcept
        {
            if (_undo.id != 0)
            {
                _undo = {};
                _changes |= ChangedUndo;
            }
        }

        bool CanTakeBack(uint64_t undo) const noexcept
        {
            return undo != 0 && _undo.id == undo;
        }

        // Takes back what the last answer saved. What was already done with it
        // stays done.
        bool TakeBack(uint64_t undo)
        {
            if (!CanTakeBack(undo))
            {
                return false;
            }
            for (auto& [id, before] : _undo.programs)
            {
                std::erase_if(_programs, [&](const Program& program) { return program.id == id; });
                if (before)
                {
                    _programs.push_back(std::move(*before));
                }
            }
            if (_allowAllUntil != _undo.allowAll)
            {
                _allowAllUntil = _undo.allowAll;
                _changes |= ChangedAllowAll;
            }
            ForgetUndo();
            _changes |= ChangedPrograms;
            return true;
        }

        // ---- everything, for a while -----------------------------------------

        void AllowAll(Time duration, Time now)
        {
            if (duration <= 0 || duration > 12 * Hour)
            {
                return;
            }
            Tick(now);
            ForgetUndo();
            _allowAllUntil = now + duration;
            _changes |= ChangedAllowAll;
            while (!_questions.empty())
            {
                _decide(_questions.front().asks.front().id, Outcome::AllAllowed);
            }
        }

        void StopAllowAll()
        {
            ForgetUndo();
            if (_allowAllUntil != 0)
            {
                _allowAllUntil = 0;
                _changes |= ChangedAllowAll;
            }
        }

        Time AllowAllUntil() const noexcept { return _allowAllUntil; }

        // ---- the Settings, in a process of their own -------------------------

        // What the process with the terminals has besides the file
        // (OutsideControlShare.h). That one decides, and this one shows it.
        void Show(Time allowAllUntil, std::vector<Program> temporary, std::vector<Entry> asked)
        {
            _allowAllUntil = allowAllUntil;
            std::erase_if(_programs, [](const Program& program) { return program.temporary; });
            for (auto& program : temporary)
            {
                program.temporary = true;
                _programs.push_back(std::move(program));
            }
            _activity.assign(std::make_move_iterator(asked.begin()), std::make_move_iterator(asked.end()));
            _changes |= ChangedAllowAll | ChangedPrograms | ChangedActivity;
        }

        // Those of them that Forget would take away with this one.
        std::vector<uint64_t> TemporaryLike(uint64_t id) const
        {
            std::vector<uint64_t> out;
            const auto found = std::find_if(_programs.begin(), _programs.end(), [&](const Program& program) { return program.id == id; });
            if (found != _programs.end())
            {
                for (const auto& other : _programs)
                {
                    if (other.temporary && (other.id == id || (found->tie == Tie::Key && other.tie == Tie::Key && SameHash(other.keyHash, found->keyHash))))
                    {
                        out.push_back(other.id);
                    }
                }
            }
            return out;
        }

        // ---- programs --------------------------------------------------------

        const std::vector<Program>& Programs() const noexcept { return _programs; }

        // One of the four rows of a program. A program known only by a name
        // can't be allowed anything: anybody can use that name.
        bool SetProgramKind(uint64_t id, Kind kind, Rule rule)
        {
            const auto program = _byId(id);
            if (!program || program->tie == Tie::HostInTab || (program->tie == Tie::Name && rule != Rule::Block && rule != Rule::Unset))
            {
                return false;
            }
            ForgetUndo();
            program->kinds[Index(kind)] = rule;
            if (rule != Rule::Unset)
            {
                // The row speaks for the whole kind now.
                std::erase_if(program->grants, [&](const Grant& grant) { return grant.kind == kind; });
            }
            if (program->IsEmpty())
            {
                return Forget(id);
            }
            _refuseBlocked();
            _changes |= ChangedPrograms;
            return true;
        }

        // Stop allowing, Unblock, or Take the key back.
        bool Forget(uint64_t id)
        {
            const auto program = _byId(id);
            if (!program)
            {
                return false;
            }
            ForgetUndo();
            const auto tie = program->tie;
            const auto keyHash = program->keyHash;
            std::erase_if(_programs, [&](const Program& other) {
                return other.id == id || (tie == Tie::Key && other.tie == Tie::Key && SameHash(other.keyHash, keyHash));
            });
            _changes |= ChangedPrograms;
            return true;
        }

        // A program somebody chose in Settings, or "Always allow" and "Block"
        // on a past request. Returns 0 for a host: it needs a key, and a past
        // request can't be given one.
        uint64_t AddProgram(const Client& client, std::optional<Kind> allow, const std::wstring& action, const std::wstring& actionName, Time now)
        {
            if (!client.IsOwnProgram())
            {
                return 0;
            }
            if (!allow)
            {
                for (const auto program : _matching(client, {}, std::nullopt))
                {
                    if (!program->temporary && _isWhereItWas(client, *program))
                    {
                        return program->id;
                    }
                }
            }
            Program rule;
            rule.tie = client.publisher.empty() ? Tie::File : Tie::Publisher;
            rule.name = ShownName(client, {});
            rule.path = client.path;
            rule.publisher = client.publisher;
            rule.hash = client.hash;
            rule.since = now;
            if (allow && *allow == Kind::Act && !action.empty())
            {
                rule.grants.push_back({ Kind::Act, action, actionName, 0, {} });
            }
            else if (allow)
            {
                rule.kinds[Index(*allow)] = Rule::Allow;
            }
            else
            {
                rule.kinds.fill(Rule::Ask);
                rule.kinds[Index(Kind::See)] = Rule::Unset;
            }
            ForgetUndo();
            Undo undo;
            return _merge(std::move(rule), undo);
        }

        uint64_t BlockProgram(const Client& client, std::wstring_view caller, Time now)
        {
            Program rule;
            rule.name = ShownName(client, caller);
            rule.host = client.host;
            rule.path = client.path;
            rule.since = now;
            rule.kinds.fill(Rule::Block);
            if (client.IsOwnProgram())
            {
                rule.tie = client.publisher.empty() ? Tie::File : Tie::Publisher;
                rule.publisher = client.publisher;
                rule.hash = client.hash;
            }
            else if (rule.name.empty())
            {
                return 0;
            }
            ForgetUndo();
            Undo undo;
            const auto id = _merge(std::move(rule), undo);
            _refuseBlocked();
            return id;
        }

        // "Make a key for a script": everything asks until its rows are set.
        std::string AddKey(std::wstring_view name, Time now, uint64_t& id)
        {
            id = 0;
            auto key = _makeKey();
            const auto hash = key.empty() ? std::nullopt : HashKey(key);
            if (!hash)
            {
                return {};
            }
            Program rule;
            rule.tie = Tie::Key;
            rule.host = Host::Other;
            rule.name = NameFromCaller(name);
            rule.keyHash = *hash;
            rule.since = now;
            rule.kinds[Index(Kind::Type)] = Rule::Ask;
            ForgetUndo();
            Undo undo;
            id = _merge(std::move(rule), undo);
            return key;
        }

        // "Only in this tab" ends with the tab, and so does a question about it.
        void TabClosed(uint64_t tab, Time now)
        {
            if (tab == 0)
            {
                return;
            }
            Tick(now);
            for (auto& program : _programs)
            {
                if (std::erase_if(program.grants, [&](const Grant& grant) { return grant.tab == tab; }))
                {
                    ForgetUndo();
                    _changes |= ChangedPrograms;
                }
            }
            std::erase_if(_programs, [](const Program& program) { return program.temporary && program.IsEmpty(); });

            std::vector<uint64_t> gone;
            for (const auto& question : _questions)
            {
                for (const auto& ask : question.asks)
                {
                    if (ask.request.tab == tab)
                    {
                        gone.push_back(ask.id);
                    }
                }
            }
            for (const auto ask : gone)
            {
                _decide(ask, Outcome::NotAsked, 0, {}, "no-such-pane");
            }
        }

        // ---- the first start after the update --------------------------------

        // Who used the pipe lately, for one question about all of them. Called
        // with what the log knows; nobody is allowed anything by this.
        void OfferFirstStart(const std::vector<Used>& used, Time now)
        {
            if (_settings.firstStartDone)
            {
                return;
            }
            _candidates.clear();
            for (const auto& one : used)
            {
                if (one.when > now || now - one.when > FirstStartShown || one.kind == Kind::See)
                {
                    continue;
                }
                auto found = std::find_if(_candidates.begin(), _candidates.end(), [&](const Candidate& candidate) { return _isIn(candidate, one.client, one.name); });
                if (found == _candidates.end())
                {
                    Candidate candidate;
                    candidate.id = _candidates.size() + 1;
                    candidate.name = one.name;
                    candidate.names.push_back(one.name);
                    candidate.client = one.client;
                    candidate.canKeep = one.client.IsOwnProgram();
                    _candidates.push_back(std::move(candidate));
                    found = std::prev(_candidates.end());
                }
                found->requests++;
                found->last = std::max(found->last, one.when);
                if (one.kind != Kind::Act)
                {
                    found->kinds[Index(one.kind)] = true;
                }
                else if (!one.action.empty() && std::none_of(found->actions.begin(), found->actions.end(), [&](const auto& action) { return action.first == one.action; }))
                {
                    found->actions.emplace_back(one.action, one.actionName);
                }
                found->ticked = found->canKeep && !found->client.publisher.empty() && now - found->last <= FirstStartTicked;
            }
            _joinCandidates();
            // What a script did once is no habit. It asks if it comes back.
            std::erase_if(_candidates, [](const Candidate& candidate) { return !candidate.canKeep && candidate.requests < 2; });
            for (auto& candidate : _candidates)
            {
                for (const auto& known : _keeps)
                {
                    if (_isIn(candidate, known.client, known.name))
                    {
                        candidate.key = known.keeps;
                    }
                }
            }
            // Those with something to decide first.
            std::stable_sort(_candidates.begin(), _candidates.end(), [](const Candidate& a, const Candidate& b) { return a.canKeep != b.canKeep ? a.canKeep : a.last > b.last; });
            if (_candidates.empty())
            {
                _settings.firstStartDone = true;
                _changes |= ChangedSettings;
            }
            _changes |= ChangedFirstStart;
        }

        const std::vector<Candidate>& FirstStart() const noexcept { return _candidates; }

        // "Keep n allowed", or none of them for "Ask for all" and ×. Each is
        // allowed what it did before, and no more.
        void AnswerFirstStart(const std::vector<uint64_t>& keep, Time now)
        {
            ForgetUndo();
            for (const auto& candidate : _candidates)
            {
                if (!candidate.canKeep || std::find(keep.begin(), keep.end(), candidate.id) == keep.end())
                {
                    continue;
                }
                Program rule;
                rule.tie = candidate.client.publisher.empty() ? Tie::File : Tie::Publisher;
                rule.name = ShownName(candidate.client, {});
                rule.path = candidate.client.path;
                rule.publisher = candidate.client.publisher;
                rule.hash = candidate.client.hash;
                rule.since = now;
                rule.lastRequest = candidate.last;
                rule.requests = candidate.requests;
                for (size_t i = 0; i < KindCount; i++)
                {
                    rule.kinds[i] = candidate.kinds[i] ? Rule::Allow : Rule::Unset;
                }
                for (const auto& [action, actionName] : candidate.actions)
                {
                    rule.grants.push_back({ Kind::Act, action, actionName, 0, {} });
                }
                if (!rule.IsEmpty())
                {
                    Undo undo;
                    _merge(std::move(rule), undo);
                }
            }
            _candidates.clear();
            _keeps.clear();
            _settings.firstStartDone = true;
            _changes |= ChangedFirstStart | ChangedSettings;
        }

        // ---- the list --------------------------------------------------------

        // Whether a yes to this also covers one Enter sent right behind it. Not
        // if it brings its own.
        static bool CoversEnter(const Request& request) noexcept
        {
            return request.op == L"send-input" && !request.text.ends_with(L'\r') && !request.text.ends_with(L'\n');
        }

        // A request is over: what became of it, for the list. A text that was
        // typed because somebody just said yes covers the Enter behind it.
        void Finished(const Client& client, const Request& request, const Decision& decision, bool ok, std::wstring result, Time started, Time now)
        {
            const auto name = ShownName(client, request.caller);
            const auto keyHash = _keyOf(request);
            if (ok && CoversEnter(request) &&
                (decision.outcome == Outcome::AllowedByYou || decision.outcome == Outcome::AllowedNextTime))
            {
                _enters.push_back({ client, _who(client, name, _matching(client, name, keyHash), keyHash), request.pane, request.session, now + EnterTime });
            }

            if (ok && request.kind != Kind::See && decision.outcome != Outcome::AlreadyInFront)
            {
                _used(client, name, now);
            }

            Entry entry;
            entry.id = ++_nextEntry;
            entry.when = now;
            entry.request = request;
            entry.request.origin = CleanOrigin(request.origin);
            entry.client = client;
            const auto keyed = client.host == Host::Unknown ? nullptr : _programWithKey(keyHash);
            entry.name = keyed && !keyed->name.empty() ? keyed->name : NameToShow(name, entry.request.origin, client.IsOwnProgram() || keyed);
            entry.sentWith = entry.name == name ? std::wstring{} : name;
            entry.decision = decision;
            entry.waited = decision.ask != 0 ? now - started : 0;
            entry.ok = ok;
            entry.result = std::move(result);
            // No key leaves here, whichever field it was put in.
            entry.request.key.clear();
            entry.decision.key.clear();
            for (auto* field : { &entry.request.text, &entry.request.action, &entry.request.needle })
            {
                entry.cut |= CutTo(*field, MaxListedText);
            }
            for (auto* field : { &entry.request.text, &entry.request.action, &entry.request.actionName, &entry.request.needle })
            {
                auto clean = RedactKeys(*field);
                entry.cut |= clean != *field;
                *field = std::move(clean);
            }
            for (auto* field : { &entry.request.ends, &entry.request.reason, &entry.request.caller, &entry.request.tabTitle, &entry.client.looksLike, &entry.name, &entry.sentWith })
            {
                *field = RedactKeys(*field);
            }
            entry.cut |= request.tooLong;
            // "Allow next time" is a yes to what the list shows, so not to
            // something it doesn't show whole. Nobody has said no to what nobody
            // answered.
            entry.same = IsUnanswered(decision.outcome) && !entry.cut ? _sameAs(client, name, request) : std::wstring{};
            _activity.push_front(std::move(entry));
            if (IsUnanswered(decision.outcome))
            {
                // The card of it may still be there and wants this entry.
                _changes |= ChangedQuestions;
            }
            if (_activity.size() > MaxActivity)
            {
                _activity.pop_back();
            }
            _unseen = std::min(_unseen + 1, MaxActivity);
            _changes |= ChangedActivity;
        }

        // Newest first.
        const std::deque<Entry>& Activity() const noexcept { return _activity; }
        size_t Unseen() const noexcept { return _unseen; }
        void MarkSeen() noexcept
        {
            if (_unseen != 0 || Missed() != 0)
            {
                _unseen = 0;
                _missedSeen = _nextEntry;
                _changes |= ChangedActivity;
            }
        }

        // Refused without anybody having said no, since somebody last looked.
        size_t Missed() const noexcept
        {
            return static_cast<size_t>(std::count_if(_activity.begin(), _activity.end(), [&](const Entry& entry) {
                return entry.id > _missedSeen && IsUnanswered(entry.decision.outcome);
            }));
        }

        // Refused because nobody was there, since this was last closed.
        std::vector<const Entry*> RefusedWhileAway() const
        {
            std::vector<const Entry*> out;
            for (const auto& entry : _activity)
            {
                if (entry.id > _awaySeen && entry.decision.outcome == Outcome::Away)
                {
                    out.push_back(&entry);
                }
            }
            return out;
        }

        void ForgetRefusedWhileAway() noexcept
        {
            _awaySeen = _nextEntry;
            _missedSeen = _nextEntry;
            _changes |= ChangedActivity;
        }

        // The same request again goes through once, until midnight.
        bool AllowNextTime(uint64_t entry, bool allow, Time midnight)
        {
            for (auto& one : _activity)
            {
                if (one.id == entry && !one.same.empty())
                {
                    std::erase_if(_nextTime, [&](const NextTime& next) { return next.entry == entry; });
                    if (allow)
                    {
                        _nextTime.push_back({ entry, one.same, midnight });
                    }
                    one.nextTime = allow;
                    _changes |= ChangedActivity;
                    return true;
                }
            }
            return false;
        }

        static constexpr size_t Index(Kind kind) noexcept { return static_cast<size_t>(kind); }

    private:
        struct Undo
        {
            uint64_t id{ 0 };
            Time allowAll{ 0 };
            std::vector<std::pair<uint64_t, std::optional<Program>>> programs;
        };

        struct Enter
        {
            Client client;
            std::wstring who;
            uint64_t pane;
            std::wstring session;
            Time until;
        };

        struct NextTime
        {
            uint64_t entry;
            std::wstring same;
            Time until;
        };

        // What a program said about keys, for the row of its name.
        struct Known
        {
            Client client;
            std::wstring name;
            Keeps keeps;
        };

        // Whether this row is about that program. Only rows are told apart by
        // this: it allows nobody anything.
        static bool _isIn(const Candidate& candidate, const Client& client, const std::wstring& name)
        {
            return client.IsOwnProgram() ? candidate.canKeep && details::SameNoCase(candidate.client.path, client.path) :
                                           !candidate.canKeep && candidate.client.host == client.host &&
                                               std::any_of(candidate.names.begin(), candidate.names.end(), [&](const std::wstring& one) { return details::SameNoCase(one, name); });
        }

        // One row for what looks like two names of one script in one place. The
        // shorter name is the one people know.
        void _joinCandidates()
        {
            for (size_t i = 0; i < _candidates.size(); i++)
            {
                for (auto j = i + 1; j < _candidates.size();)
                {
                    auto& one = _candidates[i];
                    auto& other = _candidates[j];
                    if (one.canKeep || other.canKeep || one.client.host != other.client.host || one.client.host == Host::Unknown || !IsSameFamily(one.name, other.name))
                    {
                        j++;
                        continue;
                    }
                    if (other.name.size() < one.name.size())
                    {
                        one.name = other.name;
                    }
                    one.names.insert(one.names.end(), other.names.begin(), other.names.end());
                    for (size_t kind = 0; kind < KindCount; kind++)
                    {
                        one.kinds[kind] = one.kinds[kind] || other.kinds[kind];
                    }
                    for (const auto& action : other.actions)
                    {
                        if (std::find(one.actions.begin(), one.actions.end(), action) == one.actions.end())
                        {
                            one.actions.push_back(action);
                        }
                    }
                    one.last = std::max(one.last, other.last);
                    one.requests += other.requests;
                    _candidates.erase(_candidates.begin() + j);
                    // The name may be shorter now, and be the start of more.
                    j = i + 1;
                }
            }
        }

        // Whether a script can keep a key is only known once it asks.
        void _learnKey(const Client& client, const std::wstring& name, const Request& request)
        {
            static constexpr size_t MaxKnown = 64;

            if (_settings.firstStartDone || client.IsOwnProgram() || client.host == Host::Unknown || name.empty())
            {
                return;
            }
            const auto keeps = request.canKeepKey || LooksLikeKey(BareKey(request.key)) ? Keeps::Can : Keeps::Cannot;
            std::erase_if(_keeps, [&](const Known& known) { return known.client.host == client.host && details::SameNoCase(known.name, name); });
            if (_keeps.size() >= MaxKnown)
            {
                _keeps.erase(_keeps.begin());
            }
            _keeps.push_back({ client, name, keeps });
            for (auto& candidate : _candidates)
            {
                if (_isIn(candidate, client, name) && candidate.key != keeps)
                {
                    candidate.key = keeps;
                    _changes |= ChangedFirstStart;
                }
            }
        }

        // The row says when it was last there. Those with a box stay where they
        // are: somebody may be about to press one.
        void _used(const Client& client, const std::wstring& name, Time now)
        {
            const auto found = std::find_if(_candidates.begin(), _candidates.end(), [&](const Candidate& candidate) { return _isIn(candidate, client, name); });
            if (found == _candidates.end())
            {
                return;
            }
            found->last = std::max(found->last, now);
            const auto rest = std::find_if(_candidates.begin(), _candidates.end(), [](const Candidate& candidate) { return !candidate.canKeep; });
            std::stable_sort(rest, _candidates.end(), [](const Candidate& a, const Candidate& b) { return a.last > b.last; });
            _changes |= ChangedFirstStart;
        }

        // Keeps what ran out for as long as nothing else is asked.
        void _keepOver(Question question, Outcome outcome)
        {
            if (_questions.empty())
            {
                question.ended = outcome;
                _over = std::move(question);
            }
        }

        // A key keeps its name. An agent is only named if everything in the
        // question comes from it.
        void _callIt(Question& question)
        {
            const auto keyed = _byId(question.keyed);
            const auto& first = question.asks.front().request.origin;
            const auto isOne = std::all_of(question.asks.begin(), question.asks.end(), [&](const Ask& ask) {
                return ask.request.origin.by == first.by && ask.request.origin.app == first.app;
            });
            question.shown = keyed && !keyed->name.empty() ? keyed->name : NameToShow(question.name, isOne ? first : Origin{}, question.IsProven());
        }

        // For a program Windows can't name, a key only tells whether it is
        // blocked: see _rule and Offers.
        static std::optional<Hash> _keyOf(const Request& request) noexcept
        {
            const auto key = BareKey(request.key);
            return LooksLikeKey(key) ? HashKey(key) : std::nullopt;
        }

        // Whoever it is about has asked once more.
        static void _count(const std::vector<Program*>& matches, Time now) noexcept
        {
            for (const auto program : matches)
            {
                program->lastRequest = now;
                program->requests++;
            }
        }

        // Rules 3 to 6: blocked, everything allowed, a saved answer, the
        // setting. Nothing if it is to be asked. `anyTab`: what is allowed in
        // some tab counts as allowed.
        std::optional<Decision> _rule(const Client& client, const Request& request, const std::vector<Program*>& matches, Time now, bool anyTab) const
        {
            Decision decision;
            const auto say = [&](Verdict verdict, Outcome outcome, const Program* program = nullptr, Time at = 0) {
                decision.verdict = verdict;
                decision.outcome = outcome;
                decision.program = program ? program->id : 0;
                decision.at = at;
                return decision;
            };

            for (const auto program : matches)
            {
                if (program->IsBlocked())
                {
                    return say(Verdict::Refused, Outcome::Blocked, program, program->since);
                }
            }

            if (_allowAllUntil > now)
            {
                return say(Verdict::Allowed, Outcome::AllAllowed, nullptr, _allowAllUntil);
            }

            // A saved answer, or else the setting for that kind.
            const Program* answer = nullptr;
            auto exact = false;
            auto rule = _saved(client, matches, request.kind, request, answer, &exact, anyTab);
            rule = rule == Rule::Unset ? _settings.kinds[Index(request.kind)] : rule;
            for (const auto& [does, kind] : { std::pair{ request.alsoTypes, Kind::Type }, std::pair{ request.alsoFront, Kind::Front } })
            {
                if (request.kind != Kind::Act || !does)
                {
                    continue;
                }
                // Whichever is stricter. A yes to exactly this action was a yes
                // to that as well.
                const Program* by = nullptr;
                auto also = _saved(client, matches, kind, request, by, nullptr, anyTab);
                also = also == Rule::Unset ? _settings.kinds[Index(kind)] : also;
                if ((also == Rule::Block && rule != Rule::Block) || (also == Rule::Ask && rule == Rule::Allow && !exact))
                {
                    rule = also;
                    answer = by;
                }
            }
            if (rule == Rule::Block)
            {
                return answer ? say(Verdict::Refused, Outcome::Blocked, answer, answer->since) :
                                say(Verdict::Refused, Outcome::RefusedBySetting);
            }
            // Whoever hides what it is doesn't get what somebody else was
            // allowed.
            if (rule == Rule::Allow && (!answer || client.host != Host::Unknown))
            {
                return !answer           ? say(Verdict::Allowed, Outcome::AllowedBySetting) :
                       answer->temporary ? say(Verdict::Allowed, Outcome::AllowedForNow, answer, answer->until) :
                                           say(Verdict::Allowed, Outcome::AlwaysAllowed, answer, answer->since);
            }
            return std::nullopt;
        }

        static bool _isToFront(const Request& request) noexcept
        {
            return request.op == L"focus-pane" && !request.test;
        }

        // Whether it may find out what is on the screen without a question.
        bool _maySee(const Client& client, const Request& request, const std::vector<Program*>& matches) const
        {
            const Program* by = nullptr;
            const auto see = _saved(client, matches, Kind::See, request, by);
            return (see == Rule::Allow && client.host != Host::Unknown) || (see == Rule::Unset && _settings.kinds[Index(Kind::See)] == Rule::Allow);
        }

        // To bring a tab to the front that is there already. A quick answer to
        // that says what is in front, so only somebody who may see it gets one.
        bool _changesNothing(const Client& client, const Request& request, const std::vector<Program*>& matches) const
        {
            return _isToFront(request) && request.failsWith.empty() && _maySee(client, request, matches);
        }

        // Every saved answer that is about this program.
        std::vector<Program*> _matching(const Client& client, const std::wstring& name, const std::optional<Hash>& keyHash)
        {
            const auto own = client.IsOwnProgram();
            std::vector<Program*> out;
            for (auto& program : _programs)
            {
                auto same = false;
                switch (program.tie)
                {
                case Tie::Publisher:
                    same = own && !client.publisher.empty() && client.publisher == program.publisher && details::SameNoCase(client.path, program.path);
                    break;
                case Tie::File:
                    same = own && client.publisher.empty() && !client.hash.empty() && client.hash == program.hash;
                    break;
                case Tie::Key:
                    same = keyHash && SameHash(*keyHash, program.keyHash);
                    break;
                case Tie::Name:
                    same = !own && !name.empty() && details::SameNoCase(name, program.name);
                    break;
                case Tie::HostInTab:
                    same = !own && client.host == program.host && client.host != Host::Unknown && client.host != Host::None;
                    break;
                }
                if (same)
                {
                    out.push_back(&program);
                }
            }
            return out;
        }

        Program* _programWithKey(const std::optional<Hash>& keyHash)
        {
            Program* found = nullptr;
            for (auto& program : _programs)
            {
                if (keyHash && program.tie == Tie::Key && SameHash(*keyHash, program.keyHash) && (!found || found->temporary))
                {
                    found = &program;
                }
            }
            return found;
        }

        // A file nobody signed is known by its contents, and those may load
        // whatever lies beside them. So a copy somewhere else is allowed
        // nothing, and is blocked all the same.
        static bool _isWhereItWas(const Client& client, const Program& program) noexcept
        {
            return program.tie != Tie::File || details::SameNoCase(client.path, program.path);
        }

        // What the saved answers say about one kind. A refusal wins over a
        // permission, and a permission over "ask".
        // `exact`: the permission is for this action and no other.
        static Rule _saved(const Client& client, const std::vector<Program*>& matches, Kind kind, const Request& request, const Program*& by, bool* exact = nullptr, bool anyTab = false)
        {
            auto out = Rule::Unset;
            for (const auto program : matches)
            {
                auto rule = program->kinds[Index(kind)];
                if (rule != Rule::Block)
                {
                    if (!_isWhereItWas(client, *program))
                    {
                        continue;
                    }
                    for (const auto& grant : program->grants)
                    {
                        // One for something that ends programs is from another
                        // time, or was written into the file.
                        if (grant.kind == kind && !(kind == Kind::Act && request.closes) && (grant.tab == 0 || grant.tab == request.tab || anyTab) && (kind != Kind::Act || grant.action == request.action))
                        {
                            rule = Rule::Allow;
                            if (exact)
                            {
                                *exact = kind == Kind::Act;
                            }
                        }
                    }
                }
                const auto stronger = rule == Rule::Block || (rule == Rule::Allow && out != Rule::Block && out != Rule::Allow) || (rule == Rule::Ask && out == Rule::Unset);
                if (stronger)
                {
                    out = rule;
                    by = program;
                }
            }
            return out;
        }

        // What makes two requests come from "one program".
        static std::wstring _who(const Client& client, const std::wstring& name, const std::vector<Program*>& matches, const std::optional<Hash>& keyHash)
        {
            if (keyHash && client.host != Host::Unknown)
            {
                for (const auto program : matches)
                {
                    if (program->tie == Tie::Key)
                    {
                        const auto hex = ToHex(program->keyHash);
                        return L"key|" + std::wstring{ hex.begin(), hex.end() };
                    }
                }
            }
            if (client.IsOwnProgram())
            {
                return L"file|" + details::LowerInvariant(client.path) + L"|" + client.publisher + L"|" + std::wstring{ client.hash.begin(), client.hash.end() };
            }
            auto who = L"name|" + std::to_wstring(static_cast<int>(client.host)) + L"|" + details::LowerInvariant(client.path) + L"|" + details::LowerInvariant(name);
            if (client.host == Host::Unknown || name.empty())
            {
                who += L"|" + std::to_wstring(client.pid) + L"|" + std::to_wstring(client.started);
            }
            return who;
        }

        static std::wstring _sameAs(const Client& client, const std::wstring& name, const Request& request)
        {
            if (client.host == Host::Unknown)
            {
                return {};
            }
            auto out = _who(client, name, {}, std::nullopt) + L"|" + std::to_wstring(request.pane);
            // Lengths in front, so that no text can pose as the next field.
            for (const auto* field : { &request.op, &request.session, &request.target, &request.text, &request.action, &request.needle, &request.ends, &request.closing })
            {
                // The pane is the session. Its address may have changed.
                if (field == &request.target && !request.session.empty())
                {
                    continue;
                }
                out += L"|" + std::to_wstring(field->size()) + L":" + *field;
            }
            return out;
        }

        bool _takeNextTime(const std::wstring& same, Time now)
        {
            const auto found = same.empty() ? _nextTime.end() : std::find_if(_nextTime.begin(), _nextTime.end(), [&](const NextTime& next) { return next.same == same && next.until > now; });
            if (found == _nextTime.end())
            {
                return false;
            }
            for (auto& entry : _activity)
            {
                if (entry.id == found->entry)
                {
                    entry.nextTime = false;
                }
            }
            _nextTime.erase(found);
            return true;
        }

        // One Enter, in the pane the text went to, from the program that typed
        // it: the same process, or one that shows it is the same program.
        bool _takeEnter(const Client& client, const std::wstring& who, const Request& request, Time now)
        {
            if (request.op != L"send-input" || !IsEnter(request.text) || request.session.empty())
            {
                return false;
            }
            const auto found = std::find_if(_enters.begin(), _enters.end(), [&](const Enter& enter) {
                return enter.until > now && enter.pane == request.pane && enter.session == request.session &&
                       (client.SameProcess(enter.client) || (enter.who == who && !who.starts_with(L"name|")));
            });
            if (found == _enters.end())
            {
                return false;
            }
            _enters.erase(found);
            return true;
        }

        Decision _ask(const Client& client, Request request, const std::wstring& name, const Program* keyed, Time now, std::wstring who = L"test")
        {
            Decision decision;
            size_t waiting = 0;
            for (const auto& question : _questions)
            {
                waiting += question.asks.size();
            }
            auto question = std::find_if(_questions.begin(), _questions.end(), [&](const Question& other) { return other.who == who; });
            if (waiting >= MaxWaiting || (question != _questions.end() && question->asks.size() >= MaxWaitingPerProgram))
            {
                decision.outcome = Outcome::Busy;
                return decision;
            }
            if (question == _questions.end())
            {
                Question fresh;
                fresh.id = ++_nextQuestion;
                fresh.who = std::move(who);
                fresh.name = name;
                fresh.keyed = keyed ? keyed->id : 0;
                fresh.deadline = now + static_cast<Time>(_settings.noAnswerSeconds) * Second;
                _questions.push_back(std::move(fresh));
                question = std::prev(_questions.end());
                _over.reset();
            }
            question->revision++;

            Ask ask;
            ask.id = ++_nextAsk;
            ask.revision = question->revision;
            ask.placed = question->revision;
            ask.at = now;
            ask.tabStayed = request.tabInFront;
            ask.client = client;
            ask.request = std::move(request);
            decision.verdict = Verdict::Waiting;
            decision.ask = ask.id;
            question->asks.push_back(std::move(ask));
            _callIt(*question);
            _changes |= ChangedQuestions;
            return decision;
        }

        Question* _find(uint64_t id)
        {
            const auto found = std::find_if(_questions.begin(), _questions.end(), [&](const Question& question) { return question.id == id; });
            return found == _questions.end() ? nullptr : &*found;
        }

        Program* _byId(uint64_t id)
        {
            const auto found = id == 0 ? _programs.end() : std::find_if(_programs.begin(), _programs.end(), [&](const Program& program) { return program.id == id; });
            return found == _programs.end() ? nullptr : &*found;
        }

        // Takes a request off its question and tells whoever waits.
        void _decide(uint64_t ask, Outcome outcome, uint64_t program = 0, std::string key = {}, std::string error = {})
        {
            for (auto question = _questions.begin(); question != _questions.end(); ++question)
            {
                const auto found = std::find_if(question->asks.begin(), question->asks.end(), [&](const Ask& one) { return one.id == ask; });
                if (found == question->asks.end())
                {
                    continue;
                }
                std::optional<Question> over;
                if (outcome == Outcome::HungUp && question->asks.size() == 1)
                {
                    over = *question;
                }
                const auto after = question->asks.erase(found);
                if (question->asks.empty())
                {
                    _questions.erase(question);
                    if (over)
                    {
                        _keepOver(std::move(*over), outcome);
                    }
                }
                else
                {
                    // What was behind it moves up to where something else was,
                    // so it has to be shown there and rest again. With the first
                    // one gone, that is all of them, and the program in front
                    // may be another one. What stays where it is goes on: a
                    // program that joins and leaves can't keep it from being
                    // allowed.
                    question->revision++;
                    for (auto left = after; left != question->asks.end(); ++left)
                    {
                        left->placed = question->revision;
                        left->shownAt = 0;
                    }
                    question->deadline = std::max(question->deadline, question->asks.front().at + static_cast<Time>(_settings.noAnswerSeconds) * Second);
                    _callIt(*question);
                }
                _changes |= ChangedQuestions;
                _tell(ask, outcome, program, std::move(key), std::move(error));
                return;
            }
        }

        void _tell(uint64_t ask, Outcome outcome, uint64_t program = 0, std::string key = {}, std::string error = {})
        {
            Decision decision;
            decision.verdict = outcome == Outcome::AllowedByYou || outcome == Outcome::AllAllowed || outcome == Outcome::AlreadyInFront ? Verdict::Allowed : Verdict::Refused;
            decision.outcome = outcome;
            decision.ask = ask;
            decision.program = program;
            decision.key = std::move(key);
            decision.error = std::move(error);
            decision.at = outcome == Outcome::AllAllowed ? _allowAllUntil : 0;
            if (_decided)
            {
                _decided(decision);
            }
        }

        // Whoever has just been blocked is not kept waiting.
        void _refuseBlocked()
        {
            std::vector<uint64_t> blocked;
            for (const auto& question : _questions)
            {
                for (const auto& ask : question.asks)
                {
                    const auto name = ShownName(ask.client, ask.request.caller);
                    const auto matches = ask.request.test ? std::vector<Program*>{} : _matching(ask.client, name, _keyOf(ask.request));
                    const Program* by = nullptr;
                    if (_saved(ask.client, matches, ask.request.kind, ask.request, by) == Rule::Block ||
                        (ask.request.alsoTypes && _saved(ask.client, matches, Kind::Type, ask.request, by) == Rule::Block) ||
                        (ask.request.alsoFront && _saved(ask.client, matches, Kind::Front, ask.request, by) == Rule::Block))
                    {
                        blocked.push_back(ask.id);
                    }
                }
            }
            for (const auto ask : blocked)
            {
                _decide(ask, Outcome::Blocked);
            }
        }

        // Adds to the saved answer for the same program, or starts one.
        uint64_t _merge(Program rule, Undo& undo)
        {
            _changes |= ChangedPrograms;
            for (auto& program : _programs)
            {
                if (program.temporary != rule.temporary || program.until != rule.until)
                {
                    continue;
                }
                if (!details::SameProgram(program, rule))
                {
                    continue;
                }
                undo.programs.emplace_back(program.id, program);
                const auto wasBlocked = program.IsBlocked();
                for (size_t i = 0; i < KindCount; i++)
                {
                    if (rule.kinds[i] != Rule::Unset)
                    {
                        program.kinds[i] = rule.kinds[i];
                    }
                }
                if (rule.IsBlocked())
                {
                    program.grants.clear();
                }
                for (auto& grant : rule.grants)
                {
                    if (std::find(program.grants.begin(), program.grants.end(), grant) == program.grants.end())
                    {
                        program.grants.push_back(std::move(grant));
                    }
                }
                if (wasBlocked != program.IsBlocked())
                {
                    program.since = rule.since;
                }
                program.lastRequest = std::max(program.lastRequest, rule.lastRequest);
                return program.id;
            }

            rule.id = rule.temporary ? FirstTemporary + ++_nextTemporary : _nextProgram++;
            undo.programs.emplace_back(rule.id, std::nullopt);
            const auto id = rule.id;
            _programs.push_back(std::move(rule));
            return id;
        }

        // Far from the saved ones: another Mullion may have saved more of those
        // by the next time the file is read.
        static constexpr uint64_t FirstTemporary = uint64_t{ 1 } << 48;

        DecidedCallback _decided;
        std::function<std::string()> _makeKey;
        Settings _settings;
        std::vector<Program> _programs;
        std::vector<Question> _questions;
        std::optional<Question> _over;
        // Until when one focus-pane is the answer to a link. Never saved.
        Time _linkUntil{ 0 };
        std::vector<Enter> _enters;
        std::vector<NextTime> _nextTime;
        std::vector<Candidate> _candidates;
        std::vector<Known> _keeps;
        std::deque<Entry> _activity;
        Undo _undo;
        Time _allowAllUntil{ 0 };
        size_t _unseen{ 0 };
        uint64_t _awaySeen{ 0 };
        uint64_t _missedSeen{ 0 };
        uint32_t _changes{ 0 };
        uint64_t _nextProgram{ 1 };
        uint64_t _nextTemporary{ 0 };
        uint64_t _nextQuestion{ 0 };
        uint64_t _nextAsk{ 0 };
        uint64_t _nextEntry{ 0 };
        uint64_t _nextUndo{ 0 };
    };
}
