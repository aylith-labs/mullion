// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/PromptBox.h"
#include "PromptScreens.h"

using namespace WEX::Common;
using namespace WEX::TestExecution;
using namespace Mullion;
using PromptBox::Prompt;
using PromptBox::State;

namespace ControlUnitTests
{
    class PromptBoxTests
    {
        BEGIN_TEST_CLASS(PromptBoxTests)
        END_TEST_CLASS()

        TEST_METHOD(ReadsEveryCapturedDraftAsItWasTyped);
        TEST_METHOD(AScreenWithNoPromptIsNeverADraft);
        TEST_METHOD(FillsInWhatWasPasted);
        TEST_METHOD(KeepsWhatIsTypedUntilItIsSent);
        TEST_METHOD(PutsTextBackOnce);
        TEST_METHOD(LeavesAPromptWithTextAlone);
    };

    // The captures hold no text wider than one column a character where that matters.
    static size_t _columns(const std::wstring_view text)
    {
        return text.size();
    }

    static Prompt _read(const std::wstring_view agent, const std::wstring_view screen)
    {
        return PromptBox::Read(agent, screen, 120, 40, _columns);
    }

    static std::wstring _numbered(const std::wstring_view word, const size_t digits, const int count)
    {
        std::wstring text;
        for (auto i = 0; i < count; ++i)
        {
            const auto number = std::to_wstring(i);
            text.append(i ? L" " : L"").append(word).append(digits - number.size(), L'0').append(number);
        }
        return text;
    }

    // What each draft was. "lines" was pasted, and an agent may show a paste as a stand-in.
    // "tall" is longer than most prompts grow. Nothing for a draft that agent has no answer to.
    static std::optional<Prompt> _drafted(const std::wstring_view agent, const std::wstring_view draft)
    {
        const auto text = [](std::wstring typed) { return Prompt{ State::Text, std::move(typed) }; };
        const Prompt partly{ State::Partly, {} };

        if (draft == L"empty")
        {
            return Prompt{ State::Empty, {} };
        }
        if (draft == L"typed")
        {
            return text(L"zebra draft");
        }
        if (draft == L"wrap" || draft == L"long")
        {
            // Cline's is as tall as it grows then, so there could be more above.
            return agent == L"cline" ? partly :
                   draft == L"wrap"  ? text(L"zebra " + _numbered(L"word", 3, 45)) :
                                       text(std::wstring(300, L'x') + L" end");
        }
        if (draft == L"lines")
        {
            return text(agent == L"claude"   ? L"[Pasted text #1 +3 lines]" :
                        agent == L"opencode" ? L"[Pasted ~4 lines]" :
                                               L"zebra one\n  indented two\n\nfour");
        }
        if (draft == L"tall")
        {
            return agent == L"letta" || agent == L"codex" ? text(_numbered(L"tall", 4, 260)) : partly;
        }
        if (draft == L"paste")
        {
            if (agent == L"omp")
            {
                return partly;
            }
            const auto standIn = agent == L"claude"                                              ? L"see [Pasted text #1 +29 lines] tail" :
                                 agent == L"cline"                                               ? L"see [zebra line 0 zebra line 1 zebra line 2 zebra lin... Pasted +30 lines] tail" :
                                 agent == L"letta"                                               ? L"see [Pasted text #1 +30 lines] tail" :
                                 agent == L"qwen"                                                ? L"see [Pasted Content 409 chars] tail" :
                                 agent == L"copilot"                                             ? L"see [Paste #1 - 30 lines] tail" :
                                 agent == L"opencode" || agent == L"kilo"                        ? L"see [Pasted ~30 lines]  tail" :
                                 agent == L"pi" || agent == L"mastracode" || agent == L"kimi" ? L"see [paste #1 +30 lines] tail" :
                                                                                                   nullptr;
            return standIn ? std::optional{ text(standIn) } : std::nullopt;
        }
        return std::nullopt;
    }

    void PromptBoxTests::ReadsEveryCapturedDraftAsItWasTyped()
    {
        for (const auto& known : PromptBox::Descriptions)
        {
            auto screens = 0;
            for (const auto& capture : PromptScreens)
            {
                const auto want = capture.Agent == known.Agent ? _drafted(capture.Agent, capture.Draft) : std::nullopt;
                if (!want)
                {
                    continue;
                }
                ++screens;
                const auto got = _read(capture.Agent, capture.Screen);
                const auto name = std::wstring{ capture.Agent } + L" " + std::wstring{ capture.Draft } + L": " + got.Text;
                VERIFY_ARE_EQUAL(static_cast<int>(want->What), static_cast<int>(got.What), name.c_str());
                VERIFY_IS_TRUE(want->Text == got.Text, name.c_str());
            }
            VERIFY_IS_GREATER_THAN_OR_EQUAL(screens, 5, std::wstring{ known.Agent }.c_str());
        }
    }

