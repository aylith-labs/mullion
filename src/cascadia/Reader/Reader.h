// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The readers of this part of Mullion: each DLL that includes this has its own, and they
// exist only while there is something to read. See ReaderProtocol.h.

#pragma once

#include "ReaderClient.h"

namespace Mullion::Reader
{
    inline Client& Shared()
    {
        // Never destroyed: something may still be read when the process ends, and the
        // readers end with it.
        static auto& client = *[]() {
            const auto folder = std::filesystem::path{ wil::GetModuleFileNameW<std::wstring>(wil::GetModuleInstanceHandle()) }.parent_path();
            auto made = std::make_unique<Client>(folder / L"mullion-reader.exe");
            made->report = [](const Job& job, const Answer& answer) {
                LOG_HR_MSG(E_FAIL, "mullion-reader: item %u %ls, %08x", static_cast<unsigned int>(job.op), ToString(answer.outcome).data(), answer.exitCode);
            };
            return made.release();
        }();
        return client;
    }
}
