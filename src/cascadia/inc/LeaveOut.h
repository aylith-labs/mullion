// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

// For lists that are made from the user's settings, of which there are more kinds than anybody
// has tested. One item that can't be made is left out, and the others are still there.
//
// This is about C++ exceptions, which say that something wasn't possible. It's not about access
// violations: after one of those nothing in the process can be trusted, and it has to end.

#pragma once

#include <algorithm>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Mullion::LeaveOut
{
    // What was left out, for a note to the user.
    class Names
    {
    public:
        void Add(std::wstring name)
        {
            if (std::find(_names.begin(), _names.end(), name) == _names.end())
            {
                _names.push_back(std::move(name));
            }
        }

        // All of them on one line, as long as it's short. Empty if there are none, and from then on.
        std::wstring Take()
        {
            static constexpr size_t most{ 3 };
            std::wstring text;
            const auto names = std::exchange(_names, {});
            for (size_t i = 0; i < std::min(names.size(), most); ++i)
            {
                text.append(i ? L", " : L"").append(names[i]);
            }
            if (names.size() > most)
            {
                text.append(L" +").append(std::to_wstring(names.size() - most));
            }
            return text;
        }

    private:
        std::vector<std::wstring> _names;
    };

    // "name" is only asked if "make" has failed, and may fail as well. "failed" is called while the
    // exception is still the current one.
    template<typename Make, typename Name, typename Failed>
    bool Try(Make&& make, Name&& name, Failed&& failed)
    {
        try
        {
            make();
            return true;
        }
        catch (...)
        {
            std::wstring text;
            try
            {
                text = name();
            }
            catch (...)
            {
            }
            failed(text.empty() ? std::wstring{ L"?" } : std::move(text));
            return false;
        }
    }
}
