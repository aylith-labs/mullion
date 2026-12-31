// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "../../inc/GitHubAuthentication.h"
#include "../inc/LinkCardFacts.h"
#include "HyperlinkPreviewService.h"
#include "ProcessCapture.h"
#include "../UIMarkdown/AdfMarkdown.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Security.Cryptography.h>
#include <winrt/Windows.Security.Cryptography.Certificates.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>

#include <til/string.h>
#include <til/u8u16convert.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <utility>
#include <vector>

// Last, and deliberately: <icu.h> brings a large C header full of macros along
// with it, and everything above should see the SDK's own spelling of things.
#include <til/regex.h>

using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;

namespace Model = winrt::Microsoft::Terminal::Settings::Model;
namespace Control = winrt::Microsoft::Terminal::Control;
namespace WWH = winrt::Windows::Web::Http;

namespace winrt::TerminalApp::implementation
{
    // Everything the service knows between two Rebuild() calls. Immutable once
    // published, so a fetch that is already running keeps a coherent view of
    // the world even while the user is editing settings.
    struct HyperlinkPreviewSnapshot
    {
        // A compiled matcher. The regex here is a TEMPLATE and is never matched
        // against directly: a URegularExpression carries the match state, so
        // each use clones it (uregex_clone, which is far cheaper than reopening
        // the pattern -- the same reasoning as Terminal::_getPatterns).
        struct Matcher
        {
            Model::IntegrationMatcherKind Kind{ Model::IntegrationMatcherKind::Link };
            til::ICU::unique_uregex Regex;
            // ICU can map a name to a group number but cannot enumerate the
            // names in a pattern, so they are scraped out of the pattern text.
            std::vector<std::wstring> GroupNames;
            std::wstring HostSetting;
            std::wstring LinkTemplate;
            std::wstring OpenAction;
        };

        struct Step
        {
            std::wstring Id;
            bool IsCommand{ false };
            std::wstring Url;
            std::wstring Method;
            std::vector<std::pair<std::wstring, std::wstring>> Headers;
            std::wstring AuthType;
            std::wstring AuthUser;
            std::wstring AuthPassword;
            std::wstring Body;
            bool AllowUntrusted{ false };
            std::wstring CommandLine;
            std::wstring Stdin;
            std::wstring When;
            std::wstring Unless;
            unsigned long TimeoutMs{ 8000 };
            // A failing optional step is stepped over rather than ending the
            // pipeline: an undocumented endpoint that 400s on some servers, or
            // a probe (`gh auth token`) that is allowed to come back empty.
            bool Optional{ false };
            // Skipped by the fetch that paints the card; run by GetTabAsync
            // when a tab naming this step is first opened.
            bool Deferred{ false };
            // See SharedAnswer.
            bool Shared{ false };
        };

        struct Field
        {
            std::wstring Key;
            std::wstring Label;
            std::wstring Path;
            std::wstring IconPath;
            // Non-empty: a pointer to an array this field repeats over, each
            // element readable as the step id "item".
            std::wstring EachPath;
            std::wstring Placement;
            std::wstring LinkTemplate;
            // A URL the result carries whole, read as a pointer rather than
            // built (and percent-encoded) as a template.
            std::wstring LinkPath;
            std::wstring ColorPath;
            std::wstring Color;
            std::wstring Format;
            int32_t Kind{ 0 };
            // Chosen for Details. A row on the card can hold any field.
            bool Visible{ true };
        };

        // A kind of link the manifest names, and the fields it can show. See
        // Model::LinkFieldCatalog, which offers the same list to the editors.
        struct LinkKind
        {
            std::wstring Key;
            std::wstring Card;
            std::wstring When;
            struct Entry
            {
                std::wstring Field;
                std::wstring Group;
                std::wstring GroupLabel;
                bool OnFirstLine{ false };
            };
            std::vector<Entry> Fields;
        };

        // A display grouping: which field keys belong together, and what to
        // call the heading they sit under.
        struct FieldGroup
        {
            std::wstring Key;
            std::wstring Label;
            std::vector<std::wstring> Fields;
        };

        // Secondary content the user turned on. Body reads one value out of the
        // step results; List repeats one entry shape over an array.
        struct Tab
        {
            std::wstring Key;
            std::wstring Label;
            bool IsList{ false };
            std::wstring Path;
            std::wstring Format;
            std::wstring ItemAuthorPath;
            std::wstring ItemAvatarPath;
            std::wstring ItemBodyPath;
            std::wstring ItemTimePath;
            // The deferred step this tab's content comes from, if any.
            std::wstring StepId;
        };

        // Something the user can do to the thing behind the link. A Choice
        // action's options come out of the step results; a Button's request is
        // simply fired.
        struct Action
        {
            std::wstring Key;
            std::wstring Label;
            bool IsChoice{ false };
            // Templates tested against the card's own results: offered only
            // when When is present and Unless is not (see IsPresent).
            std::wstring When;
            std::wstring Unless;

            std::wstring OptionsPath;
            std::wstring OptionIdPath;
            std::wstring OptionLabelPath;
            std::wstring OptionBadgePath;
            std::wstring OptionColorPath;
            std::wstring OptionTargetIdPath;
            std::wstring CurrentStatePath;
            std::wstring OptionFieldsPath;

            std::wstring Method;
            std::wstring Url;
            std::wstring Body;
            std::vector<std::pair<std::wstring, std::wstring>> Headers;
            std::wstring AuthType;
            std::wstring AuthUser;
            std::wstring AuthPassword;
            bool AllowUntrusted{ false };
            unsigned long TimeoutMs{ 8000 };
        };

        struct Plugin
        {
            std::wstring Id;
            std::wstring Name;
            std::wstring Icon;
            std::wstring Html;
            // URL template of the integration's embeddable full view; see Integrations.idl.
            std::wstring Embed;
            int32_t CacheSeconds{ 300 };
            // Every required setting has a value and every credential is
            // present. Nothing is ever fetched for an integration that isn't.
            bool Configured{ false };
            std::map<std::wstring, std::wstring> Settings;
            std::map<std::wstring, std::wstring> Credentials;
            std::vector<Matcher> Matchers;
            std::vector<Step> Steps;
            // In manifest order.
            std::vector<Field> Fields;
            std::vector<LinkKind> LinkKinds;
            // Every group the manifest declared, whether or not any of its
            // fields survived the user's selection -- the stamping below looks
            // a field's group up by key, so an empty group simply never hits.
            std::vector<FieldGroup> FieldGroups;
            // Only the tabs the user chose to see, in manifest order.
            std::vector<Tab> Tabs;
            std::vector<Action> Actions;
            // ICU patterns the terminal scans output for while this integration
            // is enabled. Nothing in the fetch reads them -- what actually puts
            // them in front of the renderer is TerminalSettings, which builds
            // the same list straight off the manifests. They are kept here so
            // the snapshot stays a complete record of what an enabled
            // integration declared.
            std::vector<std::wstring> DetectPatterns;
        };

        // The window's enabled text-kind tooltip rules. These decide whether a
        // piece of plain terminal text is eligible for a preview at all.
        struct TextRule
        {
            til::ICU::unique_uregex Regex;
            std::wstring Integration;
        };

        std::vector<std::shared_ptr<Plugin>> Plugins;
        std::vector<TextRule> TextRules;
    };

    // What one run of an integration's steps produced. Kept alongside the
    // preview in the cache, because a tab opened later is built from the same
    // results the card was -- and a deferred step then joins them rather than
    // the whole pipeline being run again. Named in the header (as an incomplete
    // type) for that reason; the anonymous namespace below calls it
    // PipelineOutcome, which is what every use of it reads as.
    struct HyperlinkPreviewPipeline
    {
        // Keyed by step id, exactly as a "stepId:/pointer" path spells it.
        std::map<std::wstring, Windows::Data::Json::IJsonValue> Results;
        // The last step that parsed at all: what an unqualified "/pointer"
        // reads against.
        Windows::Data::Json::IJsonValue Last{ nullptr };
        std::wstring Error;
        Control::HyperlinkErrorKind ErrorKind{ Control::HyperlinkErrorKind::None };
        uint32_t ErrorStatus{ 0 }; // HTTP, 0 when there is none
        // Optional steps that failed. Deliberately NOT the card's error: an
        // absent `gh` or a Jira site without dev-status is an ordinary outcome,
        // and putting it on a hover card would train the user to ignore the
        // error line. Surfaced only when the fetch produced nothing else.
        std::vector<std::wstring> OptionalErrors;
        // Their ids, so that what they would have filled is not taken for empty.
        std::set<std::wstring> FailedSteps;
        // One of them may well work next time: the answer is not kept for long.
        bool Incomplete{ false };
        // Only while a first answer is made: the steps that are still to come.
        std::set<std::wstring> Outstanding;
    };
}

namespace
{
    using Snapshot = winrt::TerminalApp::implementation::HyperlinkPreviewSnapshot;
    using PipelineOutcome = winrt::TerminalApp::implementation::HyperlinkPreviewPipeline;
    using TemplateValueMap = std::map<std::wstring, std::wstring>;
    namespace Facts = ::Microsoft::Terminal::LinkCards;

    // ---- small string helpers -------------------------------------------

    std::wstring_view Trim(std::wstring_view text) noexcept
    {
        while (!text.empty() && (text.front() == L' ' || text.front() == L'\t'))
        {
            text.remove_prefix(1);
        }
        while (!text.empty() && (text.back() == L' ' || text.back() == L'\t'))
        {
            text.remove_suffix(1);
        }
        return text;
    }

    // ---- ICU ------------------------------------------------------------

    til::ICU::unique_uregex CompileRegex(const std::wstring& pattern)
    {
        if (pattern.empty())
        {
            return nullptr;
        }
        UErrorCode status = U_ZERO_ERROR;
        auto regex = til::ICU::CreateRegex(pattern, 0, &status);
        if (U_FAILURE(status))
        {
            // An unusable pattern is skipped, never fatal: manifests and rules
            // both come from files a person edits by hand.
            return nullptr;
        }
        return regex;
    }

