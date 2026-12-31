// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <set>

#include "../inc/KnownAgents.h"

using namespace WEX::TestExecution;
using namespace Mullion;

namespace ControlUnitTests
{
    class KnownAgentsTests
    {
        BEGIN_TEST_CLASS(KnownAgentsTests)
        END_TEST_CLASS()

        TEST_METHOD(FindsByAnyOfItsNames);
        TEST_METHOD(NamesBelongToOneAgent);
        TEST_METHOD(IconsAreForXaml);
        TEST_METHOD(ReadsIconNames);
        TEST_METHOD(ReadsAgentsFromSettings);
    };

    void KnownAgentsTests::FindsByAnyOfItsNames()
    {
        const auto claude = Agents::Find(L"claude");
        VERIFY_IS_TRUE(claude && claude->Name == L"Claude Code");
        VERIFY_IS_TRUE(Agents::Find(L"Claude-Code") == claude);
        VERIFY_IS_TRUE(Agents::Find(L"Claude Code") == claude);
        const auto cursor = Agents::Find(L"cursor-agent");
        VERIFY_IS_TRUE(cursor && cursor->Id == L"cursor");
        VERIFY_IS_NULL(Agents::Find(L""));
        VERIFY_IS_NULL(Agents::Find(L"vim"));
        VERIFY_IS_NULL(Agents::Find(L"claude-something"));
    }

    void KnownAgentsTests::NamesBelongToOneAgent()
    {
        std::set<std::wstring_view> names;
        for (const auto& agent : Agents::Known)
        {
            VERIFY_IS_FALSE(agent.Id.empty() || agent.Name.empty());
            std::set<std::wstring_view> own{ agent.Id };
            for (const auto name : { agent.Name, agent.Program, agent.App })
            {
                if (!name.empty())
                {
                    own.insert(name);
                }
            }
            for (const auto name : own)
            {
                VERIFY_IS_TRUE(names.insert(name).second, std::wstring{ name }.c_str());
            }
        }
    }

    void KnownAgentsTests::IconsAreForXaml()
    {
        for (const auto& agent : Agents::Known)
        {
            if (agent.Icon.empty())
            {
                continue;
            }
            VERIFY_IS_TRUE(agent.Icon.starts_with(L"F0M") || agent.Icon.starts_with(L"F1M"));
            VERIFY_ARE_EQUAL(std::wstring_view::npos, agent.Icon.find_first_not_of(L"0123456789.- FMmLlHhVvCcSsQqTtAaZz"));
        }
    }

    void KnownAgentsTests::ReadsIconNames()
    {
        const auto claude = Agents::Find(L"claude");
        VERIFY_ARE_EQUAL(std::wstring{ L"agent:claude" }, Agents::IconOf(*claude));
        VERIFY_IS_TRUE(Agents::FromIcon(L"agent:claude") == claude);
        VERIFY_IS_TRUE(Agents::IsIcon(L"agent:unknown"));
        VERIFY_IS_NULL(Agents::FromIcon(L"agent:unknown"));
        VERIFY_IS_FALSE(Agents::IsIcon(L"agent:"));
        VERIFY_IS_FALSE(Agents::IsIcon(L"ms-appx:///ProfileIcons/pwsh.png"));
    }

    void KnownAgentsTests::ReadsAgentsFromSettings()
    {
        const auto own = Agents::ParseOwn(L" my-agent = C:/a=b.png ");
        VERIFY_IS_TRUE(own.Name == L"my-agent");
        VERIFY_IS_TRUE(own.Icon == L"C:/a=b.png");
        const auto icon = Agents::IconOf(own);
        VERIFY_IS_TRUE(Agents::IsIcon(icon));
        VERIFY_IS_NULL(Agents::FromIcon(icon));
        VERIFY_IS_TRUE(Agents::PlainIcon(icon) == own.Icon);

        for (const auto text : { L"other", L"other=" })
        {
            VERIFY_IS_TRUE(Agents::ParseOwn(text).Name == L"other");
            VERIFY_IS_TRUE(Agents::ParseOwn(text).Icon == L"\xE99A");
        }
        VERIFY_IS_TRUE(Agents::PlainIcon(L"agent:claude") == L"agent:claude");
        VERIFY_IS_TRUE(Agents::PlainIcon(L"C:/a.png") == L"C:/a.png");
    }
}
