// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <bitset>

#include "SearchBoxControl.h"
#include "LinkCard.h"
#include "PageLayer.h"
#include "RestoredLine.h"
#include "TermControl.g.h"
#include "../../buffer/out/search.h"
#include "../../cascadia/TerminalCore/Terminal.hpp"
#include "../../renderer/uia/UiaRenderer.hpp"
#include "../../tsf/Handle.h"

namespace Microsoft::Console::VirtualTerminal
{
    struct MouseButtonState;
}

namespace Microsoft::Terminal::WebViews
{
    class InlinePages;
    struct PageKey;
}

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct ControlCore;
    struct ControlInteractivity;
    enum class ImageGesture;
    struct TermControl;
    struct TermControlAutomationPeer;
    struct CoreScrollPositionUpdate;

    // Only forward-declared here: HyperlinkHtmlHost.h pulls in the whole of WebView2.h,
    // and TermControl.cpp is the one file that has any business owning one. ~TermControl
    // is defined out of line, so the unique_ptr below never needs the complete type
    // anywhere else.
    class HyperlinkHtmlHost;

    struct TsfDataProvider : ::Microsoft::Console::TSF::IDataProvider
    {
        explicit TsfDataProvider(TermControl* termControl) noexcept;
        virtual ~TsfDataProvider() = default;

        STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) noexcept override;
        ULONG STDMETHODCALLTYPE AddRef() noexcept override;
        ULONG STDMETHODCALLTYPE Release() noexcept override;

        HWND GetHwnd() override;
        RECT GetViewport() override;
        RECT GetCursorPosition() override;
        void HandleOutput(std::wstring_view text) override;
        ::Microsoft::Console::Render::Renderer* GetRenderer() override;

    private:
        ControlCore* _getCore() const noexcept;

        TermControl* _termControl = nullptr;
        HWND _hwnd = nullptr;
    };

    struct TermControl : TermControlT<TermControl>
    {
        static IContentHandle CreateContent(IControlSettings settings,
                                            Control::IControlAppearance unfocusedAppearance,
                                            TerminalConnection::ITerminalConnection connection);

        static Control::TermControl NewControlByAttachingContent(const IContentHandle& content);
        static void ShaderTrialsFolder(const winrt::hstring& path);

        TermControl(winrt::com_ptr<ControlInteractivity> interactivity);
        TermControl(const IContentHandle& content);

        TermControl(IControlSettings settings, Control::IControlAppearance unfocusedAppearance, TerminalConnection::ITerminalConnection connection);

        void UpdateControlSettings(Control::IControlSettings settings);
        void UpdateControlSettings(Control::IControlSettings settings, Control::IControlAppearance unfocusedAppearance);
        IControlSettings Settings() const;

        void KeyBindings(const Control::IKeyBindings& bindings) { _keyBindings = bindings; }
        void HyperlinkPreviewProvider(const Control::IHyperlinkPreviewProvider& provider) { _hyperlinkPreviewProvider = provider; }
        void HyperlinkTooltipsSuppressed(bool suppressed);

        uint64_t ContentId() const;

        hstring GetStartingTitle() const;

        bool CopySelectionToClipboard(bool dismissSelection, bool singleLine, bool withControlSequences, const CopyFormat formats);
        void PasteTextFromClipboard();
        void SelectAll();
        bool ToggleBlockSelection();
        void ToggleMarkMode();
        bool SwitchSelectionEndpoint();
        bool ExpandSelectionToWord();
        void LabelLinks(const LinkLabelAction action, const winrt::hstring& letters);
        bool FocusLinkCard();
        void WindowMoved();
        void RestoreFromPath(winrt::hstring path, bool showRestoredLine);
        void ContinueFromPath(winrt::hstring path);
        bool KeepRunning(const winrt::hstring& path, const winrt::hstring& description);
        void PersistToPath(const winrt::hstring& path, bool elevated);
        safe_void_coroutine PersistToPathInBackground(winrt::hstring path, bool elevated);
        static int64_t TakePersistMicroseconds() noexcept;
        void OpenCWD();
        void Close();
        Windows::Foundation::Size CharacterDimensions() const;
        Windows::Foundation::Size MinimumSize();
        float SnapDimensionToGrid(const bool widthOrHeight, const float dimension);
        void PreviewInput(const winrt::hstring& text);

        Windows::Foundation::Point CursorPositionInDips();
        double QuickFixButtonWidth();
        double QuickFixButtonCollapsedWidth();

        void WindowVisibilityChanged(const bool showOrHide);

        void ColorSelection(Control::SelectionColor fg, Control::SelectionColor bg, Core::MatchMode matchMode);

#pragma region ICoreState
        const uint64_t TaskbarState() const noexcept;
        const uint64_t TaskbarProgress() const noexcept;
        Control::ProgramStatusInfo GetProgramStatus() const;
        void MarkProgramStatusSeen();
        void WatchText(const winrt::hstring& text);
        void StopWatchingText();
        bool IsWatchingText() const noexcept;
        void GoToMatch(const Control::TextMatchedEventArgs& match);

        hstring Title();
        Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() noexcept;
        winrt::Windows::UI::Color BackgroundColor() noexcept;
        hstring WorkingDirectory() const;

        TerminalConnection::ConnectionState ConnectionState() const;

        int ScrollOffset() const;
        Core::Size ViewportSize() const;
        int BufferHeight() const;

        bool HasSelection() const;
        bool HasMultiLineSelection() const;
        winrt::hstring SelectedText(bool trimTrailingWhitespace) const;

        bool BracketedPasteEnabled() const noexcept;

        float BackgroundOpacity() const;

        uint64_t OwningHwnd();
        void OwningHwnd(uint64_t owner);

        Windows::Foundation::Collections::IVector<Control::ScrollMark> ScrollMarks() const;
        void AddMark(const Control::ScrollMark& mark);
        void ClearMark();
        void ClearAllMarks();
        void ScrollToMark(const Control::ScrollToMarkDirection& direction);
        void SelectCommand(const bool goUp);
        void SelectOutput(const bool goUp);
        bool ReadAloud();
#pragma endregion

        void ScrollViewport(int viewTop);

        void AdjustFontSize(float fontSizeDelta);
        void ResetFontSize();
        winrt::Windows::Foundation::Size GetFontSize() const;

        void WriteInputString(const winrt::hstring& wstr, WriteInputStringType type);
        void WriteInputStringWithoutBroadcast(const winrt::hstring& wstr, WriteInputStringType type);
        void ClearBuffer(Control::ClearBufferType clearType);

        void ToggleShaderEffects();

        void RenderEngineSwapChainChanged(IInspectable sender, IInspectable args);
        void _AttachDxgiSwapChainToXaml(HANDLE swapChainHandle);
        // The views CreatePicture handed out, to follow a new swap chain.
        std::vector<winrt::weak_ref<Windows::UI::Xaml::Controls::SwapChainPanel>> _pictures;
        // How many of them are on the screen.
        int _picturesShown = 0;
        safe_void_coroutine _RendererEnteredErrorState(IInspectable sender, IInspectable args);

        void _RenderRetryButton_Click(const IInspectable& button, const IInspectable& args);
        safe_void_coroutine _RendererWarning(IInspectable sender,
                                             Control::RendererWarningArgs args);

        void CreateSearchBoxControl();

        void SearchMatch(const bool goForward);

        bool SearchBoxEditInFocus() const;

        bool OnDirectKeyEvent(const uint32_t vkey, const uint8_t scanCode, const bool extended, const bool down);

        bool OnMouseWheel(const Windows::Foundation::Point location, const winrt::Microsoft::Terminal::Core::Point delta, const bool leftButtonDown, const bool midButtonDown, const bool rightButtonDown);

        ~TermControl();

        Windows::UI::Xaml::Automation::Peers::AutomationPeer OnCreateAutomationPeer();
        const Windows::UI::Xaml::Thickness GetPadding();
        Windows::UI::Xaml::FrameworkElement CreatePicture();

        static Windows::Foundation::Size GetProposedDimensions(const IControlSettings& settings,
                                                               const uint32_t dpi,
                                                               int32_t commandlineCols,
                                                               int32_t commandlineRows);
        static Windows::Foundation::Size GetProposedDimensions(const IControlSettings& settings, const uint32_t dpi, const winrt::Windows::Foundation::Size& initialSizeInChars);

        winrt::Windows::Foundation::Size GetNewDimensions(const winrt::Windows::Foundation::Size& initialSizeInChars);

        void BellLightOn();

        bool ReadOnly() const noexcept;
        void ToggleReadOnly();
        void SetReadOnly(const bool readOnlyState);

        static Control::MouseButtonState GetPressedMouseButtons(const winrt::Windows::UI::Input::PointerPoint point);
        static unsigned int GetPointerUpdateKind(const winrt::Windows::UI::Input::PointerPoint point);
        static Windows::UI::Xaml::Thickness ParseThicknessFromPadding(const hstring padding);

        hstring ReadEntireBuffer() const;
        hstring ReadViewportText(int32_t maxRows) const;
        bool ViewportContains(const hstring& needle) const;

        void HoverCell(Core::Point cell);
        void EndHoverCell();
        hstring HoveredLink() const;
        hstring HoverKind();
        Windows::UI::Xaml::FrameworkElement HoverElement();

        Control::CommandHistoryContext CommandHistory() const;
        void UpdateWinGetSuggestions(Windows::Foundation::Collections::IVector<hstring> suggestions);

        void AdjustOpacity(const float opacity, const bool relative);

        bool RawWriteKeyEvent(const WORD vkey, const WORD scanCode, const winrt::Microsoft::Terminal::Core::ControlKeyStates modifiers, const bool keyDown);
        bool RawWriteChar(const wchar_t character, const WORD scanCode, const winrt::Microsoft::Terminal::Core::ControlKeyStates modifiers);
        void InjectTextAtCursor(const winrt::hstring& text);
        bool SendTmuxCommand(const winrt::hstring& command);
        void SetFixedSize(int32_t columns, int32_t rows);

        void ShowContextMenu();
        bool OpenQuickFixMenu();
        void RefreshQuickFixMenu();
        void ClearQuickFix();

        void Detach();

        TerminalConnection::ITerminalConnection Connection();
        void Connection(const TerminalConnection::ITerminalConnection& connection);
        void HardResetWithoutErase();

        Control::CursorDisplayState CursorVisibility() const noexcept;
        void CursorVisibility(Control::CursorDisplayState cursorVisibility);

        void ApplyPreviewColorScheme(const Core::ICoreScheme& scheme);
        void ResetPreviewColorScheme();
        void SetOverrideColorScheme(const Core::ICoreScheme& scheme);

        // -------------------------------- WinRT Events ---------------------------------
        // clang-format off
        til::property_changed_event PropertyChanged;

        til::typed_event<IInspectable, Control::OpenHyperlinkEventArgs> OpenHyperlink;
        til::typed_event<IInspectable, Control::HyperlinkTooltipActionInvokedEventArgs> HyperlinkTooltipActionInvoked;
        til::typed_event<IInspectable, Control::ShowHyperlinkPreviewRequestedEventArgs> ShowHyperlinkPreviewRequested;
        til::typed_event<IInspectable, Control::EditHyperlinkRuleRequestedEventArgs> EditHyperlinkRuleRequested;
        til::typed_event<IInspectable, Control::NoticeEventArgs> RaiseNotice;
        til::typed_event<> HidePointerCursor;
        til::typed_event<> RestorePointerCursor;
        til::typed_event<> ReadOnlyChanged;
        til::typed_event<IInspectable, IInspectable> FocusFollowMouseRequested;
        til::typed_event<Control::TermControl, Windows::UI::Xaml::RoutedEventArgs> Initialized;
        til::typed_event<> WarningBell;
        til::typed_event<IInspectable, Control::KeySentEventArgs> KeySent;
        til::typed_event<IInspectable, Control::CharSentEventArgs> CharSent;
        til::typed_event<IInspectable, Control::StringSentEventArgs> StringSent;
        til::typed_event<IInspectable, Control::SearchMissingCommandEventArgs> SearchMissingCommand;
        til::typed_event<IInspectable, Control::WindowSizeChangedEventArgs> WindowSizeChanged;
        til::typed_event<IInspectable, Control::EnterTmuxControlEventArgs> EnterTmuxControl;

        // UNDER NO CIRCUMSTANCES SHOULD YOU ADD A (PROJECTED_)FORWARDED_TYPED_EVENT HERE
        // Those attach the handler to the core directly, and will explode if
        // the core ever gets detached & reattached to another window.
        BUBBLED_FORWARDED_TYPED_EVENT(TitleChanged,             IInspectable, Control::TitleChangedEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(TabColorChanged,          IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(SetTaskbarProgress,       IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(ConnectionStateChanged,   IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(ShowWindowChanged,        IInspectable, Control::ShowWindowArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(CloseTerminalRequested,   IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(CompletionsChanged,       IInspectable, Control::CompletionsChangedEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(RestartTerminalRequested, IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(WriteToClipboard,         IInspectable, Control::WriteToClipboardEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(PasteFromClipboard,       IInspectable, IInspectable);
        BUBBLED_FORWARDED_TYPED_EVENT(ShowNotification,         IInspectable, Control::ShowNotificationEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(CommandFinished,          IInspectable, Control::CommandFinishedEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(TextMatched,              IInspectable, Control::TextMatchedEventArgs);
        BUBBLED_FORWARDED_TYPED_EVENT(ProgramStatusChanged,     IInspectable, IInspectable);

        // clang-format on

        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::Media::Brush, BackgroundBrush, PropertyChanged.raise, nullptr);

    private:
        friend struct TermControlT<TermControl>; // friend our parent so it can bind private event handlers
        friend struct TermControlAutomationPeer;
        friend struct TsfDataProvider;

        // NOTE: _uiaEngine must be ordered before _core.
        //
        // ControlCore::AttachUiaEngine receives a IRenderEngine as a raw pointer, which we own.
        // We must ensure that we first destroy the ControlCore before the UiaEngine instance
        // in order to safely resolve this unsafe pointer dependency. Otherwise, a deallocated
        // IRenderEngine is accessed when ControlCore calls Renderer::TriggerTeardown.
        // (C++ class members are destroyed in reverse order.)
        // Further, the TermControlAutomationPeer must be destructed after _uiaEngine!
        winrt::com_ptr<Control::implementation::TermControlAutomationPeer> _automationPeer{ nullptr };
        winrt::com_ptr<Control::implementation::ControlInteractivity> _interactivity{ nullptr };
        winrt::com_ptr<Control::implementation::ControlCore> _core{ nullptr };
        Control::IKeyBindings _keyBindings{ nullptr };
        Control::IHyperlinkPreviewProvider _hyperlinkPreviewProvider{ nullptr };
        TsfDataProvider _tsfDataProvider{ this };
        winrt::com_ptr<SearchBoxControl> _searchBox;

        enum class AltNumpadEncoding
        {
            OEM,
            ANSI,
            Unicode,
        };
        struct AltNumpadState
        {
            struct CachedKey
            {
                WORD vkey;
                WORD scanCode;
                ::Microsoft::Terminal::Core::ControlKeyStates modifiers;
                bool keyDown;
            };
            AltNumpadEncoding encoding = AltNumpadEncoding::OEM;
            uint32_t accumulator = 0;
            // Checking for accumulator != 0 to see if we have an ongoing Alt+Numpad composition is insufficient.
            // The state can be active, while the accumulator is 0, if the user pressed Alt+Numpad0 which enabled
            // the OEM encoding mode (= active), and then pressed Numpad0 again (= accumulator is still 0).
            bool active = false;
            til::small_vector<CachedKey, 4> cachedKeyEvents;
        };
        AltNumpadState _altNumpadState;

        bool _closing{ false };
        bool _focused{ false };
        bool _initializedTerminal{ false };
        bool _quickFixButtonCollapsible{ false };
        bool _quickFixesAvailable{ false };
        til::CoordType _quickFixBufferPos{};

        std::shared_ptr<ThrottledFunc<>> _playWarningBell;

        bool _isInternalScrollBarUpdate;

        winrt::Windows::UI::Composition::ScalarKeyFrameAnimation _bellLightAnimation{ nullptr };
        winrt::Windows::UI::Composition::ScalarKeyFrameAnimation _bellDarkAnimation{ nullptr };
        SafeDispatcherTimer _bellLightTimer;

        winrt::Windows::UI::Xaml::Controls::SwapChainPanel::LayoutUpdated_revoker _layoutUpdatedRevoker;
        winrt::hstring _restorePath;
        bool _showRestoredLine{ true };
        bool _continues{ false };
        // Guards against a second periodic capture starting while the last one
        // is still writing this pane's file. Both would be writing the same
        // path, and the loser would leave a half-serialized buffer behind.
        std::atomic<bool> _persistInFlight{ false };
        // While it is, the buffer has only a part of what the file has.
        std::atomic<bool> _restoring{ false };
        bool _canPersist() const noexcept;
        // Process-wide, because the cost worth reporting is what a whole
        // persistence pass took across every pane, not what one of them did.
        static inline std::atomic<int64_t> _persistMicroseconds{ 0 };

        // The cards for links; see LinkCard.h, and TermControl.LinkCard.cpp for when one
        // opens and goes away. At most one of them is not pinned, and that one comes and
        // goes with the pointer. The timers are the ones GH#8242 said we would have to
        // write ourselves.
        std::vector<winrt::com_ptr<LinkCard>> _linkCards;
        SafeDispatcherTimer _linkCardShowTimer;
        SafeDispatcherTimer _linkCardHideTimer;
        // The link a card is about to open for, the text as the buffer holds it.
        LinkContext _hoveredLink;
        Core::Point _hoveredLinkCell{};
        // A link label asked for the card, so there is no pointer at the link.
        bool _hoveredByKeyboard{ false };
        // The pointer itself is moving. Otherwise it was the text that moved under it.
        bool _pointerMoving{ false };
        // Where the link of the card that is not pinned was pointed at.
        Core::Point _linkCardCell{};
        // The pointer is on a link whose card could not open while another was being used.
        bool _linkCardRefused{ false };
        // Only ever compared.
        const LinkCard* _linkCardUnderPointer{ nullptr };
        // The key a card took last. The rest of it is not the terminal's either.
        WORD _linkCardKey{ 0 };

        // While a link preview pane is showing "pane only", hovering does nothing at all.
        bool _hyperlinkTooltipsSuppressed{ false };
        // The link the pane was last asked to show, so that hovering along a link --
        // which reports a change on every pointer move -- asks exactly once.
        winrt::hstring _lastPanePreviewUri;

        LinkContext _linkFor(const winrt::hstring& uri) const;
        std::wstring _remoteFileTargetFor(std::wstring_view text) const;
        std::wstring _wslDistribution() const;
        std::wstring _linkFile(const LinkContext& link) const;
        winrt::hstring _linkTarget(const LinkContext& link) const;
        winrt::hstring _linkCopyText(const LinkContext& link) const;
        winrt::hstring _linkCopyPath(const LinkContext& link) const;

        // The one place that decides what an action id means, so a card button and
        // a click chord bound to the same id behave identically.
        void _invokeHyperlinkActionById(const LinkContext& link, const winrt::hstring& actionId);
        safe_void_coroutine _invokeHyperlinkOpenAction(winrt::hstring text, winrt::hstring integration, winrt::hstring openAction, winrt::hstring fallbackUri);
        void _raiseShowHyperlinkPreviewRequested(const LinkContext& link, bool hover = false, bool createPane = true);

        std::optional<LinkPlace> _linkPlace(Core::Point cell, const winrt::hstring& uri, bool byPointer);
        void _showLinkCard();
        void _hideLinkCard();
        void _hideUnusedLinkCard();
        void _markPinnedLinkCards(const winrt::hstring& uri);
        void _forgetLinkCardKey();
        bool _typingPastLinkCard(wchar_t character);
        void _linkCardsLeft();
        void _scheduleLinkCardHide();
        winrt::com_ptr<LinkCard> _temporaryLinkCard() const;
        winrt::com_ptr<LinkCard> _shownLinkCard() const;
        void _removeLinkCard(const LinkCard* which);
        void _linkCardHovered(const LinkCard* card, bool over);
        bool _linkCardContainsFocus() const;
        bool _escapeLinkCard();
        bool _clickedOutsideLinkCard();
        void _moveLinkCards();
        void _closeLinkCards();
        void _showRestoredTip(const ::Microsoft::Terminal::RestoredLine::Times& times, Core::Point cell);

        bool _showMarksInScrollbar{ false };
        std::optional<SafeDispatcherTimer> _resizeOverlayTimer;
        Core::Size _lastResizeOverlaySize{};
        void _ShowResizeOverlay();

        bool _isBackgroundLight{ false };
        bool _detached{ false };
        til::CoordType _searchScrollOffset = 0;

        Windows::Foundation::Collections::IObservableVector<Windows::UI::Xaml::Controls::ICommandBarElement> _originalPrimaryElements{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::UI::Xaml::Controls::ICommandBarElement> _originalSecondaryElements{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::UI::Xaml::Controls::ICommandBarElement> _originalSelectedPrimaryElements{ nullptr };
        Windows::Foundation::Collections::IObservableVector<Windows::UI::Xaml::Controls::ICommandBarElement> _originalSelectedSecondaryElements{ nullptr };

        Control::CursorDisplayState _cursorVisibility{ Control::CursorDisplayState::Default };

        inline bool _IsClosing() const noexcept
        {
#ifndef NDEBUG
            // _closing isn't atomic and may only be accessed from the main thread.
            if (const auto dispatcher = Dispatcher())
            {
                assert(dispatcher.HasThreadAccess());
            }
#endif
            return _closing;
        }

        void _initializeForAttach();

        void _UpdateSettingsFromUIThread();
        void _UpdateAppearanceFromUIThread(Control::IControlAppearance newAppearance);

        void _ApplyUISettings();
        void UpdateAppearance(Control::IControlAppearance newAppearance);
        void _SetBackgroundImage(const IControlAppearance& newAppearance);
        Windows::Foundation::Uri _backgroundImageUri{ nullptr };

        void _InitializeBackgroundBrush();
        safe_void_coroutine _coreBackgroundColorChanged(const IInspectable& sender, const IInspectable& args);
        void _changeBackgroundColor(til::color bg);
        static bool _isColorLight(til::color bg) noexcept;
        void _changeBackgroundOpacity();

        enum InitializeReason : bool
        {
            Create,
            Reattach
        };
        bool _InitializeTerminal(const InitializeReason reason);
        safe_void_coroutine _restoreInBackground();
        void _TappedHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::TappedRoutedEventArgs& e);
        void _KeyDownHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _KeyUpHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e);
        void _CharacterHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::CharacterReceivedRoutedEventArgs& e);
        void _PointerPressedHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _PointerMovedHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _PointerReleasedHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _PointerExitedHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

        // The letters on each link while the labelLinks action waits for a label.
        struct LinkLabel
        {
            std::wstring label;
            Core::Point cell;
            winrt::hstring uri;
            winrt::Windows::UI::Xaml::Controls::Border element{ nullptr };
            winrt::Windows::UI::Xaml::Controls::TextBlock text{ nullptr };
        };
        std::vector<LinkLabel> _linkLabels;
        std::wstring _linkLabelTyped;
        LinkLabelAction _linkLabelAction{ LinkLabelAction::Open };
        int _linkLabelScrollOffset{ 0 };
        // Keys whose press was taken by the labels. Their release is taken too.
        std::bitset<256> _linkLabelKeysDown;
        // Keys that were already down when the labels came up, such as the one that
        // asked for them. Their repeats are not the user typing a label.
        std::bitset<256> _linkLabelKeysHeld;
        bool _handleLinkLabelKey(WORD vkey, WORD scanCode, ::Microsoft::Terminal::Core::ControlKeyStates modifiers, bool keyDown);
        void _updateLinkLabels();
        void _dismissLinkLabels();
        void _invokeLinkLabel(const LinkLabel& link);
        void _MouseWheelHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _ScrollbarChangeHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs& e);

        void _QuickFixButton_PointerEntered(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        void _QuickFixButton_PointerExited(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

        void _GotFocusHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);
        void _LostFocusHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& e);

        safe_void_coroutine _DragDropHandler(Windows::Foundation::IInspectable sender, Windows::UI::Xaml::DragEventArgs e);
        void _DragOverHandler(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::DragEventArgs& e);

        safe_void_coroutine _HyperlinkHandler(Windows::Foundation::IInspectable sender, Control::OpenHyperlinkEventArgs e);

        void _BellLightOff(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& e);

        void _SwapChainSizeChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& e);
        void _SwapChainScaleChanged(const Windows::UI::Xaml::Controls::SwapChainPanel& sender, const Windows::Foundation::IInspectable& args);

        void _ScrollPositionChanged(const CoreScrollPositionUpdate& args);

        bool _CapturePointer(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);
        bool _ReleasePointerCapture(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& e);

        void _KeyHandler(const Windows::UI::Xaml::Input::KeyRoutedEventArgs& e, const bool keyDown);
        bool _KeyHandler(WORD vkey, WORD scanCode, ::Microsoft::Terminal::Core::ControlKeyStates modifiers, bool keyDown);
        static ::Microsoft::Terminal::Core::ControlKeyStates _GetPressedModifierKeys() noexcept;
        bool _TryHandleKeyBinding(const WORD vkey, const WORD scanCode, ::Microsoft::Terminal::Core::ControlKeyStates modifiers) const;
        static void _ClearKeyboardState(const WORD vkey, const WORD scanCode) noexcept;
        bool _TrySendKeyEvent(const WORD vkey, const WORD scanCode, ::Microsoft::Terminal::Core::ControlKeyStates modifiers, const bool keyDown);

        winrt::Windows::Foundation::Point _toControlOrigin(const til::point terminalPosition);
        Core::Point _toTerminalOrigin(winrt::Windows::Foundation::Point cursorPosition);

        void _Search(const winrt::hstring& text, const bool goForward, const bool caseSensitive, const bool regularExpression);
        void _SearchChanged(const winrt::hstring& text, const bool goForward, const bool caseSensitive, const bool regularExpression);
        void _CloseSearchBoxControl(const winrt::Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _refreshSearch();
        void _handleSearchResults(SearchResults results);

        void _hoveredHyperlinkChanged(const IInspectable& sender, const IInspectable& args);
        safe_void_coroutine _updateSelectionMarkers(IInspectable sender, Control::UpdateSelectionMarkersEventArgs args);

        bool _updateViMode();

        struct GradientBackground;
        std::shared_ptr<GradientBackground> _gradient;

        // Live pages and files over the output. See InlinePages.h.
        std::shared_ptr<::Microsoft::Terminal::WebViews::InlinePages> _inlinePages;
        // What the question on screen is about, and since when it is there.
        std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> _pageAsked;
        // Or the address that a click in a page would open, which comes before that.
        std::wstring _pageLinkAsked;
        std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content> _pageHovered;
        Windows::Foundation::Rect _pageHoveredAt{};
        ULONGLONG _pageAskedAt{ 0 };
        SafeDispatcherTimer _pageNoticeTimer;
        bool _pageQuestionFocused{ false };
        void _startPages();
        void _stopPages();
        void _updatePagesTheme();
        bool _focusPages();
        void _askAboutPage(const std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content>& content);
        void _askAboutPageLink(const std::wstring& address);
        void _answerPageLink(bool open);
        void _showPageQuestion();
        void _hidePageQuestion();
        void _answerPageQuestion(const std::function<void(::Microsoft::Terminal::WebViews::PageAnswers&, const ::Microsoft::Terminal::RichPlacement::Content&)>& answer);
        void _hoverPage(const std::shared_ptr<const ::Microsoft::Terminal::RichPlacement::Content>& content, std::wstring_view address, Windows::Foundation::Rect where);
        void _placePageChip();
        bool _pageKeyPressed(const ::Microsoft::Terminal::WebViews::PageKey& key);
        bool _windowVisible = true;
        void _setBackgroundGradient(const IControlAppearance& appearance);
        void _layoutGradient();
        void _updateGradientMotion();
        void _gradientOpacityChanged();

        // Streamer mode
        struct PressedKey
        {
            std::wstring text;
            uint32_t times = 1;
            bool typed = false;
        };
        struct PressedKeysState
        {
            std::vector<PressedKey> items;
            // Typed, but not seen on the screen yet.
            std::wstring pending;
            til::point from;
            std::chrono::steady_clock::time_point since;
            std::chrono::steady_clock::time_point shown;
            std::optional<SafeDispatcherTimer> timer;
        };
        PressedKeysState _pressedKeys;
        Control::StreamerMode::Changed_revoker _streamerModeChanged;
        void _followStreamerMode();
        bool _showsPressedKeys() const;
        void _showKey(WORD vkey, WORD scanCode, ::Microsoft::Terminal::Core::ControlKeyStates modifiers);
        void _showCharacter(wchar_t ch, ::Microsoft::Terminal::Core::ControlKeyStates modifiers);
        void _takeEcho();
        void _drawPressedKeys();
        void _startPressedKeysTimer();
        void _hidePressedKeys();

        struct Reading;
        std::shared_ptr<Reading> _reading;
        safe_void_coroutine _readNextPart();
        void _stopReading();

        struct Starting
        {
            SafeDispatcherTimer timer;
            std::chrono::steady_clock::time_point begin;
            std::optional<std::chrono::steady_clock::time_point> lastOutput;
            til::point output;
            Windows::UI::Xaml::Controls::Grid light{ nullptr };
            Windows::UI::Xaml::Media::Animation::Storyboard turn{ nullptr };
        };
        std::optional<Starting> _starting;
        void _watchStarting();
        void _startingTick();
        void _showStartingLight();
        void _endStarting(bool fade);
        void _viSearchRequested(const bool goForward);
        bool _finishViSearch(const SearchRequest& request);

        void _coreFontSizeChanged(const IInspectable& s, const Control::FontSizeChangedArgs& args);
        void _coreTransparencyChanged(IInspectable sender, Control::TransparencyChangedEventArgs args);
        void _coreRaisedNotice(const IInspectable& s, const Control::NoticeEventArgs& args);
        void _coreWarningBell(const IInspectable& sender, const IInspectable& args);
        void _coreOutputIdle(const IInspectable& sender, const IInspectable& args);
        void _updateMounted();

        winrt::Windows::Foundation::Point _toPosInDips(const Core::Point terminalCellPos);
        void _applyScrollbarUpdate(const CoreScrollPositionUpdate& update);
        void _redrawScrollbarMarks();

        // Images in the terminal: TermControl.Images.cpp
        std::shared_ptr<const GraphicsImage> _activeImage;
        Windows::UI::Input::PointerPoint _lastPointerPoint{ nullptr };
        Windows::UI::Xaml::XamlRoot::Changed_revoker _imageViewerRootChanged;
        void _imageGestureHandler(ImageGesture gesture, const std::shared_ptr<const GraphicsImage>& image, const Core::Point position);
        void _openImageViewer();
        void _closeImageViewer();
        bool _imageViewerIsOpen();
        void _layoutImageViewer();
        void _fitImageViewer();
        void _reportImageResult(const winrt::hstring& message, bool failed);
        safe_void_coroutine _startImageDrag();
        safe_void_coroutine _copyImage();
        safe_void_coroutine _copyImageText();
        safe_void_coroutine _saveImage();
        safe_void_coroutine _ImageDragStarting(const Windows::UI::Xaml::UIElement& sender, const Windows::UI::Xaml::DragStartingEventArgs args);
        void _ImageEnlargeClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _ImageCopyClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _ImageCopyTextClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _ImageSaveClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _ImageViewerCloseClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _ImageViewerClosed(const IInspectable& sender, const IInspectable& args);
        void _ImageViewerKeyDown(const IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        void _ImageViewerTapped(const IInspectable& sender, const Windows::UI::Xaml::Input::TappedRoutedEventArgs& args);
        void _ImageViewerBarTapped(const IInspectable& sender, const Windows::UI::Xaml::Input::TappedRoutedEventArgs& args);
        void _ImageViewerDoubleTapped(const IInspectable& sender, const Windows::UI::Xaml::Input::DoubleTappedRoutedEventArgs& args);
        void _ImageViewerSizeChanged(const IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& args);
        void _ImageViewerWheel(const IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);

        void _contextMenuHandler(IInspectable sender, Control::ContextMenuRequestedEventArgs args);
        void _showContextMenuAt(const winrt::Windows::Foundation::Point& controlRelativePos);

        void _bubbleSearchMissingCommand(const IInspectable& sender, const Control::SearchMissingCommandEventArgs& args);
        safe_void_coroutine _bubbleWindowSizeChanged(const IInspectable& sender, Control::WindowSizeChangedEventArgs args);
        void _bubbleEnterTmuxControl(const IInspectable& sender, Control::EnterTmuxControlEventArgs args);
        til::CoordType _calculateSearchScrollOffset() const;

        void _PasteCommandHandler(const IInspectable& sender, const IInspectable& args);
        void _CopyCommandHandler(const IInspectable& sender, const IInspectable& args);
        void _SearchCommandHandler(const IInspectable& sender, const IInspectable& args);

        void _SelectCommandHandler(const IInspectable& sender, const IInspectable& args);
        void _SelectOutputHandler(const IInspectable& sender, const IInspectable& args);
        void _ReadAloudClick(const IInspectable& sender, const IInspectable& args);
        void _PagePartPointer(const IInspectable& sender, const Windows::UI::Xaml::Input::PointerRoutedEventArgs& args);
        void _PageQuestionGotFocus(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageQuestionLostFocus(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageQuestionKeyDown(const IInspectable& sender, const Windows::UI::Xaml::Input::KeyRoutedEventArgs& args);
        void _PageQuestionSizeChanged(const IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& args);
        void _PageQuestionShowClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageQuestionShowAllClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageQuestionRefuseClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageQuestionRefuseAllClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);
        void _PageChipSizeChanged(const IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& args);
        void _PageChipCloseClick(const IInspectable& sender, const Windows::UI::Xaml::RoutedEventArgs& args);

        struct Revokers
        {
            til::event_revoker coreScrollPositionChanged;
            til::event_revoker WarningBell;
            til::event_revoker RendererEnteredErrorState;
            til::event_revoker BackgroundColorChanged;
            til::event_revoker FontSizeChanged;
            til::event_revoker TransparencyChanged;
            til::event_revoker RaiseNotice;
            til::event_revoker HoveredHyperlinkChanged;
            til::event_revoker OutputIdle;
            til::event_revoker UpdateSelectionMarkers;
            til::event_revoker ViSearchRequested;
            til::event_revoker coreOpenHyperlink;
            til::event_revoker TitleChanged;
            til::event_revoker WriteToClipboard;
            til::event_revoker EnterTmuxControl;
            til::event_revoker TabColorChanged;
            til::event_revoker TaskbarProgressChanged;
            til::event_revoker ConnectionStateChanged;
            til::event_revoker ShowWindowChanged;
            til::event_revoker CloseTerminalRequested;
            til::event_revoker CompletionsChanged;
            til::event_revoker RestartTerminalRequested;
            til::event_revoker SearchMissingCommand;
            til::event_revoker ShowNotification;
            til::event_revoker CommandFinished;
            til::event_revoker TextMatched;
            til::event_revoker ProgramStatusChanged;
            til::event_revoker RefreshQuickFixUI;
            til::event_revoker WindowSizeChanged;
            Windows::UI::Xaml::FrameworkElement::Loaded_revoker Loaded;
            Windows::UI::Xaml::FrameworkElement::Unloaded_revoker Unloaded;

            // These are set up in _InitializeTerminal
            til::event_revoker RendererWarning;
            til::event_revoker SwapChainChanged;
            Windows::UI::ViewManagement::AccessibilitySettings::HighContrastChanged_revoker HighContrastChanged;

            til::event_revoker interactivityOpenHyperlink;
            til::event_revoker interactivityScrollPositionChanged;
            til::event_revoker PasteFromClipboard;
            til::event_revoker ContextMenuRequested;
            til::event_revoker ImageGestureMade;
        } _revokers{};
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(TermControl);
}
