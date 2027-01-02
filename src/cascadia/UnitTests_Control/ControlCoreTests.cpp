// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "../TerminalControl/EventArgs.h"
#include "../TerminalControl/ControlCore.h"
#include "MockControlSettings.h"
#include "MockConnection.h"
#include "../TerminalApp/CommandFinish.h"
#include "../TerminalControl/LinkLabels.h"
#include "../TerminalControl/RestoredLine.h"
#include "../../inc/TestUtils.h"

using namespace Microsoft::Console;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;

using namespace winrt;
using namespace winrt::Microsoft::Terminal;

namespace ControlUnitTests
{
    class ControlCoreTests
    {
        BEGIN_TEST_CLASS(ControlCoreTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:0:10") // 10s timeout
        END_TEST_CLASS()

        TEST_METHOD(ComPtrSettings);
        TEST_METHOD(InstantiateCore);
        TEST_METHOD(TestInitialize);
        TEST_METHOD(TestAdjustAcrylic);

        TEST_METHOD(TestFreeAfterClose);

        TEST_METHOD(TestFontInitializedInCtor);

        TEST_METHOD(TestClearScrollback);
        TEST_METHOD(TestClearScreen);
        TEST_METHOD(TestClearAll);
        TEST_METHOD(TestReadEntireBuffer);
        TEST_METHOD(TestReadViewportBeforeInitialize);

        TEST_METHOD(TestSelectCommandSimple);
        TEST_METHOD(TestSelectOutputSimple);
        TEST_METHOD(TestCommandContext);
        TEST_METHOD(TestCommandContextWithPwshGhostText);

        TEST_METHOD(TestSelectOutputScrolling);
        TEST_METHOD(TestSelectOutputExactWrap);

        TEST_METHOD(TestSimpleClickSelection);

        TEST_METHOD(TestLinksSurviveAppearanceChanges);

        TEST_METHOD(TestShapeGlyphsKeepTheirColor);

        TEST_METHOD(TestCommandFinished);
        TEST_METHOD(TestWatchText);
        TEST_METHOD(TestViMode);
        TEST_METHOD(TestCommandFinishedWithoutStartMark);
        TEST_METHOD(TestCommandFinishWording);

        TEST_METHOD(TestRestoredLineAddress);
        TEST_METHOD(TestRestoredLineIsNoLinkToOpen);
        TEST_METHOD(TestRestoredLineCanBeOff);

        TEST_METHOD(TestProgramStatusParsing);
        TEST_METHOD(TestProgramStatusRecords);
        TEST_METHOD(TestProgramStatus);
        TEST_METHOD(TestLongHistory);
        TEST_METHOD(TestFullHistoryKeepsPlaceWhenResized);
        TEST_METHOD(TestHistorySurvivesRestart);
        TEST_METHOD(TestProgramGoesOnInNewTerminal);

        TEST_METHOD(TestVisibleLinks);
        TEST_METHOD(TestLinkOverSeveralRows);
        TEST_METHOD(TestLinkLabels);

        TEST_METHOD(TestScrollPositionChangedIsThrottled);
        TEST_METHOD(TestScrollToMarkRaisesVisibleViewport);

        TEST_CLASS_SETUP(ModuleSetup)
        {
            winrt::init_apartment(winrt::apartment_type::single_threaded);

            return true;
        }
        TEST_CLASS_CLEANUP(ClassCleanup)
        {
            winrt::uninit_apartment();
            return true;
        }

        std::tuple<winrt::com_ptr<MockControlSettings>, winrt::com_ptr<MockConnection>> _createSettingsAndConnection()
        {
            Log::Comment(L"Create settings object");
            auto settings = winrt::make_self<MockControlSettings>();
            VERIFY_IS_NOT_NULL(settings);

            Log::Comment(L"Create connection object");
            auto conn = winrt::make_self<MockConnection>();
            VERIFY_IS_NOT_NULL(conn);

            return { settings, conn };
        }

        winrt::com_ptr<Control::implementation::ControlCore> createCore(Control::IControlSettings settings,
                                                                        TerminalConnection::ITerminalConnection conn)
        {
            Log::Comment(L"Create ControlCore object");

            auto core = winrt::make_self<Control::implementation::ControlCore>(settings, settings, conn);
            core->_inUnitTests = true;
            return core;
        }

        void _standardInit(winrt::com_ptr<Control::implementation::ControlCore> core)
        {
            // "Consolas" ends up with an actual size of 9x19 at 96DPI. So
            // let's just arbitrarily start with a 270x380px (30x20 chars) window
            core->Initialize(270, 380, 1.0);
#ifndef NDEBUG
            core->_terminal->_suppressLockChecks = true;
#endif
            VERIFY_IS_TRUE(core->_initializedTerminal);
            VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        }
    };

    void ControlCoreTests::ComPtrSettings()
    {
        Log::Comment(L"Just make sure we can instantiate a settings obj in a com_ptr");
        auto settings = winrt::make_self<MockControlSettings>();

        Log::Comment(L"Verify literally any setting, it doesn't matter");
        VERIFY_ARE_EQUAL(DEFAULT_FOREGROUND, settings->DefaultForeground());
    }

    void ControlCoreTests::InstantiateCore()
    {
        auto [settings, conn] = _createSettingsAndConnection();

        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
    }

    void ControlCoreTests::TestInitialize()
    {
        auto [settings, conn] = _createSettingsAndConnection();

        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);

        VERIFY_IS_FALSE(core->_initializedTerminal);
        // "Consolas" ends up with an actual size of 9x19 at 96DPI. So
        // let's just arbitrarily start with a 270x380px (30x20 chars) window
        core->Initialize(270, 380, 1.0);
#ifndef NDEBUG
        core->_terminal->_suppressLockChecks = true;
#endif
        VERIFY_IS_TRUE(core->_initializedTerminal);
        VERIFY_ARE_EQUAL(30, core->_terminal->GetViewport().Width());
    }

    void ControlCoreTests::TestAdjustAcrylic()
    {
        auto [settings, conn] = _createSettingsAndConnection();

        settings->UseAcrylic(true);
        settings->Opacity(0.5f);

        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);

        // A callback to make sure that we're raising TransparencyChanged events
        auto expectedOpacity = 0.5f;
        auto opacityCallback = [&](auto&&, Control::TransparencyChangedEventArgs args) mutable {
            VERIFY_ARE_EQUAL(expectedOpacity, args.Opacity());
            VERIFY_ARE_EQUAL(expectedOpacity, core->Opacity());
            // The Settings object's opacity shouldn't be changed
            VERIFY_ARE_EQUAL(0.5f, settings->Opacity());

            if (expectedOpacity < 1.0f)
            {
                VERIFY_IS_TRUE(settings->UseAcrylic());
                VERIFY_IS_TRUE(core->_settings.UseAcrylic());
            }

            // GH#603: Adjusting opacity shouldn't change whether or not we
            // requested acrylic.

            auto expectedUseAcrylic = expectedOpacity < 1.0f;
            VERIFY_IS_TRUE(core->_settings.UseAcrylic());
            VERIFY_ARE_EQUAL(expectedUseAcrylic, core->UseAcrylic());
        };
        core->TransparencyChanged(opacityCallback);

        VERIFY_IS_FALSE(core->_initializedTerminal);
        // "Cascadia Mono" ends up with an actual size of 9x19 at 96DPI. So
        // let's just arbitrarily start with a 270x380px (30x20 chars) window
        core->Initialize(270, 380, 1.0);
        VERIFY_IS_TRUE(core->_initializedTerminal);

        Log::Comment(L"Increasing opacity till fully opaque");
        expectedOpacity += 0.1f; // = 0.6;
        core->AdjustOpacity(0.1f);
        expectedOpacity += 0.1f; // = 0.7;
        core->AdjustOpacity(0.1f);
        expectedOpacity += 0.1f; // = 0.8;
        core->AdjustOpacity(0.1f);
        expectedOpacity += 0.1f; // = 0.9;
        core->AdjustOpacity(0.1f);
        expectedOpacity += 0.1f; // = 1.0;
        // cast to float because floating point numbers are mean
        VERIFY_ARE_EQUAL(1.0f, expectedOpacity);
        core->AdjustOpacity(0.1f);

        Log::Comment(L"Increasing opacity more doesn't actually change it to be >1.0");

        expectedOpacity = 1.0f;
        core->AdjustOpacity(0.1f);

        Log::Comment(L"Decrease opacity");
        expectedOpacity -= 0.25f; // = 0.75;
        core->AdjustOpacity(-0.25f);
        expectedOpacity -= 0.25f; // = 0.5;
        core->AdjustOpacity(-0.25f);
        expectedOpacity -= 0.25f; // = 0.25;
        core->AdjustOpacity(-0.25f);
        expectedOpacity -= 0.25f; // = 0.05;
        // cast to float because floating point numbers are mean
        VERIFY_ARE_EQUAL(0.0f, expectedOpacity);
        core->AdjustOpacity(-0.25f);

