// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The card that opens at a link in a terminal pane: one line that unfolds into the full
// card. TermControl decides when one opens and goes away; a card draws itself, asks for
// its own preview, and can be resized, moved and kept open. Several can be up in a pane
// at once, all but one of them pinned.
//
//   LinkCard.cpp         opening, requests, size and place, dragging, keys
//   LinkCard.View.cpp    the parts everything is made of, the first line, the rows
//   LinkCard.Body.cpp    the full card, its tabs, menus and actions
//   LinkCard.Pane.cpp    the card that fills the link preview pane
//   LinkCard.Editor.cpp  the editor for the rows, and lists with a filter

#pragma once

#include "LinkCard.g.h"
#include "HyperlinkRules.h"
#include "LinkCardIcons.h"
#include "LinkCardLayout.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // An exception that leaves a XAML event handler or a timer ends the process. A card that
    // could not do something is no reason to take every pane with it.
    template<typename Handler>
    auto Guarded(Handler handler)
    {
        return [handler = std::move(handler)](auto&&... args) mutable {
            try
            {
                handler(std::forward<decltype(args)>(args)...);
            }
            CATCH_LOG();
        };
    }

    // A link and everything known about it. A pinned card keeps its own, however far the
    // pointer has gone since.
    struct LinkContext
    {
        winrt::hstring uri;
        EffectiveHyperlinkTooltipSettings settings;
        Control::HyperlinkPreview preview{ nullptr };
    };

    // What Open acts on and what the two copy commands put on the clipboard. `file` is what
    // the link names when it is a file: a path, or a remote file:// address.
    winrt::hstring LinkTarget(const LinkContext& link, const winrt::hstring& file, const Control::IHyperlinkPreviewProvider& provider);
    winrt::hstring LinkCopyText(const LinkContext& link, const winrt::hstring& file, const Control::IHyperlinkPreviewProvider& provider);
    winrt::hstring LinkCopyPath(const winrt::hstring& file);
    // The path a link names on this machine or in this WSL distribution, or empty.
    winrt::hstring LinkFile(const LinkContext& link, std::wstring_view distribution);
    bool CopyToClipboard(const winrt::hstring& text);

    // What a card needs from the pane it is in.
    struct LinkCardHost
    {
        Control::IHyperlinkPreviewProvider provider{ nullptr };
        uint64_t window{ 0 };
        // Opened from a link in another card. It goes when that one goes, so it has no pin.
        bool nested{ false };
        // How many cards it was opened from.
        int32_t depth{ 0 };

        std::function<Control::IControlSettings()> settings;
        // The WSL distribution of the pane, for a file on another machine.
        std::function<winrt::hstring()> distribution;
        // The path or remote file:// address this link names, or empty.
        std::function<winrt::hstring(const LinkContext&)> file;
        // The address Open acts on, and what the two copy commands put on the clipboard.
        std::function<winrt::hstring(const LinkContext&)> target;
        std::function<winrt::hstring(const LinkContext&)> copyLink;
        std::function<winrt::hstring(const LinkContext&)> copyPath;

        // Opens an address the way a click in the terminal does, prompt included.
        std::function<void(const winrt::hstring&)> open;
        // A built-in action id ("open", "copyLink", "showInPane", ...) or one of "actions".
        std::function<void(const LinkContext&, const winrt::hstring&)> act;
        std::function<bool(const winrt::hstring&)> copy;
        // Empty where the settings cannot be opened at a rule.
        std::function<void(const LinkContext&)> editRule;

        // The card wants to be gone: take it out of the pane.
        std::function<void()> close;
        std::function<void()> focusTerminal;
        // The pointer is over the card or not. TermControl owns the timer that hides it.
        std::function<void(bool)> hover;
        // This key was the card's: its repeats and its release are not the terminal's.
        std::function<void(Windows::System::VirtualKey)> keyTaken;
    };

    // Where the link is, in the pane's own coordinates.
    struct LinkPlace
    {
        ::Microsoft::Terminal::LinkCard::Box link;
        ::Microsoft::Terminal::LinkCard::Extent pane;
        // Where the pointer was. Without one the keyboard opened the card.
        std::optional<double> pointer;
    };

    // In the order of the elements in LinkCard.xaml's Tones.
    enum class Tone : uint32_t
    {
        Text,
        Quiet,
        Surface,
        Band,
        Edge,
        Divider,
        Control,
        ControlHover,
        ControlEdge,
        FieldEdge,
        Hover,
        Press,
        Accent,
        OnAccent,
        Placeholder,
        Need,
        GrayBack,
        GrayText,
        GreenBack,
        GreenText,
        PurpleBack,
        PurpleText,
        YellowBack,
        YellowText,
        BlueBack,
        BlueText,
        RedBack,
        RedText,
        Shadow,
        BadgeBack,
        BadgeText,
    };

    struct LinkCard : LinkCardT<LinkCard>
    {
        LinkCard();

        // Called once, after the card has been put in the pane.
        void Open(LinkContext link, LinkCardHost host, const LinkPlace& place);
        // Hides the secrets in it, or shows them again.
        void FollowStreamerMode();
        void PaneChanged(const ::Microsoft::Terminal::LinkCard::Extent& pane);
        void Close();

        // A card on a settings page, see LinkCard.idl.
        void ShowSample(const Control::HyperlinkPreview& preview, bool fullCard);
        void EditSample(const Control::HyperlinkPreview& preview, const winrt::hstring& kindLabel, const Windows::Foundation::Collections::IVector<Windows::Foundation::Collections::IVector<winrt::hstring>>& rows);
        Windows::Foundation::Collections::IVector<Windows::Foundation::Collections::IVector<winrt::hstring>> SampleRows() const;
        til::typed_event<Control::LinkCard, Windows::Foundation::IInspectable> SampleRowsChanged;

        // The link preview pane, see LinkCard.idl.
        void FillPane(const Control::IHyperlinkPreviewProvider& provider, uint64_t window);
        void LinkSettings(const Control::IControlSettings& settings);
        void ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath);
        void HoverLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath, bool preferred);
        void EndHover();
        winrt::hstring Title() const;
        bool IsFollowing() const noexcept { return _inPane && _inPane->following; }
        til::typed_event<Control::LinkCard, Windows::Foundation::IInspectable> TitleChanged;
        til::typed_event<Control::LinkCard, Windows::Foundation::IInspectable> FollowingChanged;
        til::typed_event<Control::LinkCard, Control::EditHyperlinkRuleRequestedEventArgs> EditRuleRequested;
        til::typed_event<Control::LinkCard, Windows::Foundation::IInspectable> CloseRequested;

        const LinkContext& Link() const noexcept { return _link; }
        bool IsPinned() const noexcept { return _pinned; }
        bool IsEditing() const noexcept { return _editor.has_value(); }
        // The full card, not the one line.
        bool IsUnfolded() const noexcept { return _open; }
        // Whether the pointer leaving, or a click elsewhere in the pane, may close it.
        bool CanHide() const;
        // Whether the card of another link may take its place.
        bool CanReplace() const;
        bool CanDismiss() const;
        // A menu is open, something is typed or on its way, or a page is being read.
        bool IsInUse() const;
        // The link of this card, which is pinned, is being pointed at: show which card it is.
        void PointedAt(bool on);
        bool ContainsFocus() const;
        // The same, but not when it only has it because something in it was clicked.
        bool HasKeyboard() const;
        // The service's own page is up: something being read, with a browser behind it.
        bool ShowsPage() const;
        void PutPageAway();
        // Something that cannot be had again by pointing at the link: a form, rows that are
        // being arranged, a change that is on its way.
        bool HasWork() const noexcept { return _acting || _form || _editor; }
        // The pane left the window: another tab is in front, or it is being moved.
        void PaneLeft();
        // Whether a character that arrives while the keyboard is here is meant for the shell.
        bool TypingIsForShell();
        // Moves the keyboard to the first thing worth pressing.
        bool FocusFirst();
        // Esc while something is being dragged, which can happen with the keyboard still
        // in the terminal. False when nothing is.
        bool CancelDrag();

    private:
        using Extent = ::Microsoft::Terminal::LinkCard::Extent;
        using Glyph = ::Microsoft::Terminal::LinkCard::Glyph;
        using Grip = ::Microsoft::Terminal::LinkCard::Grip;
        using RowEditor = ::Microsoft::Terminal::LinkCard::RowEditor;
        using Shape = ::Microsoft::Terminal::LinkCard::Shape;
        using Side = ::Microsoft::Terminal::LinkCard::Side;

        using UIElement = Windows::UI::Xaml::UIElement;
        using FrameworkElement = Windows::UI::Xaml::FrameworkElement;
        using TextBlock = Windows::UI::Xaml::Controls::TextBlock;
        using Button = Windows::UI::Xaml::Controls::Button;
        using ButtonBase = Windows::UI::Xaml::Controls::Primitives::ButtonBase;
        using StackPanel = Windows::UI::Xaml::Controls::StackPanel;
        using Grid = Windows::UI::Xaml::Controls::Grid;
        using Border = Windows::UI::Xaml::Controls::Border;
        using PointerArgs = Windows::UI::Xaml::Input::PointerRoutedEventArgs;
        using KeyArgs = Windows::UI::Xaml::Input::KeyRoutedEventArgs;
        using ClickHandler = std::function<void(LinkCard&)>;

        enum class Mode
        {
            Ready,
            Loading,
            Failed,
            SignedOut,
        };
        // Something done with the pointer can leave it outside the card. The card then
        // waits for it to come back before leaving counts again.
        enum class Stay
        {
            No,
            UntilBack,
            UntilLeftAndBack,
        };

