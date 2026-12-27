// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// ResourceLog.h
//
// resources.jsonl: what this Terminal itself cost, one line a minute, so that
// "what is it doing when nothing is happening?" can be answered after the fact.
// It sits beside activity.jsonl and is governed by the same switch.
//
// The question needs two numbers, not one. A tab that prints (an agent's
// spinner, a build) makes the Terminal draw, and that cost hides the idle one.
// So every line says how much the tabs printed in that minute, and the summary
// keeps the quiet minutes apart from the rest.
//
// The writer is WindowsTerminal's ResourceSampler; the reader is the Activity
// page. Header-only, like ActivityLogReader.h and for the same reason: pure
// functions over their arguments, so a copy per module shares nothing.

#pragma once

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <ActivityLog.h>
#include <ActivityLogFormat.h>
#include <til/io.h>
#include <til/u8u16convert.h>
#include <winrt/Windows.Data.Json.h>

namespace Microsoft::Terminal::ResourceLog
{
    inline constexpr std::wstring_view Filename{ L"resources.jsonl" };
    inline constexpr std::wstring_view RotatedFilename{ L"resources.1.jsonl" };
    // About four days of minutes per file, and one older file is kept.
    inline constexpr uint64_t MaxFileBytes{ 2 * 1024 * 1024 };

    // A minute in which every tab together printed less than this is quiet. Not
    // zero: a prompt with a clock in it is still an idle terminal.
    inline constexpr uint64_t QuietOutputBytes{ 1024 };

    // The names the sampler gives threads that have none of their own.
    inline constexpr std::wstring_view UIThread{ L"UI thread" };
    inline constexpr std::wstring_view EndedThreads{ L"ended threads" };

    struct Sample
    {
        std::wstring timestamp;
        uint32_t pid{ 0 };
        // How long this line covers, not counting time the PC was asleep.
        double seconds{ 0 };
        double cpuMs{ 0 };
        // What the programs in every tab printed in that time.
        uint64_t outputBytes{ 0 };
        uint64_t privateBytes{ 0 };
        uint64_t workingSetBytes{ 0 };
        uint32_t handles{ 0 };
        uint32_t threads{ 0 };
        // CPU milliseconds by thread name. Threads that share a name are added up.
        std::map<std::wstring, double> threadMs;

        bool Quiet() const noexcept { return outputBytes < QuietOutputBytes; }
        // 100 is one core kept busy for the whole time.
        double Percent() const noexcept { return seconds > 0 ? cpuMs / (seconds * 10.0) : 0.0; }
    };

    inline std::string FormatLine(const Sample& sample)
    {
        std::string line;
        line += "{\"ts\":\"";
        ActivityLog::format::AppendEscaped(line, til::u16u8(sample.timestamp));
        line += fmt::format("\",\"pid\":{},\"seconds\":{:.1f},\"cpuMs\":{:.1f},\"outputBytes\":{},\"privateBytes\":{},\"workingSetBytes\":{},\"handles\":{},\"threads\":{},\"threadMs\":{{",
                            sample.pid,
                            sample.seconds,
                            sample.cpuMs,
                            sample.outputBytes,
                            sample.privateBytes,
                            sample.workingSetBytes,
                            sample.handles,
                            sample.threads);
        auto first = true;
        for (const auto& [name, ms] : sample.threadMs)
        {
            line += first ? "\"" : ",\"";
            first = false;
            ActivityLog::format::AppendEscaped(line, til::u16u8(name));
            line += fmt::format("\":{:.1f}", ms);
        }
        line += "}}\n";
        return line;
    }

