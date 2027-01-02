// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "precomp.h"

#include "ITermImages.hpp"
#include "KittyGraphics.hpp"
#include "SixelParser.hpp"
#include "../../types/inc/utils.hpp"

using namespace Microsoft::Console::VirtualTerminal;

namespace
{
    constexpr std::wstring_view File{ L"File=" };
    constexpr std::wstring_view MultipartFile{ L"MultipartFile=" };
    constexpr std::wstring_view FilePart{ L"FilePart=" };
    constexpr std::wstring_view FileEnd{ L"FileEnd" };
    constexpr std::wstring_view ReportCellSize{ L"ReportCellSize" };
    constexpr std::wstring_view Capabilities{ L"Capabilities" };

    // As in https://iterm2.com/feature-reporting: 24 bit color in both forms, mouse,
    // cursor styles, left and right margins, Unicode, setting the title, bracketed
    // paste, focus, strikethrough, overline, synchronized output, links, Sixel, the
    // files in here, and progress.
    constexpr std::wstring_view Features{ L"T3MSc7LrUTs2BFGsGoSyHSxFiP" };

    constexpr double MaxCells = 1000;
}

ITermImages::Length ITermImages::Length::Parse(std::wstring_view text) noexcept
{
    double value = 0;
    size_t digits = 0;
    for (; digits < text.size() && til::at(text, digits) >= L'0' && til::at(text, digits) <= L'9'; digits++)
    {
        value = std::min(value * 10 + (til::at(text, digits) - L'0'), 1e6);
    }
    if (digits == 0 || value == 0)
    {
        return {};
    }
    text.remove_prefix(digits);
    if (text.empty())
    {
        return { Unit::Cells, value };
    }
    if (text == L"px")
    {
        return { Unit::Pixels, value };
    }
    if (text == L"%")
    {
        return { Unit::Percent, value };
    }
    return {};
}

double ITermImages::Length::ToPixels(const til::CoordType cell, const til::CoordType page) const noexcept
{
    switch (unit)
    {
    case Unit::Cells:
        return value * cell;
    case Unit::Pixels:
        return value;
    case Unit::Percent:
        return value * page * cell / 100;
    default:
        return 0;
    }
}

ITermImages::Options ITermImages::Options::Parse(const std::wstring_view text)
{
    Options options;
    for (const auto argument : Microsoft::Console::Utils::SplitString(text, L';'))
    {
        const auto separator = argument.find(L'=');
        if (separator == std::wstring_view::npos)
        {
            continue;
        }
        const auto key = argument.substr(0, separator);
        const auto value = argument.substr(separator + 1);
        if (key == L"inline")
        {
            options.shown = value == L"1";
        }
        else if (key == L"width")
        {
            options.width = Length::Parse(value);
        }
        else if (key == L"height")
        {
            options.height = Length::Parse(value);
        }
        else if (key == L"preserveAspectRatio")
        {
            options.keepAspectRatio = value != L"0";
        }
        // Not in the protocol's description, but several terminals know it.
        else if (key == L"doNotMoveCursor")
        {
            options.moveCursor = value != L"1";
        }
    }
    return options;
}

// Method Description:
// - Works out how large to draw an image, and where in its cells.
// Arguments:
// - image: the size of the image in pixels
// - cell: the size of a cell in the same pixels
// - page: the size of the page in cells
// - column: where the image starts. It is made smaller if it doesn't fit from there on.
// - cells: receives how many cells the image takes up
GraphicsGeometry ITermImages::Fit(const Options& options, const til::size image, const til::size cell, const til::size page, const til::CoordType column, til::size& cells) noexcept
{
    const double imageWidth = std::max(1, image.width);
    const double imageHeight = std::max(1, image.height);
    auto boxWidth = options.width.ToPixels(cell.width, page.width);
    auto boxHeight = options.height.ToPixels(cell.height, page.height);

    if (boxWidth <= 0 && boxHeight <= 0)
    {
        boxWidth = imageWidth;
        boxHeight = imageHeight;
    }
    else if (boxWidth <= 0)
    {
        boxWidth = options.keepAspectRatio ? boxHeight * imageWidth / imageHeight : imageWidth;
    }
    else if (boxHeight <= 0)
    {
        boxHeight = options.keepAspectRatio ? boxWidth * imageHeight / imageWidth : imageHeight;
    }

    // What doesn't fit is scaled down, so that nothing of it is cut off.
    const auto maxWidth = static_cast<double>(std::max(1, page.width - column)) * cell.width;
    const auto maxHeight = MaxCells * cell.height;
    if (options.keepAspectRatio)
    {
        const auto shrink = std::min({ 1.0, maxWidth / boxWidth, maxHeight / boxHeight });
        boxWidth *= shrink;
        boxHeight *= shrink;
    }
    else
    {
        boxWidth = std::min(boxWidth, maxWidth);
        boxHeight = std::min(boxHeight, maxHeight);
    }

    auto width = boxWidth;
    auto height = boxHeight;
    if (options.keepAspectRatio)
    {
        const auto scale = std::min(boxWidth / imageWidth, boxHeight / imageHeight);
        width = imageWidth * scale;
        height = imageHeight * scale;
    }

    const auto toCells = [](const double pixels, const til::CoordType size) noexcept {
        // The small amount keeps rounding errors from adding a cell.
        return std::max(1, static_cast<til::CoordType>(std::ceil(pixels / size - 0.001)));
    };
    cells = { toCells(boxWidth, cell.width), toCells(boxHeight, cell.height) };

    GraphicsGeometry geometry;
    geometry.source = til::rect{ til::point{}, image };
    geometry.offset = { static_cast<til::CoordType>((boxWidth - width) / 2), static_cast<til::CoordType>((boxHeight - height) / 2) };
    geometry.virtualCellSize = cell;
    geometry.size = { std::max(1, static_cast<til::CoordType>(std::lround(width))), std::max(1, static_cast<til::CoordType>(std::lround(height))) };
    return geometry;
}