#pragma region LinkCard.cpp
        void _hookEvents();
        void _beginSample(const Control::HyperlinkPreview& preview);
        double _sampleWidth() const;
        void _layoutSample();
        void _request();
        safe_void_coroutine _fetchPreview(bool refresh);
        safe_void_coroutine _fetchWebPage(Control::HyperlinkWebAllow allow);
        safe_void_coroutine _fetchWebImages();
        safe_void_coroutine _fetchPicture(winrt::hstring path, Windows::Storage::Streams::IBuffer bytes);
        void _wantPicture();
        safe_void_coroutine _readIcon(Windows::Storage::Streams::IBuffer bytes);
        safe_void_coroutine _fetchTab(winrt::hstring key);
        void _arrived(const Control::HyperlinkPreview& preview);
        safe_void_coroutine _fetchRest();
        void _restArrived(const Control::HyperlinkPreview& preview);
        std::pair<winrt::hstring, winrt::hstring> _webProblem() const;
        void _useWebPreview(bool arrived);
        void _cancel();
        Control::HyperlinkPreview _fileShell(const winrt::hstring& path) const;

        void _decideSide();
        double _fullHeight() const;
        winrt::hstring _problem() const;

        Shape _shape() const;
        bool _isLink() const { return _shape() == Shape::Link; }
        bool _isFile() const;
        // A file by its path. One that a web address leads to is opened, copied and named by
        // that address, and is never looked for on this machine.
        bool _isPath() const { return _isFile() && !_link.preview.WebPage(); }
        // The page itself is what somebody wants to see, not what it says about itself.
        bool _startsWithPage() const;
        bool _isSlack() const;
        bool _refused() const;
        bool _hasViewer() const;
        bool _isLine() const { return !_open; }
        // A pane has room for what is one line in a card.
        bool _unfolds() const { return _inPane || !_isLink(); }
        bool _canOpen() const;
        bool _startsOpen() const;
        void _rememberOpen();
        bool _keepsHeight() const;
        Extent _savedSize(Shape shape, bool line) const;

        void _draw();
        void _drawArrived();
        void _menuClosed();
        void _layout();
        double _layoutLine(double width);
        void _afterLayout();
        void _toggle(bool byPointer);
        void _animateFrom(const Extent& from, double fromLeft, double fromTop, const std::array<std::optional<double>, 4>& spots, const UIElement& leaving);
        void _endAnimation();
        std::array<std::optional<double>, 4> _spots();
        void _place(double left, double top, double width, double height);
        void _moveTo(double left, double top);

        void _buildGrips();
        void _placeGrips();
        void _showBadge(bool show, std::chrono::milliseconds hideAfter = {});
        void _gripPressed(const Grip& grip, const FrameworkElement& element, const PointerArgs& e);
        void _dragMoved(const PointerArgs& e);
        void _dragEnded(const PointerArgs& e, bool lost);
        void _putBack();
        void _resizeTo(const ::Microsoft::Terminal::LinkCard::Resized& to);
        void _saveSize();
        void _resetSize();
        bool _gripKey(Windows::System::VirtualKey key, bool shift);
        bool _moveKey(Windows::System::VirtualKey key, bool shift);
        void _endMoving(bool back);

        void _keyDown(const KeyArgs& e);
        bool _escape();
        void _linePressed(const PointerArgs& e);
        void _lineMoved(const PointerArgs& e);
        void _lineReleased(const PointerArgs& e);
        Windows::UI::Xaml::DependencyObject _focusedPart() const;
        bool _isForShell(const KeyArgs& e);
        void _focusLine(Windows::UI::Xaml::FocusState state = Windows::UI::Xaml::FocusState::Keyboard);
        // After the menu that asked for it has closed and given the keyboard back.
        void _later(ClickHandler what);
        void _trackPointer(const PointerArgs& e);
        void _waitForPointer();
        void _requestClose(bool focusTerminal);
        void _togglePin();
        void _say(const winrt::hstring& text);
        bool _isDark() const;
        static bool _motion();