        Log::Comment(L"Decreasing opacity more doesn't actually change it to be < 0");
        expectedOpacity = 0.0f;
        core->AdjustOpacity(-0.25f);
    }

    void ControlCoreTests::TestFreeAfterClose()
    {
        {
            auto [settings, conn] = _createSettingsAndConnection();

            auto core = createCore(*settings, *conn);
            VERIFY_IS_NOT_NULL(core);

            Log::Comment(L"Close the Core, like a TermControl would");
            core->Close();
        }

        VERIFY_IS_TRUE(true, L"Make sure that the test didn't crash when the core when out of scope");
    }

    void ControlCoreTests::TestFontInitializedInCtor()
    {
        // This is to catch a dumb programming mistake I made while working on
        // the core/control split. We want the font initialized in the ctor,
        // before we even get to Core::Initialize.

        auto [settings, conn] = _createSettingsAndConnection();

        // Make sure to use something dumb like "Impact" as a font name here so
        // that you don't default to Cascadia*
        settings->FontFace(L"Impact");

        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);

        VERIFY_ARE_EQUAL(L"Impact", std::wstring_view{ core->_desiredFont.GetFaceName() });
    }

    void ControlCoreTests::TestClearScrollback()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print 40 rows of 'Foo', and a single row of 'Bar' "
                     L"(leaving the cursor after 'Bar')");
        for (auto i = 0; i < 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        conn->WriteInput(winrt_wstring_to_array_view(L"Bar"));

        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        Log::Comment(L"Check the buffer viewport before the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        Log::Comment(L"Clear the buffer");
        core->ClearBuffer(Control::ClearBufferType::Scrollback);

        Log::Comment(L"Check the buffer after the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(0, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(20, core->BufferHeight());

        // In this test, we can't actually check if we cleared the buffer
        // contents. ConPTY will handle the actual clearing of the buffer
        // contents. We can only ensure that the viewport moved when we did a
        // clear scrollback.
    }
    void ControlCoreTests::TestClearScreen()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print 40 rows of 'Foo', and a single row of 'Bar' "
                     L"(leaving the cursor after 'Bar')");
        for (auto i = 0; i < 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        conn->WriteInput(winrt_wstring_to_array_view(L"Bar"));

        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        Log::Comment(L"Check the buffer viewport before the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        Log::Comment(L"Clear the buffer");
        core->ClearBuffer(Control::ClearBufferType::Screen);

        Log::Comment(L"Check the buffer after the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        // In this test, we can't actually check if we cleared the buffer
        // contents. ConPTY will handle the actual clearing of the buffer
        // contents. We can only ensure that the viewport moved when we did a
        // clear scrollback.
    }
    void ControlCoreTests::TestClearAll()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print 40 rows of 'Foo', and a single row of 'Bar' "
                     L"(leaving the cursor after 'Bar')");
        for (auto i = 0; i < 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        conn->WriteInput(winrt_wstring_to_array_view(L"Bar"));

        // We printed that 40 times, but the final \r\n bumped the view down one MORE row.
        Log::Comment(L"Check the buffer viewport before the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(21, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(41, core->BufferHeight());

        Log::Comment(L"Clear the buffer");
        core->ClearBuffer(Control::ClearBufferType::All);

        Log::Comment(L"Check the buffer after the clear");
        VERIFY_ARE_EQUAL(20, core->_terminal->GetViewport().Height());
        VERIFY_ARE_EQUAL(0, core->ScrollOffset());
        VERIFY_ARE_EQUAL(20, core->ViewportSize().Height);
        VERIFY_ARE_EQUAL(20, core->BufferHeight());

        // In this test, we can't actually check if we cleared the buffer
        // contents. ConPTY will handle the actual clearing of the buffer
        // contents. We can only ensure that the viewport moved when we did a
        // clear scrollback.
    }

    void ControlCoreTests::TestReadEntireBuffer()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n"));

        Log::Comment(L"Check the buffer contents");
        VERIFY_ARE_EQUAL(L"This is some text\r\nwith varying amounts\r\nof whitespace\r\n",
                         core->ReadEntireBuffer());
    }

    // The control pipe can ask for the text of a pane that was never drawn.
    void ControlCoreTests::TestReadViewportBeforeInitialize()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);

        VERIFY_ARE_EQUAL(L"", core->ReadViewportText(0));
        VERIFY_IS_FALSE(core->ViewportContains(L"Foo"));

        _standardInit(core);
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo"));
        VERIFY_ARE_EQUAL(L"Foo", core->ReadViewportText(0));
        VERIFY_IS_TRUE(core->ViewportContains(L"Foo"));
    }

    static void _writePrompt(const winrt::com_ptr<MockConnection>& conn, const std::wstring_view& path)
    {
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;D\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;A\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]9;9;"));
        conn->WriteInput(winrt_wstring_to_array_view(path));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"PWSH "));
        conn->WriteInput(winrt_wstring_to_array_view(path));
        conn->WriteInput(winrt_wstring_to_array_view(L"> "));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;B\x7"));
    }

    void ControlCoreTests::TestSelectCommandSimple()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n"));

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the buffer contents");
        const auto& buffer = core->_terminal->GetTextBuffer();
        const auto& cursor = buffer.GetCursor();

        {
            const til::point expectedCursor{ 17, 4 };
            VERIFY_ARE_EQUAL(expectedCursor, cursor.GetPosition());
        }

        VERIFY_IS_FALSE(core->HasSelection());
        core->SelectCommand(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 17, 0 };
            const til::point expectedEnd{ 24, 0 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }

        core->_terminal->ClearSelection();
        conn->WriteInput(winrt_wstring_to_array_view(L"Boo-far"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        VERIFY_IS_FALSE(core->HasSelection());
        {
            const til::point expectedCursor{ 24, 4 };
            VERIFY_ARE_EQUAL(expectedCursor, cursor.GetPosition());
        }
        VERIFY_IS_FALSE(core->HasSelection());
        core->SelectCommand(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 17, 4 };
            const til::point expectedEnd{ 24, 4 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        core->SelectCommand(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 17, 0 };
            const til::point expectedEnd{ 24, 0 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        core->SelectCommand(false);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 17, 4 };
            const til::point expectedEnd{ 24, 4 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
    }
    void ControlCoreTests::TestSelectOutputSimple()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n"));

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the buffer contents");
        const auto& buffer = core->_terminal->GetTextBuffer();
        const auto& cursor = buffer.GetCursor();

        {
            const til::point expectedCursor{ 17, 4 };
            VERIFY_ARE_EQUAL(expectedCursor, cursor.GetPosition());
        }

        VERIFY_IS_FALSE(core->HasSelection());
        core->SelectOutput(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 24, 0 }; // The character after the prompt
            const til::point expectedEnd{ 22, 3 }; // x = the end of the text + 1 (exclusive end)
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
    }
    void ControlCoreTests::TestCommandContext()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n"));

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the command context");

        const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;
        {
            auto historyContext{ core->CommandHistory() };
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            VERIFY_ARE_EQUAL(L"", historyContext.CurrentCommandline());
        }

        Log::Comment(L"Write 'Bar' to the command...");
        conn->WriteInput(winrt_wstring_to_array_view(L"Bar"));
        {
            auto historyContext{ core->CommandHistory() };
            // Bar shouldn't be in the history, it should be the current command
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            VERIFY_ARE_EQUAL(L"Bar", historyContext.CurrentCommandline());
        }

        Log::Comment(L"then delete it");
        conn->WriteInput(winrt_wstring_to_array_view(L"\b \b"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\b \b"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\b \b"));
        {
            auto historyContext{ core->CommandHistory() };
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            // The current commandline is now empty
            VERIFY_ARE_EQUAL(L"", historyContext.CurrentCommandline());
        }
    }

    void ControlCoreTests::TestCommandContextWithPwshGhostText()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n"));

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the command context");

        const WEX::TestExecution::DisableVerifyExceptions disableExceptionsScope;
        {
            auto historyContext{ core->CommandHistory() };
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            VERIFY_ARE_EQUAL(L"", historyContext.CurrentCommandline());
        }

        Log::Comment(L"Write 'BarBar' to the command...");
        conn->WriteInput(winrt_wstring_to_array_view(L"BarBar"));
        {
            auto historyContext{ core->CommandHistory() };
            // BarBar shouldn't be in the history, it should be the current command
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            VERIFY_ARE_EQUAL(L"BarBar", historyContext.CurrentCommandline());
        }

        Log::Comment(L"then move the cursor to the left");
        // This emulates the state the buffer is in when pwsh does its "ghost
        // text" thing. We don't want to include all that ghost text in the
        // current commandline.
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[D"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[D"));
        {
            auto historyContext{ core->CommandHistory() };
            VERIFY_ARE_EQUAL(1u, historyContext.History().Size());
            // The current commandline is only the text to the left of the cursor
            auto curr{ historyContext.CurrentCommandline() };
            VERIFY_ARE_EQUAL(4u, curr.size());
            VERIFY_ARE_EQUAL(L"BarB", curr);
        }
    }

    void ControlCoreTests::TestSelectOutputScrolling()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows"); // row 0
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar")); // row 0
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n")); // row 1
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n")); // row 2
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n")); // row 3

        _writePrompt(conn, L"C:\\Windows"); // row 4
        conn->WriteInput(winrt_wstring_to_array_view(L"gci"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));

        // enough to scroll
        for (auto i = 0; i < 30; i++) // row 5-34
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"-a--- 2/8/2024  9:47 README\r\n"));
        }

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the buffer contents");
        const auto& buffer = core->_terminal->GetTextBuffer();
        const auto& cursor = buffer.GetCursor();

        {
            const til::point expectedCursor{ 17, 35 };
            VERIFY_ARE_EQUAL(expectedCursor, cursor.GetPosition());
        }

        VERIFY_IS_FALSE(core->HasSelection());

        // The second mark is the first one we'll see
        core->SelectOutput(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 20, 4 }; // The character after the prompt
            const til::point expectedEnd{ 27, 34 }; // x = the end of the text + 1 (exclusive end)
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        core->SelectOutput(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 24, 0 }; // The character after the prompt
            const til::point expectedEnd{ 22, 3 }; // x = the end of the text + 1 (exclusive end)
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
    }

    void ControlCoreTests::TestSelectOutputExactWrap()
    {
        // Just like the TestSelectOutputScrolling test, but these lines will
        // exactly wrap to the right edge of the buffer, to catch an edge case
        // present in `ControlCore::_selectSpan`
        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print some text");

        _writePrompt(conn, L"C:\\Windows"); // row 0
        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar")); // row 0
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"This is some text     \r\n")); // row 1
        conn->WriteInput(winrt_wstring_to_array_view(L"with varying amounts  \r\n")); // row 2
        conn->WriteInput(winrt_wstring_to_array_view(L"of whitespace         \r\n")); // row 3

        _writePrompt(conn, L"C:\\Windows"); // row 4
        conn->WriteInput(winrt_wstring_to_array_view(L"gci"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));

        // enough to scroll
        for (auto i = 0; i < 30; i++) // row 5-35
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"-a--- 2/8/2024  9:47 README.md\r\n"));
        }

        _writePrompt(conn, L"C:\\Windows");

        Log::Comment(L"Check the buffer contents");
        const auto& buffer = core->_terminal->GetTextBuffer();
        const auto& cursor = buffer.GetCursor();

        {
            const til::point expectedCursor{ 17, 35 };
            VERIFY_ARE_EQUAL(expectedCursor, cursor.GetPosition());
        }

        VERIFY_IS_FALSE(core->HasSelection());
        // The second mark is the first one we'll see
        core->SelectOutput(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 20, 4 }; // The character after the prompt
            const til::point expectedEnd{ 30, 34 }; // x = the end of the text + 1 (exclusive end)
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        core->SelectOutput(true);
        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 24, 0 }; // The character after the prompt
            const til::point expectedEnd{ 22, 3 }; // x = the end of the text + 1 (exclusive end)
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
    }

    void ControlCoreTests::TestSimpleClickSelection()
    {
        // Create a simple selection with the mouse, then click somewhere else,
        // and confirm the selection got updated.

        auto [settings, conn] = _createSettingsAndConnection();
        Log::Comment(L"Create ControlCore object");
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        // Here, we're using the UpdateSelectionMarkers as a stand-in to check
        // if the selection got updated with the renderer. Standing up a whole
        // dummy renderer for this test would be not very ergonomic. Instead, we
        // are relying on ControlCore::_updateSelectionUI both
        // TriggerSelection()'ing and also rasing this event
        bool expectedSelectionUpdate = false;
        bool gotSelectionUpdate = false;
        core->UpdateSelectionMarkers([&](auto&& /*sender*/, auto&& /*args*/) {
            VERIFY_IS_TRUE(expectedSelectionUpdate);
            expectedSelectionUpdate = false;
            gotSelectionUpdate = true;
        });

        auto needToCopy = false;
        expectedSelectionUpdate = true;
        core->LeftClickOnTerminal(til::point{ 1, 1 },
                                  1,
                                  false,
                                  true,
                                  false,
                                  needToCopy);

        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 1, 1 };
            const til::point expectedEnd{ 1, 1 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        VERIFY_IS_TRUE(gotSelectionUpdate);

        expectedSelectionUpdate = true;
        core->LeftClickOnTerminal(til::point{ 1, 2 },
                                  1,
                                  false,
                                  true,
                                  false,
                                  needToCopy);

        VERIFY_IS_TRUE(core->HasSelection());
        {
            const auto& start = core->_terminal->GetSelectionAnchor();
            const auto& end = core->_terminal->GetSelectionEnd();
            const til::point expectedStart{ 1, 1 };
            const til::point expectedEnd{ 2, 2 };
            VERIFY_ARE_EQUAL(expectedStart, start);
            VERIFY_ARE_EQUAL(expectedEnd, end);
        }
        VERIFY_IS_TRUE(gotSelectionUpdate);
    }

    // A settings reload, a focus change with an unfocused appearance, an OS theme flip:
    // each re-applies the colour scheme, and that used to clear the detected links
    // without scheduling the rescan that rebuilds them, which only output, a resize or
    // a user scroll does. Every link already on screen lost its hover card until the
    // shell next printed something.
    void ControlCoreTests::TestLinksSurviveAppearanceChanges()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);
        VERIFY_IS_TRUE(settings->DetectURLs());

        conn->WriteInput(winrt_wstring_to_array_view(L"\r\nhttps://example.com/\r\n"));
        {
            // Nothing throttled runs in a unit test; this is what outputIdle would do.
            const auto lock = core->_terminal->LockForWriting();
            core->_terminal->UpdatePatternsUnderLock();
        }
        const Core::Point onTheLink{ 5, 1 };
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(onTheLink));

        Log::Comment(L"Unfocused, then focused again");
        core->ApplyAppearance(false);
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(onTheLink));
        core->ApplyAppearance(true);
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(onTheLink));

        Log::Comment(L"A settings reload, which re-applies the appearance after it");
        core->UpdateSettings(*settings, nullptr);
        core->ApplyAppearance(true);
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(onTheLink));

        Log::Comment(L"A scrollbar mark added and cleared");
        {
            const auto lock = core->_terminal->LockForWriting();
            ::ScrollbarData mark{};
            core->_terminal->AddMarkFromUI(mark, 0);
            core->_terminal->ClearAllMarks();
        }
        VERIFY_ARE_EQUAL(L"https://example.com/", core->GetHyperlink(onTheLink));
    }

    // Powerline separators and block elements are drawn in the neighbouring segment's
    // color on purpose. With adjustIndistinguishableColors "always", a run of them
    // keeps its exact color, while ordinary text in the same colors is still adjusted.
    void ControlCoreTests::TestShapeGlyphsKeepTheirColor()
    {
        using ::Microsoft::Console::Render::RenderSettings;

        Log::Comment(L"Which glyphs count as shapes");
        for (const auto ch : { 0xE0A0, 0xE0A3, 0xE0B0, 0xE0B4, 0xE0D7, 0x2580, 0x2588, 0x259F })
        {
            const auto glyph = static_cast<wchar_t>(ch);
            VERIFY_IS_TRUE(RenderSettings::IsShapeGlyph({ &glyph, 1 }), NoThrowString().Format(L"U+%04X", ch));
        }
        for (const auto ch : { 0xE09F, 0xE0A4, 0xE0AF, 0xE0D8, 0x257F, 0x25A0, 0x2502, 0x41, 0x20 })
        {
            const auto glyph = static_cast<wchar_t>(ch);
            VERIFY_IS_FALSE(RenderSettings::IsShapeGlyph({ &glyph, 1 }), NoThrowString().Format(L"U+%04X", ch));
        }
        VERIFY_IS_FALSE(RenderSettings::IsShapeGlyph(L""));
        VERIFY_IS_FALSE(RenderSettings::IsShapeGlyph(L"\xE0B0\xE0B0"));

        Log::Comment(L"An arrow in #005f87 on a #00875f segment");
        const auto arrow = RGB(0x00, 0x5f, 0x87);
        const auto segment = RGB(0x00, 0x87, 0x5f);
        const TextAttribute attr{ arrow, segment };
        RenderSettings settings;
        settings.SetRenderMode(RenderSettings::Mode::AlwaysDistinguishableColors, true);

        Log::Comment(L"Ordinary text in those colors is adjusted");
        const auto [textFg, textBg] = settings.GetAttributeColors(attr);
        VERIFY_ARE_NOT_EQUAL(arrow, textFg);
        VERIFY_ARE_EQUAL(segment, textBg);

        Log::Comment(L"A shape-glyph run keeps the exact colors");
        settings.SetShapeGlyphRun(true);
        const auto [shapeFg, shapeBg] = settings.GetAttributeColors(attr);
        VERIFY_ARE_EQUAL(arrow, shapeFg);
        VERIFY_ARE_EQUAL(segment, shapeBg);

        Log::Comment(L"Clearing the run restores the adjustment");
        settings.SetShapeGlyphRun(false);
        VERIFY_ARE_EQUAL(textFg, settings.GetAttributeColors(attr).first);
    }

    void ControlCoreTests::TestProgramStatusParsing()
    {
        using namespace ::Microsoft::Console::VirtualTerminal::ProgramStatus;

        Log::Comment(L"Everything a report can carry");
        auto report = Parse(L"state=blocked:kind=permission:progress=40:id=build/test:app=claude-code:title=VGVzdHM:msg=UnVuIHRlc3RzPw==");
        VERIFY_IS_TRUE(report.has_value());
        VERIFY_IS_FALSE(report->clear);
        VERIFY_IS_TRUE(report->record.state == State::Blocked);
        VERIFY_IS_TRUE(report->record.need == Need::Permission);
        VERIFY_ARE_EQUAL(40u, report->record.progress.value_or(0));
        VERIFY_ARE_EQUAL(L"build/test", report->record.id);
        VERIFY_ARE_EQUAL(L"claude-code", report->record.app);
        VERIFY_ARE_EQUAL(L"Tests", report->record.title);
        VERIFY_ARE_EQUAL(L"Run tests?", report->record.message);

        Log::Comment(L"What can't be read is skipped, and the last of a repeated key counts");
        report = Parse(L"nonsense:future=1:app=a;b: state = idle :state=working:progress=101:kind=auth");
        VERIFY_IS_TRUE(report.has_value());
        VERIFY_IS_TRUE(report->record.state == State::Working);
        VERIFY_IS_TRUE(report->record.need == Need::Unspecified);
        VERIFY_IS_FALSE(report->record.progress.has_value());
        VERIFY_ARE_EQUAL(L"", report->record.app);

        Log::Comment(L"Reports that are ignored whole");
        VERIFY_IS_FALSE(Parse(L"").has_value());
        VERIFY_IS_FALSE(Parse(L"?").has_value());
        VERIFY_IS_FALSE(Parse(L"app=make").has_value());
        VERIFY_IS_FALSE(Parse(L"state=napping").has_value());
        VERIFY_IS_FALSE(Parse(L"state=clear:id=").has_value());
        VERIFY_IS_FALSE(Parse(L"state=clear:id=a//b").has_value());
        VERIFY_IS_FALSE(Parse(L"state=clear:id=a b").has_value());
        VERIFY_IS_FALSE(Parse(L"state=clear:id=1/2/3/4/5/6/7/8/9").has_value());
        VERIFY_IS_TRUE(Parse(L"state=clear:id=1/2/3/4/5/6/7/8").has_value());
        VERIFY_IS_FALSE(Parse(L"state=idle:msg=YQpi").has_value(), L"A line break");
        VERIFY_IS_FALSE(Parse(L"state=idle:msg=_w").has_value(), L"Not UTF-8");
        VERIFY_IS_FALSE(Parse(L"state=idle:app=" + std::wstring(33, L'a')).has_value());
        VERIFY_IS_FALSE(Parse(L"state=idle:msg=" + std::wstring(2736, L'Y')).has_value());
        VERIFY_IS_FALSE(Parse(L"state=idle:" + std::wstring(5000, L':')).has_value());

        Log::Comment(L"Text can't turn around what stands next to it");
        report = Parse(L"state=idle:msg=YeKArmI=");
        VERIFY_IS_TRUE(report.has_value());
        VERIFY_ARE_EQUAL(L"ab", report->record.message);

        Log::Comment(L"Why, until when and how many");
        report = Parse(L"state=idle:detail=scheduled:until=1796901900000:count=2");
        VERIFY_IS_TRUE(report.has_value());
        VERIFY_ARE_EQUAL(L"scheduled", report->record.detail);
        VERIFY_ARE_EQUAL(1796901900000ull, report->record.until.value_or(0));
        VERIFY_ARE_EQUAL(2u, report->record.count.value_or(0));
        VERIFY_IS_TRUE(ReasonOf(report->record) == L"scheduled");

        Log::Comment(L"What can't be read is left out, and the report still counts");
        for (const auto detail : { L"Scheduled", L"-scheduled", L"a;b", L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa" })
        {
            report = Parse(fmt::format(L"state=idle:detail=listening:detail={}:until=-5:count=4294967296", detail));
            VERIFY_IS_TRUE(report.has_value());
            VERIFY_ARE_EQUAL(L"", report->record.detail);
            VERIFY_IS_FALSE(report->record.until.has_value());
            VERIFY_IS_FALSE(report->record.count.has_value());
        }
        report = Parse(L"state=idle:detail=x-vendor-12345678901234567890123:until=18446744073709551615:count=4294967295");
        VERIFY_ARE_EQUAL(L"x-vendor-12345678901234567890123", report->record.detail);
        VERIFY_ARE_EQUAL(UINT64_MAX, report->record.until.value_or(0));
        VERIFY_ARE_EQUAL(UINT32_MAX, report->record.count.value_or(0));
        VERIFY_IS_FALSE(Parse(L"state=idle:until=18446744073709551616")->record.until.has_value());

        Log::Comment(L"A known reason counts for its own states only, any other for all of them");
        VERIFY_IS_TRUE(ReasonOf(Parse(L"state=working:detail=scheduled")->record).empty());
        VERIFY_IS_TRUE(ReasonOf(Parse(L"state=idle:detail=starting")->record).empty());
        VERIFY_IS_TRUE(ReasonOf(Parse(L"state=done:detail=listening")->record) == L"listening");
        VERIFY_IS_TRUE(ReasonOf(Parse(L"state=working:detail=indexing_repo")->record) == L"indexing_repo");
        VERIFY_IS_TRUE(Parse(L"state=blocked:detail=question")->record.need == Need::Question);
        VERIFY_IS_TRUE(Parse(L"state=blocked:kind=auth:detail=x-acme-policy")->record.need == Need::Auth);
    }

    void ControlCoreTests::TestProgramStatusRecords()
    {
        using namespace ::Microsoft::Console::VirtualTerminal::ProgramStatus;

        Records records;
        const auto say = [&](const std::wstring_view body) {
            const auto report = Parse(body);
            VERIFY_IS_TRUE(report.has_value());
            return records.Apply(*report);
        };

        VERIFY_IS_FALSE(records.Current().has_value());
        VERIFY_IS_FALSE(say(L"state=clear"));

        Log::Comment(L"The task that needs the user comes before the program that works");
        VERIFY_IS_TRUE(say(L"state=working:app=deploy"));
        VERIFY_IS_TRUE(say(L"state=blocked:id=eu/west"));
        VERIFY_IS_TRUE(say(L"state=done:id=us"));
        VERIFY_ARE_EQUAL(L"eu/west", records.Current()->id);
        VERIFY_ARE_EQUAL(L"deploy", records.Current()->app, L"It belongs to the program above it");

        Log::Comment(L"Clearing a task clears those beneath it, and no others");
        VERIFY_IS_FALSE(say(L"state=clear:id=e"));
        VERIFY_IS_TRUE(say(L"state=clear:id=eu"));
        VERIFY_ARE_EQUAL(L"us", records.Current()->id);

        Log::Comment(L"What finished outlives the program, until it was seen");
        VERIFY_IS_TRUE(records.EndProgram());
        VERIFY_IS_FALSE(records.EndProgram());
        VERIFY_IS_TRUE(records.Current()->state == State::Done);
        VERIFY_IS_TRUE(records.MarkSeen());
        VERIFY_IS_FALSE(records.MarkSeen());
        VERIFY_IS_TRUE(records.Current()->state == State::Idle);

        Log::Comment(L"A program that has ended waits for nothing");
        VERIFY_IS_TRUE(say(L"state=done:detail=scheduled:until=5:count=2"));
        VERIFY_IS_TRUE(records.EndProgram());
        VERIFY_ARE_EQUAL(L"", records.Current()->detail);
        VERIFY_IS_FALSE(records.Current()->until.has_value());
        VERIFY_IS_FALSE(records.EndProgram());
        VERIFY_IS_TRUE(say(L"state=clear"));

        Log::Comment(L"The latest of equals, and a report replaces the one before it whole");
        VERIFY_IS_TRUE(say(L"state=working:id=a:progress=10"));
        VERIFY_IS_TRUE(say(L"state=working:id=b"));
        VERIFY_ARE_EQUAL(L"b", records.Current()->id);
        VERIFY_IS_TRUE(say(L"state=working:id=a"));
        VERIFY_ARE_EQUAL(L"a", records.Current()->id);
        VERIFY_IS_FALSE(records.Current()->progress.has_value());

        Log::Comment(L"There is an end to how many are kept");
        VERIFY_IS_TRUE(say(L"state=clear"));
        VERIFY_IS_TRUE(say(L"state=blocked:id=first"));
        for (auto i = 0; i < 256; ++i)
        {
            VERIFY_IS_TRUE(say(L"state=idle:id=" + std::to_wstring(i)));
        }
        VERIFY_IS_TRUE(records.Current()->state == State::Idle);
    }

    void ControlCoreTests::TestLongHistory()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        settings->HistorySize(50000);
        auto core = createCore(*settings, *conn);
        _standardInit(core);

        std::wstring text;
        for (auto i = 0; i < 40000; ++i)
        {
            text += fmt::format(L"line {}\r\n", i);
        }
        conn->WriteInput(winrt_wstring_to_array_view(text));

        VERIFY_ARE_EQUAL(40001, core->BufferHeight());
        const std::wstring all{ core->ReadEntireBuffer() };
        VERIFY_IS_TRUE(til::starts_with(std::wstring_view{ all }, std::wstring_view{ L"line 0\r\nline 1\r\n" }));
        VERIFY_IS_TRUE(all.find(L"line 39999\r\n") != std::wstring::npos);

        Log::Comment(L"A different width keeps all of it too");
        core->SizeChanged(360, 380);
        const std::wstring after{ core->ReadEntireBuffer() };
        VERIFY_IS_TRUE(til::starts_with(std::wstring_view{ after }, std::wstring_view{ L"line 0\r\nline 1\r\n" }));
        VERIFY_IS_TRUE(after.find(L"line 39999\r\n") != std::wstring::npos);
    }

    void ControlCoreTests::TestFullHistoryKeepsPlaceWhenResized()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        settings->HistorySize(1000000);
        auto core = createCore(*settings, *conn);
        _standardInit(core);

        std::wstring text;
        for (auto i = 0; i < 1000100; ++i)
        {
            text += L"x\r\n";
        }
        conn->WriteInput(winrt_wstring_to_array_view(text));

        const auto top = core->ScrollOffset();
        const auto height = core->_terminal->GetViewport().Height();
        VERIFY_ARE_EQUAL(1000000, top);

        // If the buffer didn't grow with the window, the view would have to move up.
        Log::Comment(L"ConPTY adds the new rows at the bottom, so the top has to stay where it is");
        core->SizeChanged(270, 760);
        VERIFY_IS_GREATER_THAN(core->_terminal->GetViewport().Height(), height);
        VERIFY_ARE_EQUAL(top, core->ScrollOffset());
    }

    void ControlCoreTests::TestProgramStatus()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        auto changes = 0;
        core->ProgramStatusChanged([&](auto&&, auto&&) { changes++; });
        VERIFY_IS_NULL(core->GetProgramStatus());

        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]7501;state=blocked:kind=question:id=a:title=VGVzdHM:msg=UnVuIHRlc3RzPw\x7"));
        VERIFY_ARE_EQUAL(1, changes);
        VERIFY_IS_TRUE(core->GetProgramStatus().State() == Control::ProgramState::Blocked);
        VERIFY_IS_TRUE(core->GetProgramStatus().Need() == Control::ProgramNeed::Question);
        VERIFY_IS_NULL(core->GetProgramStatus().Progress());
        VERIFY_ARE_EQUAL(L"Tests: Run tests?", core->GetProgramStatus().Message());
        VERIFY_ARE_EQUAL(L"", core->GetProgramStatus().Reason());

        Log::Comment(L"Looking at it doesn't answer the question");
        core->MarkProgramStatusSeen();
        VERIFY_ARE_EQUAL(1, changes);

        Log::Comment(L"The shell's next prompt means that the program is gone");
        _writePrompt(conn, L"C:\\Windows");
        VERIFY_ARE_EQUAL(2, changes);
        VERIFY_IS_NULL(core->GetProgramStatus());

        Log::Comment(L"What it finished stays until the user has seen it");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]7501;state=done\x7"));
        _writePrompt(conn, L"C:\\Windows");
        VERIFY_ARE_EQUAL(3, changes);
        VERIFY_IS_TRUE(core->GetProgramStatus().State() == Control::ProgramState::Done);
        core->MarkProgramStatusSeen();
        VERIFY_ARE_EQUAL(4, changes);
        VERIFY_IS_TRUE(core->GetProgramStatus().State() == Control::ProgramState::Idle);

        Log::Comment(L"A full reset forgets everything");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b" L"c"));
        VERIFY_IS_NULL(core->GetProgramStatus());

        Log::Comment(L"Switched off, reports are ignored");
        settings->ShowProgramStatus(false);
        core->UpdateSettings(*settings, *settings);
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]7501;state=working\x7"));
        VERIFY_IS_NULL(core->GetProgramStatus());
    }

    void ControlCoreTests::TestWatchText()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        const auto write = [&](const std::wstring_view text) { conn->WriteInput(winrt_wstring_to_array_view(text)); };
        const auto find = [&]() {
            const auto lock = core->_terminal->LockForWriting();
            return core->_terminal->FindWatchedText();
        };

        write(L"an error before\r\n");
        VERIFY_IS_FALSE(core->IsWatchingText());
        VERIFY_ARE_EQUAL(0u, find().size());

        Log::Comment(L"What is there already is not new");
        {
            const auto lock = core->_terminal->LockForWriting();
            core->_terminal->SetWatchedText({ L"err(or|no)" });
        }
        VERIFY_ARE_EQUAL(0u, find().size());

        Log::Comment(L"What comes after it is, once");
        write(L"all is well\r\nan \x1b[31mERR\x1b[mOR after\r\n");
        auto matches = find();
        VERIFY_ARE_EQUAL(1u, matches.size());
        VERIFY_ARE_EQUAL(L"ERROR", matches[0].Text);
        VERIFY_ARE_EQUAL(L"an ERROR after", matches[0].Line);
        VERIFY_ARE_EQUAL(2u, matches[0].Row);
        VERIFY_ARE_EQUAL(0u, find().size());

        Log::Comment(L"Painting the same line again is not new, another one in an old place is");
        write(L"\x1b[3;1Han ERROR after");
        VERIFY_ARE_EQUAL(0u, find().size());
        write(L"\x1b[2;1Hnow errno 5");
        VERIFY_ARE_EQUAL(1u, find().size());

        Log::Comment(L"Nothing is missed or counted twice when the lines scroll");
        write(L"\x1b[4;1H");
        for (auto i = 0; i < 50; ++i)
        {
            write(L"line\r\nerror\r\n");
        }
        VERIFY_ARE_EQUAL(50u, find().size());
        VERIFY_ARE_EQUAL(0u, find().size());

        Log::Comment(L"Not even when the first ones leave the buffer");
        const auto height = core->_terminal->GetTextBuffer().GetSize().Height();
        for (auto i = 0; i < height; ++i)
        {
            write(L"line\r\n");
        }
        write(L"error\r\n");
        matches = find();
        VERIFY_ARE_EQUAL(1u, matches.size());
        VERIFY_IS_GREATER_THAN(core->_terminal->GetTextBuffer().RowsDropped(), 0u);
        {
            const auto lock = core->_terminal->LockForWriting();
            VERIFY_IS_TRUE(core->_terminal->SelectRow(matches[0].Row, matches[0].Start, matches[0].End));
            VERIFY_IS_FALSE(core->_terminal->SelectRow(0, { 0, 0 }, { 5, 0 }));
        }

        Log::Comment(L"Selected text is taken for what it is");
        core->WatchText(L"a+b (c)");
        VERIFY_IS_TRUE(core->IsWatchingText());
        write(L"aab c\r\nA+B (C)\r\n");
        VERIFY_ARE_EQUAL(1u, find().size());
        core->StopWatchingText();
        VERIFY_IS_FALSE(core->IsWatchingText());
        write(L"a+b (c)\r\n");
        VERIFY_ARE_EQUAL(0u, find().size());
    }

    void ControlCoreTests::TestCommandFinished()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        std::vector<Control::CommandFinishedEventArgs> finished;
        core->CommandFinished([&](auto&&, const Control::CommandFinishedEventArgs& args) { finished.push_back(args); });

        Log::Comment(L"The end mark a shell sends before its first prompt is not a command");
        _writePrompt(conn, L"C:\\Windows");
        VERIFY_ARE_EQUAL(0u, finished.size());

        conn->WriteInput(winrt_wstring_to_array_view(L"Foo-bar"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;C\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\r\noutput\r\n"));
        VERIFY_ARE_EQUAL(0u, finished.size());
        Sleep(30);
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;D;3\x7"));
        VERIFY_ARE_EQUAL(1u, finished.size());
        VERIFY_ARE_EQUAL(L"Foo-bar", finished[0].Command());
        VERIFY_IS_TRUE(finished[0].Duration() >= std::chrono::milliseconds{ 20 });
        VERIFY_IS_NOT_NULL(finished[0].ExitCode());
        VERIFY_ARE_EQUAL(3u, finished[0].ExitCode().Value());

        Log::Comment(L"A second end mark, sent with the next prompt, does not report it again");
        _writePrompt(conn, L"C:\\Windows");
        VERIFY_ARE_EQUAL(1u, finished.size());

        Log::Comment(L"A new prompt without an end mark drops the command that was running");
        conn->WriteInput(winrt_wstring_to_array_view(L"ssh\x1b]133;C\x7\r\n\x1b]133;A\x7$ \x1b]133;B\x7"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;D\x7"));
        VERIFY_ARE_EQUAL(1u, finished.size());

        Log::Comment(L"No exit code means the shell did not say");
        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"again\x1b]133;C\x7\r\n\x1b]133;D\x7"));
        VERIFY_ARE_EQUAL(2u, finished.size());
        VERIFY_ARE_EQUAL(L"again", finished[1].Command());
        VERIFY_IS_NULL(finished[1].ExitCode());
    }

    void ControlCoreTests::TestCommandFinishedWithoutStartMark()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        settings->AutoMarkPrompts(true);
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        std::vector<Control::CommandFinishedEventArgs> finished;
        core->CommandFinished([&](auto&&, const Control::CommandFinishedEventArgs& args) { finished.push_back(args); });
        const auto pressEnter = [&]() {
            const auto lock = core->_terminal->LockForWriting();
            std::ignore = core->_terminal->SendCharEvent(L'\r', 0x1c, {});
        };

        Log::Comment(L"Enter where no shell ever marked a prompt starts nothing");
        pressEnter();
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;D\x7"));
        VERIFY_ARE_EQUAL(0u, finished.size());

        Log::Comment(L"Enter at a marked prompt starts the clock, and Enter typed into the program does not restart it");
        _writePrompt(conn, L"C:\\Windows");
        conn->WriteInput(winrt_wstring_to_array_view(L"python"));
        pressEnter();
        Sleep(40);
        pressEnter();
        conn->WriteInput(winrt_wstring_to_array_view(L"\r\n\x1b]133;D;0\x7"));
        VERIFY_ARE_EQUAL(1u, finished.size());
        VERIFY_IS_TRUE(finished[0].Duration() >= std::chrono::milliseconds{ 30 });
        VERIFY_ARE_EQUAL(0u, finished[0].ExitCode().Value());
    }

    void ControlCoreTests::TestVisibleLinks()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        settings->DetectURLs(true);
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        VERIFY_ARE_EQUAL(0u, core->GetVisibleLinks().size());

        Log::Comment(L"A detected URL, an OSC 8 link whose color changes halfway, and two of those side by side");
        conn->WriteInput(winrt_wstring_to_array_view(L"see https://a.test/x\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]8;;https://b.test\x1b\\one\x1b[31m two\x1b[m\x1b]8;;\x1b\\\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]8;;https://c.test\x1b\\c\x1b]8;;https://d.test\x1b\\d\x1b]8;;\x1b\\"));

        const auto links = core->GetVisibleLinks();
        VERIFY_ARE_EQUAL(4u, links.size());
        VERIFY_ARE_EQUAL((til::point{ 4, 0 }), links[0].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://a.test/x" }, links[0].uri);
        VERIFY_ARE_EQUAL((til::point{ 0, 1 }), links[1].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://b.test" }, links[1].uri);
        VERIFY_ARE_EQUAL((til::point{ 0, 2 }), links[2].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://c.test" }, links[2].uri);
        VERIFY_ARE_EQUAL((til::point{ 1, 2 }), links[3].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://d.test" }, links[3].uri);

        Log::Comment(L"Positions are relative to what is on screen");
        for (auto i = 0; i < 19; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"\r\n"));
        }
        const auto scrolled = core->GetVisibleLinks();
        VERIFY_ARE_EQUAL(2u, scrolled.size());
        VERIFY_ARE_EQUAL((til::point{ 0, 0 }), scrolled[0].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://c.test" }, scrolled[0].uri);
    }

    void ControlCoreTests::TestLinkOverSeveralRows()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        settings->DetectURLs(true);
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"A program wrapped a path and an address in a box of its own");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 i need you to do   \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 C:\\Temp\\pad\\she-li \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 ntel-prompt.md as  \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 https://a.test/abc \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 d?e=f              \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 https://b.test/abc \x2502\r\n"));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x2502 and then go home   \x2502\r\n"));

        const auto links = core->GetVisibleLinks();
        VERIFY_ARE_EQUAL(3u, links.size());
        const std::wstring path{ L"C:\\Temp\\pad\\she-lintel-prompt.md" };
        VERIFY_ARE_EQUAL(path, links[0].uri);
        VERIFY_ARE_EQUAL((til::point{ 2, 1 }), links[0].start);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://a.test/abcd?e=f" }, links[1].uri);
        VERIFY_ARE_EQUAL(std::wstring{ L"https://b.test/abc" }, links[2].uri);

        Log::Comment(L"Both rows are the link. The sides of the box, the blank before them and the next word are not");
        VERIFY_ARE_EQUAL(winrt::hstring{ path }, core->GetHyperlink({ 2, 1 }));
        VERIFY_ARE_EQUAL(winrt::hstring{ path }, core->GetHyperlink({ 19, 1 }));
        VERIFY_ARE_EQUAL(winrt::hstring{ path }, core->GetHyperlink({ 2, 2 }));
        VERIFY_ARE_EQUAL(winrt::hstring{ path }, core->GetHyperlink({ 15, 2 }));
        VERIFY_ARE_EQUAL(L"", core->GetHyperlink({ 0, 2 }));
        VERIFY_ARE_EQUAL(L"", core->GetHyperlink({ 1, 2 }));
        VERIFY_ARE_EQUAL(L"", core->GetHyperlink({ 17, 2 }));
        VERIFY_IS_TRUE(core->IsSameHyperlink({ 10, 1 }, { 5, 2 }, winrt::hstring{ path }));
        VERIFY_IS_FALSE(core->IsSameHyperlink({ 10, 1 }, { 5, 3 }, winrt::hstring{ path }));

        Log::Comment(L"The card keeps off every row of the link");
        VERIFY_IS_TRUE((core->GetHyperlinkRows({ 2, 1 }) == std::pair<int32_t, int32_t>{ 1, 2 }));
        VERIFY_IS_TRUE((core->GetHyperlinkRows({ 2, 2 }) == std::pair<int32_t, int32_t>{ 1, 2 }));
        VERIFY_IS_TRUE((core->GetHyperlinkRows({ 2, 5 }) == std::pair<int32_t, int32_t>{ 5, 5 }));
        VERIFY_IS_TRUE((core->GetHyperlinkRows({ 2, 0 }) == std::pair<int32_t, int32_t>{ 0, 0 }));
    }

    void ControlCoreTests::TestLinkLabels()
    {
        using namespace ::Microsoft::Terminal::LinkLabels;

        VERIFY_ARE_EQUAL(0u, Make(0, L"ab").size());
        VERIFY_IS_TRUE((std::vector<std::wstring>{ L"a" }) == Make(1, L"abc"));
        VERIFY_IS_TRUE((std::vector<std::wstring>{ L"a", L"b", L"c" }) == Make(3, L"abc"));
        VERIFY_IS_TRUE((std::vector<std::wstring>{ L"b", L"c", L"aa", L"ab" }) == Make(4, L"abc"));

        Log::Comment(L"No label is the beginning of another, however many there are");
        for (const auto count : { 5u, 27u, 100u, 700u })
        {
            const auto labels = Make(count, count == 5u ? std::wstring_view{ L"ab" } : DefaultLetters);
            VERIFY_ARE_EQUAL(count, labels.size());
            for (size_t i = 0; i < labels.size(); ++i)
            {
                for (size_t j = 0; j < labels.size(); ++j)
                {
                    if (i != j && labels[j].starts_with(labels[i]))
                    {
                        VERIFY_FAIL(NoThrowString().Format(L"%s begins %s", labels[i].c_str(), labels[j].c_str()));
                    }
                }
            }
        }

        VERIFY_ARE_EQUAL(std::wstring{ L"as1" }, NormalizeLetters(L"A s;S1\x00e9"));
        VERIFY_ARE_EQUAL(std::wstring{ DefaultLetters }, NormalizeLetters(L""));
        VERIFY_ARE_EQUAL(std::wstring{ DefaultLetters }, NormalizeLetters(L"aaa"));
    }

    void ControlCoreTests::TestViMode()
    {
        using ::Microsoft::Terminal::Core::ControlKeyStates;
        auto [settings, conn] = _createSettingsAndConnection();
        settings->ViMode(true);
        settings->ViModeKeys(winrt::single_threaded_vector<winrt::hstring>({ L"H lineStart", L"not a shortcut" }));
        auto core = createCore(*settings, *conn);
        _standardInit(core);

        std::wstring copied;
        core->WriteToClipboard([&](auto&&, const Control::WriteToClipboardEventArgs& args) { copied = args.Plain(); });
        std::optional<bool> searching;
        core->ViSearchRequested([&](const bool goForward) { searching = goForward; });

        for (auto i = 1; i <= 40; ++i)
        {
            conn->WriteInput(winrt_wstring_to_array_view(L"line " + std::to_wstring(i) + L" of forty\r\n"));
        }
        conn->WriteInput(winrt_wstring_to_array_view(L"$ "));

        const auto press = [&](const std::string_view keys) {
            for (const auto key : keys)
            {
                const auto scan = VkKeyScanW(static_cast<wchar_t>(key));
                const auto vkey = LOBYTE(scan);
                ControlKeyStates mods;
                if (HIBYTE(scan) & 1)
                {
                    mods |= ControlKeyStates::ShiftPressed;
                }
                VERIFY_IS_TRUE(core->TryViModeKey(vkey, static_cast<WORD>(MapVirtualKeyW(vkey, MAPVK_VK_TO_VSC)), mods));
            }
        };
        const auto cursor = [&]() { return core->_terminal->ViCursor(); };

        Log::Comment(L"Outside of mark mode the keys are the shell's");
        VERIFY_IS_FALSE(core->TryViModeKey('J', 0x24, {}));

        core->ToggleMarkMode();
        VERIFY_IS_TRUE(core->InViMode());
        VERIFY_ARE_EQUAL((til::point{ 2, 40 }), cursor());

        press("kk");
        VERIFY_ARE_EQUAL((til::point{ 2, 38 }), cursor());
        press("w");
        VERIFY_ARE_EQUAL((til::point{ 5, 38 }), cursor());
        press("yy");
        VERIFY_ARE_EQUAL(std::wstring{ L"line 39 of forty" }, copied);
        VERIFY_IS_FALSE(core->InViMode());

        Log::Comment(L"A selection includes the character under the cursor");
        core->ToggleMarkMode();
        press("ggwve");
        VERIFY_IS_TRUE(core->ViInfo()->Selecting == ::Microsoft::Terminal::Core::Terminal::ViSelecting::Characters);
        press("y");
        VERIFY_ARE_EQUAL(std::wstring{ L"1 of" }, copied);

        Log::Comment(L"Nothing selected, nothing copied");
        core->ToggleMarkMode();
        VERIFY_IS_TRUE(core->TryViModeKey(VK_RETURN, 0x1c, {}));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 of" }, copied);
        VERIFY_IS_FALSE(core->InViMode());

        Log::Comment(L"A shortcut from the settings, and a block");
        core->ToggleMarkMode();
        press("gg$H");
        VERIFY_ARE_EQUAL((til::point{ 0, 0 }), cursor());
        VERIFY_IS_TRUE(core->TryViModeKey('V', 0x2f, ControlKeyStates::LeftCtrlPressed));
        press("jl");
        press("y");
        VERIFY_ARE_EQUAL(std::wstring{ L"li\r\nli" }, copied);

        Log::Comment(L"Searching, with the keys that repeat it");
        core->ToggleMarkMode();
        press("gg/");
        VERIFY_IS_TRUE(searching == true);
        Control::SearchRequest request{};
        request.Text = L"line 3";
        request.GoForward = true;
        VERIFY_IS_TRUE(core->ViSearch(request));
        VERIFY_ARE_EQUAL((til::point{ 0, 2 }), cursor());
        press("n");
        VERIFY_ARE_EQUAL((til::point{ 0, 29 }), cursor());
        press("N");
        VERIFY_ARE_EQUAL((til::point{ 0, 2 }), cursor());
        press("N");
        VERIFY_ARE_EQUAL((til::point{ 0, 38 }), cursor());
        request.Text = L"no such text";
        VERIFY_IS_FALSE(core->ViSearch(request));

        Log::Comment(L"Shortcuts of the terminal still work, and keys without a meaning don't reach the shell");
        VERIFY_IS_FALSE(core->TryViModeKey('P', 0x19, ControlKeyStates::LeftCtrlPressed | ControlKeyStates::ShiftPressed));
        press("x");
        VERIFY_IS_TRUE(core->InViMode());

        Log::Comment(L"Escape stops selecting first");
        press("v");
        VERIFY_IS_TRUE(core->TryViModeKey(VK_ESCAPE, 1, {}));
        VERIFY_IS_TRUE(core->InViMode());
        VERIFY_IS_TRUE(core->TryViModeKey(VK_ESCAPE, 1, {}));
        VERIFY_IS_FALSE(core->InViMode());
        VERIFY_IS_FALSE(core->HasSelection());
    }

    void ControlCoreTests::TestRestoredLineAddress()
    {
        using namespace ::Microsoft::Terminal::RestoredLine;

        const Times times{ 1798441500, 1798452600 };
        VERIFY_ARE_EQUAL(std::wstring{ L"mullion-restored:1798441500/1798452600" }, Uri(times));
        VERIFY_IS_TRUE(times == Parse(Uri(times)));

        Log::Comment(L"Any program can print the scheme, so only two plain numbers count");
        for (const auto uri : { L"", L"https://a.test", L"mullion-restored:", L"mullion-restored:1", L"mullion-restored:/", L"mullion-restored:1/", L"mullion-restored:1/2/3", L"mullion-restored:-1/2", L"mullion-restored:1/2x", L"mullion-restored:999999999999/1" })
        {
            VERIFY_IS_FALSE(Parse(uri).has_value(), uri);
        }

        const int64_t now = 1798452600;
        VERIFY_ARE_EQUAL(std::wstring{ L"just now" }, Age(now + 500, now));
        VERIFY_ARE_EQUAL(std::wstring{ L"just now" }, Age(now - 59, now));
        VERIFY_ARE_EQUAL(std::wstring{ L"1 minute ago" }, Age(now - 60, now));
        VERIFY_ARE_EQUAL(std::wstring{ L"3 hours ago" }, Age(now - 3 * 3600 - 300, now));
        VERIFY_ARE_EQUAL(std::wstring{ L"2 days ago" }, Age(now - 2 * 86400, now));

        Log::Comment(L"2000-01-01 00:00:00 UTC");
        VERIFY_ARE_EQUAL(946684800ll, FromFileTime(FILETIME{ 0x256D4000, 0x01BF53EB }));
        VERIFY_IS_FALSE(DateAndTime(now).empty());
    }

    void ControlCoreTests::TestRestoredLineIsNoLinkToOpen()
    {
        using namespace ::Microsoft::Terminal::RestoredLine;

        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        const Times times{ 1798441500, 1798452600 };
        conn->WriteInput(winrt_wstring_to_array_view(Message(L"Restored", times)));
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]8;;https://a.test\x1b\\a\x1b]8;;\x1b\\"));

        Log::Comment(L"Hovering it finds the times");
        core->SetHoveredCell({ 4, 0 });
        VERIFY_IS_TRUE(times == Parse(core->HoveredUriText()));
        Log::Comment(L"The padding around the words is not part of it");
        core->SetHoveredCell({ 0, 0 });
        VERIFY_IS_TRUE(core->HoveredUriText().empty());

        Log::Comment(L"A click finds nothing to open, and it gets no label");
        VERIFY_IS_TRUE(core->GetHyperlink({ 4, 0 }).empty());
        VERIFY_ARE_EQUAL(L"https://a.test", core->GetHyperlink({ 0, 1 }));
        const auto links = core->GetVisibleLinks();
        VERIFY_ARE_EQUAL(1u, links.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"https://a.test" }, links[0].uri);
    }

    void ControlCoreTests::TestRestoredLineCanBeOff()
    {
        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        const auto path = std::filesystem::temp_directory_path() / L"mullion-restored-line-test.txt";
        {
            constexpr std::wstring_view contents{ L"\xfeffold output\r\n" };
            std::ofstream file{ path, std::ios::binary | std::ios::trunc };
            file.write(reinterpret_cast<const char*>(contents.data()), contents.size() * sizeof(wchar_t));
        }
        const auto cleanup = wil::scope_exit([&]() noexcept {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        });

        core->RestoreFromPath(path.c_str(), false);
        VERIFY_ARE_EQUAL(L"old output\r\n", core->ReadEntireBuffer());
    }

    void ControlCoreTests::TestProgramGoesOnInNewTerminal()
    {
        const auto path = std::filesystem::temp_directory_path() / L"mullion-keep-running-test.txt";
        const auto cleanup = wil::scope_exit([&]() noexcept {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        });

        std::wstring lines;
        for (auto i = 0; i < 100; ++i)
        {
            fmt::format_to(std::back_inserter(lines), FMT_COMPILE(L"\x1b[3{}mline {}\x1b[m\r\n"), i % 8, i);
        }

        struct Case
        {
            const wchar_t* name;
            std::wstring before; // what the program printed while there was a window
            std::wstring after; // ...and what comes next
        };
        const Case cases[]{
            { L"A few lines", L"one\r\ntwo\r\n> ", L"echo hello" },
            { L"Nothing at all", L"", L"hello" },
            { L"A long history", lines + L"> ", L"echo hello\r\nhello\r\n> " },
            { L"Text in the last column of the last row", lines + std::wstring(30, L'x'), L"next row" },
            { L"The screen was cleared", lines + L"\x1b[2J\x1b[H> ", L"after\r\n> " },
            { L"In the middle of the screen", lines + L"\x1b[5;7H\x1b[1;44mhere", L"and on\x1b[m" },
            { L"Margins, colors and modes", lines + L"\x1b[3;9r\x1b[?1h\x1b[?1003h\x1b[?1006h\x1b[?2004h\x1b[?25l\x1b[?7l\x1b[5 q\x1b]4;1;#123456\x1b\\\x1b]11;#101010\x1b\\\x1b[9;1H\x1b(0", L"\r\nqqq\x1b(B" },
            { L"A full-screen program", lines + L"> vim\x1b[?1049h\x1b[2J\x1b[H\x1b[7mtitle\x1b[m\x1b[10;3Htext", L"more\x1b[?1049l\r\n> " },
            { L"In the middle of a sequence", lines + L"\x1b[38;2;1", L"0;20;30mcolored\x1b[m" },
            { L"In the middle of a title", lines + L"\x1b]2;half a", L" title\x07text" },
        };

        for (const auto& test : cases)
        {
            Log::Comment(test.name);
            auto [settings, conn] = _createSettingsAndConnection();
            settings->HistorySize(1000);
            auto core = createCore(*settings, *conn);
            _standardInit(core);
            conn->WriteInput(winrt_wstring_to_array_view(test.before));
            core->PersistToPath(path.native(), false);
            const auto screen = core->SerializeScreen();

            auto [newSettings, newConn] = _createSettingsAndConnection();
            newSettings->HistorySize(1000);
            auto newCore = createCore(*newSettings, *newConn);
            _standardInit(newCore);
            newCore->RestoreFromPath(path.c_str(), false, true);
            newConn->WriteInput(winrt_wstring_to_array_view(screen));

            const auto compare = [&]() {
                VERIFY_ARE_EQUAL(std::wstring{ core->ReadEntireBuffer() }, std::wstring{ newCore->ReadEntireBuffer() });
                VERIFY_ARE_EQUAL(core->_terminal->GetViewport().Top(), newCore->_terminal->GetViewport().Top());
                VERIFY_ARE_EQUAL(core->_terminal->GetTextBuffer().GetCursor().GetPosition(), newCore->_terminal->GetTextBuffer().GetCursor().GetPosition());
                // This has everything else.
                VERIFY_ARE_EQUAL(core->SerializeScreen(), newCore->SerializeScreen());
            };

            // The first one gave away the sequence that wasn't complete.
            const auto unfinished = newCore->_terminal->GetStateMachine().TakeUnfinishedSequence();
            compare();

            Log::Comment(L"...and after more output");
            for (const auto& c : { conn, newConn })
            {
                c->WriteInput(winrt_wstring_to_array_view(unfinished + test.after));
            }
            compare();
        }
    }

    void ControlCoreTests::TestHistorySurvivesRestart()
    {
        const auto path = std::filesystem::temp_directory_path() / L"mullion-history-test.txt";
        const auto cleanup = wil::scope_exit([&]() noexcept {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        });
        const auto firstBytes = [&]() {
            std::array<char, 2> bytes{};
            std::ifstream{ path, std::ios::binary }.read(bytes.data(), bytes.size());
            return bytes;
        };
        const auto restored = [&]() {
            auto [settings, conn] = _createSettingsAndConnection();
            settings->HistorySize(100000);
            auto core = createCore(*settings, *conn);
            _standardInit(core);
            core->RestoreFromPath(path.c_str(), false);
            return std::wstring{ core->ReadEntireBuffer() };
        };

        auto [settings, conn] = _createSettingsAndConnection();
        settings->HistorySize(100000);
        auto core = createCore(*settings, *conn);
        _standardInit(core);

        Log::Comment(L"A short one is text that Windows Terminal can read, too");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[31mred\x1b[m \x6f22\x5b57 \xD83D\xDE00\r\n"));
        core->PersistToPath(path.native(), false);
        VERIFY_IS_TRUE(firstBytes() == (std::array{ '\xff', '\xfe' }));
        VERIFY_ARE_EQUAL(std::wstring{ core->ReadEntireBuffer() }, restored());

        Log::Comment(L"A long one is compressed, and comes back whole");
        std::wstring text;
        for (auto i = 0; i < 40000; ++i)
        {
            fmt::format_to(std::back_inserter(text), FMT_COMPILE(L"\x1b[3{}mline {}\x1b[m \x6f22 \xD83D\xDE00\r\n"), i % 8, i);
        }
        conn->WriteInput(winrt_wstring_to_array_view(text));
        core->PersistToPath(path.native(), false);
        VERIFY_IS_TRUE(firstBytes() == (std::array{ '\x1f', '\x8b' }));
        const std::wstring all{ core->ReadEntireBuffer() };
        const auto again = restored();
        VERIFY_IS_TRUE(all == again);
        VERIFY_ARE_NOT_EQUAL(std::wstring::npos, again.find(L"line 0 "));
        VERIFY_ARE_NOT_EQUAL(std::wstring::npos, again.find(L"line 39999 "));

        Log::Comment(L"Without new text there is nothing to write");
        std::filesystem::resize_file(path, 2);
        core->PersistToPath(path.native(), false);
        VERIFY_ARE_EQUAL(uintmax_t{ 2 }, std::filesystem::file_size(path));
        conn->WriteInput(winrt_wstring_to_array_view(L"more\r\n"));
        core->PersistToPath(path.native(), false);
        VERIFY_IS_GREATER_THAN(std::filesystem::file_size(path), uintmax_t{ 2 });
        VERIFY_IS_FALSE(std::filesystem::exists(path.native() + L".tmp"));

        Log::Comment(L"What was cleared is not kept in the file");
        conn->WriteInput(winrt_wstring_to_array_view(L"\x1b[3J"));
        core->PersistToPath(path.native(), false);
        VERIFY_ARE_EQUAL(std::wstring::npos, restored().find(L"line 0 "));
    }

    void ControlCoreTests::TestCommandFinishWording()
    {
        using namespace ::TerminalApp::CommandFinish;
        VERIFY_ARE_EQUAL(std::wstring{ L"0s" }, FormatDuration(std::chrono::seconds{ 0 }));
        VERIFY_ARE_EQUAL(std::wstring{ L"59s" }, FormatDuration(std::chrono::seconds{ 59 }));
        VERIFY_ARE_EQUAL(std::wstring{ L"2m 14s" }, FormatDuration(std::chrono::seconds{ 134 }));
        VERIFY_ARE_EQUAL(std::wstring{ L"3h 5m" }, FormatDuration(std::chrono::seconds{ 3 * 3600 + 5 * 60 + 9 }));

        VERIFY_ARE_EQUAL(std::wstring{ L"npm run build" }, Shorten(L"  npm   run\r\n build   "));
        VERIFY_ARE_EQUAL(std::wstring{}, Shorten(L"   "));
        VERIFY_ARE_EQUAL(std::wstring{ L"abc\x2026" }, Shorten(L"abcdef", 3));
        Log::Comment(L"The cut never leaves half an emoji");
        VERIFY_ARE_EQUAL(std::wstring{ L"ab\x2026" }, Shorten(L"ab\xD83D\xDE00zz", 3));
    }

    void ControlCoreTests::TestScrollPositionChangedIsThrottled()
    {
        std::atomic<int> callbacks{ 0 };
        std::atomic<bool> raisedOffDispatcher{ false };
        std::atomic<int> lastViewTop{ -1 };
        std::atomic<int> lastBufferSize{ -1 };

        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        core->ScrollPositionChanged = [&, dispatcher = core->_dispatcher](const Control::implementation::CoreScrollPositionUpdate& args) {
            ++callbacks;
            if (!dispatcher.HasThreadAccess())
            {
                raisedOffDispatcher = true;
            }
            lastViewTop = args.viewportTop;
            lastBufferSize = args.bufferHeight;
            til::atomic_notify_one(lastBufferSize);
        };

        // _inUnitTests disables throttling. This test, puzzlingly, wants to test throttling.
        core->_inUnitTests = false;
        auto restore = wil::scope_exit([&]() {
            // Prevent ~ControlCore from throwing since we're driving it from a background thread.
            core->_inUnitTests = true;
        });

        Log::Comment(L"Print 100 lines in a single write. The last 81 line feeds scroll the viewport.");
        std::wstring output;
        for (auto i = 0; i < 100; ++i)
        {
            output.append(L"Foo\r\n");
        }
        conn->WriteInput(winrt_wstring_to_array_view(output));

        const auto expectedViewTop = core->ScrollOffset();
        const auto expectedBufferSize = core->BufferHeight();
        VERIFY_ARE_EQUAL(81, expectedViewTop);
        VERIFY_ARE_EQUAL(101, expectedBufferSize);

        Log::Comment(L"Wait for the throttled update with the final position");
        int lastReadBufferSize;
        while ((lastReadBufferSize = lastBufferSize.load()) != expectedBufferSize)
        {
            VERIFY_IS_TRUE(til::atomic_wait(lastBufferSize, lastReadBufferSize, 5000));
        }

        VERIFY_ARE_EQUAL(expectedBufferSize, lastBufferSize.load());
        VERIFY_ARE_EQUAL(expectedViewTop, lastViewTop.load());
        VERIFY_IS_FALSE(raisedOffDispatcher.load(), L"ScrollPositionChanged must be raised on the core's dispatcher");

        Log::Comment(NoThrowString().Format(L"81 scroll notifications resulted in %d ScrollPositionChanged events", callbacks.load()));
        VERIFY_IS_GREATER_THAN_OR_EQUAL(callbacks.load(), 1);
        VERIFY_IS_LESS_THAN(callbacks.load(), 81);
    }

    void ControlCoreTests::TestScrollToMarkRaisesVisibleViewport()
    {
        // Declared before the core, so that they outlive it.
        auto events = 0;
        auto lastViewTop = -1.;
        auto lastViewHeight = -1.;
        auto lastBufferSize = -1.;

        auto [settings, conn] = _createSettingsAndConnection();
        auto core = createCore(*settings, *conn);
        VERIFY_IS_NOT_NULL(core);
        _standardInit(core);

        Log::Comment(L"Print 100 lines, with prompt marks on rows 10 and 95");
        for (auto i = 0; i < 100; ++i)
        {
            if (i == 10 || i == 95)
            {
                conn->WriteInput(winrt_wstring_to_array_view(L"\x1b]133;A\x7"));
            }
            conn->WriteInput(winrt_wstring_to_array_view(L"Foo\r\n"));
        }
        VERIFY_ARE_EQUAL(81, core->ScrollOffset());
        VERIFY_ARE_EQUAL(101, core->BufferHeight());

        core->ScrollPositionChanged = [&, dispatcher = core->_dispatcher](const Control::implementation::CoreScrollPositionUpdate& args) {
            ++events;
            lastViewTop = args.viewportTop;
            lastViewHeight = args.viewportHeight;
            lastBufferSize = args.bufferHeight;
        };

        // Expect one ScrollPositionChanged per call, for the (possibly clamped) viewport it scrolled to.
        const auto scrollToMark = [&](const Control::ScrollToMarkDirection direction, const int expectedTop) {
            events = 0;
            core->ScrollToMark(direction);
            VERIFY_ARE_EQUAL(expectedTop, core->ScrollOffset());
            VERIFY_ARE_EQUAL(1, events);
            VERIFY_ARE_EQUAL(expectedTop, lastViewTop);
            VERIFY_ARE_EQUAL(20, lastViewHeight);
            VERIFY_ARE_EQUAL(101, lastBufferSize);
        };

        Log::Comment(L"Previous: from the bottom (row 81) to the mark on row 10");
        scrollToMark(Control::ScrollToMarkDirection::Previous, 10);
        Log::Comment(L"Previous: there's no mark above row 10, so scroll to the top");
        scrollToMark(Control::ScrollToMarkDirection::Previous, 0);
        Log::Comment(L"Next: back to the mark on row 10");
        scrollToMark(Control::ScrollToMarkDirection::Next, 10);
        Log::Comment(L"Next: the mark on row 95 is on the last page, so the viewport stops at row 81");
        scrollToMark(Control::ScrollToMarkDirection::Next, 81);
    }
}
