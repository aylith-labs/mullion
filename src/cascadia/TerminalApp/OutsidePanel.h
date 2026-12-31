// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What hangs from the badge in the tab row: the question a program outside is
// waiting on, what an answer led to, what was refused while nobody was there,
// the note at the first start, and the list of the latest requests
// (doc/control-pipe.md, "Asking first").
//
// It is part of the window's own content and no popup, so that showing it can't
// take the keyboard. Only two things ever move the focus into it: the shortcut
// and a key pressed inside of it. Every answer goes through _guard: it does
// nothing for 0.7 s after anything under the pointer changed, nothing for a key
// that is held down, and names the question that was on screen. The buttons look
// the same all that time. A press that didn't count is told on the line below them.
//
// A question that nobody answered stands there for a moment longer and says that
// it was refused, with everything in its place.

#pragma once

#include "../inc/OutsideControlParts.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace OutsidePanel
{
    namespace WUX = winrt::Windows::UI::Xaml;
    namespace WUXC = winrt::Windows::UI::Xaml::Controls;
    namespace MTSM = winrt::Microsoft::Terminal::Settings::Model;
    using OutsideParts::Kit;

    struct Host
    {
        std::function<void(uint64_t tab)> goToTab;
        std::function<void()> openSettings;
        // Nothing: the page as it is. A name: only that program.
        std::function<void(const winrt::hstring& program)> openActivity;
        std::function<void()> focusTerminal;
        // The keys that lead to the question, or empty.
        std::function<winrt::hstring()> shortcut;
        // The badge and the tab row should be drawn again.
        std::function<void()> changed;
        // Whether this window is the one in front. Nothing: Windows says of no
        // window that it is.
        std::function<std::optional<bool>()> inFront;
        // Whether there is a way to who started a request, and to go there.
        std::function<bool(const MTSM::OutsideOrigin& origin)> leads;
        std::function<void(const MTSM::OutsideOrigin& origin)> follow;
    };

    enum class BadgeKind
    {
        Quiet,
        Asking,
        AllAllowed,
        Refused,
    };

    struct Badge
    {
        BadgeKind kind{ BadgeKind::Quiet };
        winrt::hstring text;
        winrt::hstring number;
        winrt::hstring tip;
        // The list hangs right below it.
        bool open{ false };

        bool operator==(const Badge&) const = default;
    };

    Badge BadgeOf(const MTSM::OutsideControl& control, bool open);
    void PaintBadge(const WUXC::Button& button, const Kit& kit, const Badge& badge);

    // A question in three lines of plain text, for a notification.
    struct Notice
    {
        winrt::hstring title;
        winrt::hstring text;
        winrt::hstring reason;
    };
    Notice NoticeOf(const MTSM::OutsideQuestion& question);

    // Where there is room for it, in the coordinates of the parent.
    struct Place
    {
        double badge{ 0 };
        double width{ 0 };
        // From the edge the tab row is on to the other one.
        double height{ 0 };
        double edge{ 0 };
        // The tab row is at the bottom.
        bool up{ false };

        bool operator==(const Place&) const = default;
    };

    class Panel : public std::enable_shared_from_this<Panel>
    {
    public:
        static std::shared_ptr<Panel> Make(const MTSM::OutsideControl& control, Host host);

        const WUXC::Grid& Root() const noexcept { return _root; }

        // The engine changed. Called on the UI thread.
        void Refresh();
        // Whether questions open by themselves in this window. One window has them,
        // or the same question would stand in all of them.
        void Lead(bool leads);
        bool Leads() const noexcept { return _leads; }
        void ToggleList();
        void CloseList();
        bool IsListOpen() const noexcept { return _list; }
        // Onto the question itself, never onto a button. False: there is nothing.
        bool TakeFocus();
        void MoveTo(const Place& place);
        // The tab the question on screen is about, or 0.
        uint64_t TabAsked() const noexcept { return _tabAsked; }
        void Close();
        // Whether this is the window somebody works in.
        void Active(bool active);
        // Somebody pressed a key or clicked beside the panel. A question that is
        // over goes then. The press itself is none of its business.
        void PressedElsewhere();

    private:
        struct Result
        {
            OutsideParts::Mark mark{ OutsideParts::Mark::Check };
            winrt::hstring format;
            std::vector<winrt::hstring> pieces;
            uint64_t undo{ 0 };
        };
        struct Clock
        {
            WUXC::TextBlock text{ nullptr };
            int64_t deadline{ 0 };
        };
        // The line below the buttons of a question.
        struct Line
        {
            WUXC::TextBlock text{ nullptr };
            int64_t deadline{ 0 };
        };
        // A button that allows something, and what its tooltip says.
        struct Resting
        {
            WUXC::Control button{ nullptr };
            winrt::hstring tip;
            // That it only brings the window to the front stands there instead.
            bool behind{ false };
        };
        enum class Early
        {
            No,
            // Before the time to read was over.
            TooSoon,
            // The press that brought the window to the front, or one right after it.
            Behind,
        };
        struct Listed
        {
            MTSM::OutsideEntry entry{ nullptr };
            std::wstring key;
            uint32_t count{ 1 };
            int64_t first{ 0 };
        };

        Panel(const MTSM::OutsideControl& control, Host host);
        void _start();

        // Where a button that allows something stands, and until when a click on it
        // counts for nothing because it came to stand there only just now.
        struct Spot
        {
            double left{ 0 };
            double top{ 0 };
            double width{ 0 };
            int64_t until{ 0 };
        };

        int64_t _now() const { return _control.Now(); }
        int64_t _askedUntil() const;
        bool _isResting() const { return !_active || _now() < std::max(_restsUntil, _askedUntil()); }
        // How many of the requests a yes covers: those that were on screen long
        // enough. All of them, while none was.
        uint32_t _readyOf(const MTSM::OutsideQuestion& question) const;
        bool _mayAllow(int64_t pressed, bool byPointer, const std::wstring& key = {});
        void _rest();
        void _lookInFront();
        void _onceSeen();
        void _showRest();
        void _sayBehind(const Resting& one);
        void _tooEarly();
        winrt::hstring _again() const;
        void _tell(const winrt::hstring& text, const winrt::hstring& about);
        winrt::hstring _refusedIn(int64_t deadline) const;
        void _lookWhere();
        bool _isUnhidden(const MTSM::OutsideQuestion& question) const;
        void _notAllowing();
        void _letGo();
        void _holdScroll(std::wstring key, const WUXC::ScrollViewer& scroll);
        void _scrollBack(std::wstring_view prefix);
        WUX::FrameworkElement _hideSecrets(const WUX::FrameworkElement& content, const WUXC::Panel& notes, bool isShown, bool blocks, std::wstring key, std::function<void(Panel&)> toggle);
        void _onTimer();
        void _later(std::function<void()> action);

        void _draw(bool rows);
        void _layOut();
        std::wstring _shape() const;
        std::wstring _parts() const;
        const MTSM::OutsideQuestion* _current() const;
        // The one on screen, whether it can still be answered or not.
        const MTSM::OutsideQuestion* _onScreen() const;
        void _dropOver();
        void _closeOver();
        std::vector<MTSM::OutsideEntry> _endedOf(const MTSM::OutsideQuestion& question) const;
        // 0: there is room for everything. 1: a row of the list needs a second
        // line. 2: the first card too. 3: every row needs a third.
        int _narrow() const;
        // What there is for the text of a question, in a line of its own.
        double _textWidth() const;
        void _guard(const WUXC::Primitives::ButtonBase& button, std::wstring key, bool rests, std::function<void(Panel&)> action);
        WUXC::Button _button(std::wstring_view style, const winrt::hstring& text, const winrt::hstring& tip, std::wstring key, bool rests, std::function<void(Panel&)> action);
        WUXC::Button _icon(OutsideParts::Mark mark, const winrt::hstring& name, std::wstring key, bool rests, std::function<void(Panel&)> action);
        WUXC::MenuFlyoutItem _item(const winrt::hstring& text, const winrt::hstring& right, bool rests, std::function<void(Panel&)> action);
        void _openMenu(const WUX::FrameworkElement& at, const WUXC::MenuFlyout& menu);

        std::optional<std::wstring> _focusedKey() const;
        void _toTerminal();
        WUX::FocusState _focusLook() const noexcept;
        void _onKey(const WUX::Input::KeyRoutedEventArgs& e);
        void _announce();

        WUX::FrameworkElement _question(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _title(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _what(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _asks(const MTSM::OutsideQuestion& question);
        WUXC::Button _tabLine(const MTSM::OutsideRequest& request, std::wstring key, double less);
        WUX::FrameworkElement _lineOf(const MTSM::OutsideQuestion& question);
        WUXC::Button _nextTime(const std::vector<MTSM::OutsideEntry>& entries, std::wstring key);
        WUX::FrameworkElement _whole(const WUX::FrameworkElement& content, std::wstring key);
        void _addNotes(const WUXC::StackPanel& to, const MTSM::OutsideRequest& request);
        WUXC::TextBlock _stops(const MTSM::OutsideRequest& request);
        WUX::FrameworkElement _answersOf(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _detailsOf(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _othersOf(const MTSM::OutsideQuestion& question);
        WUX::FrameworkElement _resultLine();
        WUX::FrameworkElement _away();
        WUX::FrameworkElement _firstStart();
        WUX::FrameworkElement _listHeading();
        WUX::FrameworkElement _allAllowed();
        void _drawRows();
        void _addRows();
        const Listed* _listed(const std::wstring& key) const;
        void _fillRow(const Listed& row, const WUXC::Border& box);
        void _toggleRow(const std::wstring& key);
        void _drawRow(const std::wstring& key);
        void _forgetInside(const std::wstring& key);
        WUXC::Button _row(const Listed& row);
        WUX::FrameworkElement _opened(const Listed& row);
        WUX::FrameworkElement _outcome(const OutsideParts::Verdict& verdict) const;
        WUXC::TextBlock _typed(const MTSM::OutsideRequest& request, double size, bool withoutLast = false);
        WUXC::TextBlock _timeLeft(int64_t deadline);
        winrt::hstring _when(int64_t when) const;
        winrt::hstring _resultText() const;
        WUX::FrameworkElement _count(uint32_t count) const;
        MTSM::OutsideProgram _ruleOf(const MTSM::OutsideEntry& entry) const;

        void _answer(uint64_t question, uint32_t revision, MTSM::OutsideAnswer answer);

        MTSM::OutsideControl _control;
        Host _host;
        std::optional<Kit> _kit;
        bool _contrast{ false };

        WUXC::Grid _root{ nullptr };
        WUXC::Border _plate{ nullptr };
        std::vector<WUXC::Border> _shadows;
        WUXC::ContentControl _frame{ nullptr };
        WUXC::ScrollViewer _top{ nullptr };
        WUXC::ScrollViewer _rows{ nullptr };
        WUXC::StackPanel _rowsPanel{ nullptr };
        WUX::DispatcherTimer _timer{ nullptr };
        WUXC::MenuFlyout _menu{ nullptr };

        std::vector<MTSM::OutsideQuestion> _questions;
        // The one that stood here when its time was over.
        std::optional<MTSM::OutsideQuestion> _over;
        // Until when it stays. 0: nobody has been here since.
        int64_t _overUntil{ 0 };
        int64_t _overSince{ 0 };
        std::vector<MTSM::OutsideEntry> _refused;
        std::vector<Listed> _entries;
        size_t _drawn{ 0 };

        bool _leads{ false };
        bool _list{ false };
        bool _closed{ false };
        bool _details{ false };
        bool _reasonOpen{ false };
        bool _group{ true };
        bool _absolute{ false };
        bool _firstLater{ false };
        // The programs on the first card that have nothing to choose.
        bool _firstOpen{ false };
        // The keyboard is in here because somebody uses it here, not because of a click.
        bool _byKeys{ false };
        uint64_t _shown{ 0 };
        // The question that was drawn as over.
        uint64_t _ended{ 0 };
        uint64_t _tabAsked{ 0 };
        uint64_t _announced{ 0 };
        // Rows that are open, those of them whose reason is, and those in which
        // somebody asked to see what streamer mode hides.
        std::set<std::wstring> _openRows;
        std::set<std::wstring> _openReasons;
        std::set<std::wstring> _unhiddenRows;
        // What each row stands in: the button, and below it what a press opens.
        std::unordered_map<std::wstring, WUXC::Border> _rowBoxes;
        std::optional<Result> _result;
        // What was ticked or unticked by hand at the first start.
        std::map<uint64_t, bool> _picks;

        int64_t _restsUntil{ 0 };
        uint32_t _restTurn{ 0 };
        bool _active{ true };
        // Since when this window is in front, if it came there while this was open.
        int64_t _frontSince{ 0 };
        // A press that didn't count, and until when the line says so.
        Early _early{ Early::No };
        int64_t _earlyUntil{ 0 };
        // The question that stands there, in the version that was drawn.
        uint64_t _drawnQuestion{ 0 };
        uint32_t _drawnRevision{ 0 };
        // What streamer mode hides and somebody asked to see: which requests of a
        // question, and which other card.
        std::unordered_set<uint64_t> _unhiddenAsks;
        std::wstring _unhidden;
        // Something that would be allowed is hidden now. Nobody can say yes to that.
        bool _hidden{ false };
        bool _hiding{ false };
        std::unordered_map<std::wstring, Spot> _spots;
        // As tall and as wide as it has been for this question. A request that comes
        // and goes would move the buttons each time.
        double _upper{ 0 };
        double _lower{ 0 };
        double _onceWidth{ 0 };
        // Long texts, and how far down in them somebody is.
        std::unordered_map<std::wstring, WUXC::ScrollViewer> _scrolls;
        std::unordered_map<std::wstring, double> _offsets;
        // The person's own last answer: a double click is one answer.
        int64_t _answeredAt{ 0 };
        uint32_t _ready{ 0 };
        std::wstring _lastShape;
        std::wstring _lastTop;
        double _lastLeft{ -1 };
        double _lastWidth{ 0 };
        // How tall the list is above a tab row at the bottom: it would grow under
        // the pointer.
        double _listTall{ 0 };
        int _drawnNarrow{ 0 };
        Place _place;
        double _wanted{ 496 };

        // What of the drawing changes by itself.
        std::vector<Clock> _clocks;
        std::optional<Line> _line;
        std::unordered_map<std::wstring, Resting> _resting;
        // The names of tabs, and how much of the line isn't theirs.
        std::vector<std::pair<WUXC::TextBlock, double>> _tabNames;
        std::vector<WUXC::Button> _answers;
        std::unordered_map<std::wstring, winrt::weak_ref<WUXC::Control>> _keys;
    };
}