#pragma endregion

#pragma region LinkCard.View.cpp
        Windows::UI::Xaml::Media::Brush _brush(Tone tone);
        Windows::UI::Xaml::Style _style(std::wstring_view key);
        FrameworkElement _icon(Glyph glyph, Tone tone, double size = 16);
        TextBlock _text(const winrt::hstring& text, Tone tone, double size = 14, bool strong = false, double lineHeight = 0);
        TextBlock _valueText(const winrt::hstring& label, const winrt::hstring& value, Tone tone);
        using ImageSource = Windows::UI::Xaml::Media::ImageSource;
        ImageSource _keptImage(const std::wstring& key, const std::function<ImageSource()>& load, const Windows::Storage::Streams::IBuffer& bytes = nullptr);
        ImageSource _imageFromUri(const winrt::hstring& uri);
        ImageSource _imageFromBytes(const Windows::Storage::Streams::IBuffer& bytes, int32_t decodeHeight);
        FrameworkElement _bitmap(const ImageSource& source, double width, double height);
        FrameworkElement _serviceIcon(const winrt::hstring& path);
        FrameworkElement _avatar(const winrt::hstring& name, const winrt::hstring& uri, double size);
        FrameworkElement _ring(const winrt::hstring& name);
        FrameworkElement _bar(double percent);
        struct Labelled
        {
            Button button{ nullptr };
            TextBlock label{ nullptr };
        };
        Labelled _button(std::wstring_view style, std::wstring_view key, std::optional<Glyph> glyph, const winrt::hstring& label, const winrt::hstring& tip, ClickHandler click);
        Button _iconButton(std::wstring_view key, Glyph glyph, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click);
        Labelled _copyButton(std::wstring_view key, const winrt::hstring& label, bool iconOnly);
        void _flashCopied(const winrt::hstring& key, bool ok);
        void _showCopied(bool copied, bool ok);
        Windows::UI::Xaml::Controls::HyperlinkButton _linkButton(std::wstring_view key, const FrameworkElement& content, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click);
        FrameworkElement _addressLink(std::wstring_view key, const TextBlock& text, const winrt::hstring& address, const winrt::hstring& tip, const winrt::hstring& label = {});
        void _onClick(const ButtonBase& button, std::wstring_view key, ClickHandler click);
        void _remember(const Windows::UI::Xaml::Controls::Control& control, std::wstring_view key);
        static void _tip(const Windows::UI::Xaml::DependencyObject& element, const winrt::hstring& text);
        void _tipWhenCut(const TextBlock& text, const winrt::hstring& full, const winrt::hstring& always = {});
        void _name(const Windows::UI::Xaml::DependencyObject& element, const winrt::hstring& name);

        static bool _isWeb(std::wstring_view text);
        winrt::hstring _ago(const Windows::Foundation::DateTime& when, Control::HyperlinkTimeKind kind = Control::HyperlinkTimeKind::None) const;
        static winrt::hstring _exact(const Windows::Foundation::DateTime& when);
        TextBlock _agoText(const Windows::Foundation::DateTime& when, Control::HyperlinkTimeKind kind, Tone tone);
        winrt::hstring _service() const;
        winrt::hstring _openName() const;
        winrt::hstring _openTip() const;
        winrt::hstring _numberTip() const;
        winrt::hstring _crumb() const;
        winrt::hstring _address() const;

        void _buildLine();
        void _buildWebLine();
        bool _isKnownPage() const;
        FrameworkElement _askButtons();
        FrameworkElement _fileFacts();
        FrameworkElement _logo();
        FrameworkElement _pageIcon(const Windows::Storage::Streams::IBuffer& bytes);
        void _tileIcon();
        void _addHost(const winrt::hstring& host, std::wstring what = {});
        FrameworkElement _state();
        FrameworkElement _foldButton();
        FrameworkElement _pinButton();
        FrameworkElement _need();
        FrameworkElement _undoButton(bool onLine);
        TextBlock _addressText(const winrt::hstring& address);
        void _addText(const FrameworkElement& element, int yields);
        void _addTail(const FrameworkElement& element, double top);
        void _addLead(const FrameworkElement& element, double top);

        FrameworkElement _buildRows();
        void _fitRows(double width);
        double _rowsWidth() const;
