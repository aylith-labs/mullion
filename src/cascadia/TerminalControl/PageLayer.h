// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What the core tells whoever draws the live pages and files over the output. Apart from
// InlinePages.h, so that the core needs no WebView2.

#pragma once

#include <array>
#include <mutex>
#include <set>

#include <OrzmaPages.h>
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

        // These come from a program written for orzma, on a thread of its own. Nothing: the
        // keyboard goes back to the terminal.
        virtual void FocusPage(std::optional<std::wstring> instance) = 0;
        virtual void NavigatePage(std::wstring instance, ::Microsoft::Terminal::Orzma::Navigation navigation) = 0;
        virtual void TellPages(std::vector<std::wstring> instances, std::string message) = 0;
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
            if (content.program)
            {
                const auto& path = content.program->path;
                const auto it = _programs.find(path);
                return it != _programs.end() ? (it->second ? PageAnswer::Yes : PageAnswer::No) :
                       _everywhere(path)     ? PageAnswer::Yes :
                                               PageAnswer::None;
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
            if (content.program)
            {
                // A program that runs here, and not something that was printed. So a yes is for
                // all of its pages, in every terminal until Mullion ends.
                const auto& path = content.program->path;
                _programs.insert_or_assign(path, yes);
                if (yes && !path.empty())
                {
                    _everywhere(path, true);
                }
                return;
            }
            _answers.insert_or_assign(content.id, std::pair{ _subject(content), yes });
        }

        // They have no network. An address is asked for every time.
        void AllowFiles() { _allFiles = true; }
        void RefuseAll() { _nothing = true; }

    private:
        using Subject = std::array<std::wstring, 3>;
        std::map<std::wstring, std::pair<Subject, bool>> _answers;
        std::map<std::wstring, bool> _programs;
        bool _allFiles{ false };
        bool _nothing{ false };

        static bool _everywhere(const std::wstring& path, const bool add = false)
        {
            static std::mutex mutex;
            static std::set<std::wstring> allowed;
            const std::scoped_lock lock{ mutex };
            return add ? allowed.insert(path).second : allowed.contains(path);
        }

        static Subject _subject(const ::Microsoft::Terminal::RichPlacement::Content& content)
        {
            return { content.meta.type, content.meta.host, ::Microsoft::Terminal::RichPlacement::OriginOf(content.meta.url) };
        }
    };
}
