// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Module Name:
// - ControlCore.h
//
// Abstract:
// - This encapsulates a `Terminal` instance, a `AtlasEngine` and `Renderer`, and
//   an `ITerminalConnection`. This is intended to be everything that someone
//   might need to stand up a terminal instance in a control, but without any
//   regard for how the UX works.
//
// Author:
// - Mike Griese (zadjii-msft) 01-Apr-2021

#pragma once

#include "SelectionColor.g.h"
#include "CommandHistoryContext.g.h"

#include "../../audio/midi/MidiAudio.hpp"
#include "../../buffer/out/search.h"
#include "../../cascadia/TerminalCore/Terminal.hpp"
#include "../../renderer/inc/FontInfoDesired.hpp"
#include "../../terminal/adapter/ITermDispatch.hpp"

#include "PageLayer.h"

#include <functional>

namespace Microsoft::Console::Render::Atlas
{
    class AtlasEngine;
    struct CustomShader;
}

namespace Microsoft::Console::Render
{
    class UiaEngine;
}

namespace ControlUnitTests
{
    class ControlCoreTests;
    class ControlInteractivityTests;
};

#define RUNTIME_SETTING(type, name, setting)                 \
private:                                                     \
    std::optional<type> _runtime##name{ std::nullopt };      \
    void name(const type newValue)                           \
    {                                                        \
        _runtime##name = newValue;                           \
    }                                                        \
                                                             \
