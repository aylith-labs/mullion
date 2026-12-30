// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Settings, Activity, while it shows the requests of programs outside: the row
// of filters and the list, one line for each request and all about it on
// request. Built in code from ../inc/OutsideControlParts.h, so that a request
// looks here like it did when it was asked about. What is in the list, and what
// a filter does, is ActivityViewModel's.

#pragma once

#include "../inc/ActivityLogReader.h"
#include "../inc/OutsideControlParts.h"

#include <set>
#include <unordered_map>

namespace OutsideSettings
{
    namespace WUX = winrt::Windows::UI::Xaml;
    namespace WUXC = winrt::Windows::UI::Xaml::Controls;
    namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;

    // What nobody answered was refused, so there is nothing else.
    enum class Answers : int32_t
    {
        All,
        Allowed,
        Refused,
    };

    // Allowed or Refused.
    Answers AnswersOf(const ::Microsoft::Terminal::ActivityLog::ReadEntry& entry) noexcept;

    // Whether what stands under "Result" has this in it, all in lower case: the log
    // itself only says "noAnswer". `known` keeps the words between two calls.
    bool SaysResult(const ::Microsoft::Terminal::ActivityLog::ReadEntry& entry, const std::wstring& needle, std::unordered_map<std::wstring, std::wstring>& known);

    // One line: a request, or several that are the same in what is named here.
    struct Line
    {
        ::Microsoft::Terminal::ActivityLog::ReadEntry newest;
        uint32_t count{ 1 };
        std::wstring oldest;
        bool sameProgram{ true };
        bool sameRequest{ true };
        bool sameAnswer{ true };
    };

    struct Shown
    {
        std::vector<Line> lines;
        std::vector<winrt::hstring> kinds;
        int32_t kind{ 0 };
        winrt::hstring find;
        Answers answers{ Answers::All };
        // Of what the other filters leave, in the order of Answers.
        std::array<size_t, 3> counts{};
        bool filters{ false };
        bool absoluteTime{ false };
        // When the oldest request was that has an answer. 0: none has.
        std::wstring firstAnswered;
    };

    struct RequestsHost
    {
        std::function<void(const winrt::hstring&)> find;
        std::function<void(int32_t)> kind;
        std::function<void(Answers)> answers;
        std::function<void(bool)> filters;
    };

    class Requests : public std::enable_shared_from_this<Requests>
    {
    public:
        static std::shared_ptr<Requests> Make(const MTSM::OutsideControl& control, RequestsHost host);

        const WUXC::Grid& Head() const noexcept { return _head; }
        const WUXC::Border& List() const noexcept { return _box; }
        void Show(Shown shown);

    private:
        Requests(const MTSM::OutsideControl& control, RequestsHost host);
        void _wire();
        template<typename F>
        auto _with(F&& action);

        void _arrange(double width);
        double _timeWidth() const;
        WUXC::Grid _columnsOf() const;
        void _fit();
        void _draw();
        void _drawHead();
        void _addLines();
        WUX::FrameworkElement _line(size_t at);
        void _toggle(size_t at, const WUXC::StackPanel& holder);
        WUX::FrameworkElement _opened(size_t at);
        MTSM::OutsideRequest _requestOf(const Line& line) const;
        MTSM::OutsideHost _hostOf(const Line& line) const;
        winrt::hstring _nameOf(const Line& line) const;
        OutsideParts::Verdict _verdictOf(const Line& line) const;
        winrt::hstring _when(const std::wstring& timestamp) const;
        bool _isBefore(const Line& line) const;

        std::optional<OutsideParts::Kit> _kit;
        MTSM::OutsideControl _control;
        RequestsHost _host;
        Shown _shown;

        WUXC::Grid _head;
        WUXC::TextBox _find;
        WUXC::Border _findSign;
        WUXC::ComboBox _kinds;
        WUXC::Border _answers;
        WUXC::Primitives::ToggleButton _filters;

        WUXC::Border _box;
        WUXC::Border _columns;
        WUXC::ScrollViewer _scroll;
        WUXC::StackPanel _list;
        WUXC::ScrollViewer _page{ nullptr };
        WUXC::ScrollViewer::SizeChanged_revoker _pageSized;

        // What programs that Windows knows are called, by the path of their file.
        std::map<std::wstring, winrt::hstring> _products;
        size_t _drawn{ 0 };
        std::wstring _headDrawn;
        // The lines that are open, to open them again when the list is drawn anew,
        // and those of them whose reason is.
        std::set<std::wstring> _open;
        std::set<std::wstring> _reasonsOpen;
        bool _wrapped{ false };
        bool _narrow{ false };
        bool _setting{ false };
    };
}
