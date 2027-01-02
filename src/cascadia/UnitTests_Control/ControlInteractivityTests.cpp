// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "../TerminalControl/EventArgs.h"
#include "../TerminalControl/ControlInteractivity.h"
#include "../TerminalControl/ImageEncoding.h"

#include "../../inc/TestUtils.h"
#include "MockControlSettings.h"
#include "MockConnection.h"

using namespace ::Microsoft::Console;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;

using namespace winrt;
using namespace winrt::Microsoft::Terminal;
using namespace ::Microsoft::Terminal::Core;
using namespace ::Microsoft::Console::VirtualTerminal;

namespace ControlUnitTests
{
    class ControlInteractivityTests
    {
        BEGIN_TEST_CLASS(ControlInteractivityTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:0:10") // 10s timeout
        END_TEST_CLASS()

        TEST_METHOD(TestAdjustAcrylic);
        TEST_METHOD(TestScrollWithMouse);

        TEST_METHOD(CreateSubsequentSelectionWithDragging);
        TEST_METHOD(ScrollWithSelection);
        TEST_METHOD(TestScrollWithTrackpad);
        TEST_METHOD(TestQuickDragOnSelect);

        TEST_METHOD(TestDragSelectOutsideBounds);

        TEST_METHOD(PointerClickOutsideActiveRegion);
        TEST_METHOD(IncrementCircularBufferWithSelection);

        TEST_METHOD(GetMouseEventsInTest);
        TEST_METHOD(AltBufferClampMouse);

        TEST_METHOD(SingleClickOpensLink);

        TEST_METHOD(FindsImages);
        TEST_METHOD(ImageGestures);
        TEST_METHOD(EncodesImages);

        TEST_CLASS_SETUP(ClassSetup)
        {
            winrt::init_apartment(winrt::apartment_type::single_threaded);

            return true;
        }
        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            winrt::uninit_apartment();
            return true;
        }

        std::tuple<winrt::com_ptr<MockControlSettings>,
                   winrt::com_ptr<MockConnection>>
        _createSettingsAndConnection()
        {
            Log::Comment(L"Create settings object");
            auto settings = winrt::make_self<MockControlSettings>();
            VERIFY_IS_NOT_NULL(settings);

            Log::Comment(L"Create connection object");
            auto conn = winrt::make_self<MockConnection>();
            VERIFY_IS_NOT_NULL(conn);

            return { settings, conn };
        }

        std::tuple<winrt::com_ptr<Control::implementation::ControlCore>,
                   winrt::com_ptr<Control::implementation::ControlInteractivity>>
        _createCoreAndInteractivity(Control::IControlSettings settings,
                                    TerminalConnection::ITerminalConnection conn)
        {
            Log::Comment(L"Create ControlInteractivity object");
            auto interactivity = winrt::make_self<Control::implementation::ControlInteractivity>(settings, settings, conn);
            VERIFY_IS_NOT_NULL(interactivity);
            auto core = interactivity->_core;
            core->_inUnitTests = true;
            VERIFY_IS_NOT_NULL(core);

            return { core, interactivity };
        }

        void _standardInit(winrt::com_ptr<Control::implementation::ControlCore> core,
                           winrt::com_ptr<Control::implementation::ControlInteractivity> interactivity)
        {
            // "Consolas" ends up with an actual size of 9x19 at 96DPI. So
            // let's just arbitrarily start with a 270x380px (30x20 chars) window
            core->Initialize(270, 380, 1.0);
#ifndef NDEBUG
            core->_terminal->_suppressLockChecks = true;
#endif
            VERIFY_IS_TRUE(core->_initializedTerminal);
            VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
            interactivity->Initialize();
        }

        // Returns a scope_exit callback that should be used to ensure all
        // output is drained.
        auto _addInputCallback(const winrt::com_ptr<MockConnection>& conn,
                               std::deque<std::wstring>& expectedOutput)
        {
            conn->TerminalOutput([&](const winrt::array_view<const char16_t> str) {
                VERIFY_IS_GREATER_THAN(expectedOutput.size(), 0u);
                const auto actual = winrt_array_to_wstring_view(str);
                const auto expected = expectedOutput.front();
                expectedOutput.pop_front();
                Log::Comment(fmt::format(L"Received: \"{}\"", til::visualize_nonspace_control_codes(std::wstring{ actual })).c_str());
                Log::Comment(fmt::format(L"Expected: \"{}\"", til::visualize_nonspace_control_codes(expected)).c_str());
                VERIFY_ARE_EQUAL(expected, actual);
            });

            return std::move(wil::scope_exit([&]() {
                VERIFY_ARE_EQUAL(0u, expectedOutput.size(), L"Validate we drained all the expected output");
            }));
        }
    };

    void ControlInteractivityTests::TestAdjustAcrylic()
    {
        Log::Comment(L"Test that scrolling the mouse wheel with Ctrl+Shift changes opacity");
        Log::Comment(L"(This test won't log as it goes, because it does some 200 verifications.)");

        WEX::TestExecution::SetVerifyOutput verifyOutputScope{ WEX::TestExecution::VerifyOutputSettings::LogOnlyFailures };

        BEGIN_TEST_METHOD_PROPERTIES()
            TEST_METHOD_PROPERTY(L"Data:useAcrylic", L"{true, false}")
        END_TEST_METHOD_PROPERTIES()
        bool useAcrylic;
        VERIFY_SUCCEEDED(TestData::TryGetValue(L"useAcrylic", useAcrylic), L"whether or not we should enable acrylic");

        auto [settings, conn] = _createSettingsAndConnection();

        settings->UseAcrylic(useAcrylic);
        settings->Opacity(0.5f);

        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);

        // A callback to make sure that we're raising TransparencyChanged events
        auto expectedOpacity = 0.5f;
        auto opacityCallback = [&](auto&&, Control::TransparencyChangedEventArgs args) mutable {
            VERIFY_ARE_EQUAL(expectedOpacity, args.Opacity());
            VERIFY_ARE_EQUAL(expectedOpacity, core->Opacity());
            // The Settings object's opacity shouldn't be changed
            VERIFY_ARE_EQUAL(0.5f, settings->Opacity());

            auto expectedUseAcrylic = expectedOpacity < 1.0f &&
                                      (useAcrylic);
            VERIFY_ARE_EQUAL(useAcrylic, settings->UseAcrylic());
            VERIFY_ARE_EQUAL(expectedUseAcrylic, core->UseAcrylic());
        };
        core->TransparencyChanged(opacityCallback);

        const auto modifiers = ControlKeyStates(ControlKeyStates::RightCtrlPressed | ControlKeyStates::ShiftPressed);
        const Control::MouseButtonState buttonState{};

        Log::Comment(L"Scroll in the positive direction, increasing opacity");
        // Scroll more than enough times to get to 1.0 from .5.
        for (auto i = 0; i < 55; i++)
        {
            // each mouse wheel only adjusts opacity by .01
            expectedOpacity += 0.01f;
            if (expectedOpacity >= 1.0f)
            {
                expectedOpacity = 1.0f;
            }

            // The mouse location and buttons don't matter here.
            interactivity->MouseWheel(modifiers,
                                      Core::Point{ 0, 30 },
                                      Core::Point{ 0, 0 },
                                      buttonState);
        }