ITermImages::ITermImages(AdaptDispatch& dispatcher) noexcept :
    _dispatcher{ dispatcher }
{
}

bool ITermImages::Handles(const std::wstring_view string) noexcept
{
    return string.starts_with(File) ||
           string.starts_with(MultipartFile) ||
           string.starts_with(FilePart) ||
           string == FileEnd ||
           string == ReportCellSize ||
           string == Capabilities;
}

void ITermImages::Command(const std::wstring_view string)
try
{
    if (string.starts_with(FilePart))
    {
        _add(string.substr(FilePart.size()));
    }
    else if (string == FileEnd)
    {
        _end();
    }
    else if (string.starts_with(MultipartFile))
    {
        _begin(Options::Parse(string.substr(MultipartFile.size())));
    }
    else if (string.starts_with(File))
    {
        const auto separator = string.find(L':');
        if (separator != std::wstring_view::npos)
        {
            _begin(Options::Parse(string.substr(File.size(), separator - File.size())));
            _add(string.substr(separator + 1));
            _end();
        }
    }
    else if (string == ReportCellSize)
    {
        const auto cell = _dispatcher._api.GetCellSize();
        _dispatcher._api.ReturnResponse(fmt::format(FMT_COMPILE(L"\x1b]1337;ReportCellSize={}.0;{}.0;1.0\x1b\\"), cell.height, cell.width));
    }
    else if (string == Capabilities)
    {
        _dispatcher._api.ReturnResponse(fmt::format(FMT_COMPILE(L"\x1b]1337;Capabilities={}\x1b\\"), Features));
    }
}
catch (...)
{
    // For instance out of memory. The rest of the file is ignored.
    LOG_CAUGHT_EXCEPTION();
    _options.reset();
    _data = {};
}

void ITermImages::_begin(const Options& options) noexcept
{
    _options.reset();
    _data = {};
    _base64 = {};
    if (options.shown)
    {
        _options = options;
    }
}

void ITermImages::_add(const std::wstring_view text)
{
    if (_options && !_base64.Decode(text, _data))
    {
        _options.reset();
        _data = {};
    }
}

void ITermImages::_end()
{
    if (!_options)
    {
        return;
    }
    const auto options = *_options;
    const auto data = std::move(_data);
    _options.reset();
    _data = {};

    const auto isConPTY = _dispatcher._api.IsConPTY();
    if (isConPTY && options.moveCursor)
    {
        // ConPTY and the attached terminal move the cursor by the same amount, unless
        // one of them couldn't read the image. This makes ConPTY ask if it matters.
        _dispatcher._api.UnknownSequence();
    }

    const auto image = std::make_shared<GraphicsImage>();
    if (!ImageDecoder::Decode(_dispatcher._api, data, ImageDecoder::Formats::Common, isConPTY, *image))
    {
        return;
    }
    image->revision = GraphicsImage::NextRevision();

    auto page = _dispatcher._pages.ActivePage();
    auto& cursor = page.Cursor();
    // After a line that is full to the last column, an image starts on the next one,
    // the same as text does.
    if (cursor.GetDelayEOLWrap() == cursor.GetPosition() && _dispatcher._api.GetSystemMode(ITerminalApi::Mode::AutoWrap))
    {
        cursor.ResetDelayEOLWrap();
        if (_dispatcher._DoLineFeed(page, true, true))
        {
            page.MoveViewportDown();
        }
    }

    const auto placement = std::make_shared<GraphicsPlacement>();
    til::size cells;
    placement->image = image;
    placement->geometry = Fit(options, image->size, _dispatcher._api.GetCellSize(), page.Size(), cursor.GetPosition().x, cells);
    placement->columns = cells.width;
    placement->rows = cells.height;
    placement->revision = GraphicsImage::NextRevision();
    _dispatcher._graphics().Show(placement, options.moveCursor);
}