#pragma endregion

#pragma region LinkCard.Body.cpp
        struct TabInfo
        {
            winrt::hstring key;
            winrt::hstring label;
            int32_t count{ 0 };
        };
        FrameworkElement _buildFull();
        FrameworkElement _buildHead();
        FrameworkElement _buildForm();
        FrameworkElement _buildTabs();
        FrameworkElement _buildFoot();
        FrameworkElement _buildSay();
        FrameworkElement _buildPictureBox();
        FrameworkElement _buildWarning();
        FrameworkElement _bodyFor(const winrt::hstring& tab);
        FrameworkElement _details();
        FrameworkElement _fields(const std::vector<Control::HyperlinkPreviewField>& fields, bool address);
        FrameworkElement _comments(const Control::HyperlinkPreviewTab& tab, bool heading);
        FrameworkElement _prose(const winrt::hstring& text, const winrt::hstring& format);
        FrameworkElement _message();
        FrameworkElement _webPage();
        FrameworkElement _value(const Control::HyperlinkPreviewField& field);
        void _fillArea();
        FrameworkElement _fade(const Windows::UI::Xaml::Controls::ScrollViewer& scroll, const FrameworkElement& body);
        void _emptyArea();
        winrt::hstring _ledTo() const;
        struct HeldText
        {
            Windows::UI::Xaml::DependencyObject text{ nullptr };
            Windows::UI::Xaml::Documents::TextPointer start{ nullptr };
            Windows::UI::Xaml::Documents::TextPointer end{ nullptr };
        };
        HeldText _holdText();
        void _returnToText(const HeldText& held);
        void _pointerCame(const PointerArgs& e);
        void _layoutFull(double width);
        void _arrangeWebPage();
        void _showPage();
        int32_t _commentCount() const;
        FrameworkElement _wait(const winrt::hstring& text, bool bars);
        FrameworkElement _sayText(const winrt::hstring& text);
        bool _isPicture() const;
        std::vector<TabInfo> _tabs() const;
        Control::HyperlinkPreviewTab _tab(const winrt::hstring& key) const;
        void _showTab(const winrt::hstring& key, bool focus);
        void _hidePage();

        void _openLink();
        void _openMenu(const FrameworkElement& at, const Windows::UI::Xaml::Controls::MenuFlyout& menu, std::optional<Windows::Foundation::Point> point = std::nullopt);
        void _watchFlyout(const Windows::UI::Xaml::Controls::Primitives::FlyoutBase& flyout);
        void _addItem(const Windows::UI::Xaml::Controls::MenuFlyout& menu, wchar_t icon, const winrt::hstring& text, ClickHandler click, const winrt::hstring& right = {}, bool enabled = true);
        void _showMore(const FrameworkElement& at, std::optional<Windows::Foundation::Point> point = std::nullopt);
        void _showWhen(const FrameworkElement& at);
        void _showChoices(const winrt::hstring& actionKey, const FrameworkElement& at);
        Control::HyperlinkPreviewAction _action(const winrt::hstring& key) const;
        winrt::hstring _stateFor(const winrt::hstring& actionKey) const;
        void _choose(const winrt::hstring& actionKey, const winrt::hstring& optionId);
        safe_void_coroutine _runAction(winrt::hstring actionKey, winrt::hstring choiceId, Windows::Foundation::Collections::IMap<winrt::hstring, winrt::hstring> values, std::optional<winrt::hstring> was);
        void _copyText(const winrt::hstring& text, const winrt::hstring& flash = {});