    // False for anything that is not a whole sample, such as the torn last line
    // of a process that died while writing it.
    inline bool ParseLine(std::string_view line, Sample& out)
    try
    {
        winrt::Windows::Data::Json::JsonObject obj{ nullptr };
        if (!winrt::Windows::Data::Json::JsonObject::TryParse(winrt::hstring{ til::u8u16(line) }, obj) || !obj)
        {
            return false;
        }

        out = {};
        out.timestamp = obj.GetNamedString(L"ts", L"");
        out.pid = static_cast<uint32_t>(obj.GetNamedNumber(L"pid", 0));
        out.seconds = obj.GetNamedNumber(L"seconds", 0);
        out.cpuMs = obj.GetNamedNumber(L"cpuMs", 0);
        out.outputBytes = static_cast<uint64_t>(obj.GetNamedNumber(L"outputBytes", 0));
        out.privateBytes = static_cast<uint64_t>(obj.GetNamedNumber(L"privateBytes", 0));
        out.workingSetBytes = static_cast<uint64_t>(obj.GetNamedNumber(L"workingSetBytes", 0));
        out.handles = static_cast<uint32_t>(obj.GetNamedNumber(L"handles", 0));
        out.threads = static_cast<uint32_t>(obj.GetNamedNumber(L"threads", 0));
        if (const auto threads{ obj.GetNamedObject(L"threadMs", nullptr) })
        {
            for (const auto& pair : threads)
            {
                out.threadMs[std::wstring{ pair.Key() }] = pair.Value().GetNumber();
            }
        }
        return out.seconds > 0;
    }
    catch (...)
    {
        return false;
    }

    // The quiet minutes, or the ones in which a tab printed.
    struct Usage
    {
        size_t samples{ 0 };
        // The median, so one busy minute (settings opening, a window moving)
        // does not decide what "idle" is.
        double medianPercent{ 0 };
        // Average percent of one core, by thread name.
        std::map<std::wstring, double> threadPercent;
    };

    struct Summary
    {
        Usage quiet;
        Usage busy;
    };

    inline Usage Summarize(const std::vector<Sample>& samples, bool quiet)
    {
        Usage usage;
        std::vector<double> percents;
        double seconds{ 0 };
        for (const auto& sample : samples)
        {
            if (sample.Quiet() != quiet || sample.seconds <= 0)
            {
                continue;
            }
            percents.push_back(sample.Percent());
            seconds += sample.seconds;
            for (const auto& [name, ms] : sample.threadMs)
            {
                usage.threadPercent[name] += ms;
            }
        }

        usage.samples = percents.size();
        if (percents.empty())
        {
            return usage;
        }

        std::sort(percents.begin(), percents.end());
        const auto middle{ percents.size() / 2 };
        usage.medianPercent = percents.size() % 2 ? percents[middle] : (percents[middle - 1] + percents[middle]) / 2;
        for (auto& [name, value] : usage.threadPercent)
        {
            value /= seconds * 10.0;
        }
        return usage;
    }

    inline Summary Summarize(const std::vector<Sample>& samples)
    {
        return { Summarize(samples, true), Summarize(samples, false) };
    }

    inline std::filesystem::path Path(std::wstring_view filename = Filename) noexcept
    try
    {
        auto path{ ActivityLog::Path() };
        if (!path.empty())
        {
            path.replace_filename(filename);
        }
        return path;
    }
    catch (...)
    {
        return {};
    }

    // Oldest first. An unreadable file reads as an empty one.
    inline std::vector<Sample> ReadAll() noexcept
    try
    {
        std::vector<Sample> samples;
        for (const auto filename : { RotatedFilename, Filename })
        {
            const auto path{ Path(filename) };
            if (path.empty())
            {
                continue;
            }
            const auto contents{ til::io::read_file_as_utf8_string_if_exists(path) };
            for (size_t pos = 0; pos < contents.size();)
            {
                auto end{ contents.find('\n', pos) };
                if (end == std::string::npos)
                {
                    end = contents.size();
                }
                Sample sample;
                if (end > pos && ParseLine(std::string_view{ contents }.substr(pos, end - pos), sample))
                {
                    samples.push_back(std::move(sample));
                }
                pos = end + 1;
            }
        }
        return samples;
    }
    catch (...)
    {
        return {};
    }
}
