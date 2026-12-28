// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Module Name:
// - ControlInteractivity.h
//
// Abstract:
// - This is a wrapper for the `ControlCore`. It holds the logic for things like
//   double-click, right click copy/paste, selection, etc. This is intended to
//   be a UI framework-independent abstraction. The methods this layer exposes
//   can be called the same from both the WinUI `TermControl` and the WPF
//   control.
//
// Author:
// - Mike Griese (zadjii-msft) 01-Apr-2021

#pragma once

#include "EventArgs.h"
#include "../buffer/out/search.h"

#include "ControlCore.h"
#include "../../renderer/uia/UiaRenderer.hpp"

namespace ControlUnitTests
{
    class ControlCoreTests;
    class ControlInteractivityTests;
};

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // What the user did to an image in the terminal.
    enum class ImageGesture
    {
        Enlarge,
        Menu,
        Drag,
    };

    struct ControlInteractivity : winrt::implements<ControlInteractivity, winrt::Windows::Foundation::IInspectable, IContentHandle>
    {
    public:
        ControlInteractivity(IControlSettings settings,
                             Control::IControlAppearance unfocusedAppearance,
                             TerminalConnection::ITerminalConnection connection,
                             Windows::System::DispatcherQueue dispatcher = nullptr);

        void GotFocus();
        void LostFocus();
        void UpdateSettings();
        void Initialize();
        winrt::com_ptr<ControlCore> Core();

        void Close();
        void Detach();

        void SetUiaEventDispatcher(::Microsoft::Console::Types::IUiaEventDispatcher* uiaEventDispatcher);
        ::Microsoft::Console::Render::IRenderData* GetRenderData() const;

#pragma region Input Methods
        void PointerPressed(const uint32_t pointerId,
                            Control::MouseButtonState buttonState,
                            const unsigned int pointerUpdateKind,
                            const uint64_t timestamp,
                            const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                            const Core::Point pixelPosition);
        void TouchPressed(const Core::Point contactPoint);

        bool PointerMoved(const uint32_t pointerId,
                          Control::MouseButtonState buttonState,
                          const unsigned int pointerUpdateKind,
                          const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                          const Core::Point pixelPosition);
        void TouchMoved(const Core::Point newTouchPoint);

        void PointerReleased(const uint32_t pointerId,
                             Control::MouseButtonState buttonState,
                             const unsigned int pointerUpdateKind,
                             const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                             const Core::Point pixelPosition);
        void TouchReleased();

        bool MouseWheel(const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                        const Core::Point delta,
                        const Core::Point pixelPosition,
                        const Control::MouseButtonState state);

        void UpdateScrollbar(const float newValue);

#pragma endregion

        bool CopySelectionToClipboard(bool singleLine,
                                      bool withControlSequences,
                                      const CopyFormat formats);
        void RequestPasteTextFromClipboard();
        void SetEndSelectionPoint(const Core::Point pixelPosition);

        uint64_t Id();
        void AttachToNewControl();

        til::typed_event<IInspectable, Control::OpenHyperlinkEventArgs> OpenHyperlink;
        til::typed_event<IInspectable, Control::PasteFromClipboardEventArgs> PasteFromClipboard;
        til::typed_event<IInspectable, Control::ScrollPositionChangedArgs> ScrollPositionChanged;
        til::typed_event<IInspectable, Control::ContextMenuRequestedEventArgs> ContextMenuRequested;
        // The position is in pixels, like the one the pointer event came with.
        til::event<winrt::delegate<ImageGesture, std::shared_ptr<const GraphicsImage>, Core::Point>> ImageGestureMade;

        til::typed_event<IInspectable, IInspectable> Closed;

    private:
        // NOTE: _uiaEngine must be ordered before _core.
        //
        // ControlCore::AttachUiaEngine receives a IRenderEngine as a raw pointer, which we own.
        // We must ensure that we first destroy the ControlCore before the UiaEngine instance
        // in order to safely resolve this unsafe pointer dependency. Otherwise, a deallocated
        // IRenderEngine is accessed when ControlCore calls Renderer::TriggerTeardown.
        // (C++ class members are destroyed in reverse order.)
        std::unique_ptr<::Microsoft::Console::Render::UiaEngine> _uiaEngine;

        winrt::com_ptr<ControlCore> _core{ nullptr };
        UINT _rowsToScroll = 3;
        float _internalScrollbarPosition = 0;

        // If this is set, then we assume we are in the middle of panning the
        //      viewport via touch input.
        std::optional<Core::Point> _touchAnchor;

        using Timestamp = uint64_t;

        // imported from WinUser
        // Used for PointerPoint.Timestamp Property (https://docs.microsoft.com/en-us/uwp/api/windows.ui.input.pointerpoint.timestamp#Windows_UI_Input_PointerPoint_Timestamp)
        Timestamp _multiClickTimer;
        unsigned int _multiClickCounter;
        Timestamp _lastMouseClickTimestamp;
        std::optional<Core::Point> _lastMouseClickPos;
        std::optional<Core::Point> _singleClickTouchdownPos;
        // Link pressed with a left-click chord; activated on release, but only if it
        // did not turn into a selection drag. The position and time of that press let
        // the release tell a click from a drag, and the first click of a double-click
        // from the second, without relying on the selection - which an app with VT
        // mouse mode on never gets to make.
        winrt::hstring _pendingSingleClickHyperlink;
        std::optional<Core::Point> _pendingSingleClickPos;
        Timestamp _pendingSingleClickTimestamp{ 0 };
        // Which of the two chords armed the pending link, so the release runs
        // the matching action rather than always the primary one.
        bool _pendingSingleClickAlternative{ false };
        // GH#20630: a middle- or double-click chord consumes its press, so the app
        // never sees the press; the matching release must not reach it either.
        bool _hyperlinkChordConsumedPress{ false };
        std::optional<Core::Point> _lastMouseClickPosNoSelection;
        // The image the left button went down on. Releasing it there enlarges
        // the image, moving away first drags it out.
        struct ImagePress
        {
            std::shared_ptr<const GraphicsImage> image;
            Core::Point position{};
        };
        std::optional<ImagePress> _imagePress;
        // This field tracks whether the selection has changed meaningfully
        // since it was last copied. It's generally used to prevent copyOnSelect
        // from firing when the pointer _just happens_ to be released over the
        // terminal.
        bool _selectionNeedsToBeCopied;

        std::optional<til::point> _lastHoveredCell{ std::nullopt };
        // Track the last hyperlink ID we hovered over
        uint16_t _lastHoveredId{ 0 };

        std::optional<interval_tree::IntervalTree<til::point, size_t>::interval> _lastHoveredInterval{ std::nullopt };

        uint64_t _id;
        static std::atomic<uint64_t> _nextId;

        bool _focused{ false };

        // Auto scroll occurs when user, while selecting, drags cursor outside
        // viewport. View is then scrolled to 'follow' the cursor.
        double _autoScrollVelocity;
        std::optional<uint32_t> _autoScrollingPointerId;
        std::optional<Core::Point> _autoScrollingPointerPoint;
        ControlCore::TimerHandle _autoScrollTimer;
        std::optional<std::chrono::high_resolution_clock::time_point> _lastAutoScrollUpdateTime;
        bool _pointerPressedInBounds{ false };

        std::shared_ptr<const GraphicsImage> _imageToPress(const til::point terminalPosition, const ::Microsoft::Terminal::Core::ControlKeyStates modifiers) const;
        bool _movedFromPress(const Core::Point pressed, const Core::Point now) const;

        void _tryStartAutoScroll(const uint32_t id, const Core::Point& point, const double scrollVelocity);
        void _tryStopAutoScroll(const uint32_t pointerId);
        void _updateAutoScroll();
        double _getAutoScrollSpeed(double cursorDistanceFromBorder) const;

        void _createInteractivityTimers();
        void _destroyInteractivityTimers();

        unsigned int _numberOfClicks(Core::Point clickPos, Timestamp clickTime);
        void _updateSystemParameterSettings() noexcept;

        void _mouseTransparencyHandler(const int32_t mouseDelta) const;
        void _mouseZoomHandler(const int32_t mouseDelta) const;
        void _mouseScrollHandler(const int32_t mouseDelta,
                                 const Core::Point terminalPosition,
                                 const bool isLeftButtonPressed);

        void _hyperlinkHandler(const std::wstring_view uri, const bool isAlternative = false);
        bool _canSendVTMouseInput(const ::Microsoft::Terminal::Core::ControlKeyStates modifiers);

        // Which configured click chord, if any, a press matches. Chords are
        // (modifier, gesture) pairs -- see hyperlink.primaryClick* and
        // hyperlink.alternativeClick*.
        enum class HyperlinkChord
        {
            None = 0,
            Primary,
            Alternative,
        };
        HyperlinkChord _matchHyperlinkChord(const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                                            const Control::MouseButtonState buttonState,
                                            const unsigned int clickCount) const;
        Control::HyperlinkClickGesture _hyperlinkChordGesture(const HyperlinkChord chord) const;
        // What _numberOfClicks would return, without advancing its state -- a
        // chord has to be identified before we know which branch consumes it.
        unsigned int _peekClickCount(Core::Point clickPos, Timestamp clickTime) const;
        bool _shouldSendAlternateScroll(const ::Microsoft::Terminal::Core::ControlKeyStates modifiers, const Core::Point delta);

        til::point _getTerminalPosition(const til::point pixelPosition, bool roundToNearestCell);

        bool _sendMouseEventHelper(const til::point terminalPosition,
                                   const unsigned int pointerUpdateKind,
                                   const ::Microsoft::Terminal::Core::ControlKeyStates modifiers,
                                   const SHORT wheelDelta,
                                   Control::MouseButtonState buttonState);

        friend class ControlUnitTests::ControlCoreTests;
        friend class ControlUnitTests::ControlInteractivityTests;
    };
}
