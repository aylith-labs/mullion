// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Live pages and files over the output. What the messages mean is in inc/RichPlacement.h;
// this is the grid that they lie over. Everything in here needs the lock.

#include "pch.h"
#include "Terminal.hpp"

using namespace Microsoft::Terminal::Core;
using namespace Microsoft::Console::VirtualTerminal;
namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;

class Terminal::PlacementGrid final : public RichPlacement::Grid
{
public:
    explicit PlacementGrid(const Terminal& terminal) :
        _terminal{ terminal },
        _buffer{ terminal._activeBuffer() },
        _top{ terminal._GetMutableViewport().Top() }
    {
    }

    int Rows() const override
    {
        return _terminal._GetMutableViewport().Height();
    }

    int Columns() const override
    {
        return _terminal._GetMutableViewport().Width();
    }

    std::pair<int, int> Cursor() const override
    {
        const auto position = _buffer.GetCursor().GetPosition();
        return { position.y - _top, position.x };
    }

    bool IsAlternate() const override
    {
        return _terminal._inAltBuffer();
    }

    bool IsBlank(const int row, const int column, const int rows, const int columns) const override
    {
        for (auto y = row; y < row + rows; y++)
        {
            if (const auto text = _row(y); text && text->GetText(column, column + columns).find_first_not_of(L' ') != std::wstring_view::npos)
            {
                return false;
            }
        }
        return true;
    }

    bool IsColored(const int row, const int column, const int rows, const int columns) const override
    {
        for (auto y = row; y < row + rows; y++)
        {
            const auto text = _row(y);
            if (!text)
            {
                continue;
            }
            auto start = 0;
            for (const auto& run : text->Attributes().runs())
            {
                const auto end = start + run.length;
                if (end > column && start < column + columns && (!run.value.BackgroundIsDefault() || run.value.IsReverseVideo()))
                {
                    return true;
                }
                start = end;
            }
        }
        return false;
    }

    std::shared_ptr<PageAnchor> Attach(const int row, const int column) override
    {
        auto& anchors = _buffer.GetMutableRowByOffset(_top + row).GetMutablePageAnchors();
        if (!anchors)
        {
            anchors = std::make_unique<PageAnchors::element_type>();
        }
        std::erase_if(*anchors, [](const auto& anchor) { return !anchor->used; });
        return anchors->emplace_back(std::make_shared<PageAnchor>(column));
    }

    void EachAnchor(const int first, const int last, const std::function<void(const PageAnchor*, int)>& each) const override
    {
        for (auto y = std::max(first, -_top); y <= last; y++)
        {
            const auto row = _row(y);
            if (!row)
            {
                break;
            }
            if (const auto& anchors = row->GetPageAnchors())
            {
                for (const auto& anchor : *anchors)
                {
                    each(anchor.get(), y);
                }
            }
        }
    }

private:
    const Terminal& _terminal;
    TextBuffer& _buffer;
    int _top;

    const ROW* _row(const int y) const
    {
        const auto row = _top + y;
        return row >= 0 && row < _buffer.TotalRowCount() ? &_buffer.GetRowByOffset(row) : nullptr;
    }
};

RichPlacement::Host& Terminal::Placements() noexcept
{
    _assertLocked();
    return _placements;
}

std::vector<RichPlacement::Shown> Terminal::VisiblePlacements()
{
    _assertLocked();
    if (!HasPlacements())
    {
        return {};
    }
    const PlacementGrid grid{ *this };
    const auto scrolled = _GetMutableViewport().Top() - _VisibleStartIndex();
    auto all = _placements.Visible(grid, scrolled);
    _mounts.Visible(grid, scrolled, all);
    return all;
}

bool Terminal::HasPlacements() const noexcept
{
    return !_placements.Empty() || !_mounts.Empty();
}

void Terminal::MountPage(std::shared_ptr<const RichPlacement::Content> content, const ::Microsoft::Terminal::Orzma::Place& place)
{
    _assertLocked();
    PlacementGrid grid{ *this };
    _mounts.Mount(std::move(content), place, grid, GetTickCount64());
    _activeBuffer().NotifyPaintFrame();
}

void Terminal::UnmountPages(const std::vector<std::wstring>& instances)
{
    _assertLocked();
    _mounts.Unmount(instances);
    _activeBuffer().NotifyPaintFrame();
}

void Terminal::RemoveAllPlacements()
{
    _assertLocked();
    _placements.Reset();
    _mounts.Reset();
    _activeBuffer().NotifyPaintFrame();
}

void Terminal::SetPlacementTypesCallback(std::function<std::vector<std::wstring>()> pfn) noexcept
{
    _pfnPlacementTypes = std::move(pfn);
}

std::wstring Terminal::ThisMachine()
{
    std::wstring name(MAX_COMPUTERNAME_LENGTH + 1, L'\0');
    auto size = gsl::narrow_cast<DWORD>(name.size());
    if (!GetComputerNameExW(ComputerNameDnsHostname, name.data(), &size) && GetLastError() == ERROR_MORE_DATA)
    {
        name.resize(size);
        LOG_IF_WIN32_BOOL_FALSE(GetComputerNameExW(ComputerNameDnsHostname, name.data(), &size));
    }
    name.resize(size);
    return RichPlacement::details::lower(name);
}

void Terminal::ReceivePlacement(const std::wstring_view message)
{
    _assertLocked();

    if (const auto types = std::exchange(_pfnPlacementTypes, nullptr))
    {
        _placements.settings.types = types();
        _placements.settings.self = ThisMachine();
    }

    // In milliseconds, and without the time that the computer slept.
    ULONGLONG now = 0;
    QueryUnbiasedInterruptTime(&now);

    PlacementGrid grid{ *this };
    ReturnResponse(_placements.Receive(message, grid, now / 10'000));
    _activeBuffer().NotifyPaintFrame();
}

void Terminal::ErasePlacements(const std::optional<DispatchTypes::EraseType> type)
{
    if (type)
    {
        _placements.Erasing(static_cast<int>(*type), PlacementGrid{ *this });
        _activeBuffer().NotifyPaintFrame();
    }
    else
    {
        RemoveAllPlacements();
    }
}