#pragma endregion

#pragma region LinkCard.Pane.cpp
        // The width of the text in a pane that is wider than anybody reads.
        double _textWidth(double width) const;
        void _layoutInPane();
        void _showLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath);
        void _leaveLink();
        void _tellTitle();
        bool _canRefresh() const;
        void _refresh();
        void _pinLink();
        void _follow();
        void _leavePage();
        FrameworkElement _paneToggle(std::wstring_view key, Glyph glyph, bool on, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click);
        void _addPaneButtons();
        void _buildEmptyLine();
        FrameworkElement _followingLine();
        FrameworkElement _linkBody();
        FrameworkElement _fileView();
#pragma endregion

#pragma region LinkCard.Editor.cpp
        struct PickItem
        {
            winrt::hstring id;
            winrt::hstring label;
            winrt::hstring right;
            winrt::hstring group;
            bool used{ false };
        };
        void _startEditing();
        void _endEditing(bool save);
        void _redrawEditor(bool focus = true);
        void _tellRows();
        static Windows::Foundation::Collections::IVector<Windows::Foundation::Collections::IVector<winrt::hstring>> _rowList(const RowEditor::Rows& rows);
        Windows::Foundation::Collections::IVector<Control::HyperlinkPreviewField> _catalog() const;
        FrameworkElement _buildEditor();
        FrameworkElement _editorRow(size_t row);
        void _focusField();
        bool _editorKey(Windows::System::VirtualKey key, bool shift, const KeyArgs& e);
        void _showFieldMenu(const FrameworkElement& at);
        void _pickField(const FrameworkElement& at, size_t row, size_t column, bool replace);
        void _pick(const FrameworkElement& at, std::vector<PickItem> items, bool fields, std::function<void(LinkCard&, const winrt::hstring&)> chosen);
        void _fieldPressed(const FrameworkElement& field, size_t row, size_t column, const PointerArgs& e);
        void _fieldMoved(const PointerArgs& e);
        void _fieldDropped(bool back);
        winrt::hstring _fieldValue(std::wstring_view key) const;
        Control::HyperlinkPreviewField _field(std::wstring_view key) const;
        winrt::hstring _fieldLabel(std::wstring_view key) const;
        winrt::hstring _kinds() const;
        double _editorWidth() const;
        RowEditor::Rows _savedRows() const;
