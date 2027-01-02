// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Where the pages of programs written for orzma lie over the output. Kept apart from the
// placements of inc/RichPlacement.h, as the two protocols have ids and limits of their own,
// and other rules: erasing doesn't remove one of these. See doc/inline-pages.md.

#pragma once

#include "OrzmaProtocol.h"
#include "RichPlacement.h"

namespace Microsoft::Terminal::Orzma
{
    inline constexpr size_t MaxPlacements = 12;
    // A mount comes over the socket, and the switch to the other screen through the console.
    // So the first may overtake the second. One that is this old belongs where it is, in milliseconds.
    inline constexpr uint64_t MaxOvertaking = 1000;

    // What a page belongs to.
    struct Source
    {
        std::shared_ptr<const Registration> registration;
        std::wstring instance;
        std::weak_ptr<Program> program;
        // The file that runs, which is who asks.
        std::wstring path;

        template<typename T>
        void Tell(T&& tell) const
        {
            if (const auto to = program.lock())
            {
                tell(*to);
            }
        }
    };

    class Mounts
    {
    public:
        using Content = RichPlacement::Content;

        bool Empty() const noexcept
        {
            return _all.empty();
        }

        // Moves one that is there already, and its page stays as it is. `now` is in milliseconds.
        void Mount(std::shared_ptr<const Content> content, const Place& place, RichPlacement::Grid& grid, const uint64_t now)
        {
            _sweep();
            if (!content || !content->program || place.row >= grid.Rows() || place.column >= grid.Columns())
            {
                return;
            }
            auto it = std::ranges::find(_all, content->id, [](const auto& mount) { return mount.content->id; });
            if (it == _all.end())
            {
                if (_all.size() >= MaxPlacements)
                {
                    return;
                }
                // Apart from the numbers of the other placements, and above them.
                _all.push_back({ .serial = First | ++_counter, .content = std::move(content) });
                it = _all.end() - 1;
            }
            it->order = First | ++_counter;
            it->place = place;
            it->time = now;
            it->alternate = grid.IsAlternate();
            _letGo(*it);
            // That screen has no lines that scroll away, and a program may erase and redraw it.
            it->anchor = it->alternate ? nullptr : grid.Attach(place.row, place.column);
        }

        void Unmount(const std::vector<std::wstring>& instances)
        {
            _erase([&](const auto& mount) { return std::ranges::find(instances, mount.content->id) != instances.end(); });
        }

        void EnterAlternate(const uint64_t now)
        {
            _erase([](const auto& mount) { return mount.alternate; });
            for (auto& mount : _all)
            {
                if (now - mount.time < MaxOvertaking)
                {
                    mount.alternate = true;
                    _letGo(mount);
                    mount.anchor.reset();
                }
            }
        }

        void LeaveAlternate()
        {
            _erase([](const auto& mount) { return mount.alternate; });
        }

        void Reset()
        {
            _erase([](const auto&) { return true; });
        }

        // Adds them to `all`. `scrolled` is how many rows the person has scrolled up.
        void Visible(const RichPlacement::Grid& grid, const int scrolled, std::vector<RichPlacement::Shown>& all)
        {
            _sweep();
            if (_all.empty())
            {
                return;
            }
            std::map<const PageAnchor*, int> rows;
            if (!grid.IsAlternate())
            {
                grid.EachAnchor(-scrolled - MaxRows, grid.Rows() - 1 - scrolled, [&](const PageAnchor* anchor, const int row) { rows.emplace(anchor, row + scrolled); });
            }
            for (const auto& mount : _all)
            {
                auto& shown = all.emplace_back(RichPlacement::Shown{
                    .serial = mount.serial,
                    .order = mount.order,
                    .rows = mount.place.rows,
                    .columns = mount.place.columns,
                    .away = mount.alternate != grid.IsAlternate(),
                    .content = mount.content,
                });
                if (shown.away)
                {
                    continue;
                }
                shown.top = mount.place.row;
                shown.left = mount.place.column;
                if (!mount.alternate)
                {
                    const auto anchor = mount.anchor.lock();
                    const auto row = rows.find(anchor.get());
                    if (row == rows.end())
                    {
                        continue;
                    }
                    shown.top = row->second;
                    shown.left = anchor->column;
                }
                const auto first = std::max(shown.top, 0);
                const auto last = std::min(shown.top + shown.rows, grid.Rows());
                const auto right = std::min(shown.left + shown.columns, grid.Columns());
                if (last > first && right > shown.left)
                {
                    shown.part = RichPlacement::Window{ first - shown.top, 0, last - first, right - shown.left };
                    // In orzma a page lies below the text, and a background hides it. So a program
                    // draws its help over its page. Here the whole page makes room for that.
                    shown.covered = mount.alternate && grid.IsColored(first, shown.left, last - first, right - shown.left);
                }
            }
        }

    private:
        static constexpr uint64_t First = 1ull << 63;

        struct Entry
        {
            uint64_t serial = 0;
            uint64_t order = 0;
            uint64_t time = 0;
            std::shared_ptr<const Content> content;
            Place place;
            bool alternate = false;
            std::weak_ptr<PageAnchor> anchor;
        };

        std::vector<Entry> _all;
        uint64_t _counter = 0;

        static void _letGo(const Entry& mount)
        {
            if (const auto anchor = mount.anchor.lock())
            {
                anchor->used = false;
            }
        }

        template<typename T>
        void _erase(T&& predicate)
        {
            std::erase_if(_all, [&](const auto& mount) {
                const auto gone = predicate(mount);
                if (gone)
                {
                    _letGo(mount);
                }
                return gone;
            });
        }

        // One goes with the line that it starts on.
        void _sweep()
        {
            std::erase_if(_all, [](const auto& mount) { return !mount.alternate && mount.anchor.expired(); });
        }
    };
}
