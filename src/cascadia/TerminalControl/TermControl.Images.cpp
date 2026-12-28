// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the user can do with an image in the terminal: enlarge it, copy it, copy
// the text in it, save it, and drag it to another window.

#include "pch.h"
#include "TermControl.h"

#include <LibraryResources.h>
#include <til/io.h>
#include <Utils.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Media.Ocr.h>

#include "ControlInteractivity.h"
#include "ImageEncoding.h"
#include "../../types/inc/utils.hpp"

using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
namespace ImageEncoding = ::Microsoft::Terminal::ImageEncoding;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // XAML can't show a picture larger than a texture.
    static constexpr til::CoordType MaxShownDimension = 8192;

    static std::filesystem::path _imageFileName()
    {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        return fmt::format(FMT_COMPILE(L"Terminal image {:04}-{:02}-{:02} {:02}.{:02}.{:02}.png"), now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    }

    // Method Description:
    // - Writes the file a dragged image is dropped as. It has to outlive the
    //   drop, because the program it's dropped on may read it later, so
    //   yesterday's files are cleaned up here instead.
    static std::filesystem::path _writeDragFile(const GraphicsImage& image)
    {
        const auto root = std::filesystem::temp_directory_path() / L"Mullion images";
        std::filesystem::create_directories(root);

        const auto yesterday = std::filesystem::file_time_type::clock::now() - std::chrono::hours{ 24 };
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator{ root, ec })
        {
            if (const auto written = entry.last_write_time(ec); !ec && written < yesterday)
            {
                std::filesystem::remove_all(entry.path(), ec);
            }
        }

        // A folder of its own, so that two images dragged within a second keep their name.
        const auto folder = root / fmt::format(FMT_COMPILE(L"{}-{}"), GetCurrentProcessId(), GraphicsImage::NextRevision());
        std::filesystem::create_directories(folder);
        const auto path = folder / _imageFileName();
        til::io::write_utf8_string_to_file(path, ImageEncoding::ToPng(image));
        return path;
    }

    void TermControl::_imageGestureHandler(const ImageGesture gesture, const std::shared_ptr<const GraphicsImage>& image, const Core::Point position)
    {
        _activeImage = image;
        switch (gesture)
        {
        case ImageGesture::Enlarge:
            _openImageViewer();
            break;
        case ImageGesture::Menu:
        {
            const auto inverseScale = 1.0f / static_cast<float>(XamlRoot().RasterizationScale());
            const auto padding = GetPadding();
            ImageMenu().ShowAt(*this, Point{ position.X * inverseScale + static_cast<float>(padding.Left), position.Y * inverseScale + static_cast<float>(padding.Top) });
            break;
        }
        case ImageGesture::Drag:
            _startImageDrag();
            break;
        }
    }

    bool TermControl::_imageViewerIsOpen()
    {
        // The viewer doesn't exist until it's first opened.
        const auto viewer = ImageViewer();
        return viewer && viewer.IsOpen();
    }

    void TermControl::_openImageViewer()
    try
    {
        if (!_activeImage)
        {
            return;
        }
        FindName(L"ImageViewer");

        const auto size = _activeImage->size;
        auto shown = _activeImage;
        if (const auto longest = std::max(size.width, size.height); longest > MaxShownDimension)
        {
            shown = ImageEncoding::Resize(shown, { std::max(1, gsl::narrow_cast<til::CoordType>(int64_t{ size.width } * MaxShownDimension / longest)), std::max(1, gsl::narrow_cast<til::CoordType>(int64_t{ size.height } * MaxShownDimension / longest)) });
        }

        Media::Imaging::WriteableBitmap bitmap{ shown->size.width, shown->size.height };
        const auto buffer = bitmap.PixelBuffer();
        memcpy(buffer.data(), shown->pixels.data(), std::min<size_t>(buffer.Capacity(), shown->ByteSize()));
        bitmap.Invalidate();
        ImageViewerImage().Source(bitmap);
        ImageViewerSizeText().Text(winrt::hstring{ fmt::format(FMT_COMPILE(L"{} × {}"), size.width, size.height) });
        ImageViewerStatus().Visibility(Visibility::Collapsed);

        _layoutImageViewer();
        _imageViewerRootChanged = XamlRoot().Changed(winrt::auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
            if (const auto self{ weakThis.get() }; self && self->_imageViewerIsOpen())
            {
                self->_layoutImageViewer();
            }
        });
        ImageViewer().IsOpen(true);
        ImageViewerRoot().UpdateLayout();
        _fitImageViewer();
        ImageViewerCloseButton().Focus(FocusState::Programmatic);
    }
    CATCH_LOG()

    void TermControl::_closeImageViewer()
    {
        if (_imageViewerIsOpen())
        {
            ImageViewer().IsOpen(false);
        }
    }

    // Method Description:
    // - Covers the window with the viewer, wherever in it this pane is.
    void TermControl::_layoutImageViewer()
    {
        const auto size = XamlRoot().Size();
        const auto origin = RootGrid().TransformToVisual(nullptr).TransformPoint({ 0, 0 });
        ImageViewer().HorizontalOffset(-origin.X);
        ImageViewer().VerticalOffset(-origin.Y);
        ImageViewerRoot().Width(size.Width);
        ImageViewerRoot().Height(size.Height);
        ImageViewerRoot().RequestedTheme(ActualTheme());
    }

    // Method Description:
    // - Sizes the image to the space there is. Small ones grow up to four
    //   times: more than that is a blur. The zoom factor counts from this size.
    void TermControl::_fitImageViewer()
    {
        const auto scroller = ImageViewerScroller();
        const auto width = scroller.ActualWidth();
        const auto height = scroller.ActualHeight();
        if (!_activeImage || width <= 0 || height <= 0)
        {
            return;
        }

        const auto pixel = 1.0 / XamlRoot().RasterizationScale();
        const auto naturalWidth = _activeImage->size.width * pixel;
        const auto naturalHeight = _activeImage->size.height * pixel;
        const auto fit = std::min({ width / naturalWidth, height / naturalHeight, 4.0 });
        ImageViewerImage().Width(naturalWidth * fit);
        ImageViewerImage().Height(naturalHeight * fit);
        scroller.ChangeView(nullptr, nullptr, 1.0f, true);
    }

    // Method Description:
    // - Says how it went: below the image while it's enlarged. From the menu,
    //   only failures are worth interrupting for.
    void TermControl::_reportImageResult(const winrt::hstring& message, const bool failed)
    {
        if (_IsClosing())
        {
            return;
        }
        if (_imageViewerIsOpen())
        {
            ImageViewerStatus().Text(message);
            ImageViewerStatus().Visibility(Visibility::Visible);
        }
        else if (failed)
        {
            RaiseNotice.raise(*this, winrt::make<NoticeEventArgs>(NoticeLevel::Info, message));
        }
    }

    safe_void_coroutine TermControl::_copyImage()
    {
        const auto strong = get_strong();
        const auto image = _activeImage;
        if (!image)
        {
            co_return;
        }

        co_await winrt::resume_background();
        std::string png;
        std::string dib;
        try
        {
            png = ImageEncoding::ToPng(*image);
            dib = ImageEncoding::ToDib(*image);
        }
        CATCH_LOG();

        co_await wil::resume_foreground(Dispatcher());
        if (png.empty() || dib.empty())
        {
            _reportImageResult(RS_(L"ImageCopyFailed"), true);
            co_return;
        }
        _WriteToClipboardHandlers(*this, winrt::make<WriteToClipboardEventArgs>(winrt::hstring{}, std::string{}, std::string{}, std::move(png), std::move(dib)));
        _reportImageResult(RS_(L"ImageCopied"), false);
    }

    safe_void_coroutine TermControl::_copyImageText()
    {
        const auto strong = get_strong();
        const auto image = _activeImage;
        if (!image)
        {
            co_return;
        }

        co_await winrt::resume_background();
        std::wstring text;
        auto available = false;
        auto failed = false;
        try
        {
            if (const auto engine = Windows::Media::Ocr::OcrEngine::TryCreateFromUserProfileLanguages())
            {
                available = true;
                const auto readable = ImageEncoding::PrepareForReading(image, gsl::narrow_cast<til::CoordType>(Windows::Media::Ocr::OcrEngine::MaxImageDimension()));
                const auto bytes = gsl::narrow<uint32_t>(readable->ByteSize());
                Streams::Buffer buffer{ bytes };
                memcpy(buffer.data(), readable->pixels.data(), bytes);
                buffer.Length(bytes);
                const auto bitmap = Windows::Graphics::Imaging::SoftwareBitmap::CreateCopyFromBuffer(buffer,
                                                                                                     Windows::Graphics::Imaging::BitmapPixelFormat::Bgra8,
                                                                                                     readable->size.width,
                                                                                                     readable->size.height,
                                                                                                     Windows::Graphics::Imaging::BitmapAlphaMode::Premultiplied);
                const auto result = co_await engine.RecognizeAsync(bitmap);
                for (const auto& line : result.Lines())
                {
                    if (!text.empty())
                    {
                        text.append(L"\r\n");
                    }
                    text.append(line.Text());
                }
            }
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            failed = true;
        }

        co_await wil::resume_foreground(Dispatcher());
        if (failed)
        {
            _reportImageResult(RS_(L"ImageTextFailed"), true);
        }
        else if (!available)
        {
            _reportImageResult(RS_(L"ImageTextUnavailable"), true);
        }
        else if (text.empty())
        {
            _reportImageResult(RS_(L"ImageTextNotFound"), true);
        }
        else
        {
            _WriteToClipboardHandlers(*this, winrt::make<WriteToClipboardEventArgs>(winrt::hstring{ text }, std::string{}, std::string{}));
            _reportImageResult(RS_(L"ImageTextCopied"), false);
        }
    }

    safe_void_coroutine TermControl::_saveImage()
    {
        static constexpr COMDLG_FILTERSPEC fileTypes[] = { { L"PNG (*.png)", L"*.png" } };
        // Associates all save dialogs for images with each other, so that they
        // open in the folder the last one was in.
        static constexpr winrt::guid clientGuid{ 0x2f1b1c5e, 0x7a0d, 0x4c57, { 0x9d, 0x2e, 0x61, 0x0b, 0x3a, 0x84, 0xf7, 0x19 } };

        const auto strong = get_strong();
        const auto image = _activeImage;
        if (!image)
        {
            co_return;
        }

        // Let the menu close first, so that it doesn't stay behind the dialog.
        co_await wil::resume_foreground(Dispatcher(), CoreDispatcherPriority::Low);
        auto failed = false;
        try
        {
            const auto path = co_await SaveFilePicker(reinterpret_cast<HWND>(OwningHwnd()), [](auto&& dialog) {
                THROW_IF_FAILED(dialog->SetClientGuid(clientGuid));
                try
                {
                    const auto folder = winrt::capture<IShellItem>(&SHGetKnownFolderItem, FOLDERID_Pictures, KF_FLAG_DEFAULT, nullptr);
                    THROW_IF_FAILED(dialog->SetDefaultFolder(folder.get()));
                }
                CATCH_LOG(); // non-fatal
                THROW_IF_FAILED(dialog->SetFileTypes(ARRAYSIZE(fileTypes), fileTypes));
                THROW_IF_FAILED(dialog->SetFileTypeIndex(1)); // the array is 1-indexed
                THROW_IF_FAILED(dialog->SetDefaultExtension(L"png"));
                THROW_IF_FAILED(dialog->SetFileName(_imageFileName().c_str()));
            });
            if (path.empty())
            {
                co_return;
            }

            co_await winrt::resume_background();
            til::io::write_utf8_string_to_file_atomic(std::filesystem::path{ std::wstring_view{ path } }, ImageEncoding::ToPng(*image));
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            failed = true;
        }

        co_await wil::resume_foreground(Dispatcher());
        _reportImageResult(failed ? RS_(L"ImageSaveFailed") : RS_(L"ImageSaved"), failed);
    }

    safe_void_coroutine TermControl::_startImageDrag()
    {
        const auto strong = get_strong();
        // XAML can't drag anything out of an elevated window.
        if (!_lastPointerPoint || !::Microsoft::Console::Utils::CanUwpDragDrop())
        {
            co_return;
        }

        const auto panel = SwapChainPanel();
        if (const auto captured = panel.Parent().try_as<UIElement>())
        {
            captured.ReleasePointerCaptures();
        }
        co_await panel.StartDragAsync(_lastPointerPoint);
    }

    safe_void_coroutine TermControl::_ImageDragStarting(const UIElement& /*sender*/, const DragStartingEventArgs args)
    {
        const auto strong = get_strong();
        const auto image = _activeImage;
        if (!image)
        {
            args.Cancel(true);
            co_return;
        }

        const auto deferral = args.GetDeferral();
        const auto dispatcher = Dispatcher();
        StorageFile file{ nullptr };
        co_await winrt::resume_background();
        try
        {
            const auto path = _writeDragFile(*image);
            file = co_await StorageFile::GetFileFromPathAsync(path.native());
        }
        CATCH_LOG();

        co_await wil::resume_foreground(dispatcher);
        try
        {
            if (file)
            {
                args.Data().SetStorageItems(winrt::single_threaded_vector<IStorageItem>({ file }));
                args.Data().RequestedOperation(DataPackageOperation::Copy);
                args.AllowedOperations(DataPackageOperation::Copy);
            }
            else
            {
                args.Cancel(true);
            }
        }
        CATCH_LOG();
        deferral.Complete();
    }

    void TermControl::_ImageEnlargeClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*args*/)
    {
        _openImageViewer();
    }

    void TermControl::_ImageCopyClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*args*/)
    {
        _copyImage();
    }

    void TermControl::_ImageCopyTextClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*args*/)
    {
        _copyImageText();
    }

    void TermControl::_ImageSaveClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*args*/)
    {
        _saveImage();
    }

    void TermControl::_ImageViewerCloseClick(const IInspectable& /*sender*/, const RoutedEventArgs& /*args*/)
    {
        _closeImageViewer();
    }

    void TermControl::_ImageViewerClosed(const IInspectable& /*sender*/, const IInspectable& /*args*/)
    {
        _imageViewerRootChanged.revoke();
        ImageViewerImage().Source(nullptr);
        _activeImage.reset();
        if (!_IsClosing())
        {
            Focus(FocusState::Programmatic);
        }
    }

    void TermControl::_ImageViewerKeyDown(const IInspectable& /*sender*/, const Input::KeyRoutedEventArgs& args)
    {
        const auto ctrl = _GetPressedModifierKeys().IsCtrlPressed();
        switch (args.OriginalKey())
        {
        case Windows::System::VirtualKey::Escape:
            _closeImageViewer();
            break;
        case Windows::System::VirtualKey::C:
            if (!ctrl)
            {
                return;
            }
            _copyImage();
            break;
        case Windows::System::VirtualKey::S:
            if (!ctrl)
            {
                return;
            }
            _saveImage();
            break;
        default:
            return;
        }
        args.Handled(true);
    }

    // Method Description:
    // - A click beside the image closes the viewer. While it's zoomed in there
    //   are scroll bars, and nothing beside it to click on.
    void TermControl::_ImageViewerTapped(const IInspectable& /*sender*/, const Input::TappedRoutedEventArgs& args)
    {
        if (args.OriginalSource() != ImageViewerImage() && ImageViewerScroller().ZoomFactor() < 1.01f)
        {
            _closeImageViewer();
        }
        args.Handled(true);
    }

    void TermControl::_ImageViewerBarTapped(const IInspectable& /*sender*/, const Input::TappedRoutedEventArgs& args)
    {
        args.Handled(true);
    }

    // Method Description:
    // - Switches between the whole image and its actual size, or twice the
    //   size if the whole image is shown at least that large already.
    void TermControl::_ImageViewerDoubleTapped(const IInspectable& /*sender*/, const Input::DoubleTappedRoutedEventArgs& args)
    {
        const auto scroller = ImageViewerScroller();
        const auto image = ImageViewerImage();
        auto zoom = 1.0;
        if (_activeImage && scroller.ZoomFactor() < 1.01f)
        {
            const auto actual = _activeImage->size.width / XamlRoot().RasterizationScale() / image.Width();
            zoom = actual > 1.01 ? std::min(actual, 16.0) : 2.0;
        }
        const auto onImage = args.GetPosition(image);
        const auto onScreen = args.GetPosition(scroller);
        scroller.ChangeView(onImage.X * zoom - onScreen.X, onImage.Y * zoom - onScreen.Y, static_cast<float>(zoom), false);
        args.Handled(true);
    }

    void TermControl::_ImageViewerSizeChanged(const IInspectable& /*sender*/, const SizeChangedEventArgs& /*args*/)
    {
        _fitImageViewer();
    }

    // Method Description:
    // - The wheel zooms, and what's under the pointer stays there.
    void TermControl::_ImageViewerWheel(const IInspectable& /*sender*/, const Input::PointerRoutedEventArgs& args)
    {
        const auto scroller = ImageViewerScroller();
        const auto onImage = args.GetCurrentPoint(ImageViewerImage()).Position();
        const auto onScreen = args.GetCurrentPoint(scroller);
        const auto steps = onScreen.Properties().MouseWheelDelta() / static_cast<double>(WHEEL_DELTA);
        const auto zoom = std::clamp(scroller.ZoomFactor() * std::pow(1.25, steps), 1.0, 16.0);
        scroller.ChangeView(onImage.X * zoom - onScreen.Position().X, onImage.Y * zoom - onScreen.Position().Y, static_cast<float>(zoom), true);
        args.Handled(true);
    }
}