        Log::Comment(L"Scroll in the negative direction, decreasing opacity");
        // Scroll more than enough times to get to 0.0 from 1.0
        for (auto i = 0; i < 105; i++)
        {
            // each mouse wheel only adjusts opacity by .01
            expectedOpacity -= 0.01f;
            if (expectedOpacity <= 0.0f)
            {
                expectedOpacity = 0.0f;
            }

            // The mouse location and buttons don't matter here.
            interactivity->MouseWheel(modifiers,
                                      Core::Point{ 0, -30 },
                                      Core::Point{ 0, 0 },
                                      buttonState);
        }
    }

    void ControlInteractivityTests::TestScrollWithMouse()
    {
        BEGIN_TEST_METHOD_PROPERTIES()
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD_PROPERTIES()

        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);
        // For the sake of this test, scroll one line at a time
        interactivity->_rowsToScroll = 1;

        auto expectedTop = 0;
        auto expectedViewHeight = 20;
        auto expectedBufferHeight = 20;
        auto expectedToFire = true;

        auto scrollChangedHandler = [&](const Control::implementation::CoreScrollPositionUpdate& args) mutable {
            VERIFY_ARE_EQUAL(true, expectedToFire);
            VERIFY_ARE_EQUAL(true, args.applyViewportTop);
            VERIFY_ARE_EQUAL(expectedTop, args.viewportTop);
            VERIFY_ARE_EQUAL(expectedViewHeight, args.viewportHeight);
            VERIFY_ARE_EQUAL(expectedBufferHeight, args.bufferHeight);
        };
        core->ScrollPositionChanged = scrollChangedHandler;

        for (auto i = 0; i < 40; ++i)
        {
            Log::Comment(NoThrowString().Format(L"Writing line #%d", i));
            // The \r\n in the 19th loop will cause the view to start moving
            if (i >= 19)
            {
                expectedTop++;
                expectedBufferHeight++;
            }

            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        Log::Comment(L"Scroll up a line");
        const Control::MouseButtonState buttonState{};
        const auto modifiers = ControlKeyStates();
        expectedBufferHeight = 41;
        expectedTop = 20;

        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, WHEEL_DELTA },
                                  Core::Point{ 0, 0 },
                                  buttonState);

        Log::Comment(L"Scroll up 19 more times, to the top");
        for (auto i = 0; i < 20; ++i)
        {
            expectedTop--;
            interactivity->MouseWheel(modifiers,
                                      Core::Point{ 0, WHEEL_DELTA },
                                      Core::Point{ 0, 0 },
                                      buttonState);
        }
        Log::Comment(L"Scrolling up more should do nothing");
        expectedTop = 0;
        expectedToFire = false;
        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, WHEEL_DELTA },
                                  Core::Point{ 0, 0 },
                                  buttonState);
        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, WHEEL_DELTA },
                                  Core::Point{ 0, 0 },
                                  buttonState);
        expectedToFire = true;

        Log::Comment(L"Scroll down 21 more times, to the bottom");
        for (auto i = 0; i < 21; ++i)
        {
            Log::Comment(NoThrowString().Format(L"---scroll down #%d---", i));
            expectedTop++;
            interactivity->MouseWheel(modifiers,
                                      Core::Point{ 0, -WHEEL_DELTA },
                                      Core::Point{ 0, 0 },
                                      buttonState);
            Log::Comment(NoThrowString().Format(L"internal scrollbar pos:%f", interactivity->_internalScrollbarPosition));
        }
        Log::Comment(L"Scrolling down more should do nothing");
        expectedTop = 21;
        expectedToFire = false;
        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, -WHEEL_DELTA },
                                  Core::Point{ 0, 0 },
                                  buttonState);
        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, -WHEEL_DELTA },
                                  Core::Point{ 0, 0 },
                                  buttonState);
        expectedToFire = true;
    }

    void ControlInteractivityTests::CreateSubsequentSelectionWithDragging()
    {
        BEGIN_TEST_METHOD_PROPERTIES()
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD_PROPERTIES()

        // This is a test for GH#9725
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const Control::MouseButtonState noMouseDown{};

        const til::size fontSize{ 9, 21 };

        interactivity->GotFocus();

        Log::Comment(L"Click on the terminal");
        const til::point terminalPosition0{ 0, 0 };
        const auto cursorPosition0 = terminalPosition0 * fontSize;
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());
        Log::Comment(L"Verify that there's not yet a selection");

        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"Drag the mouse just a little");
        // move not quite a whole cell, but enough to start a selection
        const til::point terminalPosition1{ 0, 0 };
        const til::point cursorPosition1{ 6, 0 };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's one selection");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Drag the mouse down a whole row");
        const til::point terminalPosition2{ 1, 1 };
        const auto cursorPosition2 = terminalPosition2 * fontSize;
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition2.to_core_point());
        Log::Comment(L"Verify that there's now two selections (one on each row)");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Release the mouse");
        interactivity->PointerReleased(0,
                                       noMouseDown,
                                       WM_LBUTTONUP, //pointerUpdateKind
                                       modifiers,
                                       cursorPosition2.to_core_point());
        Log::Comment(L"Verify that there's still two selections");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"click outside the current selection");
        const til::point terminalPosition3{ 2, 2 };
        const auto cursorPosition3 = terminalPosition3 * fontSize;
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition3.to_core_point());
        Log::Comment(L"Verify that there's now no selection");
        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"Drag the mouse");
        const til::point terminalPosition4{ 3, 2 };
        const auto cursorPosition4 = terminalPosition4 * fontSize;
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition4.to_core_point());
        Log::Comment(L"Verify that there's now one selection");
        VERIFY_IS_TRUE(core->HasSelection());
    }

    void ControlInteractivityTests::ScrollWithSelection()
    {
        // This is a test for GH#9955.a
        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);
        // For the sake of this test, scroll one line at a time
        interactivity->_rowsToScroll = 1;

        Log::Comment(L"Add some test to the terminal so we can scroll");
        for (auto i = 0; i < 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };

        const til::size fontSize{ 9, 21 };

        interactivity->GotFocus();
        // This test is sensitive to the number of rows scrolled per scroll wheel,
        // which is reloaded from the system parameters when focus is received.
        // Reset it.
        interactivity->_rowsToScroll = 1;

        Log::Comment(L"Click on the terminal");
        const til::point terminalPosition0{ 5, 5 };
        const auto cursorPosition0{ terminalPosition0 * fontSize };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());

        Log::Comment(L"Verify that there's not yet a selection");
        VERIFY_IS_FALSE(core->HasSelection());

        VERIFY_IS_TRUE(interactivity->_singleClickTouchdownPos.has_value());
        VERIFY_ARE_EQUAL(cursorPosition0.to_core_point(), interactivity->_singleClickTouchdownPos.value());

        Log::Comment(L"Drag the mouse just a little");
        // move not quite a whole cell, but enough to start a selection
        const auto cursorPosition1{ cursorPosition0 + til::point{ 6, 0 } };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's one selection");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Verify the location of the selection");
        // The viewport is on row 21, so the selection will be on:
        // {(5, 5)+(0, 21)} to {(5, 5)+(0, 21)}
        til::point expectedAnchor{ 5, 26 };
        til::point expectedEnd{ 6, 26 }; // add 1 to x-coordinate because end is exclusive
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
        VERIFY_ARE_EQUAL(expectedEnd, core->_terminal->GetSelectionEnd());

        Log::Comment(L"Scroll up a line, with the left mouse button selected");
        interactivity->MouseWheel(modifiers,
                                  Core::Point{ 0, WHEEL_DELTA },
                                  cursorPosition1.to_core_point(),
                                  leftMouseDown);

        Log::Comment(L"Verify the location of the selection");
        // The viewport is now on row 20, so the selection will be on:
        // {(5 + 1, 5)+(0, 20)} to {(5, 5)+(0, 21)}
        // NOTE: newExpectedAnchor should be expectedEnd moved up one row
        til::point newExpectedAnchor{ 6, 25 };
        // Remember, the anchor is always before the end in the buffer. So yes,
        // we started the selection on 5,26, but now that's the end.
        VERIFY_ARE_EQUAL(newExpectedAnchor, core->_terminal->GetSelectionAnchor());
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionEnd());
    }

    void ControlInteractivityTests::TestScrollWithTrackpad()
    {
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);
        // For the sake of this test, scroll one line at a time
        interactivity->_rowsToScroll = 1;

        for (auto i = 0; i < 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        Log::Comment(L"Scroll up a line");
        const auto modifiers = ControlKeyStates();

        // Deltas that I saw while scrolling with the surface laptop trackpad
        // were on the range [-22, 7], though I'm sure they could be greater in
        // magnitude.
        //
        // WHEEL_DELTA is 120, so we'll use 24 for now as the delta, just so the tests don't take forever.

        const auto delta = WHEEL_DELTA / 5;
        const Core::Point mousePos{ 0, 0 };
        Control::MouseButtonState state{};

        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 1/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());

        Log::Comment(L"Scroll up 4 more times. Once we're at 3/5 scrolls, "
                     L"we'll round the internal scrollbar position to scrolling to the next row.");
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 2/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 3/5
        VERIFY_ARE_EQUAL(20, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 4/5
        VERIFY_ARE_EQUAL(20, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 5/5
        VERIFY_ARE_EQUAL(20, core->ScrollOffset());

        Log::Comment(L"Jump to line 5, so we can scroll down from there.");
        interactivity->ScrollToOffset(5, true);
        VERIFY_ARE_EQUAL(5, core->ScrollOffset());
        Log::Comment(L"Scroll down 5 times, at which point we should accumulate a whole row of delta.");
        interactivity->MouseWheel(modifiers, Core::Point{ 0, -delta }, mousePos, state); // 1/5
        VERIFY_ARE_EQUAL(5, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, -delta }, mousePos, state); // 2/5
        VERIFY_ARE_EQUAL(5, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, -delta }, mousePos, state); // 3/5
        VERIFY_ARE_EQUAL(6, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, -delta }, mousePos, state); // 4/5
        VERIFY_ARE_EQUAL(6, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, -delta }, mousePos, state); // 5/5
        VERIFY_ARE_EQUAL(6, core->ScrollOffset());

        Log::Comment(L"Jump to the bottom.");
        interactivity->ScrollToOffset(21, true);
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        Log::Comment(L"Scroll a bit, then emit a line of text. We should reset our internal scroll position.");
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 1/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 2/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());

        conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        VERIFY_ARE_EQUAL(22, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 1/5
        VERIFY_ARE_EQUAL(22, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 2/5
        VERIFY_ARE_EQUAL(22, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 3/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 4/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        interactivity->MouseWheel(modifiers, Core::Point{ 0, delta }, mousePos, state); // 5/5
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
    }

    void ControlInteractivityTests::TestQuickDragOnSelect()
    {
        // This is a test for GH#9955.c

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };

        const til::size fontSize{ 9, 21 };

        interactivity->GotFocus();

        Log::Comment(L"Click on the terminal");
        const til::point cursorPosition0{ 6, 0 };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());

        Log::Comment(L"Verify that there's not yet a selection");
        VERIFY_IS_FALSE(core->HasSelection());

        VERIFY_IS_TRUE(interactivity->_singleClickTouchdownPos.has_value());
        VERIFY_ARE_EQUAL(cursorPosition0.to_core_point(), interactivity->_singleClickTouchdownPos.value());

        Log::Comment(L"Drag the mouse a lot. This simulates dragging the mouse real fast.");
        const til::point cursorPosition1{ 6 + fontSize.width * 2, 0 };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's one selection");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Verify that it started on the first cell we clicked on, not the one we dragged to");
        til::point expectedAnchor{ 0, 0 };
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
    }

    void ControlInteractivityTests::TestDragSelectOutsideBounds()
    {
        // This is a test for GH#4603

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const Control::MouseButtonState noMouseDown{};

        interactivity->GotFocus();

        const til::size fontSize{ 9, 21 };
        Log::Comment(L"Click on the terminal");
        const til::point cursorPosition0{ 6, 0 };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());

        Log::Comment(L"Verify that there's not yet a selection");
        VERIFY_IS_FALSE(core->HasSelection());

        VERIFY_IS_TRUE(interactivity->_singleClickTouchdownPos.has_value());
        VERIFY_ARE_EQUAL(cursorPosition0.to_core_point(), interactivity->_singleClickTouchdownPos.value());

        Log::Comment(L"Drag the mouse a lot. This simulates dragging the mouse real fast.");
        const til::point cursorPosition1{ 6 + fontSize.width * 2, 0 };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's one selection");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Verify that it started on the first cell we clicked on, not the one we dragged to");
        til::point expectedAnchor{ 0, 0 };
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
        til::point expectedEnd{ 3, 0 }; // add 1 to x-coordinate because end is exclusive
        VERIFY_ARE_EQUAL(expectedEnd, core->_terminal->GetSelectionEnd());

        interactivity->PointerReleased(0,
                                       noMouseDown,
                                       WM_LBUTTONUP,
                                       modifiers,
                                       cursorPosition1.to_core_point());

        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
        VERIFY_ARE_EQUAL(expectedEnd, core->_terminal->GetSelectionEnd());

        Log::Comment(L"Simulate dragging the mouse into the control, without first clicking into the control");
        const til::point cursorPosition2{ fontSize.width * 10, 0 };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition2.to_core_point());

        Log::Comment(L"The selection should be unchanged.");
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
        VERIFY_ARE_EQUAL(expectedEnd, core->_terminal->GetSelectionEnd());
    }

    void ControlInteractivityTests::PointerClickOutsideActiveRegion()
    {
        // This is a test for GH#10642
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const Control::MouseButtonState noMouseDown{};

        const til::size fontSize{ 9, 21 };
        interactivity->_rowsToScroll = 1;
        auto expectedTop = 0;
        auto expectedViewHeight = 20;
        auto expectedBufferHeight = 20;

        interactivity->GotFocus();
        // This test is sensitive to the number of rows scrolled per scroll wheel,
        // which is reloaded from the system parameters when focus is received.
        // Reset it.
        interactivity->_rowsToScroll = 1;

        auto scrollChangedHandler = [&](const Control::implementation::CoreScrollPositionUpdate& args) mutable {
            VERIFY_ARE_EQUAL(true, args.applyViewportTop);
            VERIFY_ARE_EQUAL(expectedTop, args.viewportTop);
            VERIFY_ARE_EQUAL(expectedViewHeight, args.viewportHeight);
            VERIFY_ARE_EQUAL(expectedBufferHeight, args.bufferHeight);
        };
        core->ScrollPositionChanged = scrollChangedHandler;

        for (auto i = 0; i < 40; ++i)
        {
            Log::Comment(NoThrowString().Format(L"Writing line #%d", i));
            // The \r\n in the 19th loop will cause the view to start moving
            if (i >= 19)
            {
                expectedTop++;
                expectedBufferHeight++;
            }

            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        expectedBufferHeight = 41;
        expectedTop = 21;

        Log::Comment(L"Scroll up 10 times");
        for (auto i = 0; i < 11; ++i)
        {
            expectedTop--;
            interactivity->MouseWheel(modifiers,
                                      Core::Point{ 0, WHEEL_DELTA },
                                      Core::Point{ 0, 0 },
                                      noMouseDown);
        }

        // Enable VT mouse event tracking
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[?1003;1006h"));

        // Mouse clicks in the inactive region (i.e. the top 10 rows in this case) should not register
        Log::Comment(L"Click on the terminal");
        const til::point terminalPosition0{ 4, 4 };
        const auto cursorPosition0 = terminalPosition0 * fontSize;
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());
        Log::Comment(L"Verify that there's not yet a selection");

        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"Drag the mouse");
        // move the mouse as if to make a selection
        const til::point terminalPosition1{ 10, 4 };
        const auto cursorPosition1 = terminalPosition1 * fontSize;
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's still no selection");
        VERIFY_IS_FALSE(core->HasSelection());
    }

    void ControlInteractivityTests::IncrementCircularBufferWithSelection()
    {
        // This is a test for GH#10749
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        Log::Comment(L"Fill up the history buffer");
        const auto scrollbackLength = settings->HistorySize();
        // Output lines equal to history size + viewport height to make sure we're
        // at the point where outputting more lines causes circular incrementing
        for (int32_t i = 0, h = settings->HistorySize() + core->ViewportSize().Height; i < h; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        VERIFY_ARE_EQUAL(scrollbackLength, core->_terminal->GetScrollOffset());

        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };

        const til::size fontSize{ 9, 21 };

        interactivity->GotFocus();

        Log::Comment(L"Click on the terminal");
        const til::point terminalPosition0{ 5, 5 };
        const auto cursorPosition0{ terminalPosition0 * fontSize };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());

        Log::Comment(L"Verify that there's not yet a selection");
        VERIFY_IS_FALSE(core->HasSelection());

        VERIFY_IS_TRUE(interactivity->_singleClickTouchdownPos.has_value());
        VERIFY_ARE_EQUAL(cursorPosition0.to_core_point(), interactivity->_singleClickTouchdownPos.value());

        Log::Comment(L"Drag the mouse just a little");
        // move not quite a whole cell, but enough to start a selection
        const auto cursorPosition1{ cursorPosition0 + til::point{ 6, 0 } };
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        Log::Comment(L"Verify that there's one selection");
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"Verify the location of the selection");
        // The viewport is on row (historySize + 5), so the selection will be on:
        // {(5, (historySize+5))+(0, 21)} to {(5, (historySize+5))+(0, 21)}
        til::point expectedAnchor{ 5, settings->HistorySize() + 5 };
        til::point expectedEnd{ 6, expectedAnchor.y }; // add 1 to x-coordinate because end is exclusive
        VERIFY_ARE_EQUAL(expectedAnchor, core->_terminal->GetSelectionAnchor());
        VERIFY_ARE_EQUAL(expectedEnd, core->_terminal->GetSelectionEnd());

        Log::Comment(L"Output a line of text");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));

        Log::Comment(L"Verify the location of the selection");
        // The selection should now be 1 row lower
        expectedAnchor.y -= 1;
        expectedEnd.y -= 1;
        {
            const auto anchor{ core->_terminal->GetSelectionAnchor() };
            const auto end{ core->_terminal->GetSelectionEnd() };
            Log::Comment(fmt::format(L"expectedAnchor:({},{})", expectedAnchor.x, expectedAnchor.y).c_str());
            Log::Comment(fmt::format(L"anchor:({},{})", anchor.x, anchor.y).c_str());
            Log::Comment(fmt::format(L"end:({},{})", end.x, end.y).c_str());

            VERIFY_ARE_EQUAL(expectedAnchor, anchor);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        VERIFY_ARE_EQUAL(scrollbackLength - 1, core->_terminal->GetScrollOffset());

        Log::Comment(L"Output a line of text");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));

        Log::Comment(L"Verify the location of the selection");
        // The selection should now be 1 row lower
        expectedAnchor.y -= 1;
        expectedEnd.y -= 1;
        {
            const auto anchor{ core->_terminal->GetSelectionAnchor() };
            const auto end{ core->_terminal->GetSelectionEnd() };
            Log::Comment(fmt::format(L"expectedAnchor:({},{})", expectedAnchor.x, expectedAnchor.y).c_str());
            Log::Comment(fmt::format(L"anchor:({},{})", anchor.x, anchor.y).c_str());
            Log::Comment(fmt::format(L"end:({},{})", end.x, end.y).c_str());

            VERIFY_ARE_EQUAL(expectedAnchor, anchor);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        VERIFY_ARE_EQUAL(scrollbackLength - 2, core->_terminal->GetScrollOffset());

        Log::Comment(L"Move the mouse a little, to update the selection");
        // At this point, there should only be one selection region! The
        // viewport moved up to keep the selection at the same relative spot. So
        // wiggling the cursor should continue to select only the same
        // character in the buffer (if, albeit in a new location).
        //
        // This helps test GH #14462, a regression from #10749.
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition0.to_core_point());
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto anchor{ core->_terminal->GetSelectionAnchor() };
            const auto end{ core->_terminal->GetSelectionEnd() };
            Log::Comment(fmt::format(L"expectedAnchor:({},{})", expectedAnchor.x, expectedAnchor.y).c_str());
            Log::Comment(fmt::format(L"anchor:({},{})", anchor.x, anchor.y).c_str());
            Log::Comment(fmt::format(L"end:({},{})", end.x, end.y).c_str());

            // Selection was updated, but we didn't highlight a full cell
            VERIFY_ARE_EQUAL(expectedAnchor, anchor);
            VERIFY_ARE_EQUAL(expectedAnchor, end);
        }

        Log::Comment(L"Output a line and move the mouse a little to update the selection, all at once");
        // Same as above. The viewport has moved, so the mouse is still over the
        // same character, even though it's at a new offset.
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        expectedAnchor.y -= 1;
        expectedEnd.y -= 1;
        VERIFY_ARE_EQUAL(scrollbackLength - 3, core->_terminal->GetScrollOffset());
        interactivity->PointerMoved(0,
                                    leftMouseDown,
                                    WM_LBUTTONDOWN, //pointerUpdateKind
                                    modifiers,
                                    cursorPosition1.to_core_point());
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto anchor{ core->_terminal->GetSelectionAnchor() };
            const auto end{ core->_terminal->GetSelectionEnd() };
            Log::Comment(fmt::format(L"expectedAnchor:({},{})", expectedAnchor.x, expectedAnchor.y).c_str());
            Log::Comment(fmt::format(L"anchor:({},{})", anchor.x, anchor.y).c_str());
            Log::Comment(fmt::format(L"end:({},{})", end.x, end.y).c_str());

            VERIFY_ARE_EQUAL(expectedAnchor, anchor);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }

        // Output enough text for the selection to get pushed off the buffer
        for (int32_t i = 0, h = settings->HistorySize() + core->ViewportSize().Height; i < h; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        // Verify that the selection got reset
        VERIFY_IS_FALSE(core->HasSelection());
    }

    void ControlInteractivityTests::GetMouseEventsInTest()
    {
        // This is just a simple case that proves you can test mouse events
        // generated by the terminal
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        std::deque<std::wstring> expectedOutput{};
        auto validateDrained = _addInputCallback(conn, expectedOutput);

        Log::Comment(L"Enable mouse mode");
        auto& term{ *core->_terminal };
        term.Write(L"\x1b[?1000h");

        Log::Comment(L"Click on the terminal");

        expectedOutput.push_back(L"\x1b[M &&");
        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const til::size fontSize{ 9, 21 };
        const til::point terminalPosition0{ 5, 5 };
        const auto cursorPosition0{ terminalPosition0 * fontSize };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());
    }

    void ControlInteractivityTests::AltBufferClampMouse()
    {
        // This is a test for
        // * GH#10642
        // * a comment in GH#12719
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);
        auto& term{ *core->_terminal };

        // Output enough text for view to start scrolling
        for (int32_t i = 0, h = core->ViewportSize().Height * 2; i < h; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }

        // Start checking output
        std::deque<std::wstring> expectedOutput{};
        auto validateDrained = _addInputCallback(conn, expectedOutput);

        const auto originalViewport{ term.GetViewport() };
        VERIFY_ARE_EQUAL(originalViewport.Width(), 30);

        Log::Comment(L" --- Enable mouse mode ---");
        term.Write(L"\x1b[?1000h");

        Log::Comment(L" --- Click on the terminal ---");
        // Recall:
        //
        // >  !  specifies the value 1.  The upper left character position on
        // >  the terminal is denoted as 1,1
        //
        // So 5 in our buffer is 32+5+1 = '&'
        expectedOutput.push_back(L"\x1b[M &&");
        // For this test, don't use any modifiers
        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const til::size fontSize{ 9, 21 };
        const til::point terminalPosition0{ 5, 5 };
        const auto cursorPosition0{ terminalPosition0 * fontSize };
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());
        VERIFY_ARE_EQUAL(0u, expectedOutput.size(), L"Validate we drained all the expected output");

        // These first two bits are a test for GH#10642
        Log::Comment(L" --- Click on the terminal outside the width of the mutable viewport, see that it's clamped to the viewport ---");
        // Not actually possible, but for validation.
        const til::point terminalPosition1{ originalViewport.Width() + 5, 5 };
        const auto cursorPosition1{ terminalPosition1 * fontSize };

        // The viewport is only 30 wide, so clamping 35 to the buffer size gets
        // us 29, which converted is (32 + 29 + 1) = 62 = '>'
        expectedOutput.push_back(L"\x1b[M >&");
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition1.to_core_point());
        VERIFY_ARE_EQUAL(0u, expectedOutput.size(), L"Validate we drained all the expected output");

        Log::Comment(L" --- Scroll up, click the terminal. We shouldn't get any event. ---");
        core->UserScrollViewport(10);
        VERIFY_IS_GREATER_THAN(core->ScrollOffset(), 0);

        // Viewport is now above the mutable viewport, so the mouse event
        // will be clamped to the top line.

        expectedOutput.push_back(L"\x1b[M &!"); // 5, 1
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition0.to_core_point());
        // Flush it out.
        VERIFY_ARE_EQUAL(0u, expectedOutput.size(), L"Validate we drained all the expected output");

        // This is the part as mentioned in GH#12719
        Log::Comment(L" --- Switch to alt buffer ---");
        term.Write(L"\x1b[?1049h");
        auto returnToMain = wil::scope_exit([&]() { term.Write(L"\x1b[?1049h"); });

        VERIFY_ARE_EQUAL(0, core->ScrollOffset());
        Log::Comment(L" --- Click on a spot that's still outside the buffer ---");
        expectedOutput.push_back(L"\x1b[M >&");
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition1.to_core_point());

        Log::Comment(L" --- Resize the terminal to be 10 columns wider ---");
        const auto newWidth = 40.0f * fontSize.width;
        const auto newHeight = 20.0f * fontSize.height;
        core->SizeChanged(newWidth, newHeight);

        Log::Comment(L" --- Click on a spot that's NOW INSIDE the buffer ---");
        // (32 + 35 + 1) = 68 = 'D'
        expectedOutput.push_back(L"\x1b[M D&");
        interactivity->PointerPressed(0,
                                      leftMouseDown,
                                      WM_LBUTTONDOWN, //pointerUpdateKind
                                      0, // timestamp
                                      modifiers,
                                      cursorPosition1.to_core_point());
        VERIFY_ARE_EQUAL(0u, expectedOutput.size(), L"Validate we drained all the expected output");
    }

    // The click chords: which (modifier, gesture) pair activates a link, and what
    // hyperlink.clickable / hyperlink.clickableKinds do when they say a link is not
    // a click target. The interesting half is still VT mouse mode - tmux and other
    // multiplexers with `mouse on`, and
    // full-screen apps generally. There the press and the release are forwarded
    // to the app, and PointerReleased returns as soon as it has sent the event,
    // so the link has to be handled before that or it never is. It never was:
    // the click did nothing and ctrl+click stayed the only way to open a link
    // inside a multiplexer.
    void ControlInteractivityTests::SingleClickOpensLink()
    {
        WEX::TestExecution::DisableVerifyExceptions disableVerifyExceptions{};

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);
        auto& term{ *core->_terminal };

        // Out of the box the primary chord is a plain left click, and the
        // alternative is Ctrl+click. Both run "open".
        VERIFY_IS_TRUE(settings->HyperlinkClickable());
        VERIFY_ARE_EQUAL(Control::HyperlinkClickModifier::None, settings->HyperlinkPrimaryClickModifier());
        VERIFY_ARE_EQUAL(Control::HyperlinkClickGesture::LeftClick, settings->HyperlinkPrimaryClickGesture());
        VERIFY_ARE_EQUAL(Control::HyperlinkClickModifier::Ctrl, settings->HyperlinkAlternativeClickModifier());
        VERIFY_IS_TRUE(settings->DetectURLs());

        auto opened = 0;
        auto openedAlternative = 0;
        winrt::hstring lastUri;
        interactivity->OpenHyperlink([&](auto&&, const Control::OpenHyperlinkEventArgs& args) {
            ++opened;
            if (args.IsAlternative())
            {
                ++openedAlternative;
            }
            lastUri = args.Uri();
        });

        Log::Comment(L" --- Put a URL on the third row, and park the cursor well below it ---");
        // MockConnection loops back: the mouse reports this control sends to the
        // "app" are written straight into the terminal. A report is CSI M plus
        // three bytes, and CSI M is delete-line, so anything the mouse events
        // land on is destroyed. Keep the cursor - and therefore the wreckage -
        // on a row the test does not care about.
        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n\r\nhttps://example.com/\x1b[15;1H"));
        {
            // Nothing throttled runs in a unit test, so match the pattern
            // locations by hand - GetHyperlink reads that tree.
            const auto lock = term.LockForWriting();
            term.UpdatePatternsUnderLock();
        }

        const auto modifiers = ControlKeyStates();
        const auto leftMouseDown{ Control::MouseButtonState::IsLeftButtonDown };
        const Control::MouseButtonState noButtons{};

        // Column 5 of row 2: inside "https://example.com/". Derive the pixel
        // position from the real font size rather than assuming one; the drag
        // check below is measured in the same units.
        const auto fontSize{ core->FontSizeInDips() };
        const Core::Point onTheLink{ static_cast<int32_t>(5.f * fontSize.Width), static_cast<int32_t>(2.f * fontSize.Height) };
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(Core::Point{ 5, 2 }));

        Log::Comment(L" --- Click it: the link opens on release ---");
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 1'000'000, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(0, opened, L"the press alone opens nothing - it may still become a drag");
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(1, opened);
        VERIFY_ARE_EQUAL(L"https://example.com/", lastUri);

        Log::Comment(L" --- Enable VT mouse mode, as a multiplexer would ---");
        term.Write(L"\x1b[?1000h");
        VERIFY_IS_TRUE(core->IsVtMouseModeEnabled());

        Log::Comment(L" --- The same click still opens the link ---");
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 2'000'000, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(2, opened);

        Log::Comment(L" --- Dragging across the URL does not open it ---");
        // In mouse mode the terminal makes no selection of its own, so only the
        // movement tells a drag from a click. Release three cells to the right,
        // still on the same URL.
        const Core::Point furtherAlong{ static_cast<int32_t>(8.f * fontSize.Width), static_cast<int32_t>(2.f * fontSize.Height) };
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 3'000'000, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, furtherAlong);
        VERIFY_ARE_EQUAL(2, opened, L"a drag is not a click");

        Log::Comment(L" --- A double-click opens it once, not twice ---");
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 4'000'000, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(3, opened);
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 4'000'100, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(3, opened, L"the second click of a double-click opens nothing");

        Log::Comment(L" --- The alternative chord (ctrl+click) opens too, and says which fired ---");
        // Every left-click chord goes through the same drag guard, so this one
        // resolves on release as well: ctrl+dragging across a URL should select
        // it, not launch it.
        const auto ctrlHeld = ControlKeyStates{ ControlKeyStates::LeftCtrlPressed };
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 5'000'000, ctrlHeld, onTheLink);
        VERIFY_ARE_EQUAL(3, opened, L"the press alone opens nothing");
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, ctrlHeld, onTheLink);
        VERIFY_ARE_EQUAL(4, opened);
        VERIFY_ARE_EQUAL(1, openedAlternative, L"the args carry which chord fired");

        Log::Comment(L" --- Ctrl+dragging across the URL selects rather than opening ---");
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 6'000'000, ctrlHeld, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, ctrlHeld, furtherAlong);
        VERIFY_ARE_EQUAL(4, opened, L"a drag is not a click, whichever chord it is");

        Log::Comment(L" --- A chord with an extra modifier held is a different chord ---");
        const auto ctrlShiftHeld = ControlKeyStates{ ControlKeyStates::LeftCtrlPressed | ControlKeyStates::ShiftPressed };
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 7'000'000, ctrlShiftHeld, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, ctrlShiftHeld, onTheLink);
        VERIFY_ARE_EQUAL(4, opened, L"ctrl+shift matches neither configured chord");

        Log::Comment(L" --- A middle-click chord opens on press ---");
        settings->HyperlinkAlternativeClickGesture(Control::HyperlinkClickGesture::MiddleClick);
        settings->HyperlinkAlternativeClickModifier(Control::HyperlinkClickModifier::None);
        core->UpdateSettings(*settings, nullptr);
        interactivity->PointerPressed(0, Control::MouseButtonState::IsMiddleButtonDown, WM_MBUTTONDOWN, 8'000'000, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(5, opened);
        VERIFY_ARE_EQUAL(2, openedAlternative);

        Log::Comment(L" --- Nothing opens once clicking is turned off ---");
        settings->HyperlinkClickable(false);
        core->UpdateSettings(*settings, nullptr);
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 9'000'000, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(5, opened);

        Log::Comment(L" --- Nor when this kind of link is excluded ---");
        settings->HyperlinkClickable(true);
        settings->HyperlinkClickableKinds(winrt::single_threaded_vector<winrt::hstring>({ winrt::hstring{ L"rules" }, winrt::hstring{ L"osc8" } }));
        core->UpdateSettings(*settings, nullptr);
        interactivity->PointerPressed(0, leftMouseDown, WM_LBUTTONDOWN, 10'000'000, modifiers, onTheLink);
        interactivity->PointerReleased(0, noButtons, WM_LBUTTONUP, modifiers, onTheLink);
        VERIFY_ARE_EQUAL(5, opened, L"an auto-detected URL is not in clickableKinds");
    }

    // 2x2 pixels: red, green, blue, white.
    static constexpr std::wstring_view fourPixels{ L"/wAA/wD/AP8AAP///////w==" };

    void ControlInteractivityTests::FindsImages()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        const auto write = [&](const std::wstring& text) {
            conn->WriteInput(winrt_wstring_to_array_view(text));
        };
        const auto at = [&](const int x, const int y) {
            return core->GetImage(Core::Point{ x, y });
        };

        VERIFY_IS_NULL(at(0, 0).get(), L"nothing to find yet");

        Log::Comment(L"A kitty image over 3 columns and 2 rows, two columns in");
        write(fmt::format(L"\x1b[2;3H\x1b_Ga=T,q=2,C=1,i=7,f=32,s=2,v=2,c=3,r=2;{}\x1b\\", fourPixels));
        const auto image = at(2, 1);
        VERIFY_IS_NOT_NULL(image.get());
        VERIFY_ARE_EQUAL((til::size{ 2, 2 }), image->size);
        VERIFY_ARE_EQUAL(0xffff0000u, image->pixels[0]);
        VERIFY_ARE_EQUAL(0xff00ff00u, image->pixels[1]);
        VERIFY_ARE_EQUAL(0xff0000ffu, image->pixels[2]);
        VERIFY_IS_TRUE(at(4, 2) == image, L"every cell it covers finds the same image");
        VERIFY_IS_NULL(at(1, 1).get());
        VERIFY_IS_NULL(at(5, 1).get());
        VERIFY_IS_NULL(at(2, 0).get());
        VERIFY_IS_NULL(at(2, 3).get());

        Log::Comment(L"Only a part of the image is on display: that part is what is found");
        write(L"\x1b[6;1H\x1b_Ga=p,q=2,C=1,i=7,p=2,x=1,y=0,w=1,h=2,c=2,r=1\x1b\\");
        const auto part = at(0, 5);
        VERIFY_IS_NOT_NULL(part.get());
        VERIFY_ARE_EQUAL((til::size{ 1, 2 }), part->size);
        VERIFY_ARE_EQUAL(0xff00ff00u, part->pixels[0]);
        VERIFY_ARE_EQUAL(0xffffffffu, part->pixels[1]);

        Log::Comment(L"An image behind text gives way to the text");
        write(L"\x1b[8;1H\x1b_Ga=p,q=2,C=1,i=7,p=3,z=-1,c=4,r=1\x1b\\ab");
        VERIFY_IS_NULL(at(0, 7).get());
        VERIFY_IS_NOT_NULL(at(2, 7).get());

        Log::Comment(L"One behind the cells' own background is decoration, from INT32_MIN / 2 - 1 on");
        write(L"\x1b[9;1H\x1b_Ga=p,q=2,C=1,i=7,p=4,z=-1073741825,c=4,r=1\x1b\\");
        VERIFY_IS_NULL(at(0, 8).get());
        write(L"\x1b_Ga=p,q=2,C=1,i=7,p=5,z=-1073741824,c=2,r=1\x1b\\");
        VERIFY_IS_NOT_NULL(at(0, 8).get());
        VERIFY_IS_NULL(at(3, 8).get(), L"only where the other one is");

        Log::Comment(L"Placeholder characters");
        write(fmt::format(L"\x1b_Ga=T,q=2,U=1,i=42,f=32,s=2,v=2,c=2,r=1;{}\x1b\\", fourPixels));
        write(L"\x1b[10;1H\x1b[38;5;42m\xDBFB\xDEEE\x0305\x0305\xDBFB\xDEEE\x0305\x030D\x1b[m");
        VERIFY_IS_NOT_NULL(at(0, 9).get());
        VERIFY_ARE_EQUAL(42u, at(1, 9)->id);
        VERIFY_IS_NULL(at(2, 9).get());

        Log::Comment(L"Applications are told the size of a cell as it is on the screen");
        const auto fontSize = core->_actualFont.GetCellSizeInPhysicalPx();
        VERIFY_ARE_EQUAL(fontSize, core->_terminal->GetCellSize());

        // The rest of the test depends on how many cells an image covers.
        core->_terminal->SetCellSize({ 10, 20 });

        Log::Comment(L"A Sixel image, 20x18 pixels, without the padding of its last cells");
        write(L"\x1b[12;1H\x1bP0;1q\"1;1;20;18#1;2;100;0;0#1!20~-#1!20~-#1!20~\x1b\\");
        const auto sixel = at(0, 11);
        VERIFY_IS_NOT_NULL(sixel.get());
        VERIFY_ARE_EQUAL((til::size{ 20, 18 }), sixel->size);
        VERIFY_ARE_EQUAL(0xffff0000u, sixel->pixels[0]);
        VERIFY_ARE_EQUAL(0xffff0000u, sixel->pixels.back());
        VERIFY_IS_NULL(at(2, 11).get());

        Log::Comment(L"One 36 pixels high spans two rows, and another right below it is not part of it");
        const std::wstring tall{ L"\x1bP0;1q\"1;1;20;36#1;2;100;0;0#1!20~-#1!20~-#1!20~-#1!20~-#1!20~-#1!20~\x1b\\" };
        write(L"\x1b[14;1H" + tall);
        write(L"\x1b[16;1H" + tall);
        VERIFY_ARE_EQUAL((til::size{ 20, 36 }), at(0, 13)->size);
        VERIFY_ARE_EQUAL((til::size{ 20, 36 }), at(0, 14)->size);
        VERIFY_ARE_EQUAL((til::size{ 20, 36 }), at(0, 15)->size);
        VERIFY_ARE_EQUAL((til::size{ 20, 36 }), at(0, 16)->size);
    }

    void ControlInteractivityTests::ImageGestures()
    {
        using Control::implementation::ImageGesture;

        auto [settings, conn] = _createSettingsAndConnection();
        auto [core, interactivity] = _createCoreAndInteractivity(*settings, *conn);
        _standardInit(core, interactivity);

        std::vector<ImageGesture> gestures;
        interactivity->ImageGestureMade([&](const auto gesture, const auto& image, const auto) {
            VERIFY_IS_NOT_NULL(image.get());
            gestures.push_back(gesture);
        });
        auto pastes = 0;
        interactivity->PasteFromClipboard([&](auto&&, auto&&) { ++pastes; });

        // The cursor is kept away from the image, see SingleClickOpensLink.
        conn->WriteInput(winrt_wstring_to_array_view(fmt::format(L"\x1b[3;1H\x1b_Ga=T,q=2,C=1,i=7,f=32,s=2,v=2,c=6,r=3;{}\x1b\\\x1b[15;1H", fourPixels)));

        const auto fontSize{ core->FontSizeInDips() };
        const auto cell = [&](const float x, const float y) {
            return Core::Point{ static_cast<int32_t>((x + 0.5f) * fontSize.Width), static_cast<int32_t>((y + 0.5f) * fontSize.Height) };
        };
        const auto onImage = cell(1, 3);
        const auto further = cell(4, 3);
        const auto beside = cell(10, 3);
        const ControlKeyStates none{};
        const ControlKeyStates shift{ ControlKeyStates::ShiftPressed };
        const auto left{ Control::MouseButtonState::IsLeftButtonDown };
        const auto right{ Control::MouseButtonState::IsRightButtonDown };
        const Control::MouseButtonState released{};
        uint64_t time = 1'000'000;

        const auto press = [&](const Core::Point where, const ControlKeyStates mods) {
            interactivity->PointerPressed(0, left, WM_LBUTTONDOWN, time += 5'000'000, mods, where);
        };
        const auto release = [&](const Core::Point where, const ControlKeyStates mods) {
            interactivity->PointerReleased(0, released, WM_LBUTTONUP, mods, where);
        };
        const auto took = [&](const std::vector<ImageGesture>& expected) {
            const auto matches = std::exchange(gestures, {}) == expected;
            return matches;
        };
        interactivity->GotFocus();

        Log::Comment(L"A click enlarges, on release");
        press(onImage, none);
        VERIFY_IS_TRUE(took({}));
        release(onImage, none);
        VERIFY_IS_TRUE(took({ ImageGesture::Enlarge }));
        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"A drag takes the image along, once, and selects nothing");
        press(onImage, none);
        interactivity->PointerMoved(0, left, WM_MOUSEMOVE, none, further);
        interactivity->PointerMoved(0, left, WM_MOUSEMOVE, none, beside);
        release(beside, none);
        VERIFY_IS_TRUE(took({ ImageGesture::Drag }));
        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"A right-click opens the menu instead of pasting");
        interactivity->PointerPressed(0, right, WM_RBUTTONDOWN, time += 5'000'000, none, onImage);
        VERIFY_IS_TRUE(took({ ImageGesture::Menu }));
        VERIFY_ARE_EQUAL(0, pastes);
        interactivity->PointerPressed(0, right, WM_RBUTTONDOWN, time += 5'000'000, none, beside);
        VERIFY_IS_TRUE(took({}));
        VERIFY_ARE_EQUAL(1, pastes);

        Log::Comment(L"Beside the image, and with Shift, the mouse selects as ever");
        press(beside, none);
        release(beside, none);
        VERIFY_IS_TRUE(took({}));
        press(onImage, shift);
        interactivity->PointerMoved(0, left, WM_MOUSEMOVE, shift, beside);
        release(beside, shift);
        VERIFY_IS_TRUE(took({}));
        VERIFY_IS_TRUE(core->HasSelection());

        Log::Comment(L"With text selected, a click on an image only clears the selection");
        press(onImage, none);
        release(onImage, none);
        VERIFY_IS_TRUE(took({}));
        VERIFY_IS_FALSE(core->HasSelection());

        Log::Comment(L"A program that handles the mouse keeps its clicks, unless Shift is held");
        core->_terminal->Write(L"\x1b[?1000h");
        VERIFY_IS_TRUE(core->IsVtMouseModeEnabled());
        press(onImage, shift);
        release(onImage, shift);
        VERIFY_IS_TRUE(took({ ImageGesture::Enlarge }));
        press(onImage, none);
        release(onImage, none);
        VERIFY_IS_TRUE(took({}));

        Log::Comment(L"The box such a program draws behind its text is no image: Shift selects there");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[9;1H\x1b_Ga=p,q=2,C=1,i=7,p=2,z=-1073741825,c=12,r=2\x1b\\\x1b[15;1H"));
        press(cell(1, 9), shift);
        interactivity->PointerMoved(0, left, WM_MOUSEMOVE, shift, cell(6, 9));
        release(cell(6, 9), shift);
        VERIFY_IS_TRUE(took({}));
        VERIFY_IS_TRUE(core->HasSelection());
        core->ClearSelection();
        press(cell(1, 9), shift);
        release(cell(1, 9), shift);
        VERIFY_IS_TRUE(took({}), L"nor does a click enlarge it");
        core->ClearSelection();
        core->_terminal->Write(L"\x1b[?1000l");

        Log::Comment(L"Each of the three can be turned off");
        settings->ImageDragOut(false);
        core->UpdateSettings(*settings, nullptr);
        press(onImage, none);
        release(onImage, none);
        VERIFY_IS_TRUE(took({ ImageGesture::Enlarge }));
        press(onImage, none);
        interactivity->PointerMoved(0, left, WM_MOUSEMOVE, none, beside);
        release(beside, none);
        VERIFY_IS_TRUE(took({}));
        VERIFY_IS_TRUE(core->HasSelection(), L"dragging selects again");
        core->ClearSelection();

        settings->ImageClickToEnlarge(false);
        settings->ImageContextMenu(false);
        core->UpdateSettings(*settings, nullptr);
        press(onImage, none);
        release(onImage, none);
        interactivity->PointerPressed(0, right, WM_RBUTTONDOWN, time += 5'000'000, none, onImage);
        VERIFY_IS_TRUE(took({}));
        VERIFY_ARE_EQUAL(2, pastes);
    }

    void ControlInteractivityTests::EncodesImages()
    {
        using namespace ::Microsoft::Terminal::ImageEncoding;

        auto image = std::make_shared<GraphicsImage>();
        image->size = { 2, 2 };
        // Red, half transparent red / blue, nothing.
        image->pixels = { 0xffff0000, 0x80800000, 0xff0000ff, 0x00000000 };

        const auto png = ToPng(*image);
        VERIFY_IS_TRUE(std::string_view{ png }.starts_with("\x89PNG\r\n\x1a\n"));
        VERIFY_IS_TRUE(std::string_view{ png }.ends_with("IEND\xae\x42\x60\x82"));

        const auto dib = ToDib(*image);
        BITMAPINFOHEADER header{};
        VERIFY_ARE_EQUAL(sizeof(header) + 4 * sizeof(uint32_t), dib.size());
        memcpy(&header, dib.data(), sizeof(header));
        VERIFY_ARE_EQUAL(2, header.biWidth);
        VERIFY_ARE_EQUAL(2, header.biHeight);
        uint32_t pixels[4]{};
        memcpy(&pixels[0], dib.data() + sizeof(header), sizeof(pixels));
        Log::Comment(L"The bottom line comes first, and everything is on white");
        VERIFY_ARE_EQUAL(0xff0000ffu, pixels[0]);
        VERIFY_ARE_EQUAL(0xffffffffu, pixels[1]);
        VERIFY_ARE_EQUAL(0xffff0000u, pixels[2]);
        VERIFY_ARE_EQUAL(0xffff7f7fu, pixels[3]);

        Log::Comment(L"For reading, small images are doubled and large ones reduced");
        VERIFY_ARE_EQUAL((til::size{ 4, 4 }), PrepareForReading(image, 10000)->size);
        VERIFY_ARE_EQUAL((til::size{ 1, 1 }), PrepareForReading(image, 1)->size);

        Log::Comment(L"White on nothing is put on black, black on nothing on white");
        auto text = std::make_shared<GraphicsImage>();
        text->size = { 8, 1 };
        text->pixels = { 0xffffffff, 0xffffffff, 0, 0, 0, 0, 0, 0 };
        VERIFY_ARE_EQUAL(0xff000000u, PrepareForReading(text, 10000)->pixels.back());
        text->pixels = { 0xff000000, 0xff000000, 0, 0, 0, 0, 0, 0 };
        VERIFY_ARE_EQUAL(0xffffffffu, PrepareForReading(text, 10000)->pixels.back());
    }
}
