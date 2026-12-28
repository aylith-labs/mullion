// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What streamer mode takes for a secret.

#pragma once

#include <array>
#include <string_view>

namespace Secrets
{
    // ICU expressions. If one has a group, only what the group matches is hidden,
    // so that "password=" stays readable. None can find everything: what follows
    // no form and has no name next to it looks like any other word.
    inline constexpr std::array<std::wstring_view, 6> Patterns{
        // The tokens of services that start all of theirs the same way.
        LR"(\b(?:gh[pousr]_|github_pat_|glpat-|sk_live_|sk_test_|rk_live_|rk_test_|whsec_|xox[abeoprs]-|xapp-|pypi-|AIza|ya29\.|dop_v1_|shp(?:at|ca|pa|ss)_|lin_api_|ntn_|SG\.(?=[\w-]{16}))[\w.+/-]{4,}=*|\b(?:AKIA|ASIA)[A-Z0-9]{8,}|\b(?:sk-|npm_|hf_|figd_|AGE-SECRET-KEY-)[\w-]{16,}|\beyJ[\w-]{8,}(?:\.[\w-]*){0,4})",
        // A private key, up to where it ends or stops looking like one.
        LR"(-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----((?:\s+[A-Za-z0-9+/=]{16,}|\s+[A-Za-z0-9+/=]+(?=\s*-----END))+))",
        // The value of something with a telling name. A number is a count, as in "tokens: 1200".
        LR"((?i)(?:passw(?:or)?d|passphrase|secret|token|api[_-]?key|access[_-]?key|private[_-]?key|encryption[_-]?key|credential)s?(?:[_-][\w-]{0,32})?["']?\s{0,8}(?:=>?|:)\s{0,8}["']?(?!\d[\d.,]*[kKmM%]?(?:[\s,;)]|$))(?!["'\s])([^\s"',;]{3,}))",
        // The same as an option of a command, or in a connection string.
        LR"((?i)(?<![\w-])--?[\w-]{0,32}(?:password|passphrase|secret|token|api-?key)[= ]["']?(?!-)([^\s"']{3,})|;\s*pwd=([^;\s"']+))",
        // The Authorization header.
        LR"((?i)\bauthorization["']?\s*[:=]\s*["']?(?:(?:bearer|basic|token|digest)\s+)?([^\s"',]{4,})|\bbearer\s+([\w.~+/=-]{12,}))",
        // The password in an address.
        LR"(\w://[^\s/:@]*:([^\s/@]+)@)",
    };
}