    void PromptBoxTests::AScreenWithNoPromptIsNeverADraft()
    {
        const Prompt unknown;
        for (const auto& known : PromptBox::Descriptions)
        {
            for (const auto screen : { L"", L"$ ls\na  b", L"loading", L"───" })
            {
                VERIFY_IS_TRUE(_read(known.Agent, screen) == unknown, std::wstring{ known.Agent }.c_str());
            }
        }
        VERIFY_IS_TRUE(_read(L"nobody", L"❯ hi") == unknown);
        VERIFY_IS_TRUE(PromptBox::Read(L"claude", L"", 0, 0, _columns) == unknown);
    }

    void PromptBoxTests::FillsInWhatWasPasted()
    {
        const std::vector<std::wstring> pastes{ L"one", L"a\nb\nc", L"x\ny" };
        const auto fill = [&](const std::wstring_view text) { return PromptBox::Fill(text, pastes); };

        VERIFY_IS_TRUE(fill(L"see [Pasted text #1 +2 lines] ok") == L"see a\nb\nc ok");
        VERIFY_IS_TRUE(fill(L"[Pasted ~3 lines] [paste #2 +2 lines]") == L"a\nb\nc x\ny");
        VERIFY_IS_TRUE(fill(L"see [a b c... Pasted +3 lines] x") == L"see a\nb\nc x");
        VERIFY_IS_TRUE(fill(L"[Pasted Content 3 chars]") == L"one");
        VERIFY_IS_TRUE(fill(L"[Pasted text #1 +40 lines]") == L"[a paste was here]");
        VERIFY_IS_TRUE(fill(L"[Image #1] hi") == L"[a picture was here] hi");
        VERIFY_IS_TRUE(fill(L"a[0] = [1, 2]; [") == L"a[0] = [1, 2]; [");
        VERIFY_IS_TRUE(PromptBox::Fill({}, {}).empty());
    }

    using Step = PromptBox::Keeper::Step;

    static const Prompt Unknown{};
    static const Prompt Empty{ State::Empty, {} };
    static const Prompt Partly{ State::Partly, {} };

    static Prompt _typed(std::wstring text)
    {
        return { State::Text, std::move(text) };
    }

    void PromptBoxTests::KeepsWhatIsTypedUntilItIsSent()
    {
        PromptBox::Keeper keeper;
        VERIFY_IS_TRUE(keeper.Look(Unknown, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(_typed(L"zebra"), true) == Step::Save);
        VERIFY_IS_TRUE(keeper.Look(_typed(L"zebra"), true) == Step::Nothing);

        keeper.Pasted(L"a\r\nb\rc");
        VERIFY_IS_TRUE(keeper.Look(_typed(L"zebra [Pasted text #1 +2 lines]"), true) == Step::Save);
        VERIFY_IS_TRUE(keeper.Kept() == L"zebra a\nb\nc");

        // Neither a menu over the prompt nor text that no longer fits loses what was seen.
        VERIFY_IS_TRUE(keeper.Look(Unknown, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(Partly, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Kept() == L"zebra a\nb\nc");

        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Forget);
        VERIFY_IS_TRUE(keeper.Kept().empty());
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);

        VERIFY_IS_TRUE(keeper.Look(_typed(L"/exi"), true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(_typed(L"/review this"), true) == Step::Save);

        // What an earlier run left is removed by the first prompt seen empty.
        PromptBox::Keeper fresh;
        VERIFY_IS_TRUE(fresh.Look(Empty, true) == Step::Forget);
        VERIFY_IS_TRUE(fresh.Look(Empty, true) == Step::Nothing);
    }

    void PromptBoxTests::PutsTextBackOnce()
    {
        PromptBox::Keeper keeper;
        keeper.Owe(L"one\ntwo");
        VERIFY_IS_TRUE(keeper.Look(Unknown, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(Empty, false) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(Empty, false) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::PutBack);
        VERIFY_IS_TRUE(keeper.Kept() == L"one\ntwo");

        // It takes a moment to show up, and can do so as a stand-in.
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(_typed(L"[Pasted text #1 +1 lines]"), true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Kept() == L"one\ntwo");
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Forget);
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);

        // An agent that never shows it is not asked again.
        keeper.Owe(L"one");
        auto back = 0;
        for (auto i = 0; i < 20; ++i)
        {
            back += keeper.Look(Empty, true) == Step::PutBack;
        }
        VERIFY_ARE_EQUAL(1, back);
    }

    void PromptBoxTests::LeavesAPromptWithTextAlone()
    {
        // The agent put its own copy back, or the user was faster.
        PromptBox::Keeper keeper;
        keeper.Owe(L"old");
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(_typed(L"new"), true) == Step::Save);
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Forget);
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);
        VERIFY_IS_TRUE(keeper.Look(Empty, true) == Step::Nothing);
    }
}
