// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the core tells whoever draws the live pages and files over the output. Apart from
// InlinePages.h, so that the core needs no WebView2.

#pragma once

#include <array>

#include <RichPlacement.h>

namespace Microsoft::Terminal::WebViews
{
    struct PageFrame
    {
        std::vector<::Microsoft::Terminal::RichPlacement::Shown> pages;
        // Of one character, in pixels of the screen.
        til::size cell;
        // How many of those make one of XAML's.
        float scale = 1;

        bool operator==(const PageFrame&) const = default;
    };

    struct IPageLayer
    {
        virtual ~IPageLayer() = default;
        // From the render thread, right before it presents the text that the pages lie over.
        virtual void Present(const PageFrame& frame) noexcept = 0;
    };

    enum class PageAnswer
    {
        None, // nobody was asked yet
        Yes,
        No,
    };

    // What the person said about the pages in one terminal. It is forgotten with the
    // terminal, and goes with it to another window.
    class PageAnswers
    {
    public:
        PageAnswer For(const ::Microsoft::Terminal::RichPlacement::Content& content) const
        {
            if (_nothing)
            {
                return PageAnswer::No;
            }
            // A yes was to this kind of thing, from that machine, at that address.
            if (const auto it = _answers.find(content.id); it != _answers.end() && it->second.first == _subject(content))
            {
                return it->second.second ? PageAnswer::Yes : PageAnswer::No;
            }
            return _allFiles && !content.meta.IsUrl() ? PageAnswer::Yes : PageAnswer::None;
        }

        void Set(const ::Microsoft::Terminal::RichPlacement::Content& content, const bool yes)
        {
            _answers.insert_or_assign(content.id, std::pair{ _subject(content), yes });
        }

        // They have no network. An address is asked for every time.
        void AllowFiles() { _allFiles = true; }
        void RefuseAll() { _nothing = true; }

    private:
        using Subject = std::array<std::wstring, 3>;
        std::map<std::wstring, std::pair<Subject, bool>> _answers;
        bool _allFiles{ false };
        bool _nothing{ false };

        static Subject _subject(const ::Microsoft::Terminal::RichPlacement::Content& content)
        {
            return { content.meta.type, content.meta.host, ::Microsoft::Terminal::RichPlacement::OriginOf(content.meta.url) };
        }
    };
}