public:                                                      \
    type name() const                                        \
    {                                                        \
        return til::coalesce_value(_runtime##name, setting); \
    }

namespace winrt::Microsoft::Terminal::Control::implementation
{
    struct SelectionColor : SelectionColorT<SelectionColor>
    {
        TextColor AsTextColor() const noexcept;

        til::property<til::color> Color;
        til::property<bool> IsIndex16;
    };
    struct CommandHistoryContext : CommandHistoryContextT<CommandHistoryContext>
    {
        til::property<Windows::Foundation::Collections::IVector<winrt::hstring>> History;
        til::property<winrt::hstring> CurrentCommandline;
        til::property<Windows::Foundation::Collections::IVector<winrt::hstring>> QuickFixes;

        CommandHistoryContext(std::vector<winrt::hstring>&& history) :
            QuickFixes(winrt::single_threaded_vector<winrt::hstring>())
        {
            History(winrt::single_threaded_vector<winrt::hstring>(std::move(history)));
        }
    };

    struct CoreScrollPositionUpdate
    {
        bool applyViewportTop;
        int viewportTop;
        int viewportHeight;
        int bufferHeight;
    };

    // A shader of an appearance, or what is wrong with it.
    struct LoadedShader
    {
        std::wstring path;
        // What to compile. If it is empty, it is the file at the path.
        std::string hlsl;
        std::wstring error;
    };
    // Nothing while one of them still has to be translated.
    using LoadedShaders = std::optional<std::vector<LoadedShader>>;

    struct ControlCore : winrt::implements<ControlCore, winrt::Windows::Foundation::IInspectable, ICoreState>
    {
    public:
        ControlCore(Control::IControlSettings settings,
                    Control::IControlAppearance unfocusedAppearance,
                    TerminalConnection::ITerminalConnection connection,
                    Windows::System::DispatcherQueue dispatcher = nullptr);
        ~ControlCore();

        bool Initialize(const float actualWidth,
                        const float actualHeight,
                        const float compositionScale);
        bool InitializeWithHwnd(const float actualWidth,
                                const float actualHeight,
                                const float compositionScale,
                                const uint64_t hwnd);
        void EnablePainting();

        void Detach();

        void UpdateSettings(const Control::IControlSettings& settings, const IControlAppearance& newAppearance);
        void ApplyAppearance(const bool focused);
        void SetHighContrastMode(const bool enabled);
        Control::IControlSettings Settings();
        Control::IControlAppearance FocusedAppearance() const;
        Control::IControlAppearance UnfocusedAppearance() const;
        bool HasUnfocusedAppearance() const;

        void ApplyPreviewColorScheme(const Core::ICoreScheme&);
        void ResetPreviewColorScheme();
        void SetOverrideColorScheme(const Core::ICoreScheme&);

        ::Microsoft::Console::Render::Renderer* GetRenderer() const noexcept;
        HANDLE SwapChainHandle() const;
        // The size, in DIPs, that the terminal was last laid out at. Still true
        // while its tab is in the background and nothing lays it out.
        winrt::Windows::Foundation::Size PanelSize() const noexcept { return { _panelWidth, _panelHeight }; }
        void AttachToNewControl();

        void SizeChanged(const float width, const float height);
        void ScaleChanged(const float scale);
        void SizeOrScaleChanged(const float width, const float height, const float scale);

        void AdjustFontSize(float fontSizeDelta);
        void ResetFontSize();
        FontInfo GetFont() const;
        winrt::Windows::Foundation::Size FontSizeInDips() const;

        winrt::Windows::Foundation::Size FontSize() const noexcept;
        uint16_t FontWeight() const noexcept;

        til::color ForegroundColor() const;
        til::color BackgroundColor() const;

        void WriteInputString(const std::wstring_view& str, WriteInputStringType type);
        bool CopySelectionToClipboard(bool singleLine, bool withControlSequences, const CopyFormat formats);
        void SelectAll();
        void ClearSelection();
        bool ToggleBlockSelection();
        void ToggleMarkMode();
        Control::SelectionInteractionMode SelectionMode() const;
        bool SwitchSelectionEndpoint();
        bool ExpandSelectionToWord();
        bool TryMarkModeKeybinding(const WORD vkey,
                                   const ::Microsoft::Terminal::Core::ControlKeyStates modifiers);

        // How far the shell of a new pane has come.
        struct StartProgress
        {
            til::point cursor;
            bool atPrompt = false; // only known with shell integration
        };
        StartProgress GetStartProgress() const;

        // What has become of characters that were typed at a position.
        struct Echo
        {
            size_t count = 0; // this many are on the screen
            til::point end; // and the next one belongs here
            bool secret = false;
        };
        void HideSecrets(bool hide);
        til::point CursorInBuffer() const;
        Echo FindEcho(til::point from, std::wstring_view typed) const;

        std::wstring TextToReadAloud() const;
        bool HasOutputToReadAloud() const;

        bool InViMode() const;
        std::optional<::Microsoft::Terminal::Core::Terminal::ViInfo> ViInfo() const;
        bool TryViModeKey(const WORD vkey, const WORD scanCode, const ::Microsoft::Terminal::Core::ControlKeyStates modifiers);
        bool ViSearch(const SearchRequest& request);

        void GotFocus();
        void LostFocus();

        void ToggleShaderEffects();
        void AdjustOpacity(const float adjustment);
        void ResumeRendering();

        void SetHoveredCell(Core::Point terminalPosition);
        void ClearHoveredCell();
        std::vector<::Microsoft::Terminal::Core::VisibleLink> GetVisibleLinks();
        winrt::hstring GetHyperlink(const Core::Point position, ::Microsoft::Terminal::Core::HyperlinkSource* source = nullptr) const;
        std::pair<int32_t, int32_t> GetHyperlinkColumns(const Core::Point position, const winrt::hstring& uri) const;
        std::pair<int32_t, int32_t> GetHyperlinkRows(const Core::Point position) const;
        bool IsSameHyperlink(const Core::Point from, const Core::Point to, const winrt::hstring& uri) const;
        std::shared_ptr<const GraphicsImage> GetImage(const Core::Point position) const;
        bool IsHyperlinkClickable(::Microsoft::Terminal::Core::HyperlinkSource source) const;
        winrt::hstring HoveredUriText() const;
        Windows::Foundation::IReference<Core::Point> HoveredCell() const;
        til::rect HoveredHyperlinkRect() const noexcept;

        ::Microsoft::Console::Render::IRenderData* GetRenderData() const;

        void ColorSelection(const Control::SelectionColor& fg, const Control::SelectionColor& bg, Core::MatchMode matchMode);

        void Close();
        void PersistToPath(const std::wstring& path, bool elevated);
        void RestoreFromPath(const wchar_t* path, bool showRestoredLine, bool continues = false) const;
        std::wstring SerializeScreen() const;

        // No picture is read while one of these is there: the one that is being read ends, and the
        // terminal goes on without it. For whoever is about to wait for the thread that does it.
        class PictureStop
        {
        public:
            explicit PictureStop(const ControlCore& core);
            ~PictureStop();
            PictureStop(const PictureStop&) = delete;
            PictureStop& operator=(const PictureStop&) = delete;

        private:
            const ControlCore& _core;
        };

        void ClearQuickFix();

        void OpenCWD();
        void CopyTextToClipboard(const winrt::hstring& text);

#pragma region ICoreState
        const size_t TaskbarState() const noexcept;
        const size_t TaskbarProgress() const noexcept;
        Control::ProgramStatusInfo GetProgramStatus() const;
        void MarkProgramStatusSeen();

        void WatchText(const winrt::hstring& text);
        void StopWatchingText();
        bool IsWatchingText() const noexcept;
        void GoToMatch(const Control::TextMatchedEventArgs& match);

        hstring Title();
        Windows::Foundation::IReference<winrt::Windows::UI::Color> TabColor() noexcept;
        hstring WorkingDirectory() const;
        hstring WorkingDirectoryHost() const;

        TerminalConnection::ConnectionState ConnectionState() const;

        int ScrollOffset();
        Core::Size ViewportSize() const;
        int BufferHeight() const;

        void InjectTextAtCursor(const winrt::hstring& text);
        bool SendTmuxCommand(std::wstring_view command);
        void SetFixedSize(til::size size);

        bool HasSelection() const;
        bool HasMultiLineSelection() const;
        winrt::hstring SelectedText(bool trimTrailingWhitespace) const;

        bool BracketedPasteEnabled() const noexcept;

        Windows::Foundation::Collections::IVector<Control::ScrollMark> ScrollMarks() const;
        void AddMark(const Control::ScrollMark& mark);
        void ClearMark();
        void ClearAllMarks();
        void ScrollToMark(const Control::ScrollToMarkDirection& direction);

        void SelectCommand(const bool goUp);
        void SelectOutput(const bool goUp);

        void ContextMenuSelectCommand();
        void ContextMenuSelectOutput();
#pragma endregion

#pragma region ITerminalInput
        bool TrySendKeyEvent(const WORD vkey,
                             const WORD scanCode,
                             const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                             const bool keyDown);
        bool SendCharEvent(const wchar_t ch,
                           const WORD scanCode,
                           const ::Microsoft::Terminal::Core::ControlKeyStates modifiers);
        bool SendMouseEvent(const til::point viewportPos,
                            const unsigned int uiButton,
                            const ::Microsoft::Terminal::Core::ControlKeyStates states,
                            const short wheelDelta,
                            const ::Microsoft::Console::VirtualTerminal::TerminalInput::MouseButtonState state);
        void UserScrollViewport(const int viewTop, bool fromScrollBar = false);
        void ResetCursorBlinkTimeout();

        void ClearBuffer(Control::ClearBufferType clearType);

#pragma endregion

        bool IsVtMouseModeEnabled() const;
        bool ShouldSendAlternateScroll(const unsigned int uiButton, const int32_t delta) const;
        Core::Point CursorPosition() const;
        bool ForceCursorVisible() const noexcept;
        void ForceCursorVisible(bool force);

        bool CopyOnSelect() const;
        Control::SelectionData SelectionInfo() const;
        void SetSelectionAnchor(const til::point position);
        void SetEndSelectionPoint(const til::point position);

        SearchResults Search(const SearchRequest& request);
        const std::vector<til::point_span>& SearchResultRows() const noexcept;
        void ClearSearch();

        void LeftClickOnTerminal(const til::point terminalPosition,
                                 const int numberOfClicks,
                                 const bool altEnabled,
                                 const bool shiftEnabled,
                                 const bool isOnOriginalPosition,
                                 bool& selectionNeedsToBeCopied);

        void AttachUiaEngine(::Microsoft::Console::Render::UiaEngine* const pEngine);
        void DetachUiaEngine(::Microsoft::Console::Render::UiaEngine* const pEngine);

        bool IsInReadOnlyMode() const;
        void ToggleReadOnlyMode();
        void SetReadOnlyMode(const bool readOnlyState);

        hstring ReadEntireBuffer() const;
        hstring ReadViewportText(int32_t maxRows) const;
        bool ViewportContains(const hstring& needle) const;
        Control::CommandHistoryContext CommandHistory() const;
        bool QuickFixesAvailable() const noexcept;
        void UpdateQuickFixes(const Windows::Foundation::Collections::IVector<hstring>& quickFixes);

        void AdjustOpacity(const float opacity, const bool relative);

        void WindowVisibilityChanged(const bool showOrHide);
        void ContentVisibilityChanged(const bool visible);

        uint64_t OwningHwnd();
        void OwningHwnd(uint64_t owner);

        TerminalConnection::ITerminalConnection Connection();
        void Connection(const TerminalConnection::ITerminalConnection& connection);
        void HardResetWithoutErase();

        void AnchorContextMenu(til::point viewportRelativeCharacterPosition);

        bool ShouldShowSelectCommand();
        bool ShouldShowSelectOutput();

        winrt::Windows::Foundation::Size RenderedSize();
        void ResizeToDimensions(uint32_t width, uint32_t height, winrt::Windows::Foundation::Size& newSizeInPixels);

        void PreviewInput(std::wstring_view input);

        using TimerHandle = ::Microsoft::Console::Render::TimerHandle;
        TimerHandle RegisterRenderTimer(const char* name, std::function<void()> callback);
        bool IsRenderTimerRunning(TimerHandle h);
        void StartRepeatingRenderTimer(TimerHandle h, uint64_t micros);
        void StopRenderTimer(TimerHandle h);

        RUNTIME_SETTING(float, Opacity, _settings.Opacity());
        RUNTIME_SETTING(float, FocusedOpacity, FocusedAppearance().Opacity());
        RUNTIME_SETTING(bool, UseAcrylic, _settings.UseAcrylic());

        // -------------------------------- Events ---------------------------------------
        std::function<void(CoreScrollPositionUpdate)> ScrollPositionChanged;

        // Draws the live pages and files over the output: see InlinePages.h.
        void PageLayer(std::shared_ptr<::Microsoft::Terminal::WebViews::IPageLayer> layer);
        void PageShowing(uint64_t serial, ::Microsoft::Terminal::RichPlacement::Showing showing);
        const std::shared_ptr<::Microsoft::Terminal::WebViews::PageAnswers>& PageAnswers() const noexcept { return _pageAnswers; }

        // -------------------------------- WinRT Events ---------------------------------
        // clang-format off
        til::typed_event<IInspectable, Control::FontSizeChangedArgs> FontSizeChanged;

        til::typed_event<IInspectable, Control::TitleChangedEventArgs> TitleChanged;
        til::typed_event<IInspectable, Control::WriteToClipboardEventArgs> WriteToClipboard;
        til::typed_event<> WarningBell;
        til::typed_event<> TabColorChanged;
        til::typed_event<> BackgroundColorChanged;
        til::typed_event<> TaskbarProgressChanged;
        til::typed_event<> ConnectionStateChanged;
        til::typed_event<> HoveredHyperlinkChanged;
        til::typed_event<IInspectable, IInspectable> RendererEnteredErrorState;
        til::typed_event<> SwapChainChanged;
        til::typed_event<IInspectable, Control::RendererWarningArgs> RendererWarning;
        til::typed_event<IInspectable, Control::NoticeEventArgs> RaiseNotice;
        til::typed_event<IInspectable, Control::TransparencyChangedEventArgs> TransparencyChanged;
        til::typed_event<> OutputIdle;
        til::typed_event<IInspectable, Control::ShowWindowArgs> ShowWindowChanged;
        til::typed_event<IInspectable, Control::UpdateSelectionMarkersEventArgs> UpdateSelectionMarkers;
        til::typed_event<IInspectable, Control::OpenHyperlinkEventArgs> OpenHyperlink;
        // Raised by the vi keys that search, with true for the one that goes forward.
        til::event<winrt::delegate<bool>> ViSearchRequested;
        til::typed_event<IInspectable, Control::CompletionsChangedEventArgs> CompletionsChanged;
        til::typed_event<IInspectable, Control::SearchMissingCommandEventArgs> SearchMissingCommand;
        til::typed_event<IInspectable, Control::ShowNotificationEventArgs> ShowNotification;
        til::typed_event<IInspectable, Control::CommandFinishedEventArgs> CommandFinished;
        til::typed_event<IInspectable, Control::TextMatchedEventArgs> TextMatched;
        til::typed_event<> ProgramStatusChanged;
        til::typed_event<> RefreshQuickFixUI;
        til::typed_event<IInspectable, Control::WindowSizeChangedEventArgs> WindowSizeChanged;
        til::typed_event<IInspectable, Control::EnterTmuxControlEventArgs> EnterTmuxControl;
        til::typed_event<> CloseTerminalRequested;
        til::typed_event<> RestartTerminalRequested;
        // clang-format on

    private:
        struct SharedState
        {
            std::unique_ptr<til::throttled_func<>> outputIdle;
            std::unique_ptr<til::throttled_func<bool>> focusChanged;
            std::unique_ptr<til::throttled_func<>> findWatchedText;
            std::shared_ptr<ThrottledFunc<CoreScrollPositionUpdate>> updateScrollBar;
        };

        // What the user asked for in this pane, and what they asked for in settings.
        std::vector<winrt::hstring> _watchedTexts;
        std::vector<std::wstring> _watchedPatterns;
        // Read on the thread of the connection.
        std::atomic<bool> _watchesText{ false };
        void _updateWatchedTextUnderLock();

        struct ViSearchText
        {
            std::wstring Text;
            bool GoForward{ true };
            bool CaseSensitive{ false };
            bool RegularExpression{ false };
        };
        ViSearchText _viSearch;
        void _updateViModeUnderLock();
        void _updateHiddenPatternsUnderLock();
        bool _viFindNext(const bool otherWay, const int32_t count);

        void _setupDispatcherAndCallbacks();
        void _closeConnection();

        std::pair<til::CoordType, til::CoordType> _viewportRowRange(const TextBuffer& textBuffer, int32_t maxRows) const;

        bool _setFontSizeUnderLock();
        void _updateFont();
        void _updateConnectionCellSize();
        void _raiseFontSizeChanged();
        void _refreshSizeUnderLock();
        void _updateSelectionUI();
        bool _shouldTryUpdateSelection(const WORD vkey);

        void _handleControlC();
        void _sendInputToConnection(std::wstring_view wstr);
        void _sendInput(std::wstring_view wstr);

        void _emitScrollUpdate(const SharedState&, const CoreScrollPositionUpdate& update);

#pragma region TerminalCoreCallbacks
        void _terminalWarningBell();
        void _terminalTitleChanged(std::wstring_view wstr);
        void _terminalScrollPositionChanged(const int viewTop,
                                            const int viewHeight,
                                            const int bufferSize);
        void _terminalTaskbarProgressChanged();
        void _terminalShowWindowChanged(bool showOrHide);
        void _terminalPlayMidiNote(const int noteNumber,
                                   const int velocity,
                                   const std::chrono::microseconds duration);
        bool _readPicture(std::span<const uint8_t> data, bool onlyPng, GraphicsImage& image);
        std::unique_lock<til::recursive_ticket_lock> _lockBetweenWrites() const;
        safe_void_coroutine _tryGraphicsAgain(size_t retries);
        void _terminalSearchMissingCommand(std::wstring_view missingCommand, const til::CoordType& bufferRow);
        void _terminalShowNotification(std::wstring_view title, std::wstring_view body);
        void _terminalCommandFinished(std::wstring_view command, std::chrono::steady_clock::duration duration, std::optional<unsigned int> exitCode);
        void _terminalWindowSizeChanged(int32_t width, int32_t height);

        void _terminalCompletionsChanged(std::wstring_view menuJson, unsigned int replaceLength);
#pragma endregion

#pragma region RendererCallbacks
        void _rendererWarning(const HRESULT hr, wil::zwstring_view parameter);
        // What has been said about shaders already.
        std::set<std::wstring> _shaderErrors;
        // Held while the text is written to a file.
        std::mutex _persistMutex;
        std::optional<uint64_t> _persistedMutationId;
        static LoadedShaders _loadShaders(const IControlAppearance& appearance);
        static void _compileShadersElsewhere();
        static void _tryShadersAgain(const IControlAppearance& appearance);
        void _applyShadersUnderLock(LoadedShaders shaders, const IControlAppearance& appearance);
        void _showShadersUnderLock(std::vector<LoadedShader> shaders);
        safe_void_coroutine _translateShaders(std::vector<std::wstring> paths, uint64_t wanted);
        // Counts up, so that a translation that took long doesn't replace what came after it.
        uint64_t _shadersWanted{ 0 };
        safe_void_coroutine _renderEngineSwapChainChanged(const HANDLE handle);
        void _rendererBackgroundColorChanged();
        void _rendererTabColorChanged();
        void _rendererEnteredErrorState();
#pragma endregion

        void _raiseReadOnlyWarning();
        void _updateAntiAliasingMode();
        void _connectionOutputHandler(winrt::array_view<const char16_t> str);
        void _connectionStateChangedHandler(const TerminalConnection::ITerminalConnection&, const Windows::Foundation::IInspectable&);
        void _updateHoveredCell(const std::optional<til::point> terminalPosition);
        void _refreshHoveredCell();
        void _setOpacity(const float opacity, const bool focused = true);

        bool _isBackgroundTransparent();
        void _focusChanged(bool focused);

        void _selectSpan(til::point_span s);
        void _repositionCursorWithMouse(const til::point terminalPosition);

        void _contextMenuSelectMark(
            const til::point& pos,
            bool (*filter)(const ::MarkExtents&),
            til::point_span (*getSpan)(const ::MarkExtents&));

        bool _clickedOnMark(const til::point& pos, bool (*filter)(const ::MarkExtents&));

        inline bool _IsClosing() const noexcept
        {
#ifndef NDEBUG
            if (_dispatcher)
            {
                // _closing isn't atomic and may only be accessed from the main thread.
                //
                // Though, the unit tests don't actually run in TAEF's main
                // thread, so we don't care when we're running in tests.
                assert(_inUnitTests || _dispatcher.HasThreadAccess());
            }
#endif
            return _closing;
        }

        // Caches responses generated by our VT parser (= improved batching).
        std::wstring _pendingResponses;
        // From the start of tmux's control mode to its end. Set on the connection's thread.
        std::atomic<bool> _tmuxControlMode{ false };
        std::optional<til::size> _fixedSize;

        // Font stuff.
        FontInfoDesired _desiredFont;
        FontInfo _actualFont;
        bool _builtinGlyphs = true;
        bool _colorGlyphs = true;
        FontVariants _fontVariants;
        CSSLengthPercentage _cellWidth;
        CSSLengthPercentage _cellHeight;
        float _accumulatedFontSizeDelta = 0.f; // Preserved across reloads to prevent user zoom from being overwritten.

        // Rendering stuff.
        winrt::handle _lastSwapChainHandle{ nullptr };
        uint64_t _owningHwnd{ 0 };
        float _panelWidth{ 0 };
        float _panelHeight{ 0 };
        float _compositionScale{ 0 };

        // The first two need the console lock. The third is the render thread's own.
        std::shared_ptr<::Microsoft::Terminal::WebViews::IPageLayer> _pageLayer;
        ::Microsoft::Terminal::WebViews::PageFrame _pageFrame;
        std::pair<std::shared_ptr<::Microsoft::Terminal::WebViews::IPageLayer>, ::Microsoft::Terminal::WebViews::PageFrame> _presentingPages;
        std::shared_ptr<::Microsoft::Terminal::WebViews::PageAnswers> _pageAnswers{ std::make_shared<::Microsoft::Terminal::WebViews::PageAnswers>() };
        std::optional<bool> _showPages;
        void _updatePageTypesUnderLock();
        void _framePainted();
        void _framePresenting();
        uint8_t _renderFailures{ 0 };
        size_t _graphicsRetries{ 0 };
        bool _forceCursorVisible = false;
        bool _windowVisible = true;
        bool _contentVisible = true;

        // Audio stuff.
        MidiAudio _midiAudio;
        wil::unique_threadpool_timer _midiAudioSkipTimer{}; // destroyed before _midiAudio

        // A picture that is being read. The flag belongs to the terminal's lock.
        bool _readingPicture{ false };
        wil::unique_event _pictureCancel{ wil::EventOptions::ManualReset };
        mutable wil::srwlock _pictureStopsLock;
        mutable size_t _pictureStops{ 0 };

        // Other stuff.
        winrt::Windows::System::DispatcherQueue _dispatcher{ nullptr };
        IControlSettings _settings{ nullptr };
        bool _hasUnfocusedAppearance{ false };
        IControlAppearance _unfocusedAppearance{ nullptr };
        Core::ICoreScheme _focusedColorSchemeOverride{ nullptr };
        til::point _contextMenuBufferPosition{ 0, 0 };
        Windows::Foundation::Collections::IVector<hstring> _cachedQuickFixes{ nullptr };
        ::Search _searcher;
        std::optional<wchar_t> _leadingSurrogate;
        std::optional<til::point> _lastHoveredCell;
        ::Microsoft::Terminal::Core::Terminal::HyperlinkInfo _lastHoveredLink;
        std::atomic<bool> _initializedTerminal{ false };
        bool _isReadOnly{ false };
        bool _closing{ false };

        struct StashedColorScheme
        {
            std::array<COLORREF, TextColor::TABLE_SIZE> scheme;
            size_t foregroundAlias;
            size_t backgroundAlias;
        };
        std::unique_ptr<StashedColorScheme> _stashedColorScheme;

        // ----------------------------------------------------------------------------------------
        // These are ordered last to ensure they're destroyed first.
        // This ensures that their respective contents stops taking dependency on the above.
        // I recommend reading the following paragraphs in reverse order.
        // ----------------------------------------------------------------------------------------

        // ↑ This one is tricky - all of these are raw pointers:
        //   1. _terminal depends on _renderer (for invalidations)
        //   2. _renderer depends on _terminal (for IRenderData)
        //      = circular dependency = architectural flaw (lifetime issues) = TODO
        //   3. _renderer depends on _renderEngine (AtlasEngine)
        // To solve the knot, we manually stop the renderer in the destructor,
        // which breaks 2. We can proceed then proceed to break 1. and then 3.
        std::unique_ptr<::Microsoft::Console::Render::Atlas::AtlasEngine> _renderEngine{ nullptr }; // 3.
        std::unique_ptr<::Microsoft::Console::Render::Renderer> _renderer{ nullptr }; // 3.
        std::shared_ptr<::Microsoft::Terminal::Core::Terminal> _terminal{ nullptr }; // 1.

        // ↑ MOST IMPORTANTLY: `_outputIdle` takes dependency on the raw `this` pointer (necessarily).
        // Destroying SharedState here will block until all pending `debounced_func_trailing` calls are completed.
        til::shared_mutex<SharedState> _shared;

        // ↑ Prevent any more unnecessary `_outputIdle` calls.
        // Technically none of these members are destroyed here. Instead, the destructor will call Close()
        // which calls _closeConnection() which in turn manually & safely destroys them in the correct order.
        TerminalConnection::ITerminalConnection::TerminalOutput_revoker _connectionOutputEventRevoker;
        TerminalConnection::ITerminalConnection::StateChanged_revoker _connectionStateChangedRevoker;
        TerminalConnection::ITerminalConnection _connection{ nullptr };

        friend class ControlUnitTests::ControlCoreTests;
        friend class ControlUnitTests::ControlInteractivityTests;
        bool _inUnitTests{ false };
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(SelectionColor);
}
