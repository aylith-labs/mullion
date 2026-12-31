// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <LinkCardFacts.h>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal;

namespace ControlUnitTests
{
    // The one state, the one line about the user and the rest of what a card
    // says first, from what each service answers.
    class LinkCardFactsTests
    {
        BEGIN_TEST_CLASS(LinkCardFactsTests)
        END_TEST_CLASS()

        TEST_METHOD(PullRequests);
        TEST_METHOD(PullRequestReviews);
        TEST_METHOD(CountsChecks);
        TEST_METHOD(DetailsSayAThingOnce);
        TEST_METHOD(IssuesAndCommits);
        TEST_METHOD(JiraTickets);
        TEST_METHOD(SlackMessages);
        TEST_METHOD(SlackMarkup);
        TEST_METHOD(SlackStyles);
        TEST_METHOD(SessionsAndPanes);
        TEST_METHOD(NothingFetchedSaysNothing);
        TEST_METHOD(ReadsTheLinkItself);
        TEST_METHOD(AFailedTabIsNotAnEmptyOne);
        TEST_METHOD(KnowsWhyAServiceSaidNo);
        TEST_METHOD(KnowsWhatARequestWaitsFor);
    };

    using Values = std::map<std::wstring, std::wstring, std::less<>>;

    static std::wstring Find(const Values& values, const std::wstring_view key)
    {
        const auto found = values.find(key);
        return found == values.end() ? std::wstring{} : found->second;
    }

    static LinkCards::Facts Facts(const std::wstring_view service, const std::wstring_view kind, const Values& answers, const Values& link, const Values& settings = {})
    {
        LinkCards::Source source;
        source.text = [&](const std::wstring_view path) { return Find(answers, path); };
        // As many as there are entries that start with "<list>/<index>/".
        source.count = [&](const std::wstring_view list) {
            uint32_t count = 0;
            while (std::any_of(answers.begin(), answers.end(), [&](const auto& answer) { return answer.first.starts_with(std::wstring{ list } + L"/" + std::to_wstring(count) + L"/"); }))
            {
                ++count;
            }
            return count;
        };
        source.group = [&](const std::wstring_view key) { return Find(link, key); };
        source.setting = source.credential = [&](const std::wstring_view key) { return Find(settings, key); };
        return LinkCards::For(service, kind, source);
    }

    static const Values Repository{ { L"owner", L"example" }, { L"repo", L"tabs" } };

    static Values Pull(const Values& more)
    {
        Values answers{ { L"item:/title", L"Keep the width" }, { L"item:/number", L"138" }, { L"item:/state", L"open" }, { L"item:/html_url", L"https://github.com/example/tabs/pull/138" }, { L"item:/user/login", L"rowan-example" }, { L"item:/updated_at", L"2026-12-28T10:00:00Z" }, { L"me:/login", L"Theo-Example" } };
        for (const auto& [key, value] : more)
        {
            answers[key] = value;
        }
        return answers;
    }

    void LinkCardFactsTests::PullRequests()
    {
        const auto open = Facts(L"github", L"pullRequest", Pull({ { L"item:/requested_reviewers/0/login", L"someone" }, { L"item:/requested_reviewers/1/login", L"theo-example" } }), Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"Open" }, open.state);
        VERIFY_IS_TRUE(open.color == LinkCards::StateColor::Green);
        VERIFY_ARE_EQUAL(std::wstring{ L"Your review is requested" }, open.ask);
        VERIFY_ARE_EQUAL(std::wstring{ L"#138" }, open.number);
        VERIFY_ARE_EQUAL(std::wstring{ L"example/tabs #138" }, open.numberLong);
        VERIFY_ARE_EQUAL(std::wstring{ L"example/tabs" }, open.project);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://github.com/example/tabs/pull/138" }, open.titleUri);
        VERIFY_ARE_EQUAL(std::wstring{ L"Copy number #138" }, open.copyLabel);
        VERIFY_IS_TRUE(open.changedKind == LinkCards::TimeKind::Updated);

