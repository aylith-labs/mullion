// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What a link card says first: one state in one word, what is asked of the user,
// who, when, the number and the checks. Each service spells these its own way, and
// this is the only place that knows how. It reads what the integration already
// fetched, by the same "step:/pointer" paths its manifest uses.

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace Microsoft::Terminal::LinkCards
{
    // In the order of Control's enums, so they can be cast.
    enum class StateColor
    {
        Gray,
        Green,
        Purple,
        Yellow,
        Blue,
        Red
    };
    enum class StateIcon
    {
        None,
        PullRequest,
        Merged,
        Issue,
        Ticket,
        Check,
        Session
    };
    enum class TimeKind
    {
        None,
        Updated,
        Merged,
        Closed,
        Committed,
        Sent,
        Changed,
        LastActivity
    };
    enum class ChecksState
    {
        None,
        Passed,
        Running,
        Failed
    };

    struct Checks
    {
        ChecksState state{ ChecksState::None };
        int32_t total{ 0 };
        int32_t passed{ 0 };
        int32_t failed{ 0 };
        int32_t running{ 0 };
        std::wstring label;
        std::wstring uri;
    };

    // How Details says a field, where that is not how a row of the card does.
    struct Detail
    {
        std::wstring label;
        std::wstring value;
        std::wstring with; // the field that says it as well, so it takes no line while that one is shown
    };

    struct Facts
    {
        std::wstring title;
        std::wstring titleUri;
        std::wstring state;
        StateColor color{ StateColor::Gray };
        StateIcon icon{ StateIcon::None };
        std::wstring stateAction;
        std::wstring ask;
        std::wstring askShort;
        std::wstring author;
        std::wstring avatar;
        std::wstring authorRole;
        std::wstring changed; // as the service wrote it
        TimeKind changedKind{ TimeKind::None };
        std::wstring number;
        std::wstring numberUri;
        std::wstring numberLong;
        std::wstring parentNumber;
        std::wstring parentUri;
        std::wstring project;
        std::wstring projectUri;
        std::wstring copyLabel;
        std::wstring copyText;
        Checks checks;
        // Better words for some of the manifest's fields, by key.
        std::map<std::wstring, std::wstring> values;
        std::map<std::wstring, Detail> details;
    };

    struct Source
    {
        std::function<std::wstring(std::wstring_view)> text; // "" when there is nothing
        std::function<uint32_t(std::wstring_view)> count; // how long the array is
        std::function<std::wstring(std::wstring_view)> group; // from the link itself
        std::function<std::wstring(std::wstring_view)> setting;
        std::function<std::wstring(std::wstring_view)> credential;
    };

    namespace details
    {
        inline std::wstring Lower(std::wstring text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](const wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c; });
            return text;
        }

        inline std::wstring Sentence(std::wstring text)
        {
            std::replace(text.begin(), text.end(), L'_', L' ');
            text = Lower(std::move(text));
            if (!text.empty() && text[0] >= L'a' && text[0] <= L'z')
            {
                text[0] = static_cast<wchar_t>(text[0] - 32);
            }
            return text;
        }

        inline std::wstring FirstLine(const std::wstring& text)
        {
            return text.substr(0, text.find_first_of(L"\r\n"));
        }

        inline std::wstring Item(const std::wstring_view list, const uint32_t index, const std::wstring_view rest)
        {
            return std::wstring{ list } + L"/" + std::to_wstring(index) + std::wstring{ rest };
        }

        inline bool Listed(const Source& from, const std::wstring_view list, const std::wstring_view rest, const std::wstring& name)
        {
            if (name.empty())
            {
                return false;
            }
            const auto count = std::min(from.count(list), 100u);
            for (uint32_t i = 0; i < count; ++i)
            {
                if (Lower(from.text(Item(list, i, rest))) == Lower(name))
                {
                    return true;
                }
            }
            return false;
        }

        inline Checks GitHubChecks(const Source& from, const std::wstring& page)
        {
            Checks checks;
            const auto count = std::min(from.count(L"checks:/check_runs"), 100u);
            for (uint32_t i = 0; i < count; ++i)
            {
                const auto status = from.text(Item(L"checks:/check_runs", i, L"/status"));
                const auto conclusion = from.text(Item(L"checks:/check_runs", i, L"/conclusion"));
                if (status != L"completed")
                {
                    ++checks.running;
                }
                else if (conclusion == L"success" || conclusion == L"neutral" || conclusion == L"skipped")
                {
                    ++checks.passed;
                }
                else
                {
                    ++checks.failed;
                }
            }
            checks.total = std::max(static_cast<int32_t>(count), static_cast<int32_t>(std::wcstol(from.text(L"checks:/total_count").c_str(), nullptr, 10)));
            if (count == 0)
            {
                checks.total = 0;
                return checks;
            }
            const auto say = [](const int32_t n, const wchar_t* what) { return std::to_wstring(n) + (n == 1 ? L" check " : L" checks ") + what; };
            checks.state = checks.failed ? ChecksState::Failed : checks.running ? ChecksState::Running :
                                                                                  ChecksState::Passed;
            checks.label = checks.failed ? say(checks.failed, L"failed") : checks.running ? say(checks.running, L"running") :
                                                                                            L"Checks passed";
            checks.uri = page.empty() ? page : page + L"/checks";
            return checks;
        }

        inline std::wstring ChecksInFull(const Checks& checks)
        {
            std::wstring text;
            for (const auto& [n, word] : { std::pair{ checks.failed, L" failed" }, std::pair{ checks.running, L" running" }, std::pair{ checks.passed, L" passed" } })
            {
                if (n)
                {
                    text += (text.empty() ? L"" : L", ") + std::to_wstring(n) + word;
                }
            }
            return text;
        }

        // The last word of each reviewer counts, and one "no" outweighs the rest.
        inline std::wstring GitHubReview(const Source& from)
        {
            std::map<std::wstring, std::wstring> last;
            const auto count = std::min(from.count(L"reviews:"), 100u);
            for (uint32_t i = 0; i < count; ++i)
            {
                const auto state = from.text(Item(L"reviews:", i, L"/state"));
                if (state == L"APPROVED" || state == L"CHANGES_REQUESTED" || state == L"DISMISSED")
                {
                    last[from.text(Item(L"reviews:", i, L"/user/login"))] = state;
                }
            }
            const auto any = [&](const std::wstring_view wanted) { return std::any_of(last.begin(), last.end(), [&](const auto& p) { return p.second == wanted; }); };
            return any(L"CHANGES_REQUESTED")                                                                      ? L"Changes requested" :
                   any(L"APPROVED")                                                                               ? L"Approved" :
                   from.count(L"item:/requested_reviewers") + from.count(L"item:/requested_teams") > 0 ? L"Review requested" :
                   count > 0                                                                                      ? L"Commented" :
                                                                                                                    L"";
        }

        // "+18 −5 in 2 files": three numbers that only say something together.
        inline void GitHubChanges(Facts& facts, const Source& from, const std::wstring& added, const std::wstring_view addedPath, const std::wstring& removed, const std::wstring_view removedPath, const std::wstring& files, const std::wstring_view filesPath)
        {
            const auto plus = from.text(addedPath);
            const auto minus = from.text(removedPath);
            if (plus.empty() || minus.empty())
            {
                return;
            }
            auto text = L"+" + plus + L" \u2212" + minus;
            if (const auto count = from.text(filesPath); !count.empty())
            {
                text += L" in " + count + (count == L"1" ? L" file" : L" files");
                facts.details[files] = { {}, {}, added };
            }
            facts.details[added] = { L"Changes", text, {} };
            facts.details[removed] = { {}, {}, added };
        }

        inline Facts GitHub(const std::wstring_view kind, const Source& from)
        {
            Facts facts;
            const auto repository = from.group(L"owner") + L"/" + from.group(L"repo");
            if (repository.size() > 1)
            {
                facts.project = repository;
                facts.projectUri = L"https://github.com/" + repository;
            }

            if (kind == L"commit")
            {
                const auto sha = from.text(L"commit:/sha");
                facts.title = FirstLine(from.text(L"commit:/commit/message"));
                facts.titleUri = from.text(L"commit:/html_url");
                facts.author = from.text(L"commit:/author/login");
                facts.avatar = from.text(L"commit:/author/avatar_url");
                if (facts.author.empty())
                {
                    facts.author = from.text(L"commit:/commit/author/name");
                }
                facts.changed = from.text(L"commit:/commit/author/date");
                facts.changedKind = TimeKind::Committed;
                if (!sha.empty())
                {
                    facts.number = sha.substr(0, 7);
                    facts.numberUri = facts.titleUri;
                    facts.numberLong = facts.project + L" " + facts.number;
                    facts.copyLabel = L"Copy commit " + facts.number;
                    facts.copyText = sha;
                    facts.values[L"commitSha"] = sha.substr(0, 8);
                }
                if (const auto parent = from.text(L"commit:/parents/0/sha"); !parent.empty())
                {
                    facts.values[L"commitParent"] = parent.substr(0, 8);
                }
                facts.checks = GitHubChecks(from, facts.titleUri);
                GitHubChanges(facts, from, L"commitAdditions", L"commit:/stats/additions", L"commitDeletions", L"commit:/stats/deletions", L"commitFiles", L"commit:/files/length");
                return facts;
            }

            const auto pull = kind == L"pullRequest";
            facts.title = from.text(L"item:/title");
            if (facts.title.empty())
            {
                return facts;
            }
            facts.titleUri = from.text(L"item:/html_url");
            facts.author = from.text(L"item:/user/login");
            facts.avatar = from.text(L"item:/user/avatar_url");
            if (const auto number = from.text(L"item:/number"); !number.empty())
            {
                facts.number = L"#" + number;
                facts.numberUri = facts.titleUri;
                facts.numberLong = facts.project + L" " + facts.number;
                facts.copyLabel = L"Copy number " + facts.number;
                facts.copyText = facts.number;
            }

            auto merged = from.text(L"item:/merged_at");
            if (merged.empty())
            {
                merged = from.text(L"item:/pull_request/merged_at"); // a pull request asked for as an issue
            }
            const auto closed = from.text(L"item:/closed_at");
            const auto open = from.text(L"item:/state") != L"closed";
            facts.icon = pull ? StateIcon::PullRequest : StateIcon::Issue;
            if (pull && !merged.empty())
            {
                facts.state = L"Merged";
                facts.color = StateColor::Purple;
                facts.icon = StateIcon::Merged;
                facts.changed = merged;
                facts.changedKind = TimeKind::Merged;
            }
            else if (!open)
            {
                facts.state = L"Closed";
                // Closed work is finished work, unless it was turned down.
                facts.color = pull ? StateColor::Red : from.text(L"item:/state_reason") == L"completed" ? StateColor::Purple :
                                                                                                          StateColor::Gray;
                facts.changed = closed;
                facts.changedKind = TimeKind::Closed;
            }
            else if (pull && from.text(L"item:/draft") == L"true")
            {
                facts.state = L"Draft";
            }
            else
            {
                facts.state = L"Open";
                facts.color = StateColor::Green;
            }
            if (facts.changed.empty())
            {
                facts.changed = from.text(L"item:/updated_at");
                facts.changedKind = TimeKind::Updated;
            }

            if (open)
            {
                const auto me = from.text(L"me:/login");
                if (pull && Listed(from, L"item:/requested_reviewers", L"/login", me))
                {
                    facts.ask = L"Your review is requested";
                    facts.askShort = L"Review requested";
                }
                else if (Listed(from, L"item:/assignees", L"/login", me))
                {
                    facts.ask = facts.askShort = L"Assigned to you";
                }
            }

            facts.values[L"state"] = facts.state;
            if (pull)
            {
                facts.checks = GitHubChecks(from, facts.titleUri);
                facts.values[L"checks"] = ChecksInFull(facts.checks);
                if (!facts.values[L"checks"].empty())
                {
                    facts.details[L"checksCount"] = { {}, {}, L"checks" };
                }
                GitHubChanges(facts, from, L"additions", L"item:/additions", L"deletions", L"item:/deletions", L"changedFiles", L"item:/changed_files");
                // Whose branch it is only matters when it is somebody else's.
                const auto branch = from.text(L"item:/head/ref");
                if (!branch.empty() && Lower(from.text(L"item:/head/label")) == Lower(from.group(L"owner") + L":" + branch))
                {
                    facts.values[L"head"] = branch;
                }
                facts.values[L"review"] = GitHubReview(from);
                const auto mergeable = from.text(L"item:/mergeable_state");
                facts.values[L"mergeable"] = mergeable == L"clean"    ? L"Ready" :
                                             mergeable == L"dirty"    ? L"Has conflicts" :
                                             mergeable == L"behind"   ? L"Behind the base branch" :
                                             mergeable == L"unstable" ? L"Checks are not passing" :
                                             mergeable == L"blocked"  ? L"Blocked by branch rules" :
                                             mergeable == L"unknown"  ? L"" :
                                                                        Sentence(mergeable);
            }
            return facts;
        }

        inline Facts Jira(const Source& from)
        {
            Facts facts;
            facts.number = from.text(L"issue:/key");
            if (facts.number.empty())
            {
                return facts;
            }
            const auto browse = L"https://" + from.setting(L"host") + L"/browse/";
            facts.title = from.text(L"issue:/fields/summary");
            facts.titleUri = facts.numberUri = browse + facts.number;
            facts.numberLong = facts.number;
            facts.copyLabel = L"Copy key " + facts.number;
            facts.copyText = facts.number;

            facts.state = from.text(L"issue:/fields/status/name");
            facts.icon = StateIcon::Ticket;
            const auto color = from.text(L"issue:/fields/status/statusCategory/colorName");
            facts.color = color == L"green"  ? StateColor::Green :
                          color == L"yellow" ? StateColor::Yellow :
                          color == L"blue"   ? StateColor::Blue :
                                               StateColor::Gray;
            if (from.count(L"transitions:/transitions") > 0)
            {
                facts.stateAction = L"transition";
            }

            facts.parentNumber = from.text(L"issue:/fields/parent/key");
            if (!facts.parentNumber.empty())
            {
                facts.parentUri = browse + facts.parentNumber;
            }
            facts.project = from.text(L"issue:/fields/project/name");
            if (const auto key = from.text(L"issue:/fields/project/key"); !key.empty())
            {
                facts.projectUri = browse + key;
            }
            facts.author = from.text(L"issue:/fields/reporter/displayName");
            facts.avatar = from.text(L"issue:/fields/reporter/avatarUrls/48x48");
            facts.authorRole = facts.author.empty() ? L"" : L"Reported by";
            facts.changed = from.text(L"issue:/fields/updated");
            facts.changedKind = TimeKind::Updated;

            // Many sites hide e-mail addresses, so the account's id is asked for too.
            const auto same = [](const std::wstring& a, const std::wstring& b) { return !a.empty() && Lower(a) == Lower(b); };
            if (from.text(L"issue:/fields/status/statusCategory/key") != L"done" &&
                (same(from.text(L"issue:/fields/assignee/accountId"), from.text(L"me:/accountId")) ||
                 same(from.text(L"issue:/fields/assignee/emailAddress"), from.credential(L"email"))))
            {
                facts.ask = facts.askShort = L"Assigned to you";
            }
            return facts;
        }

        inline Facts Stith(const Source& from)
        {
            Facts facts;
            facts.title = from.text(L"agent:/name");
            const auto id = from.group(L"id");
            if (id.empty() || (facts.title.empty() && from.text(L"agent:/status").empty()))
            {
                return facts;
            }
            facts.titleUri = from.setting(L"baseUrl") + L"/agent/" + id;
            facts.number = id.substr(0, 8);
            facts.numberUri = facts.titleUri;
            facts.numberLong = id;
            facts.copyLabel = L"Copy session id " + facts.number;
            facts.copyText = id;
            facts.project = from.text(L"agent:/projectName");
            facts.changed = from.text(L"agent:/lastActivityAt");
            facts.changedKind = TimeKind::LastActivity;
            const auto live = from.text(L"agent:/liveness");
            facts.values[L"liveness"] = live == L"live" ? L"Running" : live == L"gone" ? L"Ended" :
                                                                                         L"";
            return facts;
        }

        inline Facts Pane(const Source& from)
        {
            Facts facts;
            const auto pane = from.group(L"pane");
            if (pane.empty() || from.text(L"pane:/found") == L"false")
            {
                return facts;
            }
            facts.title = from.text(L"pane:/label");
            facts.number = facts.numberLong = pane;
            facts.copyLabel = L"Copy pane address " + pane;
            facts.copyText = pane;
            facts.project = from.text(L"pane:/workspaceLabel");
            return facts;
        }

        inline void SessionState(Facts& facts, const std::wstring& status)
        {
            const auto word = Lower(status);
            const auto is = [&](const std::initializer_list<std::wstring_view> words) { return std::find(words.begin(), words.end(), word) != words.end(); };
            if (word.empty())
            {
                return;
            }
            facts.icon = StateIcon::Session;
            facts.state = Sentence(status);
            if (is({ L"waiting", L"blocked", L"pending" }))
            {
                facts.state = L"Waiting for you";
                facts.color = StateColor::Yellow;
            }
            else if (is({ L"working", L"running", L"active", L"busy" }))
            {
                facts.state = L"Working";
                facts.color = StateColor::Green;
            }
            else if (is({ L"done", L"completed", L"finished" }))
            {
                facts.state = L"Done";
                facts.color = StateColor::Blue;
            }
            else if (is({ L"failed", L"error", L"killed" }))
            {
                facts.color = StateColor::Red;
            }
        }
    }

    // Slack writes people, links and channels as "<...>" in the text of a message.
    // "name" gives the name behind an id, or nothing.
    inline std::wstring SlackText(const std::wstring_view text, const std::function<std::wstring(const std::wstring&)>& name = {})
    {
        std::wstring out;
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == L'&')
            {
                const auto rest = text.substr(i);
                const auto known = rest.starts_with(L"&lt;") ? L'<' : rest.starts_with(L"&gt;") ? L'>' : rest.starts_with(L"&amp;") ? L'&' :
                                                                                                                                       L'\0';
                if (known)
                {
                    out.push_back(known);
                    i += known == L'&' ? 4 : 3;
                    continue;
                }
            }
            const auto end = text[i] == L'<' ? text.find(L'>', i) : text.npos;
            if (end == text.npos)
            {
                out.push_back(text[i]);
                continue;
            }
            const auto inside = text.substr(i + 1, end - i - 1);
            const auto bar = inside.find(L'|');
            const std::wstring target{ inside.substr(0, bar) };
            const std::wstring label{ bar == inside.npos ? std::wstring_view{} : inside.substr(bar + 1) };
            if (target.starts_with(L"@"))
            {
                const auto known = label.empty() && name ? name(target.substr(1)) : label;
                out += known.empty() ? L"@someone" : L"@" + known;
            }
            else if (target.starts_with(L"#"))
            {
                out += label.empty() ? L"#channel" : L"#" + label;
            }
            else if (target.starts_with(L"!"))
            {
                // "<!here>", "<!date^...|fallback>", "<!subteam^S0|@team>"
                out += label.empty() ? L"@" + target.substr(1, target.find(L'^') - 1) : label;
            }
            else
            {
                out += label.empty() ? target : label;
            }
            i = end;
        }
        return out;
    }

    // A piece of a message, and how it is written.
    struct SlackSpan
    {
        std::wstring text;
        bool bold{ false };
        bool italic{ false };
        bool strike{ false };
        bool code{ false };
    };

    inline void AddSlackSpans(std::vector<SlackSpan>& out, const std::wstring_view text, const SlackSpan& style)
    {
        constexpr std::wstring_view marks{ L"*_~" };
        const auto space = [](const wchar_t ch) { return ch == L' ' || ch == L'\t' || ch == L'\n' || ch == L'\r' || ch == L'\u00A0'; };
        // A sign counts only at the edge of a word, so "snake_case", "2 * 3" and "*.txt" stay as they are.
        const auto opens = [&](const size_t i) {
            const auto before = i == 0 || space(text[i - 1]) || (text[i - 1] != text[i] && std::wstring_view{ L"([{\"'*_~-\u2014" }.find(text[i - 1]) != text.npos);
            return before && i + 1 < text.size() && !space(text[i + 1]) && text[i + 1] != text[i];
        };
        const auto closes = [&](const size_t i) {
            const auto after = i + 1 == text.size() || space(text[i + 1]) || (text[i + 1] != text[i] && std::wstring_view{ L")]}\"'*_~-\u2014.,;:!?\u2026" }.find(text[i + 1]) != text.npos);
            return after && !space(text[i - 1]) && text[i - 1] != text[i];
        };

        auto piece = style;
        piece.text.clear();
        const auto flush = [&]() {
            if (!piece.text.empty())
            {
                out.push_back(piece);
                piece.text.clear();
            }
        };
        const auto addCode = [&](const std::wstring_view code) {
            flush();
            auto span = style;
            span.text = code;
            span.code = true;
            out.push_back(std::move(span));
        };
        // Up to where it is known that nothing closes each sign, so that a long line full of
        // them is not read again for every one.
        size_t none[3]{};
        // Bold in bold is nothing new, and so the depth of this has an end.
        const bool on[3]{ style.bold, style.italic, style.strike };
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text.substr(i).starts_with(L"```"))
            {
                const auto end = text.find(L"```", i + 3);
                auto code = text.substr(i + 3, end == text.npos ? 0 : end - i - 3);
                if (code.starts_with(L'\n'))
                {
                    code.remove_prefix(1);
                }
                if (code.ends_with(L'\n'))
                {
                    code.remove_suffix(1);
                }
                if (!code.empty())
                {
                    // On lines of its own.
                    if (i > 0 && text[i - 1] != L'\n')
                    {
                        piece.text.push_back(L'\n');
                    }
                    addCode(code);
                    i = end + 2;
                    if (i + 1 < text.size() && text[i + 1] != L'\n')
                    {
                        piece.text.push_back(L'\n');
                    }
                    continue;
                }
            }
            else if (text[i] == L'`')
            {
                const auto end = text.find_first_of(L"`\n", i + 1);
                if (end != text.npos && text[end] == L'`' && end > i + 1)
                {
                    addCode(text.substr(i + 1, end - i - 1));
                    i = end;
                    continue;
                }
            }
            else if (const auto mark = marks.find(text[i]); mark != marks.npos && !on[mark] && i >= none[mark] && opens(i))
            {
                auto end = i + 1;
                while (end < text.size() && text[end] != L'\n' && !(text[end] == text[i] && closes(end)))
                {
                    ++end;
                }
                if (end < text.size() && text[end] != L'\n')
                {
                    flush();
                    auto inside = style;
                    (mark == 0 ? inside.bold : mark == 1 ? inside.italic : inside.strike) = true;
                    AddSlackSpans(out, text.substr(i + 1, end - i - 1), inside);
                    i = end;
                    continue;
                }
                none[mark] = end;
            }
            piece.text.push_back(text[i]);
        }
        flush();
    }

    // *bold*, _italic_, ~struck~ and `code` in a message that went through SlackText.
    inline std::vector<SlackSpan> SlackSpans(const std::wstring_view text)
    {
        std::vector<SlackSpan> spans;
        AddSlackSpans(spans, text, {});
        return spans;
    }

    // The same without the signs, for places that show a title.
    inline std::wstring SlackPlain(const std::wstring_view text)
    {
        std::wstring plain;
        for (const auto& span : SlackSpans(text))
        {
            plain += span.text;
        }
        return plain;
    }

    // The address of one message: "1766850900.000100" is "p1766850900000100".
    inline std::wstring SlackMessageUri(const std::wstring& workspace, const std::wstring& channel, std::wstring ts, const std::wstring& thread)
    {
        if (workspace.empty() || channel.empty() || ts.empty())
        {
            return {};
        }
        auto uri = L"https://" + workspace + L".slack.com/archives/" + channel + L"/p";
        const auto whole = ts;
        ts.erase(std::remove(ts.begin(), ts.end(), L'.'), ts.end());
        uri += ts;
        if (!thread.empty() && thread != whole)
        {
            uri += L"?thread_ts=" + thread + L"&cid=" + channel;
        }
        return uri;
    }

    // What the link itself says, for a card whose answer is still on its way.
    inline Facts FromLink(const std::wstring_view service, const Source& from)
    {
        Facts facts;
        if (service == L"github")
        {
            const auto owner = from.group(L"owner");
            const auto repo = from.group(L"repo");
            facts.project = owner.empty() || repo.empty() ? repo : owner + L"/" + repo;
            if (!owner.empty() && !repo.empty())
            {
                facts.projectUri = L"https://github.com/" + facts.project;
            }
            const auto number = from.group(L"number");
            facts.number = number.empty() ? from.group(L"sha").substr(0, 7) : L"#" + number;
            facts.numberLong = facts.project.empty() ? facts.number : facts.project + L" " + facts.number;
        }
        else if (service == L"jira")
        {
            facts.number = facts.numberLong = from.group(L"key");
        }
        else if (service == L"stith")
        {
            facts.numberLong = from.group(L"id");
            facts.number = facts.numberLong.substr(0, 8);
        }
        else if (service == L"shefrd")
        {
            facts.number = facts.numberLong = from.group(L"pane");
        }
        return facts;
    }

    // Why a service said no. The same names and numbers as HyperlinkErrorKind.
    enum class Refusal
    {
        SignedOut = 2,
        NotFound = 3,
        TimedOut = 4,
        Other = 5,
        NoAccess = 6,
        RateLimited = 7,
        ServerError = 8
    };

    // From the HTTP status. GitHub also answers 403 when too much was asked of it, and
    // then `nothingLeft` is what tells: X-RateLimit-Remaining is 0, or it says when to
    // come back.
    inline Refusal RefusalOf(const uint32_t status, const bool nothingLeft)
    {
        switch (status)
        {
        case 401:
            return Refusal::SignedOut;
        case 403:
            return nothingLeft ? Refusal::RateLimited : Refusal::NoAccess;
        case 404:
        case 410:
            return Refusal::NotFound;
        case 408:
        case 504:
            return Refusal::TimedOut;
        case 429:
            return Refusal::RateLimited;
        default:
            return status >= 500 && status < 600 ? Refusal::ServerError : Refusal::Other;
        }
    }

    // Asking again soon would bring the same answer, so it is one, and kept like one.
    inline bool IsFinal(const Refusal refusal)
    {
        return refusal == Refusal::SignedOut || refusal == Refusal::NotFound || refusal == Refusal::NoAccess;
    }

    // Whether a template needs the answer of a step: "{{item:/head/sha}}" needs "item".
    // "{{/pointer}}" reads whatever came last, so it may need any of them.
    inline bool NeedsAnswerOf(const std::wstring_view text, const std::wstring_view stepId)
    {
        for (auto at = text.find(L"{{"); at != text.npos; at = text.find(L"{{", at))
        {
            at = text.find_first_not_of(L' ', at + 2);
            if (at == text.npos)
            {
                break;
            }
            const auto name = text.substr(at);
            if (name.starts_with(L'/') || (name.starts_with(stepId) && name.substr(stepId.size()).starts_with(L':')))
            {
                return true;
            }
        }
        return false;
    }

    // A tab nothing could be built for. True when that is because a request failed, or
    // answered with something else than a list: the tab must then not say that there is
    // nothing. "path" is the tab's own, "step:/pointer"; "stepId" is the request that runs
    // when the tab is opened, if it has one.
    inline bool TabFailed(const std::wstring_view path, const std::wstring_view stepId, const bool isList, const bool answered, const bool isArray, const bool fetchFailed, const std::set<std::wstring>& failedSteps)
    {
        const auto failed = [&](const std::wstring_view id) { return !id.empty() && failedSteps.contains(std::wstring{ id }); };
        const auto source = path.starts_with(L'/') ? std::wstring_view{} : path.substr(0, path.find(L':'));
        return fetchFailed || failed(stepId) || failed(source) || (isList && answered && !isArray);
    }

    inline Facts For(const std::wstring_view service, const std::wstring_view kind, const Source& from)
    {
        using namespace details;
        if (service == L"github")
        {
            return GitHub(kind, from);
        }
        if (service == L"jira")
        {
            return Jira(from);
        }
        if (service == L"stith")
        {
            auto facts = Stith(from);
            if (!facts.number.empty())
            {
                SessionState(facts, from.text(L"agent:/status"));
                facts.values[L"status"] = facts.state;
            }
            return facts;
        }
        if (service == L"shefrd")
        {
            auto facts = Pane(from);
            if (from.text(L"pane:/asleep") == L"true")
            {
                facts.icon = StateIcon::Session;
                facts.state = L"Asleep";
            }
            else if (!facts.number.empty())
            {
                SessionState(facts, from.text(L"pane:/status"));
            }
            if (!facts.state.empty())
            {
                facts.values[L"agentStatus"] = facts.state;
            }
            return facts;
        }

        Facts facts;
        if (service == L"slack")
        {
            const auto text = from.text(L"message:/messages/-1/text");
            const auto ts = from.text(L"message:/messages/-1/ts");
            if (ts.empty())
            {
                return facts;
            }
            // As it was written, for copying and for the body of the card.
            facts.copyText = SlackText(text, [&](const std::wstring& id) { return id == from.text(L"message:/messages/-1/user") ? from.text(L"user:/user/real_name") : std::wstring{}; });
            facts.title = SlackPlain(facts.copyText);
            facts.titleUri = SlackMessageUri(from.group(L"workspace"), from.group(L"channel"), ts, from.text(L"message:/messages/-1/thread_ts"));
            for (const auto path : { L"user:/user/profile/display_name", L"user:/user/real_name", L"message:/messages/-1/username", L"message:/messages/-1/bot_profile/name" })
            {
                if (facts.author = from.text(path); !facts.author.empty())
                {
                    break;
                }
            }
            facts.avatar = from.text(L"user:/user/profile/image_48");
            facts.changed = ts;
            facts.changedKind = TimeKind::Sent;
            if (const auto channel = from.text(L"channel:/channel/name"); !channel.empty())
            {
                facts.project = L"#" + channel;
                facts.projectUri = L"https://" + from.group(L"workspace") + L".slack.com/archives/" + from.group(L"channel");
            }
            facts.copyLabel = L"Copy message text";
            facts.values[L"text"] = facts.title;
        }
        return facts;
    }
}
