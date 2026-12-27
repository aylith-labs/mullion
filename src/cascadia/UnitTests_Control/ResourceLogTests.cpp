// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/ResourceLog.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace RL = ::Microsoft::Terminal::ResourceLog;

namespace ControlUnitTests
{
    class ResourceLogTests
    {
        BEGIN_TEST_CLASS(ResourceLogTests)
        END_TEST_CLASS()

        TEST_METHOD(LineShape);
        TEST_METHOD(ReadsBackWhatItWrote);
        TEST_METHOD(RefusesATornLine);
        TEST_METHOD(KeepsQuietMinutesApart);
        TEST_METHOD(OneBusyMinuteDoesNotMoveTheMedian);
        TEST_METHOD(NothingToSummarize);

        static RL::Sample _sample(double cpuMs, uint64_t outputBytes)
        {
            RL::Sample sample;
            sample.timestamp = L"2026-12-27T17:00:00Z";
            sample.pid = 42;
            sample.seconds = 60;
            sample.cpuMs = cpuMs;
            sample.outputBytes = outputBytes;
            sample.threadMs[std::wstring{ RL::UIThread }] = cpuMs;
            return sample;
        }
    };

    void ResourceLogTests::LineShape()
    {
        auto sample{ _sample(600, 12) };
        sample.privateBytes = 1000;
        sample.workingSetBytes = 500;
        sample.handles = 7;
        sample.threads = 3;
        sample.threadMs[L"a\"b"] = 1.25;
        VERIFY_ARE_EQUAL(std::string{ R"x({"ts":"2026-12-27T17:00:00Z","pid":42,"seconds":60.0,"cpuMs":600.0,"outputBytes":12,)x"
                                      R"x("privateBytes":1000,"workingSetBytes":500,"handles":7,"threads":3,)x"
                                      R"x("threadMs":{"UI thread":600.0,"a\"b":1.2}})x"
                                      "\n" },
                         RL::FormatLine(sample));
    }

    void ResourceLogTests::ReadsBackWhatItWrote()
    {
        auto sample{ _sample(600, 5000) };
        sample.privateBytes = 429916160;
        RL::Sample read;
        VERIFY_IS_TRUE(RL::ParseLine(RL::FormatLine(sample), read));
        VERIFY_ARE_EQUAL(sample.timestamp, read.timestamp);
        VERIFY_ARE_EQUAL(sample.pid, read.pid);
        VERIFY_ARE_EQUAL(sample.privateBytes, read.privateBytes);
        VERIFY_ARE_EQUAL(sample.outputBytes, read.outputBytes);
        VERIFY_ARE_EQUAL(1.0, read.Percent());
        VERIFY_ARE_EQUAL(600.0, read.threadMs[std::wstring{ RL::UIThread }]);
        VERIFY_IS_FALSE(read.Quiet());
    }

    void ResourceLogTests::RefusesATornLine()
    {
        const auto line{ RL::FormatLine(_sample(600, 0)) };
        RL::Sample read;
        VERIFY_IS_FALSE(RL::ParseLine(std::string_view{ line }.substr(0, line.size() / 2), read));
        VERIFY_IS_FALSE(RL::ParseLine("{}", read));
    }

    void ResourceLogTests::KeepsQuietMinutesApart()
    {
        const auto summary{ RL::Summarize({ _sample(60, 0), _sample(120, 1023), _sample(6000, 1024) }) };
        VERIFY_ARE_EQUAL(size_t{ 2 }, summary.quiet.samples);
        VERIFY_ARE_EQUAL(size_t{ 1 }, summary.busy.samples);
        VERIFY_IS_LESS_THAN(std::abs(summary.quiet.medianPercent - 0.15), 1e-9);
        VERIFY_IS_LESS_THAN(std::abs(summary.busy.medianPercent - 10.0), 1e-9);
        VERIFY_IS_LESS_THAN(std::abs(summary.quiet.threadPercent.at(std::wstring{ RL::UIThread }) - 0.15), 1e-9);
    }

    void ResourceLogTests::OneBusyMinuteDoesNotMoveTheMedian()
    {
        const auto summary{ RL::Summarize({ _sample(60, 0), _sample(30000, 0), _sample(60, 0) }) };
        VERIFY_IS_LESS_THAN(std::abs(summary.quiet.medianPercent - 0.1), 1e-9);
    }

    void ResourceLogTests::NothingToSummarize()
    {
        const auto summary{ RL::Summarize(std::vector<RL::Sample>{}) };
        VERIFY_ARE_EQUAL(size_t{ 0 }, summary.quiet.samples);
        VERIFY_ARE_EQUAL(0.0, summary.quiet.medianPercent);
        VERIFY_IS_TRUE(summary.busy.threadPercent.empty());
    }
}
