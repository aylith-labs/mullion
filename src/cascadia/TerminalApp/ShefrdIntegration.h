// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

namespace TerminalApp
{
    // Whether the user turned the shefrd integration on. Gates "Move to shefrd".
    inline bool ShefrdIntegrationEnabled(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings)
    {
        const auto map = settings ? settings.GlobalSettings().Integrations() : nullptr;
        const auto entry = map ? map.TryLookup(L"shefrd") : nullptr;
        return entry && entry.Enabled();
    }
}