    // The named capture groups a pattern declares. `(?<=` and `(?<!` are
    // lookbehind, not a group name, and an escaped `\(` opens nothing.
    std::vector<std::wstring> GroupNamesIn(std::wstring_view pattern)
    {
        std::vector<std::wstring> names;
        for (size_t i = 0; i + 3 < pattern.size(); ++i)
        {
            if (pattern[i] != L'(' || pattern[i + 1] != L'?' || pattern[i + 2] != L'<')
            {
                continue;
            }

            size_t backslashes = 0;
            for (size_t j = i; j-- > 0 && pattern[j] == L'\\';)
            {
                ++backslashes;
            }
            if (backslashes % 2 != 0)
            {
                continue;
            }

            if (pattern[i + 3] == L'=' || pattern[i + 3] == L'!')
            {
                continue;
            }

            const auto close = pattern.find(L'>', i + 3);
            if (close == std::wstring_view::npos)
            {
                continue;
            }

            const auto name = pattern.substr(i + 3, close - i - 3);
            // ICU's own rule for a capture group name: a letter followed by letters
            // and digits. Underscores are NOT allowed -- uregex_open rejects the
            // whole pattern with U_REGEX_INVALID_CAPTURE_GROUP_NAME, so a rule
            // written with "(?<ts_s>...)" never compiles and therefore never matches
            // anywhere: not here, and not in Terminal::_getPatterns either. Accepting
            // '_' here only advertised a name that could never come back.
            const auto usable = !name.empty() &&
                                ((name.front() >= L'a' && name.front() <= L'z') || (name.front() >= L'A' && name.front() <= L'Z')) &&
                                std::all_of(name.begin(), name.end(), [](wchar_t ch) {
                                    return (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9');
                                });
            if (usable)
            {
                names.emplace_back(name);
            }
        }
        return names;
    }

    // Runs one matcher against `text`, filling `groups` with the named captures
    // plus the conventional `match` (the whole match) and `uri` (the input).
    bool TryMatch(const til::ICU::unique_uregex& compiled,
                  const std::vector<std::wstring>& groupNames,
                  const std::wstring& text,
                  bool requireFullMatch,
                  TemplateValueMap& groups)
    {
        if (!compiled || text.empty())
        {
            return false;
        }

        UErrorCode status = U_ZERO_ERROR;
        til::ICU::unique_uregex regex{ uregex_clone(compiled.get(), &status) };
        if (U_FAILURE(status) || !regex)
        {
            return false;
        }

        uregex_setText(regex.get(), reinterpret_cast<const UChar*>(text.data()), gsl::narrow_cast<int32_t>(text.size()), &status);
        if (U_FAILURE(status))
        {
            return false;
        }

        const auto matched = requireFullMatch ? uregex_matches(regex.get(), 0, &status) : uregex_find(regex.get(), 0, &status);
        if (U_FAILURE(status) || !matched)
        {
            return false;
        }

        status = U_ZERO_ERROR;
        const auto wholeStart = uregex_start(regex.get(), 0, &status);
        const auto wholeEnd = uregex_end(regex.get(), 0, &status);
        if (U_SUCCESS(status) && wholeStart >= 0 && wholeEnd >= wholeStart)
        {
            groups[L"match"] = text.substr(gsl::narrow_cast<size_t>(wholeStart), gsl::narrow_cast<size_t>(wholeEnd - wholeStart));
        }
        groups[L"uri"] = text;

        for (const auto& name : groupNames)
        {
            status = U_ZERO_ERROR;
            const auto number = uregex_groupNumberFromName(regex.get(),
                                                           reinterpret_cast<const UChar*>(name.data()),
                                                           gsl::narrow_cast<int32_t>(name.size()),
                                                           &status);
            if (U_FAILURE(status) || number <= 0)
            {
                continue;
            }

            status = U_ZERO_ERROR;
            const auto start = uregex_start(regex.get(), number, &status);
            const auto end = uregex_end(regex.get(), number, &status);
            if (U_FAILURE(status) || start < 0 || end < start)
            {
                continue;
            }
            groups[name] = text.substr(gsl::narrow_cast<size_t>(start), gsl::narrow_cast<size_t>(end - start));
        }
        return true;
    }

    // ---- JSON -----------------------------------------------------------

    std::wstring FormatNumber(double value)
    {
        if (std::isfinite(value) && value == std::floor(value) && std::fabs(value) < 1e15)
        {
            return fmt::format(L"{}", static_cast<int64_t>(value));
        }
        return fmt::format(L"{}", value);
    }

    std::wstring ValueToString(const IJsonValue& value)
    {
        if (!value)
        {
            return {};
        }
        switch (value.ValueType())
        {
        case JsonValueType::String:
            return std::wstring{ value.GetString() };
        case JsonValueType::Number:
            return FormatNumber(value.GetNumber());
        case JsonValueType::Boolean:
            return value.GetBoolean() ? std::wstring{ L"true" } : std::wstring{ L"false" };
        default:
            // Null, and whole objects or arrays, have no sensible one-line
            // rendering; an empty field is simply not shown.
            return {};
        }
    }

    // RFC 6901 token escapes, decoded left to right so that "~01" is "~1".
    std::wstring UnescapePointerToken(std::wstring_view token)
    {
        std::wstring out;
        out.reserve(token.size());
        for (size_t i = 0; i < token.size(); ++i)
        {
            if (token[i] == L'~' && i + 1 < token.size())
            {
                if (token[i + 1] == L'1')
                {
                    out.push_back(L'/');
                    ++i;
                    continue;
                }
                if (token[i + 1] == L'0')
                {
                    out.push_back(L'~');
                    ++i;
                    continue;
                }
            }
            out.push_back(token[i]);
        }
        return out;
    }

    // RFC 6901, plus one extension: a negative array index counts back from the
    // end, so Slack's "the message we asked for" is /messages/-1/text whether
    // the API returned it alone or with context around it.
    IJsonValue ResolvePointer(const IJsonValue& root, std::wstring_view pointer)
    {
        if (!root)
        {
            return nullptr;
        }
        if (pointer.empty())
        {
            return root;
        }
        if (pointer.front() != L'/')
        {
            return nullptr;
        }

        auto current = root;
        size_t pos = 1;
        while (pos <= pointer.size())
        {
            if (!current)
            {
                return nullptr;
            }

            auto next = pointer.find(L'/', pos);
            if (next == std::wstring_view::npos)
            {
                next = pointer.size();
            }
            const auto token = UnescapePointerToken(pointer.substr(pos, next - pos));

            switch (current.ValueType())
            {
            case JsonValueType::Object:
            {
                const auto object = current.GetObject();
                const winrt::hstring key{ token };
                if (!object.HasKey(key))
                {
                    return nullptr;
                }
                current = object.Lookup(key);
                break;
            }
            case JsonValueType::Array:
            {
                const auto array = current.GetArray();
                if (token == L"length")
                {
                    return JsonValue::CreateNumberValue(array.Size());
                }
                int64_t index = 0;
                try
                {
                    size_t consumed = 0;
                    index = std::stoll(token, &consumed);
                    if (consumed != token.size())
                    {
                        return nullptr;
                    }
                }
                catch (...)
                {
                    return nullptr;
                }

                const auto size = static_cast<int64_t>(array.Size());
                if (index < 0)
                {
                    index += size;
                }
                if (index < 0 || index >= size)
                {
                    return nullptr;
                }
                current = array.GetAt(static_cast<uint32_t>(index));
                break;
            }
            default:
                return nullptr;
            }

            pos = next + 1;
        }
        return current;
    }

    // ---- templates ------------------------------------------------------

    struct ExpandContext
    {
        const TemplateValueMap* Groups{ nullptr };
        const TemplateValueMap* Settings{ nullptr };
        const TemplateValueMap* Credentials{ nullptr };
        const std::map<std::wstring, IJsonValue>* Results{ nullptr };
        // {{field.<key>}} -- what the user filled into an action's form. Null
        // everywhere except on the action path.
        const TemplateValueMap* ActionFields{ nullptr };
    };

    // How a substituted value is quoted for the place it lands in.
    enum class Escape
    {
        None,
        Url,
        Json
    };

    // Enough of RFC 8259 to keep a value from breaking out of the string it is
    // being pasted into. Applied to every substitution in a JSON body, not just
    // the data-derived ones: a password with a quote in it would break the body
    // exactly as surely as a comment would.
    std::wstring JsonEscape(std::wstring_view value)
    {
        std::wstring out;
        out.reserve(value.size());
        for (const auto ch : value)
        {
            switch (ch)
            {
            case L'"':
                out.append(L"\\\"");
                break;
            case L'\\':
                out.append(L"\\\\");
                break;
            case L'\b':
                out.append(L"\\b");
                break;
            case L'\f':
                out.append(L"\\f");
                break;
            case L'\n':
                out.append(L"\\n");
                break;
            case L'\r':
                out.append(L"\\r");
                break;
            case L'\t':
                out.append(L"\\t");
                break;
            default:
                if (ch < 0x20)
                {
                    out.append(fmt::format(L"\\u{:04x}", static_cast<uint32_t>(ch)));
                }
                else
                {
                    out.push_back(ch);
                }
                break;
            }
        }
        return out;
    }

    // `fromData` says whether the value came from the matched text or from an
    // earlier step's result, as opposed to from the user's own configuration.
    // Only the former is percent-encoded inside a URL: a setting like
    // "https://stith.lvh.me" is a whole scheme and host and must stay as typed.
    std::wstring LookupToken(std::wstring_view name, const ExpandContext& context, bool& fromData)
    {
        fromData = false;

        constexpr std::wstring_view settingsPrefix{ L"settings." };
        constexpr std::wstring_view credentialsPrefix{ L"credentials." };
        constexpr std::wstring_view fieldPrefix{ L"field." };

        const auto lookIn = [](const TemplateValueMap* map, std::wstring_view key) -> std::wstring {
            if (!map)
            {
                return {};
            }
            const auto found = map->find(std::wstring{ key });
            return found == map->end() ? std::wstring{} : found->second;
        };

        if (name.starts_with(settingsPrefix))
        {
            return lookIn(context.Settings, name.substr(settingsPrefix.size()));
        }
        if (name.starts_with(credentialsPrefix))
        {
            return lookIn(context.Credentials, name.substr(credentialsPrefix.size()));
        }
        if (name.starts_with(fieldPrefix))
        {
            // The user typed it, so it is data even though it never came off
            // the wire -- it gets percent-encoded in a URL like anything else.
            fromData = true;
            return lookIn(context.ActionFields, name.substr(fieldPrefix.size()));
        }

        fromData = true;

        // "<stepId>:<json-pointer>" reaches into an earlier step's result.
        if (const auto colon = name.find(L':'); colon != std::wstring_view::npos)
        {
            if (context.Results)
            {
                const auto found = context.Results->find(std::wstring{ name.substr(0, colon) });
                if (found != context.Results->end())
                {
                    return ValueToString(ResolvePointer(found->second, name.substr(colon + 1)));
                }
            }
            return {};
        }

        return lookIn(context.Groups, name);
    }

    std::wstring Expand(std::wstring_view templateText, const ExpandContext& context, Escape escape);

    // The test behind every `when`/`unless`: a template counts as present when
    // it expands to something other than nothing or "false". The second half
    // is what lets a server that always sends a boolean drive one -- stith's
    // pane card carries "hibernated": false for an awake agent, and without
    // it {{pane:/hibernated}} would be present on every pane.
    bool IsPresent(std::wstring_view templateText, const ExpandContext& context)
    {
        const auto value = Expand(templateText, context, Escape::None);
        return !value.empty() && value != L"false";
    }

    // {{name}} substitution, and nothing else. An unknown name expands to
    // nothing, which is what makes `when`/`unless` work as presence tests.
    std::wstring Expand(std::wstring_view templateText, const ExpandContext& context, Escape escape)
    {
        std::wstring out;
        out.reserve(templateText.size());

        size_t pos = 0;
        while (pos < templateText.size())
        {
            const auto open = templateText.find(L"{{", pos);
            if (open == std::wstring_view::npos)
            {
                out.append(templateText.substr(pos));
                break;
            }
            out.append(templateText.substr(pos, open - pos));

            const auto close = templateText.find(L"}}", open + 2);
            if (close == std::wstring_view::npos)
            {
                // An unterminated placeholder is literal text, not an error.
                out.append(templateText.substr(open));
                break;
            }

            const auto name = Trim(templateText.substr(open + 2, close - open - 2));
            auto fromData = false;
            auto value = LookupToken(name, context, fromData);
            if (!value.empty())
            {
                if (escape == Escape::Url && fromData)
                {
                    value = std::wstring{ Uri::EscapeComponent(winrt::hstring{ value }) };
                }
                else if (escape == Escape::Json)
                {
                    value = JsonEscape(value);
                }
            }
            out.append(value);

            pos = close + 2;
        }
        return out;
    }

    // ---- time -----------------------------------------------------------

    // Days since 1970-01-01 for a proleptic Gregorian date. Howard Hinnant's
    // days_from_civil; written out because std::chrono::year_month_day is a
    // C++20 feature this project does not otherwise lean on, and because
    // std::chrono::from_stream is not usable for the offset forms below.
    int64_t DaysFromCivil(int64_t year, int64_t month, int64_t day) noexcept
    {
        year -= month <= 2 ? 1 : 0;
        const auto era = (year >= 0 ? year : year - 399) / 400;
        const auto yearOfEra = year - era * 400; // [0, 399]
        const auto dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1; // [0, 365]
        const auto dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear; // [0, 146096]
        return era * 146097 + dayOfEra - 719468;
    }

    // Accepts the two shapes the built-in manifests actually produce:
    // Jira/stith's ISO 8601 ("2026-09-03T10:11:12.345+0000", "...Z",
    // "...+02:00") and Slack's fractional Unix seconds ("1725360000.123456").
    std::optional<int64_t> ParseEpochSeconds(const std::wstring& text)
    {
        auto year = 0;
        auto month = 0;
        auto day = 0;
        auto hour = 0;
        auto minute = 0;
        auto second = 0;

        if (text.size() >= 19 &&
            swscanf_s(text.c_str(), L"%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) == 6)
        {
            int64_t offsetSeconds = 0;
            // Scanned from index 19 so the date's own '-' separators cannot be
            // mistaken for a negative UTC offset.
            for (size_t i = 19; i < text.size(); ++i)
            {
                const auto ch = text[i];
                if (ch == L'Z' || ch == L'z')
                {
                    break;
                }
                if (ch == L'+' || ch == L'-')
                {
                    auto offsetHours = 0;
                    auto offsetMinutes = 0;
                    const auto rest = text.substr(i + 1);
                    if (swscanf_s(rest.c_str(), L"%2d:%2d", &offsetHours, &offsetMinutes) == 2 ||
                        swscanf_s(rest.c_str(), L"%2d%2d", &offsetHours, &offsetMinutes) == 2)
                    {
                        offsetSeconds = (offsetHours * 3600LL + offsetMinutes * 60LL) * (ch == L'-' ? -1 : 1);
                    }
                    break;
                }
            }

            if (month < 1 || month > 12 || day < 1 || day > 31)
            {
                return std::nullopt;
            }
            return DaysFromCivil(year, month, day) * 86400LL + hour * 3600LL + minute * 60LL + second - offsetSeconds;
        }

        wchar_t* end = nullptr;
        const auto seconds = std::wcstod(text.c_str(), &end);
        if (end != text.c_str() && seconds > 0.0 && std::isfinite(seconds))
        {
            const auto epochSeconds = seconds > 1e11 ? (seconds / 1000.0) : seconds;
            return static_cast<int64_t>(epochSeconds);
        }
        return std::nullopt;
    }

    std::wstring RelativeTime(const std::wstring& text)
    {
        const auto epoch = ParseEpochSeconds(text);
        if (!epoch)
        {
            // Unparseable: show what the service actually said rather than
            // silently dropping the field.
            return text;
        }

        const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        const auto diff = now - *epoch;

        // A timestamp in the future is a clock skew, not a fact worth showing.
        if (diff < 60)
        {
            return L"just now";
        }
        if (diff < 3600)
        {
            return fmt::format(L"{} min ago", diff / 60);
        }
        if (diff < 86400)
        {
            return fmt::format(L"{} h ago", diff / 3600);
        }
        if (diff < 7 * 86400)
        {
            return fmt::format(L"{} d ago", diff / 86400);
        }
        if (diff < 30 * 86400)
        {
            return fmt::format(L"{} wk ago", diff / (7 * 86400));
        }
        if (diff < 365 * 86400)
        {
            return fmt::format(L"{} mo ago", diff / (30 * 86400));
        }
        return fmt::format(L"{} y ago", diff / (365 * 86400));
    }

    winrt::Windows::Foundation::IReference<winrt::Windows::Foundation::DateTime> RealTime(const std::wstring& text)
    {
        const auto epoch = ParseEpochSeconds(text);
        return epoch && *epoch > 0 ? winrt::Windows::Foundation::IReference<winrt::Windows::Foundation::DateTime>{ winrt::clock::from_time_t(static_cast<time_t>(*epoch)) } : nullptr;
    }

    std::wstring LocalDate(const std::wstring& text)
    {
        const auto epoch = ParseEpochSeconds(text);
        if (!epoch || *epoch < 0)
        {
            return text;
        }

        // FILETIME counts 100ns ticks from 1601-01-01.
        const auto ticks = (static_cast<uint64_t>(*epoch) + 11644473600ULL) * 10000000ULL;
        FILETIME fileTime{ static_cast<DWORD>(ticks & 0xffffffffULL), static_cast<DWORD>(ticks >> 32) };

        SYSTEMTIME utc{};
        SYSTEMTIME local{};
        if (!FileTimeToSystemTime(&fileTime, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
        {
            return text;
        }
        return fmt::format(L"{:04}-{:02}-{:02} {:02}:{:02}", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
    }

    // ---- hosts ----------------------------------------------------------

    std::wstring UriHost(const std::wstring& text)
    {
        try
        {
            const Uri uri{ winrt::hstring{ text } };
            return std::wstring{ uri.Host() };
        }
        catch (...)
        {
            // Not a URI at all -- a text match, or something malformed.
            return {};
        }
    }

    // A hostSetting's value may be spelled as a bare host ("acme.atlassian.net")
    // or as a whole URL ("https://stith.lvh.me"). Both name the same host, and
    // the guard has to agree with either, or it silently stops matching.
    std::wstring HostOfSetting(const std::wstring& value)
    {
        if (value.empty())
        {
            return {};
        }
        if (const auto host = UriHost(value); !host.empty())
        {
            return host;
        }

        auto host = value;
        if (const auto scheme = host.find(L"://"); scheme != std::wstring::npos)
        {
            host.erase(0, scheme + 3);
        }
        if (const auto slash = host.find_first_of(L"/?#"); slash != std::wstring::npos)
        {
            host.erase(slash);
        }
        if (const auto at = host.find(L'@'); at != std::wstring::npos)
        {
            host.erase(0, at + 1);
        }
        if (const auto colon = host.find(L':'); colon != std::wstring::npos)
        {
            host.erase(colon);
        }
        return host;
    }

    // ---- matching -------------------------------------------------------

    struct MatchResult
    {
        std::shared_ptr<Snapshot::Plugin> Owner;
        const Snapshot::Matcher* Matcher{ nullptr };
        TemplateValueMap Groups;
    };

    std::optional<MatchResult> MatchIn(const std::vector<std::shared_ptr<Snapshot::Plugin>>& plugins,
                                       Model::IntegrationMatcherKind kind,
                                       const std::wstring& text,
                                       bool requireFullMatch)
    {
        for (const auto& plugin : plugins)
        {
            for (const auto& matcher : plugin->Matchers)
            {
                if (matcher.Kind != kind)
                {
                    continue;
                }

                TemplateValueMap groups;
                if (!TryMatch(matcher.Regex, matcher.GroupNames, text, requireFullMatch, groups))
                {
                    continue;
                }

                // The host guard. Without it, a look-alike link would be enough
                // to make us send this integration's credentials somewhere it
                // has never heard of.
                if (!matcher.HostSetting.empty())
                {
                    const auto host = UriHost(text);
                    if (host.empty())
                    {
                        continue;
                    }
                    const auto setting = plugin->Settings.find(matcher.HostSetting);
                    if (setting == plugin->Settings.end())
                    {
                        continue;
                    }
                    const auto expected = HostOfSetting(setting->second);
                    if (expected.empty() || !til::equals_insensitive_ascii(host, expected))
                    {
                        continue;
                    }
                }

                return MatchResult{ plugin, &matcher, std::move(groups) };
            }
        }
        return std::nullopt;
    }

    // Which integration, if any, owns this hovered text.
    //
    // hint is what the matching tooltip rule asked for: "" picks automatically,
    // "none" refuses, anything else names a single integration.
    std::optional<MatchResult> FindMatch(const std::shared_ptr<const Snapshot>& snapshot,
                                         const std::wstring& text,
                                         const std::wstring& hint,
                                         bool textMatchersOnly)
    {
        if (!snapshot || text.empty() || hint == L"none")
        {
            return std::nullopt;
        }

        std::vector<std::shared_ptr<Snapshot::Plugin>> candidates;
        for (const auto& plugin : snapshot->Plugins)
        {
            if (!hint.empty() && plugin->Id != hint)
            {
                continue;
            }
            candidates.push_back(plugin);
        }
        if (candidates.empty())
        {
            return std::nullopt;
        }

        // A text match has to be claimed by a rule first: the rules are what
        // made this text hoverable, and they say which integration owns it.
        for (const auto& rule : snapshot->TextRules)
        {
            TemplateValueMap ruleGroups;
            if (!TryMatch(rule.Regex, {}, text, true, ruleGroups))
            {
                continue;
            }
            if (rule.Integration == L"none")
            {
                continue;
            }

            std::vector<std::shared_ptr<Snapshot::Plugin>> pool;
            if (rule.Integration.empty())
            {
                pool = candidates;
            }
            else
            {
                for (const auto& plugin : candidates)
                {
                    if (plugin->Id == rule.Integration)
                    {
                        pool.push_back(plugin);
                    }
                }
            }

            if (auto found = MatchIn(pool, Model::IntegrationMatcherKind::Text, text, true))
            {
                return found;
            }
        }

        if (textMatchersOnly)
        {
            return std::nullopt;
        }
        return MatchIn(candidates, Model::IntegrationMatcherKind::Link, text, false);
    }

    // ---- fetching -------------------------------------------------------

    struct StepOutcome
    {
        std::wstring Body;
        std::wstring Error;
        Control::HyperlinkErrorKind ErrorKind{ Control::HyperlinkErrorKind::Other }; // when Error is not empty
        uint32_t ErrorStatus{ 0 };
    };

    static_assert(static_cast<int>(Facts::Refusal::SignedOut) == static_cast<int>(Control::HyperlinkErrorKind::SignedOut));
    static_assert(static_cast<int>(Facts::Refusal::Other) == static_cast<int>(Control::HyperlinkErrorKind::Other));
    static_assert(static_cast<int>(Facts::Refusal::ServerError) == static_cast<int>(Control::HyperlinkErrorKind::ServerError));

    // Not there and not allowed are answers, and stay that way.
    bool IsFinal(const Control::HyperlinkErrorKind kind)
    {
        return Facts::IsFinal(static_cast<Facts::Refusal>(kind));
    }

    WWH::HttpClient MakeClient(bool allowUntrustedCertificate)
    {
        WWH::Filters::HttpBaseProtocolFilter filter{};
        // Windows keeps answers too, and hands them out again when a service does not say how
        // long they are good for. After a change of status the card then went on showing the old
        // one, and found no way back. What may be shown again is decided here, by _cache.
        filter.CacheControl().ReadBehavior(WWH::Filters::HttpCacheReadBehavior::NoCache);
        filter.CacheControl().WriteBehavior(WWH::Filters::HttpCacheWriteBehavior::NoCache);
        if (allowUntrustedCertificate)
        {
            // Only what the manifest asked for. A self-signed development cert
            // is Untrusted; local dev certs (e.g. mkcert/lvh.me) also have no
            // revocation servers and incomplete chains, so ignore revocation failures too.
            using namespace winrt::Windows::Security::Cryptography::Certificates;
            filter.IgnorableServerCertificateErrors().Append(ChainValidationResult::Untrusted);
            filter.IgnorableServerCertificateErrors().Append(ChainValidationResult::RevocationInformationMissing);
            filter.IgnorableServerCertificateErrors().Append(ChainValidationResult::RevocationFailure);
            filter.IgnorableServerCertificateErrors().Append(ChainValidationResult::IncompleteChain);
        }

        // Nothing goes into its DefaultRequestHeaders: several requests are sent with one client
        // at the same moment, and with headers in there Windows now and then refuses one of
        // them (E_CHANGED_STATE) before it is sent.
        return WWH::HttpClient{ filter };
    }

    std::wstring BasicAuthToken(const std::wstring& user, const std::wstring& password)
    {
        using namespace winrt::Windows::Security::Cryptography;
        const auto joined = user + L":" + password;
        const auto buffer = CryptographicBuffer::ConvertStringToBinary(winrt::hstring{ joined }, BinaryStringEncoding::Utf8);
        return std::wstring{ CryptographicBuffer::EncodeToBase64String(buffer) };
    }

    // One HTTP request, described independently of what asked for it: a fetch
    // step and an action's request differ only in where their templates come
    // from, and the auth, the timeout and the error wording must not drift
    // between the two.
    struct HttpCall
    {
        std::wstring_view Url;
        std::wstring_view Method;
        const std::vector<std::pair<std::wstring, std::wstring>>* Headers{ nullptr };
        std::wstring_view AuthType;
        std::wstring_view AuthUser;
        std::wstring_view AuthPassword;
        std::wstring_view Body;
        bool AllowUntrusted{ false };
        unsigned long TimeoutMs{ 8000 };
        // The body is JSON when the manifest wrote one, so substitutions into
        // it are quoted rather than pasted raw.
        Escape BodyEscape{ Escape::None };
        // When set, this exact string is the body and Body is ignored. The
        // action path needs it: it has to expand its template and then edit
        // the resulting JSON before the request goes out.
        const std::wstring* BodyLiteral{ nullptr };
    };

    StepOutcome RunHttpCall(const HttpCall& call,
                            const ExpandContext& context,
                            const std::wstring& integrationName,
                            WWH::HttpClient& plainClient,
                            WWH::HttpClient& lenientClient)
    {
        StepOutcome outcome;

        const auto url = Expand(call.Url, context, Escape::Url);
        if (url.empty())
        {
            outcome.Error = fmt::format(L"{}: the step has no URL", integrationName);
            return outcome;
        }

        auto& client = call.AllowUntrusted ? lenientClient : plainClient;
        if (!client)
        {
            client = MakeClient(call.AllowUntrusted);
        }

        const WWH::HttpMethod method{ winrt::hstring{ call.Method.empty() ? std::wstring_view{ L"GET" } : call.Method } };
        const WWH::HttpRequestMessage request{ method, Uri{ winrt::hstring{ url } } };
        request.Headers().UserAgent().TryParseAdd(L"WindowsTerminal");

        if (call.Headers)
        {
            for (const auto& header : *call.Headers)
            {
                if (header.first.empty())
                {
                    continue;
                }
                // Appended, it would come after ours, and a service that looks at the
                // first name would see the wrong program.
                if (til::equals_insensitive_ascii(header.first, L"User-Agent"))
                {
                    request.Headers().UserAgent().Clear();
                }
                request.Headers().TryAppendWithoutValidation(winrt::hstring{ header.first },
                                                             winrt::hstring{ Expand(header.second, context, Escape::None) });
            }
        }

        if (call.AuthType == L"basic")
        {
            const auto user = Expand(call.AuthUser, context, Escape::None);
            const auto password = Expand(call.AuthPassword, context, Escape::None);
            request.Headers().Authorization(WWH::Headers::HttpCredentialsHeaderValue{ L"Basic", winrt::hstring{ BasicAuthToken(user, password) } });
        }
        else if (call.AuthType == L"bearer")
        {
            request.Headers().Authorization(WWH::Headers::HttpCredentialsHeaderValue{ L"Bearer", winrt::hstring{ Expand(call.AuthPassword, context, Escape::None) } });
        }
        else if (call.AuthType == L"header" && !call.AuthUser.empty())
        {
            request.Headers().TryAppendWithoutValidation(winrt::hstring{ call.AuthUser },
                                                         winrt::hstring{ Expand(call.AuthPassword, context, Escape::None) });
        }

        if (call.BodyLiteral ? !call.BodyLiteral->empty() : !call.Body.empty())
        {
            const auto body = call.BodyLiteral ? *call.BodyLiteral : Expand(call.Body, context, call.BodyEscape);
            request.Content(WWH::HttpStringContent{ winrt::hstring{ body },
                                                    winrt::Windows::Storage::Streams::UnicodeEncoding::Utf8,
                                                    L"application/json" });
        }

        // HttpClient has no timeout of its own, so the deadline is imposed here.
        // (RemoteIconCache has none at all; don't copy that.)
        const std::chrono::milliseconds timeout{ call.TimeoutMs };

        auto send = client.SendRequestAsync(request);
        if (send.wait_for(timeout) == AsyncStatus::Started)
        {
            send.Cancel();
            outcome.Error = fmt::format(L"{}: timed out", integrationName);
            outcome.ErrorKind = Control::HyperlinkErrorKind::TimedOut;
            return outcome;
        }
        // Rethrows whatever the request failed with; the caller turns it into
        // the card's error line.
        const auto response = send.GetResults();

        auto read = response.Content().ReadAsStringAsync();
        if (read.wait_for(timeout) == AsyncStatus::Started)
        {
            read.Cancel();
            outcome.Error = fmt::format(L"{}: timed out", integrationName);
            outcome.ErrorKind = Control::HyperlinkErrorKind::TimedOut;
            return outcome;
        }
        outcome.Body = std::wstring{ read.GetResults() };

        if (!response.IsSuccessStatusCode())
        {
            // The body is still handed back: an API that answers 4xx with a
            // JSON explanation should get to say what went wrong.
            outcome.Error = fmt::format(L"{}: {} {}",
                                        integrationName,
                                        static_cast<uint32_t>(response.StatusCode()),
                                        std::wstring{ response.ReasonPhrase() });
            const auto status = static_cast<uint32_t>(response.StatusCode());
            const auto nothingLeft = response.Headers().HasKey(L"Retry-After") || (response.Headers().HasKey(L"X-RateLimit-Remaining") && response.Headers().Lookup(L"X-RateLimit-Remaining") == L"0");
            outcome.ErrorKind = static_cast<Control::HyperlinkErrorKind>(Facts::RefusalOf(status, nothingLeft));
            outcome.ErrorStatus = status;
        }
        return outcome;
    }

    StepOutcome RunHttpStep(const Snapshot::Step& step,
                            const ExpandContext& context,
                            const std::wstring& integrationName,
                            WWH::HttpClient& plainClient,
                            WWH::HttpClient& lenientClient)
    {
        HttpCall call;
        call.Url = step.Url;
        call.Method = step.Method;
        call.Headers = &step.Headers;
        call.AuthType = step.AuthType;
        call.AuthUser = step.AuthUser;
        call.AuthPassword = step.AuthPassword;
        call.Body = step.Body;
        call.AllowUntrusted = step.AllowUntrusted;
        call.TimeoutMs = step.TimeoutMs;
        // A step's body is authored whole by the manifest and substitutes only
        // matcher groups and settings; the action path is the one that pastes
        // user input in, and it is the one that quotes.
        call.BodyEscape = Escape::None;
        return RunHttpCall(call, context, integrationName, plainClient, lenientClient);
    }

    StepOutcome RunCommandStep(const Snapshot::Step& step, const ExpandContext& context, const std::wstring& integrationName)
    {
        StepOutcome outcome;

        auto commandLine = Expand(step.CommandLine, context, Escape::None);
        if (commandLine.empty())
        {
            outcome.Error = fmt::format(L"{}: the step has no command", integrationName);
            return outcome;
        }

        const auto input = til::u16u8(Expand(step.Stdin, context, Escape::None));
        const auto output = ::TerminalApp::RunProcessCapture(std::move(commandLine), input, step.TimeoutMs);
        if (output.empty())
        {
            outcome.Error = fmt::format(L"{}: the command produced no output", integrationName);
            return outcome;
        }

        outcome.Body = til::u8u16(output);
        return outcome;
    }

    IJsonValue ParseJson(const std::wstring& text)
    {
        JsonObject asObject{ nullptr };
        JsonArray asArray{ nullptr };
        if (text.empty())
        {
            return nullptr;
        }
        if (JsonObject::TryParse(winrt::hstring{ text }, asObject))
        {
            return asObject;
        }
        if (JsonArray::TryParse(winrt::hstring{ text }, asArray))
        {
            return asArray;
        }
        return nullptr;
    }

    // Slack answers 200 to everything, and says in the body that it was a no.
    bool SlackRefused(const bool slack, const IJsonValue& answer)
    {
        return slack && answer && answer.ValueType() == JsonValueType::Object && !answer.GetObject().GetNamedBoolean(L"ok", true);
    }

    // Answers that do not belong to one link: who is signed in, what a channel or
    // a person is called. Asked once, on a thread of its own, and kept for an hour
    // for every window. The caller waits for as long as it likes and goes on
    // without; a late answer is there for the next card.
    using SharedAnswer = std::shared_future<IJsonValue>;

    SharedAnswer AskShared(const Snapshot::Plugin& plugin, const Snapshot::Step& step, const ExpandContext& context)
    {
        struct Kept
        {
            SharedAnswer Answer;
            ULONGLONG At{};
        };
        static std::mutex mutex;
        static std::map<std::wstring, Kept> answers;

        // The credential is part of the key: another account is another answer.
        const auto secret = std::hash<std::wstring>{}(Expand(step.AuthUser, context, Escape::None) + L"|" + Expand(step.AuthPassword, context, Escape::None));
        const auto key = fmt::format(L"{}|{}|{}", plugin.Id, secret, Expand(step.Url, context, Escape::Url));
        const auto now = GetTickCount64();

        std::scoped_lock lock{ mutex };
        if (const auto found = answers.find(key); found != answers.end())
        {
            const auto ready = found->second.Answer.wait_for(std::chrono::seconds{ 0 }) == std::future_status::ready;
            // One that failed is asked again soon.
            if (now - found->second.At < (ready && !found->second.Answer.get() ? 60'000ull : 3'600'000ull))
            {
                return found->second.Answer;
            }
        }
        if (answers.size() >= 512)
        {
            answers.clear();
        }

        const auto promise = std::make_shared<std::promise<IJsonValue>>();
        const auto answer = promise->get_future().share();
        answers[key] = Kept{ answer, now };

        [](std::shared_ptr<std::promise<IJsonValue>> out, Snapshot::Step asked, bool slack, std::wstring name, TemplateValueMap groups, TemplateValueMap settings, TemplateValueMap credentials, std::map<std::wstring, IJsonValue> results) -> safe_void_coroutine {
            co_await winrt::resume_background();
            IJsonValue value{ nullptr };
            try
            {
                ExpandContext sharedContext;
                sharedContext.Groups = &groups;
                sharedContext.Settings = &settings;
                sharedContext.Credentials = &credentials;
                sharedContext.Results = &results;
                WWH::HttpClient plainClient{ nullptr };
                WWH::HttpClient lenientClient{ nullptr };
                const auto outcome = RunHttpStep(asked, sharedContext, name, plainClient, lenientClient);
                if (outcome.Error.empty())
                {
                    value = ParseJson(outcome.Body);
                    if (SlackRefused(slack, value))
                    {
                        value = nullptr;
                    }
                }
            }
            CATCH_LOG();
            out->set_value(value);
        }(promise, step, plugin.Id == L"slack", plugin.Name, context.Groups ? *context.Groups : TemplateValueMap{}, context.Settings ? *context.Settings : TemplateValueMap{}, context.Credentials ? *context.Credentials : TemplateValueMap{}, context.Results ? *context.Results : std::map<std::wstring, IJsonValue>{});
        return answer;
    }

    // One step. What went wrong is in the outcome.
    StepOutcome TryStep(const Snapshot::Step& step, const ExpandContext& context, const std::wstring& name, WWH::HttpClient& plainClient, WWH::HttpClient& lenientClient)
    {
        StepOutcome outcome;
        try
        {
            outcome = step.IsCommand ? RunCommandStep(step, context, name) :
                                       RunHttpStep(step, context, name, plainClient, lenientClient);
        }
        catch (const winrt::hresult_error& e)
        {
            outcome.Error = fmt::format(L"{}: {}", name, std::wstring{ e.message() });
        }
        catch (...)
        {
            outcome.Error = fmt::format(L"{}: the request failed", name);
        }
        return outcome;
    }

    // The same on a thread of its own, with a copy of everything it reads. Nobody has to
    // wait for it.
    std::future<StepOutcome> StartStep(const Snapshot::Plugin& plugin, const Snapshot::Step& step, const ExpandContext& context, WWH::HttpClient& plainClient, WWH::HttpClient& lenientClient)
    {
        auto& client = step.AllowUntrusted ? lenientClient : plainClient;
        if (!client)
        {
            client = MakeClient(step.AllowUntrusted);
        }

        const auto promise = std::make_shared<std::promise<StepOutcome>>();
        auto answer = promise->get_future();
        [](std::shared_ptr<std::promise<StepOutcome>> out, Snapshot::Step asked, std::wstring name, TemplateValueMap groups, TemplateValueMap settings, TemplateValueMap credentials, std::map<std::wstring, IJsonValue> results, WWH::HttpClient plain, WWH::HttpClient lenient) -> safe_void_coroutine {
            co_await winrt::resume_background();
            ExpandContext own;
            own.Groups = &groups;
            own.Settings = &settings;
            own.Credentials = &credentials;
            own.Results = &results;
            out->set_value(TryStep(asked, own, name, plain, lenient));
        }(promise, step, plugin.Name, context.Groups ? *context.Groups : TemplateValueMap{}, context.Settings ? *context.Settings : TemplateValueMap{}, context.Credentials ? *context.Credentials : TemplateValueMap{}, context.Results ? *context.Results : std::map<std::wstring, IJsonValue>{}, plainClient, lenientClient);
        return answer;
    }

    // Runs every step of one integration's pipeline. The caller must already
    // have pointed `context.Results` at `outcome.Results`: steps write results
    // into it as they go, and later templates read them back out.
    //
    // A deferred step only runs when `deferredStep` names it. With `onlyDeferred`
    // it runs alone, against an outcome that already holds the rest of the
    // pipeline -- which is how one tab's payload is fetched when the user opens
    // it, without everything the card was built from being requested again.
    //
    // An optional request is sent as soon as the answers it needs are in, beside whatever
    // comes after it: a pull request's checks, reviews and comments take as long as the
    // slowest of them.
    //
    // `first` is called before a wait once a required step has answered, until it returns
    // true. `outcome.Outstanding` then says what is still to come.
    //
    // Blocking; always called from a background thread.
    void RunPipeline(const Snapshot::Plugin& plugin,
                     const ExpandContext& context,
                     PipelineOutcome& outcome,
                     WWH::HttpClient& plainClient,
                     WWH::HttpClient& lenientClient,
                     const std::wstring& deferredStep = {},
                     bool onlyDeferred = false,
                     std::function<bool()> first = {})
    {
        struct Running
        {
            const Snapshot::Step* Step;
            std::future<StepOutcome> Answer;
        };
        std::vector<Running> running;
        std::vector<std::pair<std::wstring, SharedAnswer>> shared;
        const Snapshot::Step* last = nullptr;
        auto answered = false;

        // False when that ends the pipeline.
        const auto take = [&](const Snapshot::Step& step, StepOutcome stepOutcome) {
            // Parsed even when the step reported an error: Slack answers 200
            // with {"ok":false,"error":...}, and a 4xx body often carries the
            // only useful detail there is.
            if (const auto parsed = ParseJson(stepOutcome.Body))
            {
                if (!step.Id.empty())
                {
                    outcome.Results[step.Id] = parsed;
                }
                // The last in the manifest, whichever answered last.
                if (!last || last < &step)
                {
                    outcome.Last = parsed;
                    last = &step;
                }
                if (step.Optional && stepOutcome.Error.empty() && SlackRefused(plugin.Id == L"slack", parsed))
                {
                    stepOutcome.Error = fmt::format(L"{}: {}", plugin.Name, ValueToString(ResolvePointer(parsed, L"/error")));
                    stepOutcome.ErrorKind = Control::HyperlinkErrorKind::Other;
                }
            }
            else if (stepOutcome.Error.empty())
            {
                // Something else than JSON came back, or nothing.
                outcome.FailedSteps.insert(step.Id);
                return true;
            }

            if (stepOutcome.Error.empty())
            {
                outcome.FailedSteps.erase(step.Id);
                answered |= !step.Optional;
                return true;
            }
            if (step.Optional)
            {
                outcome.Incomplete |= !step.IsCommand && !IsFinal(stepOutcome.ErrorKind);
                outcome.OptionalErrors.push_back(std::move(stepOutcome.Error));
                outcome.FailedSteps.insert(step.Id);
                return true;
            }
            outcome.Error = std::move(stepOutcome.Error);
            outcome.ErrorKind = stepOutcome.ErrorKind;
            outcome.ErrorStatus = stepOutcome.ErrorStatus;
            return false;
        };
        const auto takeShared = [&](const std::chrono::steady_clock::time_point deadline) {
            for (const auto& [id, answer] : shared)
            {
                if (answer.wait_until(deadline) == std::future_status::ready)
                {
                    if (const auto value = answer.get())
                    {
                        outcome.Results[id] = value;
                    }
                }
            }
        };
        const auto applies = [&](const Snapshot::Step& step) {
            const auto wanted = step.Deferred ? (!deferredStep.empty() && step.Id == deferredStep) :
                                                !onlyDeferred;
            return wanted &&
                   (step.When.empty() || IsPresent(step.When, context)) &&
                   (step.Unless.empty() || !IsPresent(step.Unless, context));
        };
        // `next` is where the steps begin that were not looked at yet.
        const auto beforeWaiting = [&](const size_t next) {
            if (!first || !answered)
            {
                return;
            }
            for (const auto& step : running)
            {
                outcome.Outstanding.insert(step.Step->Id);
            }
            for (auto i = next; i < plugin.Steps.size(); ++i)
            {
                if (!plugin.Steps[i].Shared && applies(plugin.Steps[i]))
                {
                    outcome.Outstanding.insert(plugin.Steps[i].Id);
                }
            }
            takeShared(std::chrono::steady_clock::now());
            if (first())
            {
                first = {};
            }
            outcome.Outstanding.clear();
        };
        // Waits for the running steps that `which` picks.
        const auto finish = [&](const size_t next, const auto& which) {
            for (auto it = running.begin(); it != running.end();)
            {
                if (!which(*it->Step))
                {
                    ++it;
                    continue;
                }
                if (it->Answer.wait_for(std::chrono::seconds{ 0 }) != std::future_status::ready)
                {
                    beforeWaiting(next);
                }
                auto stepOutcome = it->Answer.get();
                const auto& step = *it->Step;
                it = running.erase(it);
                take(step, std::move(stepOutcome)); // optional, so it never ends anything
            }
        };

        for (size_t i = 0; i < plugin.Steps.size(); ++i)
        {
            const auto& step = plugin.Steps[i];
            finish(i, [&](const Snapshot::Step& other) {
                const auto needs = [&](const std::wstring& text) { return Facts::NeedsAnswerOf(text, other.Id); };
                return needs(step.When) || needs(step.Unless) || needs(step.Url) || needs(step.Body) ||
                       needs(step.AuthUser) || needs(step.AuthPassword) || needs(step.CommandLine) || needs(step.Stdin) ||
                       std::any_of(step.Headers.begin(), step.Headers.end(), [&](const auto& header) { return needs(header.second); });
            });
            if (!applies(step))
            {
                continue;
            }
            // Two steps may fill the same place, and then the later one counts.
            finish(i, [&](const Snapshot::Step& other) { return other.Id == step.Id; });

            if (step.Shared && !step.IsCommand)
            {
                shared.emplace_back(step.Id, AskShared(plugin, step, context));
                continue;
            }

            if (plugin.Id == L"github" && step.Id == L"ghtoken" && step.IsCommand)
            {
                const auto saved = plugin.Credentials.find(L"token");
                const auto token = ::Microsoft::Terminal::GitHubToken(saved == plugin.Credentials.end() ? std::wstring{} : saved->second);
                JsonObject auth;
                auth.SetNamedValue(L"token", JsonValue::CreateStringValue(token));
                outcome.Results[step.Id] = auth;
                outcome.Last = auth;
                last = &step;
                continue;
            }

            if (step.Optional && !step.IsCommand)
            {
                running.push_back({ &step, StartStep(plugin, step, context, plainClient, lenientClient) });
                continue;
            }

            beforeWaiting(i);
            if (!take(step, TryStep(step, context, plugin.Name, plainClient, lenientClient)))
            {
                return;
            }
        }
        finish(plugin.Steps.size(), [](const Snapshot::Step&) { return true; });

        // They were asked beside everything above, so there is hardly ever
        // anything left to wait for, and never long.
        takeShared(std::chrono::steady_clock::now() + std::chrono::milliseconds{ 250 });
    }

    // Reads a path out of a finished pipeline. An unqualified "/pointer" reads
    // the last step that produced anything; "stepId:/pointer" names one.
    //
    // The pointer half may be empty, and "stepId:" then means the step's whole
    // result -- RFC 6901's reading of the empty pointer, which ResolvePointer
    // already implements. That is how a tab reads an endpoint that answers with
    // a bare array rather than an object: GitHub's issue comments are
    // "comments:", with nothing to reach into. A bare "stepId" with no colon
    // at all is accepted as the same thing, since it could not mean anything
    // else here.
    struct ResultReader
    {
        const PipelineOutcome* Pipeline{ nullptr };

        IJsonValue Json(std::wstring_view path) const
        {
            if (!Pipeline || path.empty())
            {
                return nullptr;
            }
            if (path.front() != L'/')
            {
                const auto colon = path.find(L':');
                const auto id = colon == std::wstring_view::npos ? path : path.substr(0, colon);
                const auto pointer = colon == std::wstring_view::npos ? std::wstring_view{} : path.substr(colon + 1);

                const auto found = Pipeline->Results.find(std::wstring{ id });
                if (found == Pipeline->Results.end())
                {
                    return nullptr;
                }
                return ResolvePointer(found->second, pointer);
            }
            return ResolvePointer(Pipeline->Last, path);
        }

        std::wstring Text(std::wstring_view path) const { return ValueToString(Json(path)); }
    };

    // ---- tabs -----------------------------------------------------------

    // A pointer relative to one element, where an empty pointer means "nothing"
    // rather than RFC 6901's "the element itself" -- an unset item path in a
    // manifest is an omission, not a request for the whole object.
    IJsonValue At(const IJsonValue& element, std::wstring_view pointer)
    {
        return pointer.empty() ? nullptr : ResolvePointer(element, pointer);
    }

    using MarkdownPreview::FlattenAdf;

    std::wstring TrimTrailingBlank(std::wstring text)
    {
        while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ' || text.back() == L'\t'))
        {
            text.pop_back();
        }
        return text;
    }

    // One tab. Null when there is nothing behind it: a tab with nothing in it
    // is dropped rather than shown empty -- an integration that offers Comments
    // should not put a Comments tab on an issue that has none.
    //
    // `withContent` is false while the card's own fetch is being turned into a
    // preview. The row then carries its name and Pending and nothing else, and
    // the reader is only asked "is there anything here at all" -- a pointer
    // lookup, where building the content means flattening a description or
    // fifty comment bodies. A tab fed by a deferred step cannot be asked even
    // that (the request has not been made), so it is always offered; opening it
    // is what finds out.
    //
    // The kinds are mapped by hand rather than cast: the manifest's Body/List
    // pair has no counterpart for HyperlinkPreviewTabKind::Fields, which names
    // the built-in field list the control always shows first.
    //
    // `finish` sets what only the integration knows about one comment, such as its
    // own address. False leaves the comment out.
    using FinishComment = std::function<bool(const IJsonValue&, const Control::HyperlinkPreviewComment&)>;

    Control::HyperlinkPreviewTab BuildTab(const Snapshot::Tab& tab, const ResultReader& reader, bool withContent, const FinishComment& finish = {})
    {
        Control::HyperlinkPreviewTab row{};
        row.Key(winrt::hstring{ tab.Key });
        row.Label(winrt::hstring{ tab.Label });
        row.Pending(!withContent);

        // ADF is converted here, so what leaves this function is only ever
        // "text" or "markdown" -- never a format the control would have to
        // know how to parse. The format is stamped on a Comments tab too:
        // GitHub's comment bodies are markdown and Jira's are converted
        // ADF, and nothing downstream could tell them apart otherwise.
        //
        // Converted ADF is stamped "markdown", not "text". It always came
        // out as markdown - fenced code, "- " bullets, "1. " ordered lists -
        // but calling it text meant every surface printed those markers
        // literally instead of rendering them, so a Jira description read as
        // a wall of punctuation. Headings, bold, italic, strike and links
        // come across too now.
        const auto flatten = tab.Format == L"adf";
        row.Format(winrt::hstring{ flatten ? std::wstring{ L"markdown" } :
                                             (tab.Format.empty() ? std::wstring{ L"text" } : tab.Format) });

        const auto source = tab.Path.find(L':');
        const auto fetchedLater = !tab.StepId.empty() || (source != tab.Path.npos && reader.Pipeline && reader.Pipeline->Outstanding.contains(tab.Path.substr(0, source)));
        const auto value = reader.Json(tab.Path);

        if (!tab.IsList)
        {
            row.Kind(Control::HyperlinkPreviewTabKind::Body);

            if (!withContent)
            {
                // A JSON null is an answer, not a value: Jira spells an issue
                // with no description "description": null, and a tab offered for
                // that would open on nothing.
                const auto present = value && value.ValueType() != JsonValueType::Null;
                if (!fetchedLater && !present)
                {
                    return nullptr;
                }
                return row;
            }

            std::wstring body;
            if (flatten)
            {
                FlattenAdf(value, body, 0);
            }
            else
            {
                body = ValueToString(value);
            }

            body = TrimTrailingBlank(std::move(body));
            if (body.empty())
            {
                return nullptr;
            }
            row.Body(winrt::hstring{ body });
            return row;
        }

        row.Kind(Control::HyperlinkPreviewTabKind::Comments);

        const auto isArray = value && value.ValueType() == JsonValueType::Array;
        if (!withContent)
        {
            if (!fetchedLater && !(isArray && value.GetArray().Size() > 0))
            {
                return nullptr;
            }
            return row;
        }
        if (!isArray)
        {
            return nullptr;
        }

        auto comments = winrt::single_threaded_vector<Control::HyperlinkPreviewComment>();
        const auto array = value.GetArray();
        // Bounded: a long-running issue can carry hundreds, and no
        // surface here wants to render them all.
        const auto count = std::min(array.Size(), 50u);
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto item = array.GetAt(i);

            std::wstring body;
            const auto rawBody = At(item, tab.ItemBodyPath);
            if (flatten)
            {
                FlattenAdf(rawBody, body, 0);
            }
            else
            {
                body = ValueToString(rawBody);
            }
            body = TrimTrailingBlank(std::move(body));

            const auto author = ValueToString(At(item, tab.ItemAuthorPath));
            if (body.empty() && author.empty())
            {
                continue;
            }

            Control::HyperlinkPreviewComment comment{};
            comment.Author(winrt::hstring{ author });
            comment.AvatarUri(winrt::hstring{ ValueToString(At(item, tab.ItemAvatarPath)) });
            comment.Body(winrt::hstring{ body });
            // RelativeTime hands back whatever it was given when it
            // cannot parse it, so an unexpected shape still shows.
            if (const auto when = ValueToString(At(item, tab.ItemTimePath)); !when.empty())
            {
                comment.Time(winrt::hstring{ RelativeTime(when) });
                comment.When(RealTime(when));
            }
            if (finish && !finish(item, comment))
            {
                continue;
            }
            comments.Append(comment);
        }

        if (comments.Size() == 0)
        {
            return nullptr;
        }
        row.Comments(comments);
        return row;
    }

    // The secondary content the user turned on, as a strip of names: each one's
    // content is built when it is first opened. See BuildTab.
    void BuildTabs(const Snapshot::Plugin& plugin, const ResultReader& reader, const Control::HyperlinkPreview& preview)
    {
        auto tabs = winrt::single_threaded_vector<Control::HyperlinkPreviewTab>();

        for (const auto& tab : plugin.Tabs)
        {
            if (const auto row = BuildTab(tab, reader, false))
            {
                tabs.Append(row);
            }
        }

        preview.Tabs(tabs);
    }

    // ---- actions --------------------------------------------------------

    // Jira spells a transition's demands as an object keyed by field name:
    //   "fields": { "resolution": { "required": true, "name": "Resolution",
    //                               "allowedValues": [ { "name": "Done" } ] } }
    // Anything shaped like that maps; anything else contributes no fields,
    // which simply means the action is offered without a form.
    IVector<Control::HyperlinkPreviewActionField> BuildOptionFields(const IJsonValue& spec)
    {
        auto fields = winrt::single_threaded_vector<Control::HyperlinkPreviewActionField>();
        if (!spec || spec.ValueType() != JsonValueType::Object)
        {
            return fields;
        }

        for (const auto& pair : spec.GetObject())
        {
            const auto key = pair.Key();
            const auto value = pair.Value();
            if (key.empty() || !value || value.ValueType() != JsonValueType::Object)
            {
                continue;
            }
            const auto detail = value.GetObject();

            Control::HyperlinkPreviewActionField field{};
            field.Key(key);
            auto label = detail.GetNamedString(L"name", L"");
            field.Label(label.empty() ? key : label);
            field.Required(detail.GetNamedBoolean(L"required", false));

            auto choices = winrt::single_threaded_vector<winrt::hstring>();
            if (const auto allowed = detail.GetNamedArray(L"allowedValues", nullptr))
            {
                for (uint32_t i = 0; i < allowed.Size(); ++i)
                {
                    const auto entry = allowed.GetAt(i);
                    if (!entry || entry.ValueType() != JsonValueType::Object)
                    {
                        continue;
                    }
                    const auto option = entry.GetObject();
                    auto text = option.GetNamedString(L"name", L"");
                    if (text.empty())
                    {
                        text = option.GetNamedString(L"value", L"");
                    }
                    if (text.empty())
                    {
                        text = option.GetNamedString(L"id", L"");
                    }
                    if (!text.empty())
                    {
                        choices.Append(text);
                    }
                }
            }
            field.Options(choices);

            fields.Append(field);
        }
        return fields;
    }

    Control::HyperlinkPreviewActionOption BuildOption(const Snapshot::Action& action, const IJsonValue& element)
    {
        Control::HyperlinkPreviewActionOption option{};
        option.Id(winrt::hstring{ ValueToString(At(element, action.OptionIdPath)) });
        option.Label(winrt::hstring{ ValueToString(At(element, action.OptionLabelPath)) });
        option.Badge(winrt::hstring{ ValueToString(At(element, action.OptionBadgePath)) });
        option.Color(winrt::hstring{ ValueToString(At(element, action.OptionColorPath)) });
        option.Fields(BuildOptionFields(At(element, action.OptionFieldsPath)));
        return option;
    }

    // What the card is offered, in manifest order. A button arrives with no
    // options and a choice always with at least one -- a choice with nothing to
    // choose from is dropped here -- so the card tells the two apart by that
    // alone. An action whose when/unless says it does not apply to this thing
    // (Wake on an agent that is awake) is not offered at all.
    void BuildActions(const Snapshot::Plugin& plugin, const ResultReader& reader, const ExpandContext& context, const Control::HyperlinkPreview& preview)
    {
        auto actions = winrt::single_threaded_vector<Control::HyperlinkPreviewAction>();

        for (const auto& action : plugin.Actions)
        {
            if (!action.When.empty() && !IsPresent(action.When, context))
            {
                continue;
            }
            if (!action.Unless.empty() && IsPresent(action.Unless, context))
            {
                continue;
            }

            Control::HyperlinkPreviewAction row{};
            row.Key(winrt::hstring{ action.Key });
            row.Label(winrt::hstring{ action.Label });

            auto options = winrt::single_threaded_vector<Control::HyperlinkPreviewActionOption>();
            if (action.IsChoice)
            {
                const auto value = reader.Json(action.OptionsPath);
                if (!value || value.ValueType() != JsonValueType::Array)
                {
                    // Nothing to choose from -- most often because the step
                    // that would have listed the options never ran.
                    continue;
                }
                const auto array = value.GetArray();
                for (uint32_t i = 0; i < array.Size(); ++i)
                {
                    auto option = BuildOption(action, array.GetAt(i));
                    if (option.Id().empty())
                    {
                        continue;
                    }
                    if (option.Label().empty())
                    {
                        option.Label(option.Id());
                    }
                    options.Append(option);
                }
                if (options.Size() == 0)
                {
                    continue;
                }
            }
            row.Options(options);

            actions.Append(row);
        }

        preview.Actions(actions);
    }

    struct RepoOwnerResolution
    {
        std::wstring Owner;
        bool IsPull{ false };
    };

    // repo#number names no owner, so one is supplied, in the order Lintel's SPEC
    // fixes under "Resolving repo#number": a remembered pick, the pinned
    // organizations, everything the account can reach, then repository search.
    // Process-wide rather than per service: every window asks the same account
    // the same questions, and search is rate-limited per account.
    constexpr std::wstring_view GitHubOwnerActionKey{ L"lintel.github.owner" };

    struct GitHubOwnerCandidate
    {
        std::wstring Owner;
        double Stars{};
    };

    struct GitHubOwnerState
    {
        std::mutex Mutex;
        // A card pick, held here until the settings write that persists it is
        // read back: the refresh straight after the pick cannot wait for that.
        std::map<std::wstring, std::wstring> Picks;
        std::wstring DiscoveryToken;
        ULONGLONG DiscoveredAt{};
        // The login first, then organizations, then other repository owners.
        std::vector<std::wstring> Owners;
        // Lower-cased repository name -> the reachable owners that have one.
        std::map<std::wstring, std::vector<std::wstring>> OwnersByRepo;
        std::map<std::wstring, std::pair<ULONGLONG, std::vector<GitHubOwnerCandidate>>> Searches;
    };

    GitHubOwnerState& OwnerState()
    {
        static GitHubOwnerState state;
        return state;
    }

    std::wstring LowerName(std::wstring value)
    {
        std::transform(value.begin(), value.end(), value.begin(), towlower);
        return value;
    }

    void AddOwnerOnce(std::vector<std::wstring>& owners, const std::wstring& owner)
    {
        if (::Microsoft::Terminal::ValidGitHubOwner(owner) &&
            std::none_of(owners.begin(), owners.end(), [&](const auto& known) { return ::Microsoft::Terminal::SameGitHubName(known, owner); }))
        {
            owners.push_back(owner);
        }
    }

    // GET against api.github.com under one shared deadline. Null on any
    // failure, a 404 included, and once the time is spent.
    struct GitHubClient
    {
        std::wstring Token;
        std::wstring IntegrationName;
        WWH::HttpClient& Plain;
        WWH::HttpClient& Lenient;
        ULONGLONG Deadline{};
        // Why the last question that failed did, so that "no answer" is not read as
        // "there is none". A 404 is an answer and is not kept here.
        mutable Control::HyperlinkErrorKind Failure{ Control::HyperlinkErrorKind::None };
        mutable uint32_t FailureStatus{ 0 };

        IJsonValue Get(const std::wstring& url) const
        {
            const auto now = GetTickCount64();
            if (now >= Deadline)
            {
                Failure = Control::HyperlinkErrorKind::TimedOut;
                FailureStatus = 0;
                return nullptr;
            }
            HttpCall call;
            call.Url = url;
            call.Method = L"GET";
            std::vector<std::pair<std::wstring, std::wstring>> headers = {
                { L"Accept", L"application/vnd.github+json" },
                { L"X-GitHub-Api-Version", L"2022-11-28" },
                { L"User-Agent", L"WindowsTerminal" }
            };
            call.Headers = &headers;
            if (!Token.empty())
            {
                call.AuthType = L"bearer";
                call.AuthPassword = Token;
            }
            call.TimeoutMs = static_cast<unsigned long>(Deadline - now);
            ExpandContext context;
            const auto outcome = RunHttpCall(call, context, IntegrationName, Plain, Lenient);
            JsonValue value{ nullptr };
            if (!outcome.Error.empty() || outcome.Body.empty() || !JsonValue::TryParse(winrt::hstring{ outcome.Body }, value))
            {
                if (outcome.ErrorKind != Control::HyperlinkErrorKind::NotFound)
                {
                    Failure = outcome.ErrorKind == Control::HyperlinkErrorKind::None ? Control::HyperlinkErrorKind::Other : outcome.ErrorKind;
                    FailureStatus = outcome.ErrorStatus;
                }
                return nullptr;
            }
            return value;
        }
    };

    // Who the account is and what it can reach, the same discovery the settings
    // page runs: /user, /user/orgs, and the owners of /user/repos, which is also
    // what fine-grained tokens with no visible memberships still answer. Cached
    // for the session; one that failed is used once, so the next hover retries.
    void DiscoverGitHubOwners(const GitHubClient& client)
    {
        auto& state = OwnerState();
        {
            std::scoped_lock lock{ state.Mutex };
            if (state.DiscoveredAt && state.DiscoveryToken == client.Token && GetTickCount64() - state.DiscoveredAt < 30 * 60 * 1000)
            {
                return;
            }
        }

        const auto user = client.Get(L"https://api.github.com/user");
        if (!user || user.ValueType() != JsonValueType::Object)
        {
            return;
        }
        std::vector<std::wstring> owners;
        std::map<std::wstring, std::vector<std::wstring>> byRepo;
        AddOwnerOnce(owners, std::wstring{ user.GetObject().GetNamedString(L"login", L"") });
        // A token that may not list organizations is told so every time: that is an
        // answer, and says nothing about the reference being looked for.
        const auto before = std::exchange(client.Failure, Control::HyperlinkErrorKind::None);
        const auto statusBefore = client.FailureStatus;

        const auto pages = [&](std::wstring_view resource, const auto& each) {
            for (int page = 1; page <= 3; ++page)
            {
                const auto rows = client.Get(fmt::format(L"https://api.github.com/user/{}?per_page=100&page={}", resource, page));
                if (!rows || rows.ValueType() != JsonValueType::Array)
                {
                    return;
                }
                const auto array = rows.GetArray();
                for (const auto& row : array)
                {
                    if (row.ValueType() == JsonValueType::Object)
                    {
                        try
                        {
                            each(row.GetObject());
                        }
                        CATCH_LOG();
                    }
                }
                if (array.Size() < 100)
                {
                    return;
                }
            }
        };
        pages(L"orgs", [&](const JsonObject& org) { AddOwnerOnce(owners, std::wstring{ org.GetNamedString(L"login", L"") }); });
        pages(L"repos", [&](const JsonObject& repo) {
            const std::wstring owner{ repo.GetNamedObject(L"owner").GetNamedString(L"login", L"") };
            AddOwnerOnce(owners, owner);
            AddOwnerOnce(byRepo[LowerName(std::wstring{ repo.GetNamedString(L"name", L"") })], owner);
        });

        const auto complete = client.Failure == Control::HyperlinkErrorKind::None || IsFinal(client.Failure);
        if (complete)
        {
            client.Failure = before;
            client.FailureStatus = statusBefore;
        }

        std::scoped_lock lock{ state.Mutex };
        state.DiscoveryToken = client.Token;
        state.DiscoveredAt = complete ? GetTickCount64() : 0;
        state.Owners = std::move(owners);
        state.OwnersByRepo = std::move(byRepo);
    }

    // Every public repository with exactly this name, most-starred first. Search
    // has its own rate limit (30 a minute), so an answer is kept per name.
    std::vector<GitHubOwnerCandidate> SearchGitHubOwners(const GitHubClient& client, const std::wstring& repo)
    {
        auto& state = OwnerState();
        const auto key = LowerName(repo);
        {
            std::scoped_lock lock{ state.Mutex };
            if (const auto it = state.Searches.find(key); it != state.Searches.end() && GetTickCount64() - it->second.first < 10 * 60 * 1000)
            {
                return it->second.second;
            }
        }

        const auto found = client.Get(fmt::format(L"https://api.github.com/search/repositories?q={}+in:name&sort=stars&order=desc&per_page=50", repo));
        if (!found || found.ValueType() != JsonValueType::Object)
        {
            return {};
        }
        std::vector<GitHubOwnerCandidate> candidates;
        for (const auto& item : found.GetObject().GetNamedArray(L"items", JsonArray{}))
        {
            try
            {
                const auto row = item.GetObject();
                if (!::Microsoft::Terminal::SameGitHubName(row.GetNamedString(L"name", L""), repo))
                {
                    continue;
                }
                const std::wstring owner{ row.GetNamedObject(L"owner").GetNamedString(L"login", L"") };
                if (::Microsoft::Terminal::ValidGitHubOwner(owner))
                {
                    candidates.push_back({ owner, row.GetNamedNumber(L"stargazers_count", 0) });
                }
            }
            CATCH_LOG();
        }

        std::scoped_lock lock{ state.Mutex };
        state.Searches[key] = { GetTickCount64(), candidates };
        return candidates;
    }

    std::wstring FormatStars(double stars)
    {
        // U+2605 BLACK STAR, kept out of the source as a literal.
        constexpr wchar_t star = 0x2605;
        if (stars >= 1000)
        {
            return fmt::format(L"{} {:.{}f}k", star, stars / 1000, stars < 10000 ? 1 : 0);
        }
        return fmt::format(L"{} {}", star, static_cast<uint64_t>(stars));
    }

    // The card's "which one?" list. Picking an option comes back through
    // InvokeActionAsync under GitHubOwnerActionKey and is remembered.
    Control::HyperlinkPreviewAction GitHubOwnerAction(const std::wstring& repo, const std::vector<GitHubOwnerCandidate>& candidates, const std::wstring& current)
    {
        Control::HyperlinkPreviewAction action{};
        action.Key(winrt::hstring{ GitHubOwnerActionKey });
        action.Label(current.empty() ? L"Choose the owner" : L"Change the owner");
        auto options = winrt::single_threaded_vector<Control::HyperlinkPreviewActionOption>();
        for (const auto& candidate : candidates)
        {
            if (::Microsoft::Terminal::SameGitHubName(candidate.Owner, current))
            {
                continue;
            }
            Control::HyperlinkPreviewActionOption option{};
            option.Id(winrt::hstring{ candidate.Owner });
            option.Label(winrt::hstring{ fmt::format(L"{}/{}", candidate.Owner, repo) });
            option.Badge(winrt::hstring{ FormatStars(candidate.Stars) });
            option.Fields(winrt::single_threaded_vector<Control::HyperlinkPreviewActionField>());
            options.Append(option);
        }
        action.Options(options);
        return action;
    }

    // ---- the card -------------------------------------------------------

    // The enums of LinkCardFacts.h are written out there because its tests know no
    // projection. These keep the two lists the same.
    static_assert(static_cast<int>(Facts::StateColor::Red) == static_cast<int>(Control::HyperlinkStateColor::Red));
    static_assert(static_cast<int>(Facts::StateIcon::Session) == static_cast<int>(Control::HyperlinkStateIcon::Session));
    static_assert(static_cast<int>(Facts::TimeKind::LastActivity) == static_cast<int>(Control::HyperlinkTimeKind::LastActivity));
    static_assert(static_cast<int>(Facts::ChecksState::Failed) == static_cast<int>(Control::HyperlinkChecksState::Failed));

    std::wstring ValueOf(const TemplateValueMap& map, const std::wstring_view key)
    {
        const auto found = map.find(std::wstring{ key });
        return found == map.end() ? std::wstring{} : found->second;
    }

    const Snapshot::LinkKind* KindOf(const Snapshot::Plugin& plugin, const ExpandContext& context)
    {
        for (const auto& kind : plugin.LinkKinds)
        {
            if (kind.When.empty() || IsPresent(kind.When, context))
            {
                return &kind;
            }
        }
        return nullptr;
    }

    Facts::Facts ReadFacts(const Snapshot::Plugin& plugin, const std::wstring& kind, const ExpandContext& context, const ResultReader& reader)
    {
        Facts::Source source;
        source.text = [&](const std::wstring_view path) { return reader.Text(path); };
        source.count = [&](const std::wstring_view path) {
            const auto value = reader.Json(path);
            return value && value.ValueType() == JsonValueType::Array ? value.GetArray().Size() : 0u;
        };
        source.group = [&](const std::wstring_view key) { return ValueOf(*context.Groups, key); };
        source.setting = [&](const std::wstring_view key) { return ValueOf(plugin.Settings, key); };
        source.credential = [&](const std::wstring_view key) { return ValueOf(plugin.Credentials, key); };
        return Facts::For(plugin.Id, kind, source);
    }

    void ShowFacts(const Facts::Facts& facts, const Control::HyperlinkPreview& preview)
    {
        preview.Title(winrt::hstring{ facts.title });
        preview.TitleUri(winrt::hstring{ facts.titleUri });
        preview.State(winrt::hstring{ facts.state });
        preview.StateColor(static_cast<Control::HyperlinkStateColor>(facts.color));
        preview.StateIcon(static_cast<Control::HyperlinkStateIcon>(facts.icon));
        preview.StateActionKey(winrt::hstring{ facts.stateAction });
        preview.Ask(winrt::hstring{ facts.ask });
        preview.AskShort(winrt::hstring{ facts.askShort });
        preview.Author(winrt::hstring{ facts.author });
        preview.AuthorAvatarUri(winrt::hstring{ facts.avatar });
        preview.AuthorRole(winrt::hstring{ facts.authorRole });
        if (const auto when = RealTime(facts.changed))
        {
            preview.ChangedAt(when);
            preview.ChangedKind(static_cast<Control::HyperlinkTimeKind>(facts.changedKind));
        }
        preview.Number(winrt::hstring{ facts.number });
        preview.NumberUri(winrt::hstring{ facts.numberUri });
        preview.NumberLong(winrt::hstring{ facts.numberLong });
        preview.ParentNumber(winrt::hstring{ facts.parentNumber });
        preview.ParentUri(winrt::hstring{ facts.parentUri });
        preview.Project(winrt::hstring{ facts.project });
        preview.ProjectUri(winrt::hstring{ facts.projectUri });
        preview.CopyLabel(winrt::hstring{ facts.copyLabel });
        preview.CopyText(winrt::hstring{ facts.copyText });
        if (facts.checks.state != Facts::ChecksState::None)
        {
            Control::HyperlinkPreviewChecks checks;
            checks.State(static_cast<Control::HyperlinkChecksState>(facts.checks.state));
            checks.Total(facts.checks.total);
            checks.Passed(facts.checks.passed);
            checks.Failed(facts.checks.failed);
            checks.Running(facts.checks.running);
            checks.Label(winrt::hstring{ facts.checks.label });
            checks.LinkUri(winrt::hstring{ facts.checks.uri });
            preview.Checks(checks);
        }
    }

    // Slack answers 200 to everything and puts what went wrong in the body.
    void ShowSlackError(const std::wstring& code, const Control::HyperlinkPreview& preview)
    {
        if (code == L"channel_not_found" || code == L"message_not_found" || code == L"thread_not_found" || code == L"not_in_channel")
        {
            preview.Error(L"The Slack app cannot see this message. Add it to the channel.");
            preview.ErrorKind(Control::HyperlinkErrorKind::NotFound);
        }
        else if (code == L"ratelimited")
        {
            preview.Error(L"Slack asked to wait a moment.");
            preview.ErrorKind(Control::HyperlinkErrorKind::RateLimited);
        }
        else if (code == L"missing_scope")
        {
            preview.Error(L"The Slack token may not read messages.");
            preview.ErrorKind(Control::HyperlinkErrorKind::NoAccess);
        }
        else
        {
            preview.Error(winrt::hstring{ fmt::format(L"Slack did not accept the saved token ({}).", code) });
            preview.ErrorKind(Control::HyperlinkErrorKind::SignedOut);
        }
    }

    // The address of one comment, and in Slack the name behind an id.
    FinishComment CommentFinisher(const Snapshot::Plugin& plugin, const TemplateValueMap& groups, const ResultReader& reader)
    {
        if (plugin.Id == L"github")
        {
            return [](const IJsonValue& item, const Control::HyperlinkPreviewComment& comment) {
                comment.LinkUri(winrt::hstring{ ValueToString(At(item, L"/html_url")) });
                return true;
            };
        }
        if (plugin.Id == L"jira")
        {
            const auto page = L"https://" + ValueOf(plugin.Settings, L"host") + L"/browse/" + ValueOf(groups, L"key") + L"?focusedCommentId=";
            return [page](const IJsonValue& item, const Control::HyperlinkPreviewComment& comment) {
                if (const auto id = ValueToString(At(item, L"/id")); !id.empty())
                {
                    comment.LinkUri(winrt::hstring{ page + id });
                }
                return true;
            };
        }
        if (plugin.Id != L"slack")
        {
            return {};
        }

        // Everybody in the thread is looked up at the same time, and remembered.
        const auto people = std::make_shared<std::map<std::wstring, SharedAnswer>>();
        const auto userStep = std::find_if(plugin.Steps.begin(), plugin.Steps.end(), [](const auto& step) { return step.Id == L"user"; });
        if (const auto messages = reader.Json(L"thread:/messages"); messages && messages.ValueType() == JsonValueType::Array && userStep != plugin.Steps.end())
        {
            ExpandContext context;
            context.Groups = &groups;
            context.Settings = &plugin.Settings;
            context.Credentials = &plugin.Credentials;
            const auto array = messages.GetArray();
            for (uint32_t i = 0; i < std::min(array.Size(), 50u) && people->size() < 20; ++i)
            {
                const auto id = ValueToString(At(array.GetAt(i), L"/user"));
                if (!id.empty() && !people->contains(id) && std::all_of(id.begin(), id.end(), [](const wchar_t c) { return (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9'); }))
                {
                    auto step = *userStep;
                    step.Url = L"https://slack.com/api/users.info?user=" + id;
                    people->emplace(id, AskShared(plugin, step, context));
                }
            }
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{ 4 };
        const auto person = [people, deadline](const std::wstring& id) -> IJsonValue {
            const auto found = people->find(id);
            return found != people->end() && found->second.wait_until(deadline) == std::future_status::ready ? found->second.get() : nullptr;
        };
        const auto name = [person](const std::wstring& id) {
            const auto who = person(id);
            auto text = who ? ValueToString(At(who, L"/user/profile/display_name")) : std::wstring{};
            return text.empty() && who ? ValueToString(At(who, L"/user/real_name")) : text;
        };
        return [name, person, own = reader.Text(L"message:/messages/-1/ts"), workspace = ValueOf(groups, L"workspace"), channel = ValueOf(groups, L"channel")](const IJsonValue& item, const Control::HyperlinkPreviewComment& comment) {
            const auto ts = ValueToString(At(item, L"/ts"));
            if (ts == own)
            {
                return false; // the card is about this one
            }
            const auto id = ValueToString(At(item, L"/user"));
            auto author = name(id);
            if (author.empty())
            {
                author = ValueToString(At(item, L"/username"));
            }
            comment.Author(winrt::hstring{ author.empty() ? std::wstring{ L"Someone" } : author });
            if (const auto who = person(id))
            {
                comment.AvatarUri(winrt::hstring{ ValueToString(At(who, L"/user/profile/image_48")) });
            }
            comment.Body(winrt::hstring{ Facts::SlackText(ValueToString(At(item, L"/text")), name) });
            comment.LinkUri(winrt::hstring{ Facts::SlackMessageUri(workspace, channel, ts, ValueToString(At(item, L"/thread_ts"))) });
            return true;
        };
    }

    // Nothing but where it comes from.
    Control::HyperlinkPreview NewPreview(const Snapshot::Plugin& plugin, const std::wstring& text)
    {
        Control::HyperlinkPreview preview{};
        preview.IntegrationId(winrt::hstring{ plugin.Id });
        preview.IntegrationName(winrt::hstring{ plugin.Name });
        preview.IntegrationIcon(winrt::hstring{ plugin.Icon });
        // Echoed back so a refresh or an action can be run against the same
        // thing without the caller having to remember what produced it.
        preview.SourceText(winrt::hstring{ text });

        preview.Fields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());
        preview.AllFields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());
        preview.LinkService(winrt::hstring{ plugin.Id });
        return preview;
    }

    // What the step results so far make of a card. `header` makes the part that is known
    // before anything is asked.
    Control::HyperlinkPreview BuildPreview(const Snapshot::Plugin& plugin, const ExpandContext& context, PipelineOutcome& pipeline, const std::function<Control::HyperlinkPreview()>& header, const std::wstring& assumedOwnerNote, const Control::HyperlinkPreviewAction& ownerAction)
    {
        const auto preview = header();
        const auto fields = preview.Fields();
        const ResultReader reader{ &pipeline };

        const auto kind = KindOf(plugin, context);
        const auto facts = ReadFacts(plugin, kind ? kind->Key : std::wstring{}, context, reader);
        if (kind)
        {
            preview.LinkKind(winrt::hstring{ kind->Key });
            preview.CardKind(kind->Card == L"message" ? Control::HyperlinkCardKind::Message : Control::HyperlinkCardKind::Item);
        }
        ShowFacts(facts, preview);
        if (preview.Title().empty())
        {
            // A manifest of the user's own: its title field is the title.
            for (const auto& field : plugin.Fields)
            {
                if (field.Kind == static_cast<int32_t>(Control::HyperlinkPreviewFieldKind::Title) && preview.Title().empty())
                {
                    preview.Title(winrt::hstring{ reader.Text(field.Path) });
                }
            }
        }

        // Which group each field belongs to. A manifest declares the
        // relationship the other way round -- a group lists the field keys it
        // owns -- so it is inverted once here rather than searched per field.
        // A key no group claims simply never hits, which is what leaves both
        // Group and GroupLabel empty on an ungrouped field.
        std::map<std::wstring, std::pair<std::wstring, std::wstring>> groupOfField;
        for (const auto& group : plugin.FieldGroups)
        {
            for (const auto& key : group.Fields)
            {
                groupOfField.try_emplace(key, group.Key, group.Label);
            }
        }

        // `entry` is set for a row of the card, and null for Details.
        const auto emitRow = [&](const Snapshot::Field& field, const Snapshot::LinkKind::Entry* entry) {
            auto value = reader.Text(field.Path);
            const auto when = field.Format == L"relativeTime" || field.Format == L"date" ? RealTime(value) : nullptr;
            if (const auto better = facts.values.find(field.Key); better != facts.values.end())
            {
                value = better->second;
            }
            else if (field.Format == L"relativeTime")
            {
                value = RelativeTime(value);
            }
            else if (field.Format == L"date")
            {
                value = LocalDate(value);
            }
            auto label = field.Label;
            if (const auto detail = facts.details.find(field.Key); !entry && detail != facts.details.end())
            {
                const auto& better = detail->second;
                if (!better.with.empty() && std::any_of(plugin.Fields.begin(), plugin.Fields.end(), [&](const auto& f) { return f.Visible && f.Key == better.with; }))
                {
                    return;
                }
                if (!better.value.empty())
                {
                    label = better.label;
                    value = better.value;
                }
            }
            if (value.empty())
            {
                return;
            }

            Control::HyperlinkPreviewField row{};
            row.Key(winrt::hstring{ field.Key });
            row.When(when);
            row.Label(winrt::hstring{ label });
            row.Value(winrt::hstring{ value });
            row.Placement(winrt::hstring{ field.Placement });
            row.LinkUri(winrt::hstring{ field.LinkPath.empty() ? Expand(field.LinkTemplate, context, Escape::Url) :
                                                                 reader.Text(field.LinkPath) });
            // Model::IntegrationFieldKind and Control::HyperlinkPreviewFieldKind
            // declare the same members in the same order on purpose, so the two
            // sides can be cast rather than switched over.
            row.Kind(static_cast<Control::HyperlinkPreviewFieldKind>(field.Kind));
            if (!field.IconPath.empty())
            {
                row.IconUri(winrt::hstring{ reader.Text(field.IconPath) });
            }
            auto color = field.ColorPath.empty() ? std::wstring{} : reader.Text(field.ColorPath);
            if (color.empty())
            {
                color = field.Color;
            }
            row.Color(winrt::hstring{ color });
            // A field no group claimed keeps both empty, which is what a
            // surface with room reads as "no heading".
            if (entry)
            {
                row.Group(winrt::hstring{ entry->Group });
                row.GroupLabel(winrt::hstring{ entry->GroupLabel });
                row.OnFirstLine(entry->OnFirstLine);
                preview.AllFields().Append(row);
                return;
            }
            if (const auto group = groupOfField.find(field.Key); group != groupOfField.end())
            {
                row.Group(winrt::hstring{ group->second.first });
                row.GroupLabel(winrt::hstring{ group->second.second });
            }
            fields.Append(row);
        };

        // One field is one row -- unless it declares `each`, when the array it
        // names is walked and every element gets a row of its own. The element
        // under construction is published as the step id "item", which costs no
        // new syntax anywhere: "item:/url" is read by the same code that reads
        // "issue:/key", both as a `path` and inside a {{…}} template.
        //
        // "item" is a name a manifest may already have given a step -- GitHub's
        // issue/pull step is called exactly that, and its Description tab reads
        // "item:/body" -- so the name is shadowed for the length of the loop and
        // put back afterwards. Inside an `each` field, "item:" is the element;
        // everywhere else it is whatever the manifest made it.
        const auto emit = [&](const Snapshot::Field& field, const Snapshot::LinkKind::Entry* entry) {
            if (field.EachPath.empty())
            {
                emitRow(field, entry);
                return;
            }

            const auto each = reader.Json(field.EachPath);
            if (!each || each.ValueType() != JsonValueType::Array)
            {
                return;
            }

            IJsonValue shadowed{ nullptr };
            if (const auto existing = pipeline.Results.find(L"item"); existing != pipeline.Results.end())
            {
                shadowed = existing->second;
            }

            const auto elements = each.GetArray();
            // Bounded for the same reason a comment list is: a card is not a table.
            const auto count = std::min(elements.Size(), 10u);
            for (uint32_t i = 0; i < count; ++i)
            {
                pipeline.Results[L"item"] = elements.GetAt(i);
                emitRow(field, entry);
            }

            if (shadowed)
            {
                pipeline.Results[L"item"] = shadowed;
            }
            else
            {
                pipeline.Results.erase(L"item");
            }
        };
        for (const auto& field : plugin.Fields)
        {
            if (field.Visible)
            {
                emit(field, nullptr);
            }
        }
        if (kind)
        {
            for (const auto& entry : kind->Fields)
            {
                const auto field = std::find_if(plugin.Fields.begin(), plugin.Fields.end(), [&](const auto& f) { return f.Key == entry.Field; });
                if (field != plugin.Fields.end())
                {
                    emit(*field, &entry);
                }
            }
        }

        BuildTabs(plugin, reader, preview);
        if (plugin.Id == L"slack" && reader.Text(L"message:/messages/-1/thread_ts").empty())
        {
            // A message nobody replied to has no thread to open.
            const auto tabs = preview.Tabs();
            for (auto i = tabs.Size(); i-- > 0;)
            {
                if (tabs.GetAt(i).Key() == L"thread")
                {
                    tabs.RemoveAt(i);
                }
            }
        }
        else if (plugin.Id == L"github" && pipeline.Outstanding.contains(L"comments") && reader.Text(L"item:/comments") == L"0")
        {
            // The comments are still on their way, but there are none.
            const auto tabs = preview.Tabs();
            for (auto i = tabs.Size(); i-- > 0;)
            {
                if (tabs.GetAt(i).Key() == L"comments")
                {
                    tabs.RemoveAt(i);
                }
            }
        }
        BuildActions(plugin, reader, context, preview);

        // An assumed owner says so, and the card's one action row becomes the
        // way to change it: picking the wrong repository matters more than
        // anything the manifest's own first action would do to it.
        if (!assumedOwnerNote.empty())
        {
            Control::HyperlinkPreviewField note{};
            note.Label(L"Owner");
            note.Value(winrt::hstring{ assumedOwnerNote });
            fields.Append(note);
        }
        if (ownerAction && ownerAction.Options().Size() > 0)
        {
            auto actions = preview.Actions();
            if (!actions)
            {
                actions = winrt::single_threaded_vector<Control::HyperlinkPreviewAction>();
                preview.Actions(actions);
            }
            actions.InsertAt(0, ownerAction);
        }

        // Not escaped: the template is a whole URL whose settings (the server) must
        // survive intact, and the groups it draws on are the matcher's own captures.
        if (!plugin.Embed.empty())
        {
            preview.EmbedUrl(winrt::hstring{ Expand(plugin.Embed, context, Escape::None) });
        }

        if (!plugin.Html.empty())
        {
            // Handed over untouched: what to do with it is the control's call.
            preview.Html(winrt::hstring{ plugin.Html });

            // Only the HTML representation ever needs the raw step results --
            // the fields path has already pulled out everything it wanted
            // through JSON pointers -- so this is built only when there is an
            // html template to hand it to. One object keyed by step id, exactly
            // as a "stepId:/pointer" path spells it, even when a single step
            // ran; a step that declared no id contributes nothing, because
            // nothing could address it.
            if (!pipeline.Results.empty())
            {
                JsonObject data;
                for (const auto& [stepId, value] : pipeline.Results)
                {
                    data.SetNamedValue(winrt::hstring{ stepId }, value);
                }
                preview.DataJson(data.Stringify());
            }
        }

        auto error = pipeline.Error;
        if (error.empty() &&
            fields.Size() == 0 &&
            preview.Tabs().Size() == 0 &&
            preview.Actions().Size() == 0 &&
            !pipeline.OptionalErrors.empty())
        {
            // Everything that ran was allowed to fail and did, and there is
            // nothing to show -- so the reason one of them failed is the most
            // useful thing left to say.
            error = pipeline.OptionalErrors.front();
        }
        if (!error.empty())
        {
            preview.Error(winrt::hstring{ error });
            preview.ErrorKind(pipeline.ErrorKind == Control::HyperlinkErrorKind::None ? Control::HyperlinkErrorKind::Other : pipeline.ErrorKind);
            preview.ErrorStatus(pipeline.ErrorStatus);
        }
        else if (plugin.Id == L"slack")
        {
            if (const auto code = reader.Text(L"message:/error"); !code.empty())
            {
                ShowSlackError(code, preview);
            }
            else if (reader.Text(L"message:/messages/-1/ts").empty())
            {
                ShowSlackError(L"message_not_found", preview);
            }
        }
        else if (plugin.Id == L"shefrd" && reader.Text(L"pane:/found") == L"false")
        {
            preview.Error(L"This pane is gone.");
            preview.ErrorKind(Control::HyperlinkErrorKind::NotFound);
        }
        return preview;
    }

    // Runs the whole pipeline for one integration and renders the result.
    // Blocking; always called from a background thread.
    // `pipeline` is an out-parameter rather than a local because the service
    // caches it beside the preview: a tab opened afterwards is built from the
    // same results the card was, and only a deferred step has to go out again.
    // `first` gets a preview with a title as soon as there is one, if more is on its way.
    Control::HyperlinkPreview RunFetch(const Snapshot::Plugin& plugin, const std::wstring& text, const TemplateValueMap& groups, PipelineOutcome& pipeline, const std::function<void(const Control::HyperlinkPreview&)>& first = {})
    {
        auto preview = NewPreview(plugin, text);
        TemplateValueMap effectiveGroups = groups;
        WWH::HttpClient plainClient{ nullptr };
        WWH::HttpClient lenientClient{ nullptr };

        // Offered on the card when the owner was assumed rather than known.
        Control::HyperlinkPreviewAction ownerAction{ nullptr };
        std::wstring assumedOwnerNote;
        if (plugin.Id == L"github" && effectiveGroups.find(L"owner") == effectiveGroups.end())
        {
            const auto repoIt = effectiveGroups.find(L"repo");
            const auto numberIt = effectiveGroups.find(L"number");
            if (repoIt != effectiveGroups.end() && numberIt != effectiveGroups.end())
            {
                const auto repo = repoIt->second;
                const auto number = numberIt->second;
                const auto setting = [&](const wchar_t* key) {
                    const auto it = plugin.Settings.find(key);
                    return it == plugin.Settings.end() ? std::wstring{} : it->second;
                };

                const auto credIt = plugin.Credentials.find(L"token");
                const GitHubClient client{ ::Microsoft::Terminal::GitHubToken(credIt == plugin.Credentials.end() ? std::wstring{} : credIt->second),
                                           plugin.Name,
                                           plainClient,
                                           lenientClient,
                                           GetTickCount64() + 8000 };

                RepoOwnerResolution resolution;
                std::vector<std::wstring> tried;
                const auto tryOwner = [&](const std::wstring& owner) {
                    if (std::any_of(tried.begin(), tried.end(), [&](const auto& known) { return ::Microsoft::Terminal::SameGitHubName(known, owner); }))
                    {
                        return false;
                    }
                    tried.push_back(owner);
                    const auto item = client.Get(fmt::format(L"https://api.github.com/repos/{}/{}/issues/{}", owner, repo, number));
                    if (!item || item.ValueType() != JsonValueType::Object)
                    {
                        return false;
                    }
                    resolution.Owner = owner;
                    resolution.IsPull = item.GetObject().HasKey(L"pull_request");
                    return true;
                };

                // 1. The owner the user picked for this repository name.
                auto& state = OwnerState();
                std::wstring picked;
                {
                    std::scoped_lock lock{ state.Mutex };
                    if (const auto it = state.Picks.find(LowerName(repo)); it != state.Picks.end())
                    {
                        picked = it->second;
                    }
                }
                if (picked.empty())
                {
                    for (const auto& [name, owner] : ::Microsoft::Terminal::GitHubRepoOwners(setting(L"repoOwners")))
                    {
                        if (::Microsoft::Terminal::SameGitHubName(name, repo))
                        {
                            picked = owner;
                        }
                    }
                }
                auto resolved = !picked.empty() && tryOwner(picked);
                // A pick that no longer finds the reference is never silently
                // replaced by a guess: the card asks again instead.
                const auto pickFailed = !picked.empty() && !resolved;
                const auto pickUnknown = pickFailed && client.Failure != Control::HyperlinkErrorKind::None;

                // 2. Pinned organizations, in the user's order.
                for (const auto& owner : ::Microsoft::Terminal::GitHubOwners(setting(L"candidateOwners")))
                {
                    if (resolved)
                    {
                        break;
                    }
                    resolved = tryOwner(owner);
                }

                // 3. What the account can reach: owners known to have a
                // repository of this name first, then everyone else.
                if (!resolved)
                {
                    DiscoverGitHubOwners(client);
                    std::vector<std::wstring> reachable;
                    {
                        std::scoped_lock lock{ state.Mutex };
                        if (const auto it = state.OwnersByRepo.find(LowerName(repo)); it != state.OwnersByRepo.end())
                        {
                            reachable = it->second;
                        }
                        for (const auto& owner : state.Owners)
                        {
                            AddOwnerOnce(reachable, owner);
                        }
                    }
                    for (const auto& owner : reachable)
                    {
                        if (resolved)
                        {
                            break;
                        }
                        resolved = tryOwner(owner);
                    }
                }

                // 4. Every public repository of that name, most-starred first.
                std::vector<GitHubOwnerCandidate> candidates;
                auto assumed = false;
                if (!resolved)
                {
                    candidates = SearchGitHubOwners(client, repo);
                    if (setting(L"autoPickOwner") != L"false" && !pickFailed)
                    {
                        for (size_t i = 0; i < candidates.size() && i < 5 && !resolved; ++i)
                        {
                            resolved = assumed = tryOwner(candidates[i].Owner);
                        }
                    }
                }

                if (!resolved)
                {
                    if (GetTickCount64() >= client.Deadline)
                    {
                        client.Failure = Control::HyperlinkErrorKind::TimedOut;
                        client.FailureStatus = 0;
                    }
                    if (candidates.empty() || pickUnknown)
                    {
                        const auto failure = client.Failure;
                        preview.ErrorKind(failure == Control::HyperlinkErrorKind::None ? Control::HyperlinkErrorKind::NotFound : failure);
                        preview.ErrorStatus(failure == Control::HyperlinkErrorKind::None ? 0 : client.FailureStatus);
                        preview.Error(winrt::hstring{
                            failure == Control::HyperlinkErrorKind::None        ? fmt::format(L"No GitHub repository named {} has #{}.", repo, number) :
                            failure == Control::HyperlinkErrorKind::TimedOut    ? fmt::format(L"GitHub took too long to find which {} {}#{} refers to.", repo, repo, number) :
                            failure == Control::HyperlinkErrorKind::SignedOut   ? fmt::format(L"GitHub refused the saved token while looking for {}#{}.", repo, number) :
                            failure == Control::HyperlinkErrorKind::NoAccess    ? fmt::format(L"The saved GitHub token may not look for {}#{}.", repo, number) :
                            failure == Control::HyperlinkErrorKind::RateLimited ? fmt::format(L"GitHub was asked too much to look for {}#{} now.", repo, number) :
                                                                                  fmt::format(L"GitHub could not say which {} {}#{} refers to.", repo, repo, number) });
                        return preview;
                    }
                    preview.ErrorKind(Control::HyperlinkErrorKind::NotFound);
                    preview.Error(winrt::hstring{ pickFailed ?
                                                      fmt::format(L"{}/{} has no #{}. Choose another owner for {}.", picked, repo, number, repo) :
                                                      fmt::format(L"Several repositories are named {}. Choose which one {}#{} means; the choice is remembered.", repo, repo, number) });
                    auto actions = winrt::single_threaded_vector<Control::HyperlinkPreviewAction>();
                    actions.Append(GitHubOwnerAction(repo, candidates, {}));
                    preview.Actions(actions);
                    return preview;
                }

                if (assumed)
                {
                    ownerAction = GitHubOwnerAction(repo, candidates, resolution.Owner);
                    assumedOwnerNote = fmt::format(L"{} (assumed: the most-starred {})", resolution.Owner, repo);
                }

                effectiveGroups[L"owner"] = resolution.Owner;
                if (resolution.IsPull)
                {
                    effectiveGroups[L"ispull"] = L"pull";
                    preview.ResolvedUri(winrt::hstring{ fmt::format(L"https://github.com/{}/{}/pull/{}", resolution.Owner, repo, number) });
                }
                else
                {
                    effectiveGroups[L"isissue"] = L"issues";
                    preview.ResolvedUri(winrt::hstring{ fmt::format(L"https://github.com/{}/{}/issues/{}", resolution.Owner, repo, number) });
                }
            }
        }

        ExpandContext context;
        context.Groups = &effectiveGroups;
        context.Settings = &plugin.Settings;
        context.Credentials = &plugin.Credentials;
        context.Results = &pipeline.Results;

        // The fields, the tabs and the actions have to be new each time.
        const auto resolvedUri = preview.ResolvedUri();
        const auto header = [&]() {
            auto fresh = NewPreview(plugin, text);
            fresh.ResolvedUri(resolvedUri);
            return fresh;
        };

        std::function<bool()> offer;
        // A page of the integration's own is drawn once.
        if (first && plugin.Html.empty())
        {
            offer = [&]() {
                const auto early = BuildPreview(plugin, context, pipeline, header, assumedOwnerNote, ownerAction);
                if (early.Title().empty() || !early.Error().empty())
                {
                    return false;
                }
                early.IsPartial(true);
                first(early);
                return true;
            };
        }
        RunPipeline(plugin, context, pipeline, plainClient, lenientClient, {}, false, std::move(offer));
        return BuildPreview(plugin, context, pipeline, header, assumedOwnerNote, ownerAction);
    }

    // The same, and never throws: a hover is not a place to lose an exception, and the
    // card would rather show why than show nothing.
    Control::HyperlinkPreview TryFetch(const Snapshot::Plugin& plugin, const std::wstring& text, const TemplateValueMap& groups, PipelineOutcome& pipeline, const std::function<void(const Control::HyperlinkPreview&)>& first)
    {
        std::wstring message;
        try
        {
            return RunFetch(plugin, text, groups, pipeline, first);
        }
        catch (const winrt::hresult_error& e)
        {
            message = fmt::format(L"{}: {}", plugin.Name, std::wstring{ e.message() });
        }
        catch (...)
        {
            message = fmt::format(L"{}: the preview could not be built", plugin.Name);
        }
        auto broken = NewPreview(plugin, text);
        broken.Tabs(winrt::single_threaded_vector<Control::HyperlinkPreviewTab>());
        broken.Actions(winrt::single_threaded_vector<Control::HyperlinkPreviewAction>());
        broken.Error(winrt::hstring{ message });
        broken.ErrorKind(Control::HyperlinkErrorKind::Other);
        return broken;
    }

    // ---- actions, run ---------------------------------------------------

    // The shape the far end wants one of an action's extra values in.
    //
    // A value has to be spelled the way its own field spelled it: Jira takes a
    // resolution as {"name":"Done"}, a select custom field as {"value":"..."},
    // and free text as a bare string. The submitted text came out of that
    // field's allowedValues in the first place (BuildOptionFields picks
    // name, then value, then id), so it is matched back to the entry it was
    // taken from and re-wrapped under whichever key matched.
    IJsonValue ActionFieldValue(const IJsonValue& fieldSpec, const std::wstring& text)
    {
        if (fieldSpec && fieldSpec.ValueType() == JsonValueType::Object)
        {
            const auto detail = fieldSpec.GetObject();
            if (const auto allowed = detail.GetNamedArray(L"allowedValues", nullptr))
            {
                for (uint32_t i = 0; i < allowed.Size(); ++i)
                {
                    const auto entry = allowed.GetAt(i);
                    if (!entry || entry.ValueType() != JsonValueType::Object)
                    {
                        continue;
                    }
                    const auto option = entry.GetObject();
                    for (const auto key : { L"name", L"value", L"id" })
                    {
                        const auto candidate = option.GetNamedString(key, L"");
                        if (candidate.empty() || std::wstring{ candidate } != text)
                        {
                            continue;
                        }
                        JsonObject wrapped;
                        wrapped.SetNamedValue(key, JsonValue::CreateStringValue(candidate));
                        return wrapped;
                    }
                }

                // A choice whose text matched nothing that was offered. It is
                // still a choice field, so it is sent the way the great
                // majority of them are spelled rather than as a bare string.
                JsonObject wrapped;
                wrapped.SetNamedValue(L"name", JsonValue::CreateStringValue(winrt::hstring{ text }));
                return wrapped;
            }
        }
        return JsonValue::CreateStringValue(winrt::hstring{ text });
    }

    // What the user filled in, as the object the far end expects. `spec` is the
    // chosen option's own fields declaration, or null when it declared none.
    JsonObject BuildActionFields(const IJsonValue& spec, const TemplateValueMap& values)
    {
        JsonObject fields;
        for (const auto& [key, text] : values)
        {
            if (key.empty() || text.empty())
            {
                continue;
            }

            IJsonValue fieldSpec{ nullptr };
            if (spec && spec.ValueType() == JsonValueType::Object)
            {
                const auto object = spec.GetObject();
                const winrt::hstring name{ key };
                if (object.HasKey(name))
                {
                    fieldSpec = object.Lookup(name);
                }
            }
            fields.SetNamedValue(winrt::hstring{ key }, ActionFieldValue(fieldSpec, text));
        }
        return fields;
    }

    // Puts those values into the request as a top-level "fields" object, beside
    // whatever the manifest's template produced. Done by parsing and
    // re-serialising rather than by splicing strings, so the quoting is the
    // JSON writer's problem and not a regex's.
    //
    // A body that is not a JSON object is left exactly as written: there is
    // nothing safe to merge into, and the far end gets to say what it makes of
    // the request rather than this silently rewriting it.
    std::wstring MergeActionFields(std::wstring body, const JsonObject& extra)
    {
        if (!extra || extra.Size() == 0)
        {
            return body;
        }

        JsonObject parsed{ nullptr };
        if (!body.empty() && !JsonObject::TryParse(winrt::hstring{ body }, parsed))
        {
            return body;
        }
        if (!parsed)
        {
            parsed = JsonObject{};
        }

        // A template that already wrote "fields" keeps what it put there; the
        // user's answers are added beside it.
        JsonObject target{ nullptr };
        if (parsed.HasKey(L"fields"))
        {
            if (const auto existing = parsed.Lookup(L"fields"); existing && existing.ValueType() == JsonValueType::Object)
            {
                target = existing.GetObject();
            }
        }
        if (!target)
        {
            target = JsonObject{};
        }

        for (const auto& pair : extra)
        {
            target.SetNamedValue(pair.Key(), pair.Value());
        }
        parsed.SetNamedValue(L"fields", target);
        return std::wstring{ parsed.Stringify() };
    }

    // Runs one action end to end: re-runs the fetch pipeline so the action's
    // templates have the same results the card was built from, fires the
    // action's own request, and then looks for a way back.
    //
    // Blocking; always called from a background thread. The request itself is
    // guarded here, so a normal failure comes back as an error line; anything
    // else is caught by InvokeActionAsync, which is what keeps an unexpected
    // WinRT failure from escaping into a coroutine.
    Control::HyperlinkActionResult RunAction(const Snapshot::Plugin& plugin,
                                             const Snapshot::Action& action,
                                             const TemplateValueMap& groups,
                                             const std::wstring& choiceId,
                                             const TemplateValueMap& fieldValues)
    {
        Control::HyperlinkActionResult result{};

        // {{choice}} is the picked option's id. It joins the matcher's own
        // capture groups rather than getting a namespace of its own, so a
        // manifest spells it the same way it spells {{issue}}.
        auto templateGroups = groups;
        templateGroups[L"choice"] = choiceId;

        PipelineOutcome pipeline;

        ExpandContext context;
        context.Groups = &templateGroups;
        context.Settings = &plugin.Settings;
        context.Credentials = &plugin.Credentials;
        context.Results = &pipeline.Results;
        context.ActionFields = &fieldValues;

        WWH::HttpClient plainClient{ nullptr };
        WWH::HttpClient lenientClient{ nullptr };
        RunPipeline(plugin, context, pipeline, plainClient, lenientClient);

        if (!pipeline.Error.empty())
        {
            result.Error(winrt::hstring{ pipeline.Error });
            return result;
        }

        const ResultReader reader{ &pipeline };

        // Read before the change, so the undo below has something to aim at.
        const auto stateBefore = action.CurrentStatePath.empty() ? std::wstring{} : reader.Text(action.CurrentStatePath);

        // What the chosen option said it needed, so each answer can be shaped
        // the way its own field wants it.
        IJsonValue chosenFields{ nullptr };
        if (!fieldValues.empty() && action.IsChoice && !action.OptionsPath.empty() && !action.OptionFieldsPath.empty())
        {
            if (const auto options = reader.Json(action.OptionsPath); options && options.ValueType() == JsonValueType::Array)
            {
                const auto array = options.GetArray();
                for (uint32_t i = 0; i < array.Size(); ++i)
                {
                    const auto element = array.GetAt(i);
                    if (ValueToString(At(element, action.OptionIdPath)) == choiceId)
                    {
                        chosenFields = At(element, action.OptionFieldsPath);
                        break;
                    }
                }
            }
        }

        // Expanded here rather than inside RunHttpCall, because the user's
        // answers cannot be baked into a static template: which fields a Jira
        // transition demands differs per transition, so the body carries only
        // {"transition":{"id":"{{choice}}"}} and the answers are merged into
        // the expanded JSON afterwards.
        //
        // Escape::Json for the expansion, since {{choice}} and any
        // {{field.<key>}} the manifest DID spell out land inside string
        // literals; the merge below quotes its own values.
        auto body = Expand(action.Body, context, Escape::Json);
        if (!fieldValues.empty())
        {
            body = MergeActionFields(std::move(body), BuildActionFields(chosenFields, fieldValues));
        }

        HttpCall call;
        call.Url = action.Url;
        call.Method = action.Method.empty() ? std::wstring_view{ L"POST" } : std::wstring_view{ action.Method };
        call.Headers = &action.Headers;
        call.AuthType = action.AuthType;
        call.AuthUser = action.AuthUser;
        call.AuthPassword = action.AuthPassword;
        call.AllowUntrusted = action.AllowUntrusted;
        call.TimeoutMs = action.TimeoutMs;
        call.BodyLiteral = &body;

        StepOutcome outcome;
        try
        {
            outcome = RunHttpCall(call, context, plugin.Name, plainClient, lenientClient);
        }
        catch (const winrt::hresult_error& e)
        {
            outcome.Error = fmt::format(L"{}: {}", plugin.Name, std::wstring{ e.message() });
        }
        catch (...)
        {
            outcome.Error = fmt::format(L"{}: the request failed", plugin.Name);
        }

        if (!outcome.Error.empty())
        {
            result.Error(winrt::hstring{ outcome.Error });
            return result;
        }
        result.Ok(true);

        // The way back, when the far end offers one: an option that moves the
        // thing to the state it was in before the change.
        //
        // Looked up AFTER the change, not before, and that is the whole trick:
        // Jira lists the transitions available FROM the current status, so the
        // one that returns to the previous status can only appear once the
        // change has happened. Searching the pre-action list would only ever
        // find a self-loop. It costs one more pipeline run, which the card is
        // about to pay for anyway when it refreshes.
        //
        // Often there is no way back at all -- a workflow that only moves
        // forward -- and then both fields stay empty, which the card is
        // expected to report honestly rather than paper over.
        if (action.IsChoice && !stateBefore.empty() && !action.OptionTargetIdPath.empty() && !action.OptionsPath.empty())
        {
            PipelineOutcome after;
            auto afterContext = context;
            afterContext.Results = &after.Results;
            RunPipeline(plugin, afterContext, after, plainClient, lenientClient);

            const ResultReader afterReader{ &after };
            const auto value = afterReader.Json(action.OptionsPath);
            if (value && value.ValueType() == JsonValueType::Array)
            {
                const auto array = value.GetArray();
                for (uint32_t i = 0; i < array.Size(); ++i)
                {
                    const auto element = array.GetAt(i);
                    if (ValueToString(At(element, action.OptionTargetIdPath)) != stateBefore)
                    {
                        continue;
                    }
                    const auto id = ValueToString(At(element, action.OptionIdPath));
                    if (id.empty() || id == choiceId)
                    {
                        continue;
                    }
                    auto label = ValueToString(At(element, action.OptionLabelPath));
                    if (label.empty())
                    {
                        label = id;
                    }
                    result.UndoChoiceId(winrt::hstring{ id });
                    result.UndoLabel(winrt::hstring{ label });
                    break;
                }
            }
        }

        return result;
    }
}

namespace winrt::TerminalApp::implementation
{
    void HyperlinkPreviewService::Rebuild(const Model::CascadiaSettings& settings, const Model::WindowSettings& windowSettings)
    try
    {
        auto snapshot = std::make_shared<HyperlinkPreviewSnapshot>();
        _webDetails = windowSettings ? windowSettings.HyperlinkWebDetails() : Model::HyperlinkWebDetails::Never;

        // GlobalAppSettings::Integrations() never hands back null: it is an
        // inheritable setting whose default is MakeIntegrationSettingsMap(), so
        // an unset "integrations" materialises a fresh empty map on every read.
        // There is therefore nothing to null-check -- the case worth testing is
        // an EMPTY map, which is what "no integrations configured" looks like,
        // and which means no previews and no reason to walk the registry.
        IMap<hstring, Model::IntegrationSettings> configured{ nullptr };
        IVector<Model::IntegrationManifest> manifests{ nullptr };
        if (settings)
        {
            if (const auto globals = settings.GlobalSettings())
            {
                _globals = globals;
                configured = globals.Integrations();
                if (configured.Size() > 0)
                {
                    manifests = Model::IntegrationRegistry::All();
                }
            }
        }

        if (manifests)
        {
            for (const auto& manifest : manifests)
            {
                if (!manifest)
                {
                    continue;
                }

                const auto id = manifest.Id();
                if (id.empty() || !configured.HasKey(id))
                {
                    continue;
                }
                const auto entry = configured.Lookup(id);
                if (!entry || !entry.Enabled())
                {
                    continue;
                }

                auto plugin = std::make_shared<HyperlinkPreviewSnapshot::Plugin>();
                plugin->Id = std::wstring{ id };
                plugin->Name = std::wstring{ manifest.Name() };
                plugin->Icon = std::wstring{ manifest.Icon() };
                plugin->Html = std::wstring{ manifest.Html() };
                plugin->Embed = std::wstring{ manifest.Embed() };
                plugin->CacheSeconds = manifest.CacheSeconds();

                if (const auto settingFields = manifest.Settings())
                {
                    for (const auto& field : settingFields)
                    {
                        if (!field || field.Key().empty())
                        {
                            continue;
                        }
                        if (!field.DefaultValue().empty())
                        {
                            plugin->Settings[std::wstring{ field.Key() }] = std::wstring{ field.DefaultValue() };
                        }
                        else if (!field.Placeholder().empty() &&
                                 (field.Placeholder().starts_with(L"http://") || field.Placeholder().starts_with(L"https://")))
                        {
                            plugin->Settings[std::wstring{ field.Key() }] = std::wstring{ field.Placeholder() };
                        }
                    }
                }

                if (const auto values = entry.Values())
                {
                    for (const auto& pair : values)
                    {
                        if (!pair.Value().empty())
                        {
                            plugin->Settings[std::wstring{ pair.Key() }] = std::wstring{ pair.Value() };
                        }
                    }
                }

                auto configuredFully = true;
                if (const auto settingFields = manifest.Settings())
                {
                    for (const auto& field : settingFields)
                    {
                        if (!field || !field.Required())
                        {
                            continue;
                        }
                        const auto found = plugin->Settings.find(std::wstring{ field.Key() });
                        if (found == plugin->Settings.end() || found->second.empty())
                        {
                            configuredFully = false;
                        }
                    }
                }

                // The ONLY place the credential vault is read. A hover must
                // never reach it: it is slow, it is audited, and it would put a
                // vault call on the path of every mouse move over a link.
                if (const auto credentialFields = manifest.Credentials())
                {
                    for (const auto& field : credentialFields)
                    {
                        if (!field || field.Key().empty())
                        {
                            continue;
                        }
                        std::wstring value;
                        try
                        {
                            value = std::wstring{ Model::IntegrationCredentialStore::Get(id, field.Key()) };
                        }
                        catch (...)
                        {
                            // Nothing stored, or the vault refused.
                        }
                        // Only a REQUIRED credential decides whether the
                        // integration is configured, exactly as the settings
                        // loop above treats a required setting. GitHub declares
                        // its token optional because `gh auth token` is tried
                        // first; without this test an integration that works
                        // perfectly through the CLI would be permanently "not
                        // configured" and never fetch anything.
                        if (value.empty() && field.Required())
                        {
                            configuredFully = false;
                        }
                        // Stored either way, empty included: {{credentials.x}}
                        // expanding to nothing is what makes a step's `when` /
                        // `unless` work as a presence test.
                        plugin->Credentials[std::wstring{ field.Key() }] = std::move(value);
                    }
                }
                plugin->Configured = configuredFully;

                if (const auto matchers = manifest.Matchers())
                {
                    for (const auto& matcher : matchers)
                    {
                        if (!matcher)
                        {
                            continue;
                        }
                        const std::wstring pattern{ matcher.Pattern() };
                        auto compiled = CompileRegex(pattern);
                        if (!compiled)
                        {
                            continue;
                        }

                        HyperlinkPreviewSnapshot::Matcher entryMatcher;
                        entryMatcher.Kind = matcher.Kind();
                        entryMatcher.Regex = std::move(compiled);
                        entryMatcher.GroupNames = GroupNamesIn(pattern);
                        entryMatcher.HostSetting = std::wstring{ matcher.HostSetting() };
                        entryMatcher.LinkTemplate = std::wstring{ matcher.LinkTemplate() };
                        entryMatcher.OpenAction = std::wstring{ matcher.OpenAction() };
                        plugin->Matchers.push_back(std::move(entryMatcher));
                    }
                }

                if (const auto steps = manifest.FetchSteps())
                {
                    for (const auto& step : steps)
                    {
                        if (!step)
                        {
                            continue;
                        }
                        HyperlinkPreviewSnapshot::Step entryStep;
                        entryStep.Id = std::wstring{ step.Id() };
                        entryStep.IsCommand = step.Type() == Model::IntegrationFetchType::Command;
                        entryStep.Url = std::wstring{ step.Url() };
                        entryStep.Method = std::wstring{ step.Method() };
                        entryStep.AuthType = std::wstring{ step.AuthType() };
                        entryStep.AuthUser = std::wstring{ step.AuthUser() };
                        entryStep.AuthPassword = std::wstring{ step.AuthPassword() };
                        entryStep.Body = std::wstring{ step.Body() };
                        entryStep.AllowUntrusted = step.AllowUntrustedCertificate();
                        entryStep.CommandLine = std::wstring{ step.CommandLine() };
                        entryStep.Stdin = std::wstring{ step.Stdin() };
                        entryStep.When = std::wstring{ step.When() };
                        entryStep.Unless = std::wstring{ step.Unless() };
                        entryStep.Optional = step.Optional();
                        entryStep.Deferred = step.Deferred();
                        entryStep.Shared = step.Shared();
                        entryStep.TimeoutMs = step.TimeoutMs() > 0 ? static_cast<unsigned long>(step.TimeoutMs()) : 8000ul;

                        if (const auto headers = step.Headers())
                        {
                            for (const auto& pair : headers)
                            {
                                entryStep.Headers.emplace_back(std::wstring{ pair.Key() }, std::wstring{ pair.Value() });
                            }
                        }
                        plugin->Steps.push_back(std::move(entryStep));
                    }
                }

                // The user's overrides, per key. A key the map does not mention
                // has never been decided and takes the manifest's own default --
                // which is what lets a field a manifest gains later arrive
                // visible rather than being read as one the user declined.
                const auto chosen = entry.Fields();

                if (const auto displayFields = manifest.Fields())
                {
                    for (const auto& field : displayFields)
                    {
                        if (!field)
                        {
                            continue;
                        }
                        const std::wstring key{ field.Key() };
                        const auto visible = chosen && chosen.HasKey(field.Key()) ? chosen.Lookup(field.Key()) :
                                                                                   field.DefaultVisible();

                        HyperlinkPreviewSnapshot::Field entryField;
                        entryField.Visible = visible;
                        entryField.Key = key;
                        entryField.Label = std::wstring{ field.Label() };
                        entryField.Path = std::wstring{ field.Path() };
                        entryField.IconPath = std::wstring{ field.IconPath() };
                        entryField.EachPath = std::wstring{ field.EachPath() };
                        entryField.Placement = std::wstring{ field.Placement() };
                        entryField.LinkTemplate = std::wstring{ field.LinkTemplate() };
                        entryField.LinkPath = std::wstring{ field.LinkPath() };
                        entryField.ColorPath = std::wstring{ field.ColorPath() };
                        entryField.Color = std::wstring{ field.Color() };
                        entryField.Format = std::wstring{ field.Format() };
                        entryField.Kind = static_cast<int32_t>(field.Kind());
                        plugin->Fields.push_back(std::move(entryField));
                    }
                }

                if (const auto kinds = manifest.LinkKinds())
                {
                    for (const auto& kind : kinds)
                    {
                        HyperlinkPreviewSnapshot::LinkKind entryKind;
                        entryKind.Key = std::wstring{ kind.Key() };
                        entryKind.Card = std::wstring{ kind.CardKind() };
                        entryKind.When = std::wstring{ kind.When() };
                        for (const auto& group : kind.Groups())
                        {
                            for (const auto& field : group.Fields())
                            {
                                entryKind.Fields.push_back({ std::wstring{ field.Key() }, std::wstring{ group.Key() }, std::wstring{ group.Label() }, field.OnFirstLine() });
                            }
                        }
                        plugin->LinkKinds.push_back(std::move(entryKind));
                    }
                }

                if (const auto groups = manifest.FieldGroups())
                {
                    for (const auto& group : groups)
                    {
                        if (!group)
                        {
                            continue;
                        }
                        HyperlinkPreviewSnapshot::FieldGroup entryGroup;
                        entryGroup.Key = std::wstring{ group.Key() };
                        entryGroup.Label = std::wstring{ group.Label() };
                        if (const auto members = group.Fields())
                        {
                            for (const auto& key : members)
                            {
                                entryGroup.Fields.push_back(std::wstring{ key });
                            }
                        }
                        plugin->FieldGroups.push_back(std::move(entryGroup));
                    }
                }

                // Same contract as Fields, per key.
                const auto chosenTabs = entry.Tabs();

                if (const auto tabs = manifest.Tabs())
                {
                    for (const auto& tab : tabs)
                    {
                        if (!tab)
                        {
                            continue;
                        }
                        const std::wstring key{ tab.Key() };
                        const auto visible = chosenTabs && chosenTabs.HasKey(tab.Key()) ? chosenTabs.Lookup(tab.Key()) :
                                                                                          tab.DefaultVisible();
                        if (!visible)
                        {
                            continue;
                        }

                        HyperlinkPreviewSnapshot::Tab entryTab;
                        entryTab.Key = key;
                        entryTab.Label = std::wstring{ tab.Label() };
                        // NOT a static_cast, unlike the field kinds.
                        // Model::IntegrationTabKind is { Body, List } and
                        // Control::HyperlinkPreviewTabKind is { Fields, Body,
                        // Comments } -- the control has a member for the
                        // built-in field list that no manifest can ask for, so
                        // the two enums do not line up and the mapping is
                        // written out (see BuildTabs).
                        entryTab.IsList = tab.Kind() == Model::IntegrationTabKind::List;
                        entryTab.Path = std::wstring{ tab.Path() };
                        entryTab.Format = std::wstring{ tab.Format() };
                        entryTab.ItemAuthorPath = std::wstring{ tab.ItemAuthorPath() };
                        entryTab.ItemAvatarPath = std::wstring{ tab.ItemAvatarPath() };
                        entryTab.ItemBodyPath = std::wstring{ tab.ItemBodyPath() };
                        entryTab.ItemTimePath = std::wstring{ tab.ItemTimePath() };
                        entryTab.StepId = std::wstring{ tab.StepId() };
                        plugin->Tabs.push_back(std::move(entryTab));
                    }
                }

                if (const auto actions = manifest.Actions())
                {
                    for (const auto& action : actions)
                    {
                        if (!action || action.Key().empty())
                        {
                            continue;
                        }
                        HyperlinkPreviewSnapshot::Action entryAction;
                        entryAction.Key = std::wstring{ action.Key() };
                        entryAction.Label = std::wstring{ action.Label() };
                        entryAction.IsChoice = action.Kind() == Model::IntegrationActionKind::Choice;
                        entryAction.When = std::wstring{ action.When() };
                        entryAction.Unless = std::wstring{ action.Unless() };
                        entryAction.OptionsPath = std::wstring{ action.OptionsPath() };
                        entryAction.OptionIdPath = std::wstring{ action.OptionIdPath() };
                        entryAction.OptionLabelPath = std::wstring{ action.OptionLabelPath() };
                        entryAction.OptionBadgePath = std::wstring{ action.OptionBadgePath() };
                        entryAction.OptionColorPath = std::wstring{ action.OptionColorPath() };
                        entryAction.OptionTargetIdPath = std::wstring{ action.OptionTargetIdPath() };
                        entryAction.CurrentStatePath = std::wstring{ action.CurrentStatePath() };
                        entryAction.OptionFieldsPath = std::wstring{ action.OptionFieldsPath() };
                        entryAction.Method = std::wstring{ action.Method() };
                        entryAction.Url = std::wstring{ action.Url() };
                        entryAction.Body = std::wstring{ action.Body() };
                        entryAction.AuthType = std::wstring{ action.AuthType() };
                        entryAction.AuthUser = std::wstring{ action.AuthUser() };
                        entryAction.AuthPassword = std::wstring{ action.AuthPassword() };
                        entryAction.AllowUntrusted = action.AllowUntrustedCertificate();
                        entryAction.TimeoutMs = action.TimeoutMs() > 0 ? static_cast<unsigned long>(action.TimeoutMs()) : 8000ul;

                        if (const auto headers = action.Headers())
                        {
                            for (const auto& pair : headers)
                            {
                                entryAction.Headers.emplace_back(std::wstring{ pair.Key() }, std::wstring{ pair.Value() });
                            }
                        }
                        plugin->Actions.push_back(std::move(entryAction));
                    }
                }

                if (const auto patterns = manifest.DetectPatterns())
                {
                    for (const auto& pattern : patterns)
                    {
                        if (!pattern.empty())
                        {
                            plugin->DetectPatterns.push_back(std::wstring{ pattern });
                        }
                    }
                }

                snapshot->Plugins.push_back(std::move(plugin));
            }
        }

        if (windowSettings)
        {
            if (const auto rules = windowSettings.HyperlinkTooltipRules())
            {
                for (const auto& rule : rules)
                {
                    if (!rule || !rule.Enabled() || rule.Kind() != Model::HyperlinkMatchKind::Text)
                    {
                        continue;
                    }
                    auto compiled = CompileRegex(std::wstring{ rule.Pattern() });
                    if (!compiled)
                    {
                        continue;
                    }

                    HyperlinkPreviewSnapshot::TextRule textRule;
                    textRule.Regex = std::move(compiled);
                    textRule.Integration = std::wstring{ rule.Integration() };
                    snapshot->TextRules.push_back(std::move(textRule));
                }
            }
        }

        {
            // Picks made on a card are in settings.json by now, and a pick the
            // user has since removed there must stop applying.
            auto& ownerState = OwnerState();
            std::scoped_lock ownerLock{ ownerState.Mutex };
            ownerState.Picks.clear();
        }

        std::scoped_lock lock{ _mutex };
        _snapshot = std::move(snapshot);
        // Whatever was cached was rendered against the old configuration, and so is
        // whatever is on its way.
        _cache.clear();
        _flights.clear();
    }
    CATCH_LOG()

    std::shared_ptr<const HyperlinkPreviewSnapshot> HyperlinkPreviewService::_currentSnapshot() const
    {
        std::scoped_lock lock{ _mutex };
        return _snapshot;
    }

    Control::HyperlinkPreview HyperlinkPreviewService::_cacheLookup(const std::wstring& key)
    {
        std::scoped_lock lock{ _mutex };
        const auto found = _cache.find(key);
        if (found == _cache.end())
        {
            return nullptr;
        }
        if (std::chrono::steady_clock::now() >= found->second.Expiry)
        {
            _cache.erase(found);
            return nullptr;
        }
        return found->second.Preview;
    }

    // The step results behind a cached preview, for a tab the user has just
    // opened. Null once the entry has expired, which is the caller's cue to go
    // and fetch again rather than build a tab out of nothing.
    std::shared_ptr<HyperlinkPreviewPipeline> HyperlinkPreviewService::_cachedPipeline(const std::wstring& key)
    {
        std::scoped_lock lock{ _mutex };
        const auto found = _cache.find(key);
        if (found == _cache.end())
        {
            return nullptr;
        }
        if (std::chrono::steady_clock::now() >= found->second.Expiry)
        {
            _cache.erase(found);
            return nullptr;
        }
        return found->second.Pipeline;
    }

    void HyperlinkPreviewService::_cacheErase(const std::wstring& key)
    {
        std::scoped_lock lock{ _mutex };
        _cache.erase(key);
        // One that is on its way was asked before whatever made the caller say this.
        _flights.erase(key);
    }

    // The run for this key that is on its way, or a new one. True when it is new, and
    // the caller then starts it.
    std::pair<std::shared_ptr<HyperlinkPreviewService::Flight>, bool> HyperlinkPreviewService::_join(const std::wstring& key)
    {
        std::scoped_lock lock{ _mutex };
        auto& flight = _flights[key];
        if (flight)
        {
            return { flight, false };
        }
        flight = std::make_shared<Flight>();
        return { flight, true };
    }

    // One run of the whole pipeline. It ends whoever asked for it is still there or not,
    // and everybody who asks for the same thing meanwhile gets its answer.
    safe_void_coroutine HyperlinkPreviewService::_fly(std::shared_ptr<Flight> flight, Fetch fetch, int32_t cacheSeconds, std::wstring key)
    {
        const auto strongThis = get_strong();
        const auto land = wil::scope_exit([&]() noexcept {
            {
                std::scoped_lock lock{ _mutex };
                if (const auto found = _flights.find(key); found != _flights.end() && found->second == flight)
                {
                    _flights.erase(found);
                }
            }
            flight->HasFirst.SetEvent();
            flight->HasWhole.SetEvent();
        });

        co_await winrt::resume_background();

        auto pipeline = std::make_shared<HyperlinkPreviewPipeline>();
        const auto preview = fetch(*pipeline, [&](const Control::HyperlinkPreview& early) {
            {
                std::scoped_lock lock{ _mutex };
                flight->First = early;
            }
            flight->HasFirst.SetEvent();
        });

        // A failure is cached too, briefly: a wrong token should not mean a
        // fresh round trip on every hover, but it should recover quickly once
        // the token is fixed. The same goes for an answer with a part missing.
        const auto seconds = preview.Error().empty() && !pipeline->Incomplete ? cacheSeconds : 30;

        std::scoped_lock lock{ _mutex };
        flight->Whole = preview;
        flight->Pipeline = pipeline;
        // Not when it was asked for again, or the settings changed, in the meantime.
        if (const auto found = _flights.find(key); found != _flights.end() && found->second == flight)
        {
            _cacheStore(key, preview, std::move(pipeline), seconds);
        }
    }

    void HyperlinkPreviewService::_cacheStore(const std::wstring& key,
                                             const Control::HyperlinkPreview& preview,
                                             std::shared_ptr<HyperlinkPreviewPipeline> pipeline,
                                             int32_t seconds)
    {
        // Bounded: this lives for the life of the window, and a long session
        // can hover an unbounded number of distinct links.
        if (_cache.size() >= 256)
        {
            _cache.clear();
        }
        _cache[key] = CacheEntry{ preview, std::move(pipeline), std::chrono::steady_clock::now() + std::chrono::seconds{ seconds } };
    }

    // A match -> the URL it stands for.
    //
    // Both matcher kinds are consulted, and the second one is not an
    // afterthought: this used to pass textMatchersOnly, on the reasoning that
    // "a real URI is already its own link". That is true of http(s), and false
    // of every scheme a manifest owns. `stith://session/<id>` went out
    // unresolved to ShellExecute, which needs a registered protocol handler
    // that implements that particular verb -- and when one is registered but
    // answers only some of the verbs, the rest come back SE_ERR_NOASSOC and
    // the user is told their link is invalid. Asking the matcher first means
    // the manifest's own https form is what gets opened.
    hstring HyperlinkPreviewService::ResolveLink(const hstring& text, const hstring& integrationHint)
    try
    {
        const std::wstring value{ text };
        const auto found = FindMatch(_currentSnapshot(), value, std::wstring{ integrationHint }, false);
        if (!found || !found->Matcher || found->Matcher->LinkTemplate.empty())
        {
            if (found && found->Owner && found->Owner->Id == L"github")
            {
                if (const auto cached = _cacheLookup(L"github|" + value)) return cached.ResolvedUri();
            }
            return {};
        }

        ExpandContext context;
        context.Groups = &found->Groups;
        context.Settings = &found->Owner->Settings;
        context.Credentials = &found->Owner->Credentials;
        return hstring{ Expand(found->Matcher->LinkTemplate, context, Escape::None) };
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return {};
    }

    // What opening this match should DO, when following a URL is the wrong
    // answer -- focusing the pane a session runs in, rather than opening a page
    // about it. Empty means "follow ResolveLink", which stays the default.
    hstring HyperlinkPreviewService::ResolveOpenAction(const hstring& text, const hstring& integrationHint)
    try
    {
        const auto found = FindMatch(_currentSnapshot(), std::wstring{ text }, std::wstring{ integrationHint }, false);
        if (!found || !found->Matcher)
        {
            return {};
        }
        // An action a manifest declares is only worth offering once the
        // manifest is configured enough to run it; an unconfigured plugin
        // would fire a request with an empty base URL and report a failure the
        // reader can do nothing about. Falling back to the link is the better
        // answer, and the card already says the plugin is not configured.
        if (!found->Matcher->OpenAction.empty() && !found->Owner->Configured)
        {
            return {};
        }
        return hstring{ found->Matcher->OpenAction };
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return {};
    }

    bool HyperlinkPreviewService::CanPreview(const hstring& text, const hstring& integrationHint)
    try
    {
        const auto found = FindMatch(_currentSnapshot(), std::wstring{ text }, std::wstring{ integrationHint }, false);
        return found && found->Owner->Configured && !found->Owner->Steps.empty();
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return false;
    }

    Control::HyperlinkPreview HyperlinkPreviewService::GetPreviewShell(const hstring& text, const hstring& integrationHint)
    try
    {
        const std::wstring source{ text };
        const auto found = FindMatch(_currentSnapshot(), source, std::wstring{ integrationHint }, false);
        if (!found || !found->Owner->Configured || found->Owner->Steps.empty())
        {
            return nullptr;
        }
        const auto& plugin = *found->Owner;
        if (const auto cached = _cacheLookup(plugin.Id + L"|" + source))
        {
            return cached;
        }

        const PipelineOutcome nothing{};
        ExpandContext context;
        context.Groups = &found->Groups;
        context.Settings = &plugin.Settings;
        context.Credentials = &plugin.Credentials;
        context.Results = &nothing.Results;

        Control::HyperlinkPreview preview;
        preview.IntegrationId(hstring{ plugin.Id });
        preview.IntegrationName(hstring{ plugin.Name });
        preview.IntegrationIcon(hstring{ plugin.Icon });
        preview.SourceText(text);
        preview.LinkService(hstring{ plugin.Id });
        preview.Fields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());
        preview.AllFields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());
        preview.Tabs(winrt::single_threaded_vector<Control::HyperlinkPreviewTab>());
        preview.Actions(winrt::single_threaded_vector<Control::HyperlinkPreviewAction>());
        if (found->Matcher && !found->Matcher->LinkTemplate.empty())
        {
            preview.ResolvedUri(hstring{ Expand(found->Matcher->LinkTemplate, context, Escape::None) });
        }
        else if (source.starts_with(L"https://") || source.starts_with(L"http://"))
        {
            preview.ResolvedUri(text);
        }
        const auto kind = KindOf(plugin, context);
        // "repo#138" can be an issue or a pull request, and only the answer tells.
        if (kind && (!kind->When.empty() || plugin.LinkKinds.size() == 1 || !ValueOf(found->Groups, L"isissue").empty()))
        {
            preview.LinkKind(hstring{ kind->Key });
        }
        preview.CardKind(kind && kind->Card == L"message" ? Control::HyperlinkCardKind::Message : Control::HyperlinkCardKind::Item);
        Facts::Source link;
        link.group = [&](const std::wstring_view key) { return ValueOf(found->Groups, key); };
        ShowFacts(Facts::FromLink(plugin.Id, link), preview);
        if (!preview.Number().empty())
        {
            preview.NumberUri(preview.ResolvedUri());
        }
        return preview;
    }
    catch (...)
    {
        LOG_CAUGHT_EXCEPTION();
        return nullptr;
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetPreviewAsync(hstring text, hstring integrationHint)
    {
        return _previewAsync(std::move(text), std::move(integrationHint), false, false);
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetFirstPreviewAsync(hstring text, hstring integrationHint)
    {
        return _previewAsync(std::move(text), std::move(integrationHint), false, true);
    }

    // The same fetch, with whatever is cached thrown away first -- what to call
    // once an action has changed the thing the card is describing.
    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::RefreshAsync(hstring text, hstring integrationHint)
    {
        return _previewAsync(std::move(text), std::move(integrationHint), true, false);
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::_previewAsync(hstring text, hstring integrationHint, bool bypassCache, bool first)
    {
        auto strongThis = get_strong();

        // Resolved here, on the caller's thread, and then copied out: the
        // snapshot may be replaced by a settings reload while this request is
        // in flight, and the plugin this fetch belongs to must not change
        // underneath it.
        std::shared_ptr<HyperlinkPreviewSnapshot::Plugin> plugin;
        TemplateValueMap groups;
        std::wstring source;
        std::wstring cacheKey;
        Control::HyperlinkPreview cached{ nullptr };

        try
        {
            source = std::wstring{ text };
            if (auto found = FindMatch(strongThis->_currentSnapshot(), source, std::wstring{ integrationHint }, false);
                found && found->Owner->Configured && !found->Owner->Steps.empty())
            {
                plugin = found->Owner;
                groups = std::move(found->Groups);
                cacheKey = plugin->Id + L"|" + source;
                if (bypassCache)
                {
                    strongThis->_cacheErase(cacheKey);
                }
                else
                {
                    cached = strongThis->_cacheLookup(cacheKey);
                }
            }
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
        }

        if (!plugin)
        {
            co_return nullptr;
        }
        if (cached)
        {
            co_return cached;
        }

        const auto [flight, isNew] = strongThis->_join(cacheKey);
        if (isNew)
        {
            const auto cacheSeconds = std::max(1, plugin->CacheSeconds);
            strongThis->_fly(
                flight,
                [plugin, source, groups = std::move(groups)](HyperlinkPreviewPipeline& pipeline, const std::function<void(const Control::HyperlinkPreview&)>& early) {
                    return TryFetch(*plugin, source, groups, pipeline, early);
                },
                cacheSeconds,
                cacheKey);
        }
        co_await winrt::resume_on_signal(first ? flight->HasFirst.get() : flight->HasWhole.get());

        std::scoped_lock lock{ strongThis->_mutex };
        co_return flight->Whole ? flight->Whole : flight->First;
    }

    // One tab's content, asked for when the user opens that tab.
    //
    // The pipeline the card was built from is still in the cache, so nothing is
    // requested again unless the tab names a deferred step -- and then only that
    // step runs. An expired entry means the whole pipeline has to run, which is
    // the same work a hover would have done; its result is deliberately not
    // written back, because the preview beside it describes an older fetch.
    IAsyncOperation<Control::HyperlinkPreviewTab> HyperlinkPreviewService::GetTabAsync(hstring text, hstring integrationHint, hstring tabKey)
    {
        auto strongThis = get_strong();

        // Resolved and copied on the caller's thread, for the same reason
        // _previewAsync does it: a settings reload must not pull the plugin out
        // from under a request that is already running.
        std::shared_ptr<HyperlinkPreviewSnapshot::Plugin> plugin;
        TemplateValueMap groups;
        std::wstring source;
        std::wstring cacheKey;
        std::wstring wanted{ tabKey };
        std::shared_ptr<HyperlinkPreviewPipeline> cached;
        std::shared_ptr<Flight> flight;

        try
        {
            source = std::wstring{ text };
            if (auto found = FindMatch(strongThis->_currentSnapshot(), source, std::wstring{ integrationHint }, false);
                found && found->Owner->Configured && !found->Owner->Steps.empty())
            {
                plugin = found->Owner;
                groups = std::move(found->Groups);
                cacheKey = plugin->Id + L"|" + source;
                cached = strongThis->_cachedPipeline(cacheKey);
                if (!cached)
                {
                    std::scoped_lock lock{ strongThis->_mutex };
                    if (const auto running = strongThis->_flights.find(cacheKey); running != strongThis->_flights.end())
                    {
                        flight = running->second;
                    }
                }
            }
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
        }

        if (!plugin || wanted.empty())
        {
            co_return nullptr;
        }

        const HyperlinkPreviewSnapshot::Tab* tab{ nullptr };
        for (const auto& candidate : plugin->Tabs)
        {
            if (candidate.Key == wanted)
            {
                tab = &candidate;
                break;
            }
        }
        if (!tab)
        {
            co_return nullptr;
        }

        co_await winrt::resume_background();
        if (flight)
        {
            // The card shows its first answer. The rest is on its way, and what this tab
            // needs may be in it.
            co_await winrt::resume_on_signal(flight->HasWhole.get());
            std::scoped_lock lock{ strongThis->_mutex };
            cached = flight->Pipeline;
        }

        // Same rule as a preview: nothing here may throw. Null means that there was
        // no answer, and the surface says that; an answer with nothing in it is an
        // empty tab.
        Control::HyperlinkPreviewTab row{ nullptr };
        auto failed = true;
        try
        {
            // `plugin` and therefore `tab` live in the coroutine frame, and a
            // published snapshot is never mutated, so the pointer stays good.
            HyperlinkPreviewPipeline pipeline;
            if (cached)
            {
                // Copying shares the parsed JSON rather than reparsing it: the
                // map holds refcounted IJsonValues.
                pipeline = *cached;
            }
            else
            {
                RunFetch(*plugin, source, groups, pipeline);
            }

            if (!tab->StepId.empty())
            {
                ExpandContext context;
                context.Groups = &groups;
                context.Settings = &plugin->Settings;
                context.Credentials = &plugin->Credentials;
                context.Results = &pipeline.Results;

                WWH::HttpClient plainClient{ nullptr };
                WWH::HttpClient lenientClient{ nullptr };
                RunPipeline(*plugin, context, pipeline, plainClient, lenientClient, tab->StepId, true);
            }

            const ResultReader reader{ &pipeline };
            row = BuildTab(*tab, reader, true, CommentFinisher(*plugin, groups, reader));

            const auto value = reader.Json(tab->Path);
            const auto stepRan = tab->StepId.empty() || pipeline.Results.contains(tab->StepId);
            failed = Facts::TabFailed(tab->Path, tab->StepId, tab->IsList, stepRan, value && value.ValueType() == JsonValueType::Array, !pipeline.Error.empty(), pipeline.FailedSteps);
        }
        CATCH_LOG();

        if (!row && failed)
        {
            co_return nullptr;
        }
        if (!row)
        {
            // Not the same thing as a failure: an issue really can have no
            // comments. The name stays on the strip and the tab is simply
            // empty, which is what Pending being cleared says.
            row = Control::HyperlinkPreviewTab{};
            row.Key(hstring{ wanted });
            row.Label(hstring{ tab->Label });
            row.Kind(tab->IsList ? Control::HyperlinkPreviewTabKind::Comments : Control::HyperlinkPreviewTabKind::Body);
        }

        co_return row;
    }

    IAsyncOperation<Control::HyperlinkActionResult> HyperlinkPreviewService::InvokeActionAsync(hstring text,
                                                                                              hstring integrationHint,
                                                                                              hstring actionKey,
                                                                                              hstring choiceId,
                                                                                              IMap<hstring, hstring> fieldValues)
    {
        auto strongThis = get_strong();

        // Same discipline as a preview: everything is resolved and copied on
        // the caller's thread, so a settings reload mid-flight cannot pull the
        // plugin (or the action) out from under the request.
        std::shared_ptr<HyperlinkPreviewSnapshot::Plugin> plugin;
        const HyperlinkPreviewSnapshot::Action* action{ nullptr };
        TemplateValueMap groups;
        TemplateValueMap values;
        std::wstring cacheKey;
        std::wstring failure;

        // Not a manifest action: the owner picked for a bare repo#number. It is
        // remembered at once, so the refresh the card runs next resolves with
        // it, and persisted so it outlives the session.
        if (std::wstring_view{ actionKey } == GitHubOwnerActionKey)
        {
            Control::HyperlinkActionResult result{};
            try
            {
                const std::wstring owner{ choiceId };
                const auto found = FindMatch(strongThis->_currentSnapshot(), std::wstring{ text }, std::wstring{ integrationHint }, false);
                const auto repoIt = found ? found->Groups.find(L"repo") : TemplateValueMap::const_iterator{};
                if (!found || repoIt == found->Groups.end() || !::Microsoft::Terminal::ValidGitHubOwner(owner))
                {
                    result.Error(L"That reference can no longer be resolved.");
                    co_return result;
                }
                const auto repo = repoIt->second;
                std::wstring stored;
                if (const auto it = found->Owner->Settings.find(L"repoOwners"); it != found->Owner->Settings.end())
                {
                    stored = it->second;
                }
                {
                    auto& state = OwnerState();
                    std::scoped_lock lock{ state.Mutex };
                    state.Picks[LowerName(repo)] = owner;
                    // Picks made since the last reload are not in `stored` yet.
                    for (const auto& [name, pick] : state.Picks)
                    {
                        stored = ::Microsoft::Terminal::WithGitHubRepoOwner(stored, name, pick);
                    }
                }
                // Again with the name as written, since Picks is keyed lower-case.
                stored = ::Microsoft::Terminal::WithGitHubRepoOwner(stored, repo, owner);
                strongThis->_cacheErase(found->Owner->Id + L"|" + std::wstring{ text });
                if (strongThis->PersistIntegrationSetting)
                {
                    strongThis->PersistIntegrationSetting(winrt::hstring{ found->Owner->Id }, L"repoOwners", winrt::hstring{ stored });
                }
                result.Ok(true);
            }
            catch (...)
            {
                LOG_CAUGHT_EXCEPTION();
                result.Error(L"The owner could not be remembered.");
            }
            co_return result;
        }

        try
        {
            const std::wstring source{ text };
            const std::wstring key{ actionKey };
            if (auto found = FindMatch(strongThis->_currentSnapshot(), source, std::wstring{ integrationHint }, false);
                found && found->Owner->Configured)
            {
                for (const auto& candidate : found->Owner->Actions)
                {
                    if (candidate.Key == key)
                    {
                        action = &candidate;
                        break;
                    }
                }
                if (action)
                {
                    plugin = found->Owner;
                    groups = std::move(found->Groups);
                    cacheKey = plugin->Id + L"|" + source;
                }
            }

            if (!action)
            {
                failure = L"That action is no longer available.";
            }
            else if (fieldValues)
            {
                for (const auto& pair : fieldValues)
                {
                    values[std::wstring{ pair.Key() }] = std::wstring{ pair.Value() };
                }
            }
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            failure = L"That action could not be started.";
        }

        if (!plugin || !action)
        {
            Control::HyperlinkActionResult refused{};
            refused.Error(hstring{ failure.empty() ? std::wstring{ L"That action is no longer available." } : failure });
            co_return refused;
        }

        // `plugin` and `action` both live in the coroutine frame across the
        // suspension below, and a published snapshot is never mutated, so the
        // pointer into the plugin's Actions vector stays good even if a
        // settings reload replaces the snapshot while the request is in flight.
        const std::wstring choice{ choiceId };

        co_await winrt::resume_background();

        Control::HyperlinkActionResult result{ nullptr };
        try
        {
            result = RunAction(*plugin, *action, groups, choice, values);
        }
        catch (const winrt::hresult_error& e)
        {
            result = Control::HyperlinkActionResult{};
            result.Error(hstring{ fmt::format(L"{}: {}", plugin->Name, std::wstring{ e.message() }) });
        }
        catch (...)
        {
            result = Control::HyperlinkActionResult{};
            result.Error(hstring{ fmt::format(L"{}: the action could not be run", plugin->Name) });
        }

        // Whatever the card is showing described the state before the action.
        // Even a failed one may have got far enough to change something, so the
        // entry goes either way and the next read repopulates it.
        strongThis->_cacheErase(cacheKey);

        co_return result;
    }
}
