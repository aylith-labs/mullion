// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Settings, Outside control, below the cards: the programs that were answered
// for good, as a list with the details of one beside it. Built in code from
// ../inc/OutsideControlParts.h, so that a program looks here like it does in
// the question. OutsideControlPage puts it on the page.

#pragma once

#include "../inc/OutsideControlParts.h"

namespace OutsideSettings
{
    namespace WUX = winrt::Windows::UI::Xaml;
    namespace WUXC = winrt::Windows::UI::Xaml::Controls;
    namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;

    struct Host
    {
        // What to look for in the activity log.
        std::function<void(const winrt::hstring&)> showActivity;
        std::function<void()> askTest;
        // Lets somebody choose a file, and hands its path to Add.
        std::function<void()> chooseFile;
    };

    class Programs : public std::enable_shared_from_this<Programs>
    {
    public:
        static std::shared_ptr<Programs> Make(const MTSM::OutsideControl& control, Host host);

        const WUXC::Grid& Root() const noexcept { return _root; }
        // UI thread. Draws only what is no longer true.
        void Refresh();
        // Whether a test question would be asked at all.
        void CanAsk(bool can);
        // Reads the file elsewhere, then selects the program.
        winrt::fire_and_forget Add(winrt::hstring path);

    private:
        enum class Show
        {
            All,
            Allowed,
            Blocked
        };
        enum class Fit
        {
            Unknown,
            Wide,
            Middle,
            Narrow
        };

        Programs(const MTSM::OutsideControl& control, Host host);
        void _wire();
        template<typename F>
        auto _with(F&& action);

        void _resize(double width);
        void _drawHead(bool none);
        void _drawEmpty();
        void _drawList();
        void _drawDetails();
        void _select(uint64_t id, bool focus);
        void _step(int32_t by);
        bool _matches(const MTSM::OutsideProgram& program) const;
        std::optional<MTSM::OutsideProgram> _selected() const;
        void _openAdd(const WUXC::Button& at);
        winrt::fire_and_forget _makeKey();
        void _say(const winrt::hstring& text);
        std::optional<OutsideParts::Kit> _kit;

        MTSM::OutsideControl _control;
        Host _host;
        WUXC::Grid _root;
        WUXC::StackPanel _head;
        WUXC::Border _heading;
        WUXC::TextBox _find;
        WUXC::Border _findFrame;
        WUXC::Border _findSign;
        WUXC::Border _shows;
        WUXC::Border _adds;
        WUXC::Border _problem;
        WUXC::Border _box;
        WUXC::Grid _split;
        WUXC::Border _columns;
        WUXC::ScrollViewer _scroll;
        WUXC::StackPanel _list;
        WUXC::Border _detailsFrame;
        WUXC::ScrollViewer _details;
        WUXC::Border _limits;

        std::vector<MTSM::OutsideProgram> _programs;
        Show _show{ Show::All };
        Fit _fit{ Fit::Unknown };
        uint64_t _chosen{ 0 };
        bool _canAsk{ true };
        bool _none{ true };
        // What is drawn right now, to leave alone what wouldn't change.
        std::wstring _headDrawn;
        std::wstring _listDrawn;
        std::wstring _detailsDrawn;
    };
}
