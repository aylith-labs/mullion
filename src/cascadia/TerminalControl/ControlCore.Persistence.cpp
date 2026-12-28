// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Saves the text of a pane, so that it can come back after a restart.

#include "pch.h"
#include "ControlCore.h"
#include "HistoryFile.h"

#include <filesystem>
#include <sddl.h>

using namespace ::Microsoft::Terminal;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // About how much text is taken from the terminal at once, while it is locked. That takes a
    // millisecond or two, and so neither output nor typing has to wait for a long history.
    static constexpr size_t pieceLength = 256 * 1024;
    // Files up to this length can also be read by Windows Terminal and older versions of Mullion.
    static constexpr til::CoordType maxPlainRows = SHRT_MAX;

    static wil::unique_hfile createFile(const std::filesystem::path& path, const bool elevated)
    {
        // If the app is running elevated, we create files with a mandatory
        // integrity label (ML) of "High" (HI) for reading and writing (NR, NW).
        wil::unique_hlocal_security_descriptor sd;
        SECURITY_ATTRIBUTES sa{ .nLength = sizeof(SECURITY_ATTRIBUTES) };
        if (elevated)
        {
            unsigned long cb;
            THROW_IF_WIN32_BOOL_FALSE(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"S:(ML;;NRNW;;;HI)", SDDL_REVISION_1, wil::out_param_ptr<PSECURITY_DESCRIPTOR*>(sd), &cb));
            sa.lpSecurityDescriptor = sd.get();
        }

        wil::unique_hfile file{ CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) };
        THROW_LAST_ERROR_IF(!file);
        return file;
    }

    // The time of the file is when the text was last known to be like this. See RestoreFromPath.
    static bool setFileTimeToNow(const std::filesystem::path& path) noexcept
    {
        const wil::unique_hfile file{ CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        return file && SetFileTime(file.get(), nullptr, nullptr, &now);
    }

    // Method Description:
    // - Writes the text of the main buffer to a file, all of it. The terminal is only locked
    //   for a moment at a time. Until the file is complete, the one from before stays.
    // Arguments:
    // - path: The file.
    // - elevated: Whether only elevated programs may read it.
    void ControlCore::PersistToPath(const std::wstring& path, const bool elevated)
    {
        const std::lock_guard persistLock{ _persistMutex };

        uint64_t mutationId = 0;
        {
            const auto lock = _terminal->LockForReading();
            mutationId = _terminal->MainBufferMutationId();
        }
        if (_persistedMutationId == mutationId && setFileTimeToNow(path))
        {
            return;
        }

        const std::filesystem::path temporary{ path + L".tmp" };
        auto removeTemporary = wil::scope_exit([&]() noexcept { DeleteFileW(temporary.c_str()); });

        for (auto attempt = 0;; ++attempt)
        {
            // Somebody who keeps resizing the window could make this start again forever.
            std::unique_lock<til::recursive_ticket_lock> lockAll;
            if (attempt == 3)
            {
                lockAll = _terminal->LockForReading();
            }

            til::CoordType rows = 0;
            {
                const auto lock = _terminal->LockForReading();
                mutationId = _terminal->MainBufferMutationId();
                rows = _terminal->MainBufferUsedRows();
            }

            const auto file = createFile(temporary, elevated);
            HistoryFile::Writer writer{ file.get(), rows > maxPlainRows };
            ::Microsoft::Terminal::Core::Terminal::SerializationProgress progress;
            auto result = ::Microsoft::Terminal::Core::Terminal::SerializationResult::More;
            std::wstring text;

            while (result == ::Microsoft::Terminal::Core::Terminal::SerializationResult::More)
            {
                text.clear();
                {
                    const auto lock = _terminal->LockForReading();
                    result = _terminal->SerializeMainBuffer(progress, pieceLength, text);
                }
                writer.Write(text);
            }

            if (result == ::Microsoft::Terminal::Core::Terminal::SerializationResult::Done)
            {
                writer.Finish();
                break;
            }
        }

        THROW_IF_WIN32_BOOL_FALSE(MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING));
        removeTemporary.release();
        // From before the first piece: if there was new text since, the next save has it.
        _persistedMutationId = mutationId;
    }

    // Method Description:
    // - For a program that keeps running without a window. See Terminal::SerializeScreen.
    std::wstring ControlCore::SerializeScreen() const
    {
        const auto lock = _terminal->LockForWriting();
        return _terminal->SerializeScreen();
    }
}
