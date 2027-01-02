// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace Microsoft::Console::Render::Atlas
{
    // A graphics driver that starts anew takes our device away, and a new one is all it takes.
    // A shader that keeps the graphics card busy for too long loses each new device as well, and
    // every time the whole desktop stands still for seconds. So after a few of them in a short
    // time those shaders are left out, in every pane that has them.
    //
    // Whether a shader was the reason is not known, only that it had drawn.
    class DeviceLosses
    {
    public:
        // A device is lost that was made at the time `made`. `shaders` stands for the custom
        // shaders that have drawn with it, and is 0 if there are none.
        void Lost(const size_t shaders, const uint64_t made, const uint64_t now) noexcept
        try
        {
            if (shaders == 0)
            {
                return;
            }
            const std::lock_guard lock{ _mutex };
            auto& record = _records[shaders];
            // All panes lose their devices at the same time, and notice it one after the other.
            // And Windows gives a shader two seconds, so what comes sooner is the driver's doing.
            if (record.count && (made <= record.last || now - record.last < SameLoss))
            {
                return;
            }
            if (record.count == 0 || now - record.first > Window)
            {
                record.first = now;
                record.count = 0;
            }
            record.last = now;
            record.leaveOut = ++record.count >= Most || record.leaveOut;
        }
        catch (...)
        {
            // No memory for it. It's about to be lost again.
        }

        bool LeaveOut(const size_t shaders) const
        {
            const std::lock_guard lock{ _mutex };
            const auto it = _records.find(shaders);
            return it != _records.end() && it->second.leaveOut;
        }

        // Somebody wants to see them again.
        void Forget()
        {
            const std::lock_guard lock{ _mutex };
            _records.clear();
        }

        static constexpr uint64_t Window = 60'000;
        static constexpr uint64_t SameLoss = 1'000;
        static constexpr int Most = 3;

    private:
        struct Record
        {
            uint64_t first = 0;
            uint64_t last = 0;
            int count = 0;
            bool leaveOut = false;
        };

        mutable std::mutex _mutex;
        std::unordered_map<size_t, Record> _records;
    };

    // Of all panes together.
    inline DeviceLosses shaderLosses;
}
