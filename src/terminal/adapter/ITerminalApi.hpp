/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- ITerminalApi.hpp

Abstract:
- This serves as an abstraction layer for the dispatch class to connect to conhost/terminal API functions.

Author(s):
- Michael Niksa (MiNiksa) 30-July-2015
--*/

#pragma once

#include "../parser/stateMachine.hpp"
#include "../../types/inc/IInputEvent.hpp"
#include "../../buffer/out/LineRendition.hpp"
#include "../../buffer/out/textBuffer.hpp"
#include "../../renderer/inc/RenderSettings.hpp"
#include "ProgramStatus.hpp"

#include <deque>
#include <memory>
#include <optional>
#include <span>

struct GraphicsImage;

namespace Microsoft::Console::VirtualTerminal
{
    class ITerminalApi
    {
        using RenderSettings = Microsoft::Console::Render::RenderSettings;

    public:
        virtual ~ITerminalApi() = default;
        ITerminalApi() = default;
        ITerminalApi(const ITerminalApi&) = delete;
        ITerminalApi(ITerminalApi&&) = delete;
        ITerminalApi& operator=(const ITerminalApi&) = delete;
        ITerminalApi& operator=(ITerminalApi&&) = delete;

        virtual void UnknownSequence() noexcept = 0;
        virtual void ReturnResponse(const std::wstring_view response) = 0;

        struct BufferState
        {
            TextBuffer& buffer;
            til::rect viewport;
            bool isMainBuffer;
        };

        virtual bool IsConPTY() const noexcept = 0;
        virtual StateMachine& GetStateMachine() = 0;
        virtual BufferState GetBufferAndViewport() = 0;
        virtual void SetViewportPosition(const til::point position) = 0;

        // The size of a character cell in pixels. Never empty.
        virtual til::size GetCellSize() const noexcept = 0;

        virtual bool IsVtInputEnabled() const = 0;

        enum class Mode : size_t
        {
            AutoWrap,
            LineFeed,
            BracketedPaste
        };

        virtual void SetSystemMode(const Mode mode, const bool enabled) = 0;
        virtual bool GetSystemMode(const Mode mode) const = 0;

        virtual void ReturnAnswerback() = 0;
        virtual void WarningBell() = 0;
        virtual void SetWindowTitle(const std::wstring_view title) = 0;
        virtual void UseAlternateScreenBuffer(const TextAttribute& attrs) = 0;
        virtual void UseMainScreenBuffer() = 0;

        virtual std::pair<CursorType, bool> GetUserDefaultCursorStyle() const = 0;

        virtual void ShowWindow(bool showOrHide) = 0;

        virtual void SetCodePage(const unsigned int codepage) = 0;
        virtual void ResetCodePage() = 0;
        virtual unsigned int GetOutputCodePage() const = 0;
        virtual unsigned int GetInputCodePage() const = 0;

        virtual void CopyToClipboard(const wil::zwstring_view content) = 0;
        virtual void SetTaskbarProgress(const DispatchTypes::TaskbarState state, const size_t progress) = 0;
        virtual void SetWorkingDirectory(const std::wstring_view uri) = 0;
        // The machine an OSC 7 directory is on when that is not this one, or empty.
        virtual void SetWorkingDirectoryHost(const std::wstring_view host) = 0;
        virtual void PlayMidiNote(const int noteNumber, const int velocity, const std::chrono::microseconds duration) = 0;

        virtual bool ResizeWindow(const til::CoordType width, const til::CoordType height) = 0;

        virtual void NotifyBufferRotation(const int delta) = 0;
        virtual void NotifyShellIntegrationMark() = 0;
        // Which part of a command starts here. None is the end of the command,
        // the only one that can carry an exit code.
        virtual void NotifyCommandBoundary(const MarkKind kind, const std::optional<unsigned int> exitCode) = 0;

        // Only called with OptionalFeature::ProgramStatus on, except to clear.
        virtual void ReportProgramStatus(const ProgramStatus::Report& report) = 0;

        // Live pages and files over the output. The message is what follows "OSC 6473 ;".
        virtual void ReceivePlacement(const std::wstring_view message) = 0;
        // Called before this much of the display is erased. Nothing stands for a full reset.
        virtual void ErasePlacements(const std::optional<DispatchTypes::EraseType> type) = 0;

        virtual void InvokeCompletions(std::wstring_view menuJson, unsigned int replaceLength) = 0;

        virtual void SearchMissingCommand(const std::wstring_view command) = 0;

        virtual void ShowNotification(const std::wstring_view title, const std::wstring_view body) = 0;

        virtual std::function<bool(wchar_t)> EnterTmuxControl() = 0;

        // Reads a picture file that a program sent in some other process, where a
        // mistake in the decoder does no harm. Says whether it could be read, or
        // nothing if there is no such place. The lock may be let go meanwhile.
        virtual std::optional<bool> ReadPicture(const std::span<const uint8_t> /*data*/, const bool /*onlyPng*/, GraphicsImage& /*image*/) { return std::nullopt; }
    };
}