#pragma endregion

        LinkContext _link;
        LinkCardHost _host;
        LinkPlace _at;

        Mode _mode{ Mode::Loading };
        bool _opened{ false };
        bool _closed{ false };
        bool _open{ false };
        bool _pinned{ false };
        // Said at the top: the address in the letters a browser really uses.
        winrt::hstring _warning;
        winrt::hstring _notice;

        // Requests. A result for an older generation is dropped.
        uint32_t _generation{ 0 };
        Windows::Foundation::IAsyncInfo _operation{ nullptr };
        Windows::UI::Xaml::Media::Imaging::BitmapImage _picture{ nullptr };
        bool _pictureFailed{ false };
        // Pictures that are loaded. Everything is built anew when something changes, and one
        // that is loaded anew as well is not there for a moment.
        struct KeptImage
        {
            ImageSource source{ nullptr };
            Windows::Storage::Streams::IBuffer bytes{ nullptr };
            uint32_t drawing{ 0 };
        };
        std::map<std::wstring, KeptImage> _images;
        uint32_t _drawings{ 0 };
        // The icon of a web page: 16 by 16 of it once read, to see whether it needs a tile.
        Windows::Storage::Streams::IBuffer _iconBytes{ nullptr };
        std::vector<uint8_t> _iconPixels;
        Windows::UI::Xaml::Controls::Border _iconTile{ nullptr };
        winrt::hstring _tabKey;
        std::map<std::wstring, FrameworkElement> _tabViews;
        // The colour everything was drawn for.
        std::optional<Windows::UI::Color> _drawnOn;
        std::set<std::wstring> _tabsAsked;
        // Kept here and not in the preview: other cards share that one, and may ask again.
        std::set<std::wstring> _tabsFailed;
        Control::WebEmbedHost _pageHost{ nullptr };

        // Actions.
        struct Undo
        {
            winrt::hstring action;
            // Empty when the service has no way back. That is said too.
            winrt::hstring choice;
            // The state it had. Empty when the choice was about something else.
            winrt::hstring was;
            winrt::hstring label;
        };
        std::optional<Undo> _undo;
        // The path is one on this machine that leads to another: known once somebody looked.
        bool _leadsAway{ false };
        struct Form
        {
            winrt::hstring action;
            Control::HyperlinkPreviewActionOption option{ nullptr };
            std::map<std::wstring, winrt::hstring> values;
        };
        std::optional<Form> _form;
        bool _acting{ false };

        // Size and place.
        struct Anchored
        {
            ::Microsoft::Terminal::LinkCard::Anchor anchor;
            Extent pane;
        };
        struct Moved
        {
            double left{ 0 };
            // The top of the card, or the bottom of one whose line is at the bottom.
            double edge{ 0 };
        };
        std::optional<Anchored> _anchored;
        std::optional<Moved> _moved;
        std::optional<Extent> _live;
        Side _side{ Side::Below };
        bool _turned{ false };
        double _left{ 0 };
        double _top{ 0 };
        double _width{ 0 };
        double _height{ 0 };
        double _naturalWidth{ 0 };
        double _room{ 0 };
        Extent _least;
        Windows::UI::Xaml::Media::Animation::Storyboard _storyboard{ nullptr };
        Windows::UI::Xaml::Media::Animation::Storyboard _nudge{ nullptr };
        bool _pointedAt{ false };

        // Staying open.
        Stay _stay{ Stay::No };
        // The keyboard is here because of the mouse, on text or on nothing in particular.
        bool _byMouse{ false };
        int32_t _menus{ 0 };
        // Something arrived while a menu was open.
        bool _drawAfterMenu{ false };
        bool _pointerOver{ false };
        // In the pane's coordinates.
        std::optional<Windows::Foundation::Point> _pointer;
        winrt::weak_ref<Windows::UI::Xaml::Controls::Primitives::FlyoutBase> _flyout;

        struct Drag
        {
            Grip grip;
            bool move{ false };
            bool moved{ false };
            FrameworkElement element{ nullptr };
            Windows::Foundation::Point from{};
            ::Microsoft::Terminal::LinkCard::Box start;
            double naturalWidth{ 0 };
            std::optional<Moved> wasMoved;
            std::optional<Extent> wasLive;
        };
        std::optional<Drag> _drag;
        // The button is still down after Esc put a drag back; letting go is no click.
        bool _swallowRelease{ false };
        uint64_t _lastGripPress{ 0 };
        std::optional<Windows::Foundation::Point> _linePress;
        bool _pressedNothing{ false };
        struct Moving
        {
            std::optional<Moved> wasMoved;
            std::optional<Extent> wasLive;
        };
        std::optional<Moving> _moving;
        // What Esc on the size grip goes back to: the size that was saved, if any.
        std::optional<Windows::Foundation::IReference<Windows::Foundation::Size>> _sizeBefore;
        Control::StreamerMode::Changed_revoker _streamerModeChanged;
        SafeDispatcherTimer _badgeTimer;
        SafeDispatcherTimer _copiedTimer;
        std::wstring _copiedKey;

        // The parts of what is on screen that change without a rebuild.
        std::map<std::wstring, winrt::weak_ref<Windows::UI::Xaml::Controls::Control>> _parts;
        struct TextPart
        {
            FrameworkElement element{ nullptr };
            int yields{ 0 };
        };
        struct LineView
        {
            Grid root{ nullptr };
            StackPanel leads{ nullptr };
            StackPanel tails{ nullptr };
            StackPanel texts{ nullptr };
            StackPanel acts{ nullptr };
            std::vector<TextPart> parts;
            FrameworkElement state{ nullptr };
            FrameworkElement stateWord{ nullptr };
            FrameworkElement title{ nullptr };
            FrameworkElement time{ nullptr };
            FrameworkElement size{ nullptr };
            FrameworkElement logo{ nullptr };
            FrameworkElement folder{ nullptr };
            // Whose web page it is. Loses its start when it is long, and is never left out.
            TextBlock host{ nullptr };
            winrt::hstring hostName;
            // What comes from there, said before it where there is room.
            std::wstring hostWhat;
            TextBlock wraps{ nullptr };
            // Quiet words under it.
            TextBlock below{ nullptr };
            Button fold{ nullptr };
            Border handle{ nullptr };
            // Go under 660, 560 and 440.
            std::vector<FrameworkElement> times;
            std::vector<FrameworkElement> greys;
            std::vector<FrameworkElement> narrow;
            // Go in a full card under 400.
            std::vector<FrameworkElement> roomy;
        };
        LineView _line;
        struct RowView
        {
            std::vector<FrameworkElement> fields;
            std::vector<winrt::hstring> labels;
            std::vector<double> widths;
            TextBlock more{ nullptr };
        };
        std::vector<RowView> _rows;
        FrameworkElement _rowsHost{ nullptr };
        struct FullView
        {
            Grid root{ nullptr };
            FrameworkElement owner{ nullptr };
            std::vector<FrameworkElement> roomy;
            std::vector<FrameworkElement> tight;
            std::vector<FrameworkElement> words;
            Border picture{ nullptr };
            Border body{ nullptr };
            // Where the text, the picture or the page goes.
            Border area{ nullptr };
            std::vector<std::pair<winrt::hstring, TextBlock>> tabLabels;
            Grid crumb{ nullptr };
            Windows::UI::Xaml::Controls::ColumnDefinition crumbColumn{ nullptr };
            StackPanel foot{ nullptr };
            // Only in a pane: the row the status is in, and what goes from it when it is too long.
            FrameworkElement facts{ nullptr };
            FrameworkElement place{ nullptr };
            std::vector<FrameworkElement> yielding;
            // Only in a pane: what is no wider than its text.
            std::vector<FrameworkElement> readable;
            // The actions of a rule, which go under More where there is no room.
            std::vector<std::pair<winrt::hstring, FrameworkElement>> custom;
        };
        FullView _full;
        // The one that is still seen while the card folds. What is kept hangs in it.
        FullView _folding;
        // These belong to views that are kept while the rest is drawn anew.
        Grid _groups{ nullptr };
        std::vector<FrameworkElement> _sections;
        std::vector<Grid> _lists; // the labels and values in the sections and in `_loose`
        FrameworkElement _loose{ nullptr };
        StackPanel _webBody{ nullptr };
        Border _webPicture{ nullptr };
        Grid _pageElement{ nullptr };
        bool _pageShown{ false };
        bool _pageFailed{ false };
        // Somebody chose the tab of the page for this link. The page of a site on the internet
        // is not loaded for less.
        bool _pageAsked{ false };
        // Which address the host was last told to show, and whether as a web page.
        winrt::hstring _pageAddress;
        bool _pageIsWeb{ false };
        struct GripView
        {
            Grip grip;
            FrameworkElement element{ nullptr };
        };
        std::vector<GripView> _gripViews;
        std::wstring _gripKeyBuilt;
        Border _badge{ nullptr };

        struct Sample
        {
            winrt::hstring kindLabel;
            // The rows its owner knows of.
            RowEditor::Rows told;
        };
        std::optional<Sample> _sample;

        // What is known of a link that makes way for another for a moment.
        struct Held
        {
            LinkContext link;
            winrt::hstring file;
            Mode mode{ Mode::Loading };
            winrt::hstring warning;
            winrt::hstring notice;
            winrt::hstring tabKey;
            std::optional<Undo> undo;
            bool leadsAway{ false };
        };
        struct InPane
        {
            Control::IControlSettings settings{ nullptr };
            // What the link on show names, if that is a file.
            winrt::hstring file;
            bool pinned{ false };
            bool following{ false };
            bool refreshing{ false };
            // The page of the service was chosen, for this link and for those after it.
            bool page{ false };
            // The pinned link, while another one is being pointed at.
            std::optional<Held> held;
            winrt::hstring title;
            // Which link this is. What was started for an earlier one is not for this one.
            uint32_t link{ 0 };
        };
        std::optional<InPane> _inPane;

        // Editing.
        std::optional<RowEditor> _editor;
        bool _askDiscard{ false };
        bool _saveFailed{ false };
        struct EditorView
        {
            std::vector<FrameworkElement> rows;
            std::vector<std::vector<FrameworkElement>> fields;
            FrameworkElement newRow{ nullptr };
        };
        EditorView _editorView;
        struct FieldDrag
        {
            Windows::Foundation::Point from{};
            uint32_t pointer{ 0 };
            size_t row{ 0 };
            size_t column{ 0 };
            RowEditor::Rows was;
            bool on{ false };
            bool newRow{ false };
        };
        std::optional<FieldDrag> _fieldDrag;
        static inline bool _hideUsed{ false };
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(LinkCard);
}
