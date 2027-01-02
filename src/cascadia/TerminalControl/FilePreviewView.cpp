// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
#include "pch.h"
#include "HyperlinkPreview.h"
#include <cmath>
#include <limits>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include "../inc/LintelFileTypes.g.h"
#include "../UIMarkdown/SyntaxHighlight.h"
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include "../Reader/ReaderXaml.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    namespace
    {
        using namespace Windows::UI::Xaml;
        namespace Controls = Windows::UI::Xaml::Controls;
        namespace Reader = ::Mullion::Reader;
        struct FileImageState
        {
            // Neither has a handler, so nothing but this keeps the object apart from what is
            // drawn, and a weak reference to it is empty by the time the file has been read.
            Controls::Image image{ nullptr };
            Controls::TextBlock status{ nullptr };
            weak_ref<Controls::ScrollViewer> scroll;
            weak_ref<Controls::Primitives::ToggleButton> fitButton;
            double width = 0;
            double height = 0;
            bool fit = true;
            // A small picture is shown as it is until Fit is asked for.
            bool enlarge = false;
            weak_ref<Controls::ComboBox> pages;
            // What is shown, and how many pages it has if it is a PDF.
            hstring path;
            Windows::Storage::Streams::IBuffer bytes{ nullptr };
            uint32_t pageCount = 0;
            uint32_t generation = 0;
            bool closed = false;
            bool compact = false;
        };

        // The pane says the size of a picture in its header, and the page in its picker.
        void SetStatus(const Controls::TextBlock& status, const hstring& text)
        {
            status.Text(text);
            status.Visibility(text.empty() ? Visibility::Collapsed : Visibility::Visible);
        }

        void SizeImage(const std::shared_ptr<FileImageState>& state)
        {
            const auto& image = state->image;
            const auto scroll = state->scroll.get();
            if (!image || !scroll || state->width <= 0 || state->height <= 0) return;
            if (state->compact)
            {
                // It takes the width of the card. A small one is not blown up to that.
                image.MaxWidth(state->width);
                return;
            }
            double scale = 1;
            if (state->fit)
            {
                // The scroller is as large as the pane has room for.
                const auto width = scroll.ActualWidth() - 16;
                const auto height = scroll.ActualHeight() - 16;
                if (width <= 0 || height <= 0) return;
                scale = std::min({ width / state->width, height / state->height, state->enlarge ? std::numeric_limits<double>::infinity() : 1.0 });
            }
            image.Width(state->width * scale);
            image.Height(state->height * scale);
        }

        // What to say instead of showing it. Nothing if it was read.
        hstring FailureOf(const Reader::Answer& answer, const std::wstring_view tooLarge)
        {
            switch (answer.outcome)
            {
            case Reader::Outcome::Ok:
                return {};
            case Reader::Outcome::TooLarge:
                return hstring{ tooLarge };
            case Reader::Outcome::Unreadable:
                if (const auto message = answer.Message(); !message.empty()) return hstring{ message };
                [[fallthrough]];
            default:
                return L"File could not be rendered.";
            }
        }

        // Not fire_and_forget: coming back to the UI thread after the catch fails once the
        // window is closed, and that would end every other window.
        safe_void_coroutine RenderPage(std::shared_ptr<FileImageState> state, uint32_t index)
        {
            const auto generation = ++state->generation;
            const apartment_context ui;
            hstring failure;
            try
            {
                const auto pageCount = state->pageCount;
                if (!pageCount) co_return;
                const auto path = state->path;
                const auto bytes = state->bytes;
                co_await resume_background();
                Reader::Job job{ .op = Reader::Op::PdfPage, .maxPixels = Reader::MaxPreviewPixels, .maxWidth = state->compact ? 1280u : 1600u, .page = index, .limit = std::chrono::seconds{ 20 } };
                const auto file = Reader::SetInput(job, path, bytes);
                Reader::Pixels pixels;
                failure = FailureOf(Reader::ReadPixels(Reader::Shared(), job, pixels), L"Page dimensions exceed the preview limit.");
                co_await ui;
                if (state->closed || state->generation != generation) co_return;
                if (failure.empty())
                {
                    state->width = pixels.width;
                    state->height = pixels.height;
                    SizeImage(state);
                    if (const auto& image = state->image) image.Source(Reader::ToBitmap(pixels));
                    if (const auto& status = state->status) SetStatus(status, state->compact ? L"Page " + to_hstring(index + 1) + L" of " + to_hstring(pageCount) : hstring{});
                }
            }
            catch (const hresult_error& error)
            {
                failure = error.message();
            }
            catch (...) { failure = L"File could not be rendered."; }
            co_await ui;
            if (!failure.empty() && !state->closed && state->generation == generation)
                if (const auto& status = state->status) SetStatus(status, failure);
        }

        // The language to colour a text in. A text that came from another machine has no path
        // here, and its type was worked out when it arrived.
        std::wstring LanguageOf(const Control::HyperlinkPreview& preview)
        {
            if (!preview.FilePath().empty() || !preview.File()) return std::wstring{ Lintel::FindFileType(preview.FilePath()).language };
            for (const auto& type : Lintel::FileTypes)
            {
                if (type.id == std::wstring_view{ preview.File().TypeId() }) return std::wstring{ type.language };
            }
            return {};
        }

        // An animation plays by itself, from the file. The reader got through all of it before.
        Windows::Foundation::IAsyncOperation<Media::ImageSource> Moving(hstring path, Windows::Storage::Streams::IBuffer bytes, uint32_t width)
        {
            Windows::Storage::Streams::IRandomAccessStream stream{ nullptr };
            if (bytes)
            {
                stream = Windows::Storage::Streams::InMemoryRandomAccessStream{};
                co_await stream.WriteAsync(bytes);
                stream.Seek(0);
            }
            else
            {
                const auto file = co_await Windows::Storage::StorageFile::GetFileFromPathAsync(path);
                stream = co_await file.OpenReadAsync();
            }
            Media::Imaging::BitmapImage bitmap;
            bitmap.DecodePixelWidth(static_cast<int32_t>(width));
            co_await bitmap.SetSourceAsync(stream);
            co_return bitmap;
        }

        safe_void_coroutine LoadImage(std::shared_ptr<FileImageState> state, hstring path, bool pdf, Windows::Storage::Streams::IBuffer bytes)
        {
            const auto generation = ++state->generation;
            const apartment_context ui;
            hstring failure;
            try
            {
                state->path = path;
                state->bytes = bytes;
                co_await resume_background();
                Reader::Job job{ .op = pdf ? Reader::Op::PdfPage : Reader::Op::Picture, .flags = pdf ? Reader::Flags::CountOnly : Reader::Flags::EveryFrame, .maxPixels = Reader::MaxPreviewPixels, .maxWidth = state->compact ? 640u : 4096u };
                const auto file = Reader::SetInput(job, path, bytes);
                Reader::Pixels pixels;
                const auto answer = Reader::ReadPixels(Reader::Shared(), job, pixels);
                failure = FailureOf(answer, L"Image exceeds the 16 megapixel preview limit.");
                co_await ui;
                if (state->closed || state->generation != generation) co_return;
                if (!failure.empty())
                {
                    // Said below.
                }
                else if (pdf)
                {
                    state->pageCount = answer.reply.count;
                    if (const auto pages = state->pages.get(); pages && !state->compact)
                    {
                        // Populate on demand instead of constructing one item per page of a huge PDF.
                        pages.Items().Clear();
                        const auto count = std::min(state->pageCount, 10000u);
                        for (uint32_t i = 0; i < count; ++i) pages.Items().Append(box_value(L"Page " + to_hstring(i + 1)));
                        pages.SelectedIndex(0);
                    }
                    else RenderPage(state, 0);
                }
                else
                {
                    const auto width = pixels.fullWidth;
                    const auto height = pixels.fullHeight;
                    Media::ImageSource source{ nullptr };
                    if (pixels.count > 1) source = co_await Moving(path, bytes, pixels.width);
                    else source = Reader::ToBitmap(pixels);
                    if (state->closed || state->generation != generation) co_return;
                    state->width = width;
                    state->height = height;
                    SizeImage(state);
                    if (const auto& status = state->status) SetStatus(status, state->compact ? to_hstring(width) + L" × " + to_hstring(height) : hstring{});
                    if (const auto& image = state->image) image.Source(source);
                }
            }
            catch (const hresult_error& error)
            {
                failure = error.message();
            }
            catch (...) { failure = L"File could not be rendered."; }
            co_await ui;
            if (!failure.empty() && !state->closed && state->generation == generation)
                if (const auto& status = state->status) SetStatus(status, failure);
        }
    }

    Windows::UI::Xaml::FrameworkElement HyperlinkPreviewHelpers::CreateFileView(const Control::HyperlinkPreview& preview, bool compact)
    {
        using namespace Windows::UI::Xaml;
        namespace Controls = Windows::UI::Xaml::Controls;
        if (!preview || preview.FileKind().empty() || !preview.Error().empty()) return nullptr;
        // In a pane this fills what it is given: one row of tools, and below it the file,
        // which is the only thing that scrolls.
        Controls::Panel root{ nullptr };
        Controls::StackPanel tools;
        Controls::ScrollViewer scroll;
        if (compact)
        {
            Controls::StackPanel list;
            list.Spacing(6);
            scroll.MaxHeight(560);
            root = list;
        }
        else
        {
            Controls::Grid grid;
            for (auto row = 0; row < 3; ++row)
            {
                Controls::RowDefinition definition;
                definition.Height({ 1, row == 2 ? GridUnitType::Star : GridUnitType::Auto });
                grid.RowDefinitions().Append(definition);
            }
            tools.Orientation(Controls::Orientation::Horizontal);
            tools.Spacing(4);
            grid.Children().Append(tools);
            Controls::Grid::SetRow(scroll, 2);
            root = grid;
        }
        const auto addTool = [&](const FrameworkElement& tool) {
            tools.Margin({ 0, 0, 0, 8 });
            tools.Children().Append(tool);
        };
        scroll.HorizontalScrollBarVisibility(Controls::ScrollBarVisibility::Auto);
        scroll.VerticalScrollBarVisibility(Controls::ScrollBarVisibility::Auto);
        if (preview.FileKind() == L"image" || preview.FileKind() == L"pdf")
        {
            auto state = std::make_shared<FileImageState>();
            state->compact = compact;
            state->scroll = make_weak(scroll);
            scroll.SizeChanged([state](auto&&, auto&&) { if (!state->closed && state->fit) SizeImage(state); });
            Controls::TextBlock status;
            status.Text(L"Loading preview…");
            status.TextWrapping(TextWrapping::Wrap);
            state->status = status;
            if (!compact && preview.FileKind() == L"pdf")
            {
                Controls::ComboBox pages;
                Automation::AutomationProperties::SetName(pages, L"Page");
                state->pages = make_weak(pages);
                pages.SelectionChanged([state](const Windows::Foundation::IInspectable& sender, const Controls::SelectionChangedEventArgs&) {
                    const auto index = sender.as<Controls::ComboBox>().SelectedIndex();
                    if (!state->closed && index >= 0) RenderPage(state, static_cast<uint32_t>(index));
                });
                addTool(pages);
            }
            Controls::Image image;
            image.Stretch(Media::Stretch::Uniform);
            Automation::AutomationProperties::SetName(image, preview.Title());
            state->image = image;
            scroll.Content(image);
            if (compact)
            {
                // Without this it is as wide as it was drawn, and the card cuts it off.
                scroll.HorizontalScrollMode(Controls::ScrollMode::Disabled);
                scroll.HorizontalScrollBarVisibility(Controls::ScrollBarVisibility::Disabled);
            }
            else
            {
                scroll.ZoomMode(Controls::ZoomMode::Enabled);
                scroll.MinZoomFactor(0.25f);
                scroll.MaxZoomFactor(4.0f);
                Controls::Grid::SetRow(status, 1);
                image.HorizontalAlignment(HorizontalAlignment::Center);
                image.VerticalAlignment(VerticalAlignment::Center);
                Controls::Primitives::ToggleButton fit;
                fit.Content(box_value(L"Fit"));
                fit.IsChecked(true);
                Controls::ToolTipService::SetToolTip(fit, box_value(L"Fit the whole image or page"));
                state->fitButton = make_weak(fit);
                fit.Click([state](auto&&, auto&&) {
                    state->fit = true;
                    state->enlarge = true;
                    if (const auto button = state->fitButton.get()) button.IsChecked(true);
                    SizeImage(state);
                    if (const auto view = state->scroll.get()) view.ChangeView(0.0, 0.0, 1.0f, true);
                });
                addTool(fit);
                for (const auto factor : { 0.5f, 1.0f, 2.0f })
                {
                    Controls::Button button;
                    button.Content(box_value(to_hstring(static_cast<int>(factor * 100)) + L"%"));
                    button.Click([state, factor](auto&&, auto&&) {
                        state->fit = false;
                        if (const auto button = state->fitButton.get()) button.IsChecked(false);
                        SizeImage(state);
                        if (const auto view = state->scroll.get()) view.ChangeView(0.0, 0.0, factor, true);
                    });
                    addTool(button);
                }
            }
            root.Children().Append(status);
            root.Unloaded([state](auto&&, auto&&) {
                state->closed = true; ++state->generation; state->pageCount = 0;
            });
            root.Loaded([state, path = preview.FilePath(), pdf = preview.FileKind() == L"pdf", bytes = preview.WebPage() ? preview.WebPage().Picture() : nullptr](auto&&, auto&&) {
                state->closed = false;
                LoadImage(state, path, pdf, bytes);
            });
        }
        else if (preview.FileKind() == L"markdown")
        {
            const auto sections = preview.FileSections();
            if (!sections || sections.Size() == 0) return nullptr;
            auto source = std::wstring{ sections.GetAt(0).Body() };
            const size_t limit = compact ? 65536 : 262144;
            const bool truncated = source.size() > limit;
            if (truncated) source.resize(limit);
            Controls::StackPanel buttons;
            buttons.Orientation(Controls::Orientation::Horizontal);
            buttons.Spacing(4);
            Controls::Primitives::ToggleButton formatted;
            Controls::Primitives::ToggleButton raw;
            formatted.Content(box_value(L"Formatted"));
            raw.Content(box_value(L"Raw"));
            buttons.Children().Append(formatted);
            buttons.Children().Append(raw);
            const auto show = [view = make_weak(scroll), a = make_weak(formatted), b = make_weak(raw), source = hstring{ source }, path = preview.FilePath()](bool rawMode) {
                if (const auto button = a.get()) button.IsChecked(!rawMode);
                if (const auto button = b.get()) button.IsChecked(rawMode);
                if (const auto viewControl = view.get())
                {
                    viewControl.HorizontalScrollMode(rawMode ? Controls::ScrollMode::Auto : Controls::ScrollMode::Disabled);
                    viewControl.HorizontalScrollBarVisibility(rawMode ? Controls::ScrollBarVisibility::Auto : Controls::ScrollBarVisibility::Disabled);
                    try { viewControl.Content(winrt::Microsoft::Terminal::UI::Markdown::Builder::Preview(source, path, rawMode)); }
                    catch (...) { viewControl.Content(winrt::Microsoft::Terminal::UI::Markdown::Builder::Highlight(source, L"markdown")); }
                    winrt::Microsoft::Terminal::UI::HiddenText::Apply(viewControl);
                    viewControl.ChangeView(0.0, 0.0, nullptr);
                }
            };
            formatted.Click([show](auto&&, auto&&) { show(false); });
            raw.Click([show](auto&&, auto&&) { show(true); });
            root.Children().Append(buttons);
            if (truncated)
            {
                Controls::TextBlock notice;
                notice.Text(compact ? L"Preview shortened. Open in pane for more." : L"Preview shortened. Open the file for the complete document.");
                notice.TextWrapping(TextWrapping::Wrap);
                root.Children().Append(notice);
            }
            show(false);
        }
        else
        {
            const auto sections = preview.FileSections();
            if (!sections || sections.Size() == 0) return nullptr;
            Controls::TextBlock text;
            text.FontFamily(Media::FontFamily{ L"Consolas" });
            text.IsTextSelectionEnabled(true);
            auto show = [weak = make_weak(text), view = make_weak(scroll), sections, compact, sheet = preview.FileKind() == L"sheet", numbered = preview.FileKind() == L"text", language = preview.FileKind() == L"folder" ? std::wstring{} : LanguageOf(preview)](uint32_t index) {
                std::wstring body{ sections.GetAt(index).Body() };
                // The rows of a sheet are cut by cell, below.
                auto more = !sheet && MarkdownPreview::CutLongLines(body, compact ? size_t{ 1000 } : MarkdownPreview::LongestLine);
                std::wstring result;
                size_t start = 0;
                size_t line = 1;
                // As wide as the last one, so that every line starts at the same place.
                const auto digits = std::to_wstring(std::count(body.begin(), body.end(), L'\n') + (body.ends_with(L'\n') ? 0 : 1)).size();
                while (start < body.size())
                {
                    const auto end = body.find(L'\n', start);
                    if (compact && line > 200) { more = true; break; }
                    if (numbered && !compact)
                    {
                        const auto number = std::to_wstring(line);
                        result.append(digits - std::min(digits, number.size()), L' ').append(number).append(2, L' ');
                    }
                    result.append(body, start, end == std::wstring::npos ? body.size() - start : end - start + 1);
                    if (end == std::wstring::npos) break;
                    start = end + 1;
                    ++line;
                }
                if (compact && more) result += L"\n[Open in pane for more]";
                if (sheet)
                {
                    Controls::Grid grid;
                    size_t rowStart = 0;
                    int row = 0;
                    while (rowStart < result.size() && row < 202)
                    {
                        const auto rowEnd = result.find(L'\n', rowStart);
                        const auto lineText = result.substr(rowStart, rowEnd == std::wstring::npos ? result.size() - rowStart : rowEnd - rowStart);
                        Controls::RowDefinition definition;
                        definition.Height(GridLength{ 0, GridUnitType::Auto });
                        grid.RowDefinitions().Append(definition);
                        size_t cellStart = 0;
                        int column = 0;
                        while (cellStart < lineText.size() && column < 50)
                        {
                            const auto cellEnd = lineText.find(L'\t', cellStart);
                            if (grid.ColumnDefinitions().Size() <= static_cast<uint32_t>(column))
                            {
                                Controls::ColumnDefinition col;
                                col.Width(GridLength{ 0, GridUnitType::Auto });
                                grid.ColumnDefinitions().Append(col);
                            }
                            Controls::TextBlock cell;
                            auto cellText = lineText.substr(cellStart, cellEnd == std::wstring::npos ? lineText.size() - cellStart : cellEnd - cellStart);
                            MarkdownPreview::CutLongLines(cellText, 1000);
                            cell.Text(cellText);
                            cell.Margin(Thickness{ 4, 2, 12, 2 });
                            cell.IsTextSelectionEnabled(true);
                            Controls::Grid::SetRow(cell, row);
                            Controls::Grid::SetColumn(cell, column++);
                            grid.Children().Append(cell);
                            if (cellEnd == std::wstring::npos) break;
                            cellStart = cellEnd + 1;
                        }
                        ++row;
                        if (rowEnd == std::wstring::npos) break;
                        rowStart = rowEnd + 1;
                    }
                    winrt::Microsoft::Terminal::UI::HiddenText::Apply(grid);
                    if (const auto control = view.get()) control.Content(grid);
                }
                else if (!language.empty())
                {
                    if (const auto control = view.get()) control.Content(winrt::Microsoft::Terminal::UI::Markdown::Builder::Highlight(result, language));
                }
                else if (const auto control = weak.get())
                {
                    control.Text(result);
                    winrt::Microsoft::Terminal::UI::HiddenText::Apply(control);
                }
            };
            if (!compact && sections.Size() > 1)
            {
                Controls::ComboBox selector;
                Automation::AutomationProperties::SetName(selector, L"Part of the file");
                for (const auto& section : sections) selector.Items().Append(box_value(section.Label()));
                selector.SelectionChanged([show](const Windows::Foundation::IInspectable& sender, const Controls::SelectionChangedEventArgs&) {
                    const auto index = sender.as<Controls::ComboBox>().SelectedIndex();
                    if (index >= 0) show(static_cast<uint32_t>(index));
                });
                selector.SelectedIndex(0);
                addTool(selector);
            }
            scroll.Content(text);
            show(0);
        }
        root.Children().Append(scroll);
        return root;
    }
}