        // Merged is a state of its own, and nothing is asked any more.
        const auto merged = Facts(L"github", L"pullRequest", Pull({ { L"item:/state", L"closed" }, { L"item:/closed_at", L"b" }, { L"item:/merged_at", L"a" }, { L"item:/assignees/0/login", L"theo-example" } }), Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"Merged" }, merged.state);
        VERIFY_IS_TRUE(merged.color == LinkCards::StateColor::Purple);
        VERIFY_IS_TRUE(merged.icon == LinkCards::StateIcon::Merged);
        VERIFY_IS_TRUE(merged.changedKind == LinkCards::TimeKind::Merged);
        VERIFY_ARE_EQUAL(std::wstring{ L"a" }, merged.changed);
        VERIFY_ARE_EQUAL(std::wstring{}, merged.ask);

        VERIFY_ARE_EQUAL(std::wstring{ L"Closed" }, Facts(L"github", L"pullRequest", Pull({ { L"item:/state", L"closed" } }), Repository).state);
        VERIFY_ARE_EQUAL(std::wstring{ L"Draft" }, Facts(L"github", L"pullRequest", Pull({ { L"item:/draft", L"true" } }), Repository).state);
        VERIFY_ARE_EQUAL(std::wstring{ L"Assigned to you" }, Facts(L"github", L"pullRequest", Pull({ { L"item:/assignees/0/login", L"theo-example" } }), Repository).ask);
        // Not knowing who is signed in is not a match with nobody.
        VERIFY_ARE_EQUAL(std::wstring{}, Facts(L"github", L"pullRequest", Pull({ { L"me:/login", L"" }, { L"item:/assignees/0/login", L"" } }), Repository).ask);
    }

    void LinkCardFactsTests::PullRequestReviews()
    {
        const auto review = [](const Values& more) { return Facts(L"github", L"pullRequest", Pull(more), Repository).values.at(L"review"); };
        VERIFY_ARE_EQUAL(std::wstring{}, review({}));
        VERIFY_ARE_EQUAL(std::wstring{ L"Review requested" }, review({ { L"item:/requested_reviewers/0/login", L"a" } }));
        VERIFY_ARE_EQUAL(std::wstring{ L"Approved" }, review({ { L"reviews:/0/state", L"CHANGES_REQUESTED" }, { L"reviews:/0/user/login", L"a" }, { L"reviews:/1/state", L"APPROVED" }, { L"reviews:/1/user/login", L"a" }, { L"reviews:/2/state", L"COMMENTED" }, { L"reviews:/2/user/login", L"a" } }));
        VERIFY_ARE_EQUAL(std::wstring{ L"Changes requested" }, review({ { L"reviews:/0/state", L"CHANGES_REQUESTED" }, { L"reviews:/0/user/login", L"a" }, { L"reviews:/1/state", L"APPROVED" }, { L"reviews:/1/user/login", L"b" } }));
    }

    void LinkCardFactsTests::CountsChecks()
    {
        const auto run = [](const Values& more) { return Facts(L"github", L"pullRequest", Pull(more), Repository); };
        VERIFY_IS_TRUE(run({}).checks.state == LinkCards::ChecksState::None);

        Values checks{ { L"checks:/check_runs/0/status", L"completed" }, { L"checks:/check_runs/0/conclusion", L"success" }, { L"checks:/check_runs/1/status", L"completed" }, { L"checks:/check_runs/1/conclusion", L"skipped" }, { L"checks:/total_count", L"2" } };
        auto facts = run(checks);
        VERIFY_IS_TRUE(facts.checks.state == LinkCards::ChecksState::Passed);
        VERIFY_ARE_EQUAL(std::wstring{ L"Checks passed" }, facts.checks.label);
        VERIFY_ARE_EQUAL(std::wstring{ L"2 passed" }, facts.values.at(L"checks"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://github.com/example/tabs/pull/138/checks" }, facts.checks.uri);

        checks[L"checks:/check_runs/2/status"] = L"in_progress";
        facts = run(checks);
        VERIFY_IS_TRUE(facts.checks.state == LinkCards::ChecksState::Running);
        VERIFY_ARE_EQUAL(std::wstring{ L"1 check running" }, facts.checks.label);

        checks[L"checks:/check_runs/3/status"] = L"completed";
        checks[L"checks:/check_runs/3/conclusion"] = L"timed_out";
        facts = run(checks);
        VERIFY_IS_TRUE(facts.checks.state == LinkCards::ChecksState::Failed);
        VERIFY_ARE_EQUAL(std::wstring{ L"1 check failed" }, facts.checks.label);
        VERIFY_ARE_EQUAL(std::wstring{ L"1 failed, 1 running, 2 passed" }, facts.values.at(L"checks"));
    }

    void LinkCardFactsTests::DetailsSayAThingOnce()
    {
        const Values changes{ { L"item:/additions", L"18" }, { L"item:/deletions", L"5" }, { L"item:/changed_files", L"2" } };
        auto pull = Facts(L"github", L"pullRequest", Pull(changes), Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"Changes" }, pull.details.at(L"additions").label);
        VERIFY_ARE_EQUAL(std::wstring{ L"+18 \u22125 in 2 files" }, pull.details.at(L"additions").value);
        VERIFY_ARE_EQUAL(std::wstring{ L"additions" }, pull.details.at(L"deletions").with);
        VERIFY_ARE_EQUAL(std::wstring{ L"additions" }, pull.details.at(L"changedFiles").with);
        // A row of the card still has each number by itself.
        VERIFY_IS_FALSE(pull.values.contains(L"additions"));
        // Without checks that ran, their number is all there is.
        VERIFY_IS_FALSE(pull.details.contains(L"checksCount"));
        VERIFY_IS_TRUE(Facts(L"github", L"pullRequest", Pull({}), Repository).details.empty());

        pull = Facts(L"github", L"pullRequest", Pull({ { L"checks:/check_runs/0/status", L"completed" }, { L"checks:/check_runs/0/conclusion", L"success" }, { L"checks:/total_count", L"1" } }), Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"checks" }, pull.details.at(L"checksCount").with);

        const auto commit = Facts(L"github", L"commit", { { L"commit:/sha", L"9f2c41ab71d0ee3c" }, { L"commit:/stats/additions", L"1" }, { L"commit:/stats/deletions", L"0" }, { L"commit:/files/length", L"1" } }, Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"+1 \u22120 in 1 file" }, commit.details.at(L"commitAdditions").value);

        // The owner of a branch is said when it is not the owner of the repository.
        const auto values = [](const std::wstring& label) { return Facts(L"github", L"pullRequest", Pull({ { L"item:/head/label", label }, { L"item:/head/ref", L"tab-width" } }), Repository).values; };
        VERIFY_ARE_EQUAL(std::wstring{ L"tab-width" }, values(L"Example:tab-width").at(L"head"));
        VERIFY_IS_FALSE(values(L"rowan-example:tab-width").contains(L"head"));
    }

    void LinkCardFactsTests::IssuesAndCommits()
    {
        const auto done = Facts(L"github", L"issue", Pull({ { L"item:/state", L"closed" }, { L"item:/state_reason", L"completed" } }), Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"Closed" }, done.state);
        VERIFY_IS_TRUE(done.color == LinkCards::StateColor::Purple);
        VERIFY_IS_TRUE(Facts(L"github", L"issue", Pull({ { L"item:/state", L"closed" }, { L"item:/state_reason", L"not_planned" } }), Repository).color == LinkCards::StateColor::Gray);

        const auto commit = Facts(L"github", L"commit", { { L"commit:/sha", L"9f2c41ab71d0ee3c" }, { L"commit:/commit/message", L"Read the size\n\nMore." }, { L"commit:/commit/author/name", L"Theo" }, { L"commit:/html_url", L"u" } }, Repository);
        VERIFY_ARE_EQUAL(std::wstring{ L"Read the size" }, commit.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"9f2c41a" }, commit.number);
        VERIFY_ARE_EQUAL(std::wstring{ L"9f2c41ab71d0ee3c" }, commit.copyText);
        VERIFY_ARE_EQUAL(std::wstring{ L"Theo" }, commit.author);
        VERIFY_ARE_EQUAL(std::wstring{}, commit.state);
    }

    void LinkCardFactsTests::JiraTickets()
    {
        const Values settings{ { L"host", L"example.atlassian.net" }, { L"email", L"Me@example.com" } };
        Values answers{ { L"issue:/key", L"ACME-142" }, { L"issue:/fields/summary", L"Export fails" }, { L"issue:/fields/status/name", L"In review" }, { L"issue:/fields/status/statusCategory/colorName", L"yellow" }, { L"issue:/fields/status/statusCategory/key", L"indeterminate" }, { L"issue:/fields/parent/key", L"ACME-118" }, { L"issue:/fields/reporter/displayName", L"Ines E." }, { L"issue:/fields/assignee/accountId", L"7" }, { L"me:/accountId", L"7" }, { L"transitions:/transitions/0/id", L"1" } };
        const auto ticket = Facts(L"jira", L"ticket", answers, {}, settings);
        VERIFY_ARE_EQUAL(std::wstring{ L"In review" }, ticket.state);
        VERIFY_IS_TRUE(ticket.color == LinkCards::StateColor::Yellow);
        VERIFY_ARE_EQUAL(std::wstring{ L"transition" }, ticket.stateAction);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.atlassian.net/browse/ACME-142" }, ticket.numberUri);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.atlassian.net/browse/ACME-118" }, ticket.parentUri);
        VERIFY_ARE_EQUAL(std::wstring{ L"Reported by" }, ticket.authorRole);
        VERIFY_ARE_EQUAL(std::wstring{ L"Assigned to you" }, ticket.ask);

        answers.erase(L"me:/accountId");
        VERIFY_ARE_EQUAL(std::wstring{}, Facts(L"jira", L"ticket", answers, {}, settings).ask);
        answers[L"issue:/fields/assignee/emailAddress"] = L"me@example.com";
        VERIFY_ARE_EQUAL(std::wstring{ L"Assigned to you" }, Facts(L"jira", L"ticket", answers, {}, settings).ask);
        answers[L"issue:/fields/status/statusCategory/key"] = L"done";
        VERIFY_ARE_EQUAL(std::wstring{}, Facts(L"jira", L"ticket", answers, {}, settings).ask);
    }

    void LinkCardFactsTests::SlackMessages()
    {
        const Values link{ { L"workspace", L"example" }, { L"channel", L"C0EXAMPLE" } };
        Values answers{ { L"message:/messages/-1/text", L"The export is <https://example.com/a|paused>" }, { L"message:/messages/-1/ts", L"1766850900.000100" }, { L"user:/user/real_name", L"Rowan E." } };
        auto message = Facts(L"slack", L"message", answers, link);
        VERIFY_ARE_EQUAL(std::wstring{ L"The export is paused" }, message.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"Rowan E." }, message.author);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.slack.com/archives/C0EXAMPLE/p1766850900000100" }, message.titleUri);
        VERIFY_ARE_EQUAL(std::wstring{}, message.project); // a token that may not read names
        VERIFY_ARE_EQUAL(std::wstring{ L"Copy message text" }, message.copyLabel);

        answers[L"channel:/channel/name"] = L"team-chat";
        answers[L"message:/messages/-1/thread_ts"] = L"1766850000.000200";
        message = Facts(L"slack", L"message", answers, link);
        VERIFY_ARE_EQUAL(std::wstring{ L"#team-chat" }, message.project);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.slack.com/archives/C0EXAMPLE/p1766850900000100?thread_ts=1766850000.000200&cid=C0EXAMPLE" }, message.titleUri);
    }

    void LinkCardFactsTests::SlackMarkup()
    {
        const auto name = [](const std::wstring& id) { return id == L"U1" ? std::wstring{ L"Ines" } : std::wstring{}; };
        VERIFY_ARE_EQUAL(std::wstring{ L"@Ines and @someone, see #team-chat" }, LinkCards::SlackText(L"<@U1> and <@U2>, see <#C1|team-chat>", name));
        VERIFY_ARE_EQUAL(std::wstring{ L"@here a < b && c > d" }, LinkCards::SlackText(L"<!here> a &lt; b &amp;&amp; c &gt; d"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com" }, LinkCards::SlackText(L"<https://example.com>"));
        VERIFY_ARE_EQUAL(std::wstring{ L"@team, 27 Dec" }, LinkCards::SlackText(L"<!subteam^S0|@team>, <!date^1^{date}|27 Dec>"));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 < 2 &lt" }, LinkCards::SlackText(L"1 < 2 &lt"));
        VERIFY_ARE_EQUAL(std::wstring{ L"&lt;" }, LinkCards::SlackText(L"&amp;lt;")); // once
        VERIFY_ARE_EQUAL(std::wstring{}, LinkCards::SlackText(L"<>"));
    }

    void LinkCardFactsTests::SlackStyles()
    {
        // Every piece in brackets, after the first letters of what it is.
        const auto read = [](const std::wstring_view text) {
            std::wstring all;
            for (const auto& span : LinkCards::SlackSpans(text))
            {
                all += (span.bold ? L"b" : L"") + std::wstring{ span.italic ? L"i" : L"" } + (span.strike ? L"s" : L"") + (span.code ? L"c" : L"") + L"[" + span.text + L"]";
            }
            return all;
        };
        VERIFY_ARE_EQUAL(std::wstring{ L"[before the ]b[weekly report][ goes out]" }, read(L"before the *weekly report* goes out"));
        VERIFY_ARE_EQUAL(std::wstring{ L"i[one][, ]s[two][ and ]c[a *b* _c_][.]" }, read(L"_one_, ~two~ and `a *b* _c_`."));
        VERIFY_ARE_EQUAL(std::wstring{ L"b[all ]bi[of]b[ it]" }, read(L"*all _of_ it*"));
        VERIFY_ARE_EQUAL(std::wstring{ L"bi[both]" }, read(L"*_both_*"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[(]b[note][)]" }, read(L"(*note*)"));

        // Signs that are only signs.
        for (const auto text : { L"snake_case_name", L"__init__", L"2 * 3 * 4", L"*.txt and *.md", L"~/bin and ~/lib", L"https://example.com/_a_/b_c", L"**", L"*one\ntwo*", L"* a *", L"``", L"`open", L"*" })
        {
            VERIFY_ARE_EQUAL(L"[" + std::wstring{ text } + L"]", read(text));
        }

        // A block of code is on lines of its own.
        VERIFY_ARE_EQUAL(std::wstring{ L"[run\n]c[a_b_c\n*d*][\nthen]" }, read(L"run```\na_b_c\n*d*\n```then"));
        VERIFY_ARE_EQUAL(std::wstring{ L"[```open]" }, read(L"```open"));

        VERIFY_ARE_EQUAL(std::wstring{ L"before the weekly report goes out" }, LinkCards::SlackPlain(L"before the *weekly report* goes out"));
        VERIFY_ARE_EQUAL(std::wstring{}, LinkCards::SlackPlain(L""));

        // Long, and full of signs that never close or that are nested for ever.
        std::wstring many;
        std::wstring nested;
        for (auto i = 0; i < 20000; ++i)
        {
            many += L" *a";
            nested += L"*_";
        }
        VERIFY_ARE_EQUAL(many, LinkCards::SlackPlain(many));
        VERIFY_IS_LESS_THAN_OR_EQUAL(LinkCards::SlackPlain(nested).size(), nested.size());

        const auto message = Facts(L"slack", L"message", { { L"message:/messages/-1/text", L"the *weekly report*" }, { L"message:/messages/-1/ts", L"1766850900.000100" } }, {});
        VERIFY_ARE_EQUAL(std::wstring{ L"the weekly report" }, message.title);
        VERIFY_ARE_EQUAL(std::wstring{ L"the *weekly report*" }, message.copyText);
    }

    void LinkCardFactsTests::SessionsAndPanes()
    {
        const Values settings{ { L"baseUrl", L"https://stith.example.com" } };
        const Values link{ { L"id", L"4f2a91c7-0000" }, { L"pane", L"w1N:p39" } };
        const auto session = Facts(L"stith", L"session", { { L"agent:/name", L"Refit the card" }, { L"agent:/status", L"waiting" }, { L"agent:/liveness", L"live" } }, link, settings);
        VERIFY_ARE_EQUAL(std::wstring{ L"Waiting for you" }, session.state);
        VERIFY_IS_TRUE(session.color == LinkCards::StateColor::Yellow);
        VERIFY_ARE_EQUAL(std::wstring{ L"4f2a91c7" }, session.number);
        VERIFY_ARE_EQUAL(std::wstring{ L"4f2a91c7-0000" }, session.copyText);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://stith.example.com/agent/4f2a91c7-0000" }, session.titleUri);
        VERIFY_ARE_EQUAL(std::wstring{ L"Running" }, session.values.at(L"liveness"));

        VERIFY_ARE_EQUAL(std::wstring{ L"Working" }, Facts(L"shefrd", L"pane", { { L"pane:/label", L"build" }, { L"pane:/status", L"working" } }, link).state);
        VERIFY_ARE_EQUAL(std::wstring{ L"Asleep" }, Facts(L"shefrd", L"pane", { { L"pane:/label", L"build" }, { L"pane:/status", L"idle" }, { L"pane:/asleep", L"true" } }, link).state);
        VERIFY_ARE_EQUAL(std::wstring{}, Facts(L"shefrd", L"pane", { { L"pane:/found", L"false" } }, link).number);
    }

    void LinkCardFactsTests::ReadsTheLinkItself()
    {
        const auto read = [](const std::wstring_view service, const std::map<std::wstring, std::wstring>& groups) {
            ::Microsoft::Terminal::LinkCards::Source link;
            link.group = [&](const std::wstring_view key) {
                const auto found = groups.find(std::wstring{ key });
                return found == groups.end() ? std::wstring{} : found->second;
            };
            return ::Microsoft::Terminal::LinkCards::FromLink(service, link);
        };
        const auto pull = read(L"github", { { L"owner", L"aylith-labs" }, { L"repo", L"mullion" }, { L"number", L"138" } });
        VERIFY_ARE_EQUAL(std::wstring{ L"#138" }, pull.number);
        VERIFY_ARE_EQUAL(std::wstring{ L"aylith-labs/mullion #138" }, pull.numberLong);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://github.com/aylith-labs/mullion" }, pull.projectUri);
        // "mullion#138" does not say whose repository it is.
        const auto bare = read(L"github", { { L"repo", L"mullion" }, { L"number", L"138" } });
        VERIFY_ARE_EQUAL(std::wstring{ L"mullion #138" }, bare.numberLong);
        VERIFY_ARE_EQUAL(std::wstring{}, bare.projectUri);
        VERIFY_ARE_EQUAL(std::wstring{ L"9f2c41a" }, read(L"github", { { L"owner", L"aylith-labs" }, { L"repo", L"mullion" }, { L"sha", L"9f2c41a0d2" } }).number);
        VERIFY_ARE_EQUAL(std::wstring{ L"ACME-142" }, read(L"jira", { { L"key", L"ACME-142" } }).number);
        VERIFY_ARE_EQUAL(std::wstring{ L"4f2a91c7" }, read(L"stith", { { L"id", L"4f2a91c7-0000" } }).number);
        VERIFY_ARE_EQUAL(std::wstring{ L"w1N:p39" }, read(L"shefrd", { { L"pane", L"w1N:p39" } }).number);
        VERIFY_ARE_EQUAL(std::wstring{}, read(L"slack", { { L"channel", L"C0EXAMPLE" } }).number);
    }

    void LinkCardFactsTests::KnowsWhyAServiceSaidNo()
    {
        using LinkCards::Refusal;
        const auto is = [](const Refusal expected, const uint32_t status, const bool nothingLeft = false) {
            VERIFY_ARE_EQUAL(static_cast<int>(expected), static_cast<int>(LinkCards::RefusalOf(status, nothingLeft)));
        };
        is(Refusal::SignedOut, 401);
        is(Refusal::NoAccess, 403);
        is(Refusal::RateLimited, 403, true);
        is(Refusal::RateLimited, 429);
        is(Refusal::NotFound, 404);
        is(Refusal::NotFound, 410);
        is(Refusal::TimedOut, 408);
        is(Refusal::TimedOut, 504);
        is(Refusal::ServerError, 500);
        is(Refusal::ServerError, 503);
        is(Refusal::Other, 400);
        is(Refusal::Other, 422);

        // These would be the same a moment later. The others are asked again soon.
        for (const auto refusal : { Refusal::SignedOut, Refusal::NotFound, Refusal::NoAccess })
        {
            VERIFY_IS_TRUE(LinkCards::IsFinal(refusal));
        }
        for (const auto refusal : { Refusal::TimedOut, Refusal::RateLimited, Refusal::ServerError, Refusal::Other })
        {
            VERIFY_IS_FALSE(LinkCards::IsFinal(refusal));
        }
    }

    void LinkCardFactsTests::KnowsWhatARequestWaitsFor()
    {
        using LinkCards::NeedsAnswerOf;
        VERIFY_IS_TRUE(NeedsAnswerOf(L"https://example.com/{{sha}}{{item:/head/sha}}/checks", L"item"));
        VERIFY_IS_TRUE(NeedsAnswerOf(L"{{ item:/id }}", L"item"));
        VERIFY_IS_TRUE(NeedsAnswerOf(L"{{comments:}}", L"comments"));
        VERIFY_IS_TRUE(NeedsAnswerOf(L"{{/id}}", L"item"));

        VERIFY_IS_FALSE(NeedsAnswerOf(L"https://example.com/item:/{{owner}}/{{repo}}", L"item"));
        VERIFY_IS_FALSE(NeedsAnswerOf(L"{{items:/id}}{{settings.item}}", L"item"));
        VERIFY_IS_FALSE(NeedsAnswerOf(L"{{item", L"item"));
        VERIFY_IS_FALSE(NeedsAnswerOf(L"{{", L"item"));
        VERIFY_IS_FALSE(NeedsAnswerOf(L"", L"item"));
    }

    void LinkCardFactsTests::AFailedTabIsNotAnEmptyOne()
    {
        const auto comments = [](const bool answered, const bool isArray, const bool fetchFailed, const std::set<std::wstring>& steps) {
            return LinkCards::TabFailed(L"comments:/comments", L"comments", true, answered, isArray, fetchFailed, steps);
        };
        // "No comments" needs an answer that says so.
        VERIFY_IS_FALSE(comments(true, true, false, {}));
        VERIFY_IS_FALSE(comments(true, true, false, { L"transitions" }));
        // Never asked for, because nothing says there is anything.
        VERIFY_IS_FALSE(comments(false, false, false, {}));

        VERIFY_IS_TRUE(comments(false, false, false, { L"comments" }));
        VERIFY_IS_TRUE(comments(true, false, false, { L"comments" }));
        VERIFY_IS_TRUE(comments(true, false, false, {}));
        VERIFY_IS_TRUE(comments(false, false, true, {}));

        // A tab of the first answer has no request of its own; its path names it.
        VERIFY_IS_TRUE(LinkCards::TabFailed(L"item:/body", L"", false, true, false, false, { L"item" }));
        VERIFY_IS_TRUE(LinkCards::TabFailed(L"comments:", L"", true, true, false, false, { L"comments" }));
        VERIFY_IS_FALSE(LinkCards::TabFailed(L"item:/body", L"", false, true, false, false, { L"comments" }));
        VERIFY_IS_FALSE(LinkCards::TabFailed(L"/body", L"", false, true, false, false, { L"/body" }));
    }

    void LinkCardFactsTests::NothingFetchedSaysNothing()
    {
        for (const auto& [service, kind] : { std::pair{ L"github", L"pullRequest" }, { L"github", L"issue" }, { L"github", L"commit" }, { L"jira", L"ticket" }, { L"slack", L"message" }, { L"stith", L"session" }, { L"other", L"" } })
        {
            const auto facts = Facts(service, kind, {}, { { L"id", L"4f2a91c7" } });
            VERIFY_ARE_EQUAL(std::wstring{}, facts.title);
            VERIFY_ARE_EQUAL(std::wstring{}, facts.state);
            VERIFY_ARE_EQUAL(std::wstring{}, facts.number);
            VERIFY_ARE_EQUAL(std::wstring{}, facts.copyText);
        }
    }
}
