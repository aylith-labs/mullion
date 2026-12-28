// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "HyperlinkPreview.h"
#include "../inc/FileIcons.h"
#include "../inc/RunnableFiles.h"

#include <winrt/Windows.UI.Xaml.Media.Imaging.h>

#include "HyperlinkPreviewField.g.cpp"
#include "HyperlinkPreviewComment.g.cpp"
#include "HyperlinkPreviewTab.g.cpp"
#include "HyperlinkPreviewActionField.g.cpp"
#include "HyperlinkPreviewActionOption.g.cpp"
#include "HyperlinkPreviewAction.g.cpp"
#include "HyperlinkActionResult.g.cpp"
#include "HyperlinkPreviewChecks.g.cpp"
#include "HyperlinkPreviewFile.g.cpp"
#include "HyperlinkPreviewWebPage.g.cpp"
#include "HyperlinkPreview.g.cpp"
#include "HyperlinkPreviewHelpers.g.cpp"

using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Media;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // Badge backgrounds are translucent so the same brush reads on both the
    // light and the dark card background; the text keeps the card's foreground.
    Brush HyperlinkPreviewHelpers::BadgeBrush(const hstring& color)
    {
        auto pick = [](uint8_t r, uint8_t g, uint8_t b) {
            return SolidColorBrush{ Color{ 0x55, r, g, b } };
        };

        std::wstring lowered{ color };
        std::transform(lowered.begin(), lowered.end(), lowered.begin(), ::towlower);

        if (lowered.size() == 7 && lowered.front() == L'#')
        {
            try
            {
                const auto value = std::stoul(lowered.substr(1), nullptr, 16);
                return pick(static_cast<uint8_t>((value >> 16) & 0xff),
                            static_cast<uint8_t>((value >> 8) & 0xff),
                            static_cast<uint8_t>(value & 0xff));
            }
            catch (...)
            {
            }
        }
        // Jira's statusCategory.colorName values, GitHub's state / conclusion
        // / review-state vocabulary, and a few obvious ones. GitHub spells its
        // multi-word states with an underscore, so those forms are listed as
        // well as the spaced and run-together ones.
        if (lowered == L"green" || lowered == L"success" || lowered == L"done" || lowered == L"live" ||
            lowered == L"running" || lowered == L"active" || lowered == L"approved")
        {
            return pick(0x2e, 0xa0, 0x43);
        }
        if (lowered == L"yellow" || lowered == L"inprogress" || lowered == L"in progress" || lowered == L"in_progress" ||
            lowered == L"warning" || lowered == L"waiting" || lowered == L"idle" || lowered == L"pending" || lowered == L"queued")
        {
            return pick(0xe0, 0xa8, 0x00);
        }
        if (lowered == L"red" || lowered == L"error" || lowered == L"failed" || lowered == L"failure" ||
            lowered == L"blocked" || lowered == L"dead" || lowered == L"stale" ||
            lowered == L"changes_requested" || lowered == L"changes requested" || lowered == L"timed_out")
        {
            return pick(0xd0, 0x3c, 0x3c);
        }
        // GitHub's terminal states, in GitHub's own purple -- the same value
        // github.json writes literally for its "merged" badge, so a state read
        // by name and one written as a hex colour agree.
        //
        // "closed" is here rather than in red on purpose: it is terminal, not
        // failed. A completed issue shown in red would read as a failure, which
        // is the worse mistake; a closed-unmerged pull request shown in purple
        // rather than GitHub's red is only a shade off. A manifest that wants
        // red for its own "closed" can say so with a literal colour.
        if (lowered == L"purple" || lowered == L"merged" || lowered == L"closed")
        {
            return pick(0x89, 0x57, 0xe5);
        }
        if (lowered == L"blue" || lowered == L"info" || lowered == L"new" || lowered == L"open")
        {
            return pick(0x3b, 0x82, 0xd6);
        }
        // "blue-gray" (Jira's To Do), "gray", "unknown", "exited", GitHub's
        // "neutral" / "skipped" / "cancelled" / "draft", …
        return pick(0x80, 0x88, 0x90);
    }

    ImageSource HyperlinkPreviewHelpers::ImageFromUri(const hstring& uri)
    {
        if (uri.empty())
        {
            return nullptr;
        }
        try
        {
            // BitmapImage cannot decode SVG, and it fails the way an image
            // always fails -- silently, leaving the space where the icon should
            // be. Jira Cloud spells its priority icons .svg
            // (/images/icons/priorities/medium.svg) while its issue-type icons
            // are raster avatars, so one field list needs both decoders.
            std::wstring lowered{ uri };
            std::transform(lowered.begin(), lowered.end(), lowered.begin(), ::towlower);
            // The query string is not part of the extension: an avatar URL ends
            // "...png?size=xsmall", and a .svg can carry one just as easily.
            if (const auto query = lowered.find(L'?'); query != std::wstring::npos)
            {
                lowered.erase(query);
            }
            if (lowered.ends_with(L".svg") || lowered.ends_with(L".svgz"))
            {
                Imaging::SvgImageSource svg;
                svg.RasterizePixelHeight(96);
                svg.UriSource(Windows::Foundation::Uri{ uri });
                return svg;
            }

            Imaging::BitmapImage image;
            // Pane avatars are 40 DIPs; retain enough detail for high-DPI displays.
            image.DecodePixelHeight(96);
            image.UriSource(Windows::Foundation::Uri{ uri });
            return image;
        }
        catch (...)
        {
            return nullptr;
        }
    }

    static safe_void_coroutine LoadImageBytes(Imaging::BitmapImage image, Windows::Storage::Streams::IBuffer bytes)
    {
        try
        {
            const Windows::Storage::Streams::InMemoryRandomAccessStream stream;
            co_await stream.WriteAsync(bytes);
            stream.Seek(0);
            co_await image.SetSourceAsync(stream);
        }
        catch (...)
        {
            // Not a picture after all: the space stays empty.
        }
    }

    ImageSource HyperlinkPreviewHelpers::ImageFromBytes(const Windows::Storage::Streams::IBuffer& bytes, int32_t decodeHeight)
    {
        if (!bytes || bytes.Length() == 0)
        {
            return nullptr;
        }
        Imaging::BitmapImage image;
        if (decodeHeight > 0)
        {
            image.DecodePixelHeight(decodeHeight);
        }
        LoadImageBytes(image, bytes);
        return image;
    }

    hstring HyperlinkPreviewHelpers::FileIconUri(const hstring& nameOrPath, bool dark)
    {
        return hstring{ ::Microsoft::Terminal::FileIcons::UriForPath(nameOrPath, dark) };
    }

    bool HyperlinkPreviewHelpers::FileRuns(const hstring& nameOrPath)
    {
        static const auto pathExt = wil::TryGetEnvironmentVariableW<std::wstring>(L"PATHEXT");
        return ::Microsoft::Terminal::RunnableFiles::Runs(nameOrPath, pathExt);
    }
}

#include "EmbeddedLinkPreviews.h"
