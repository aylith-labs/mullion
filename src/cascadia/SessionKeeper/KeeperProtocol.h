// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// What Mullion and its keeper say to each other. The keeper is a small program that holds on
// to sessions while no window shows them: their handles, so that they keep running, and what
// they print. It has copies of the handles of every other session as well, for the case that
// Mullion crashes. It can be older than the Mullion that talks to it, so nothing here may change
// without a new Version.

#pragma once

#include <string>
#include <vector>

#include <sddl.h>
#include <wil/resource.h>
#include <wil/result.h>
#include <wil/token_helpers.h>

namespace Mullion::Keeper
{
    constexpr uint32_t Version = 1;
    constexpr const wchar_t* ProgramName = L"mullion-keeper.exe";

    enum class Op : uint32_t
    {
        Ok,
        Failed,
        Put, // Hold on to this session. Text and data are what Take gives back.
        Take, // Give it back, with everything it printed since. If "count" is 1, this is a Hold
              // as well, and so there is no moment in which nobody has it.
        List, // The answer has one message for every session. "count" says how many.
        End, // Close it, like closing its tab would.
        Hold, // Like Put, but only from the moment on that the sender crashes. Until then it may
              // End it, which drops the handles, or Put it. "running" is 1 if it has no limit
              // then, see KeeperRules.h. For both, "count" is 1 if the console host can print its
              // screen again.
        Watch, // Start the sender again if it crashes. The text has the file with its RunRecord,
               // a line break, and what to start.
        Claim, // There's a pane for it, but nobody has looked at it yet. The keeper goes on with
               // it until Take, and ends it together with the sender like those it holds.
        Release, // ...and now there is none anymore, but it may go on.
    };

    // "count" in the answers to Take, List and Claim.
    namespace Flags
    {
        inline constexpr uint32_t Claimed{ 1 };
        inline constexpr uint32_t Stays{ 2 };
        inline constexpr uint32_t Held{ 4 };
    }

    // A keeper that doesn't know Hold answers Failed, but never closes the handles it was given.
    // So there is another one for those that do, and the older one is only asked for what it has.
    enum class Generation
    {
        First,
        WithHold,
    };

    // Values of handles, in the process of whoever receives them.
    struct Handles
    {
        uint64_t pipe; // For input and output. Overlapped.
        uint64_t signal; // For the size and so on, see winconpty.cpp.
        uint64_t host; // The process of the console...
        uint64_t client; // ...and the one of the shell.
    };

    // It's followed by the text and the data.
    struct Message
    {
        uint32_t version = Version;
        Op op = Op::Failed;
        GUID session{};
        Handles handles{};
        int64_t since = 0; // Unix seconds
        uint32_t running = 0;
        uint32_t count = 0;
        uint32_t textLength = 0; // in characters
        uint32_t dataLength = 0; // in bytes
    };
    static_assert(sizeof(Message) == 80);

    constexpr uint32_t MaxText = 64 * 1024;
    constexpr uint32_t MaxData = 64 * 1024 * 1024;

    // The pipe is overlapped on both sides, so that neither waits forever for the other.
    class Channel
    {
    public:
        explicit Channel(const HANDLE pipe) :
            _pipe{ pipe } {}

        void Send(Message message, const std::wstring_view text = {}, const std::string_view data = {})
        {
            message.textLength = gsl::narrow<uint32_t>(text.size());
            message.dataLength = gsl::narrow<uint32_t>(data.size());
            _transfer(true, &message, sizeof(message));
            _transfer(true, const_cast<wchar_t*>(text.data()), text.size() * sizeof(wchar_t));
            _transfer(true, const_cast<char*>(data.data()), data.size());
        }

        Message Receive(std::wstring& text, std::string& data)
        {
            Message message;
            _transfer(false, &message, sizeof(message));
            THROW_HR_IF(HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH), message.version != Version);
            THROW_HR_IF(E_INVALIDARG, message.textLength > MaxText || message.dataLength > MaxData);
            text.resize(message.textLength);
            data.resize(message.dataLength);
            _transfer(false, text.data(), text.size() * sizeof(wchar_t));
            _transfer(false, data.data(), data.size());
            return message;
        }

    private:
        void _transfer(const bool write, void* const buffer, const size_t size)
        {
            auto position = static_cast<std::byte*>(buffer);
            for (auto left = size; left != 0;)
            {
                OVERLAPPED overlapped{ .hEvent = _event.get() };
                const auto chunk = static_cast<DWORD>(std::min<size_t>(left, 1024 * 1024));
                const auto done = write ? WriteFile(_pipe, position, chunk, nullptr, &overlapped) : ReadFile(_pipe, position, chunk, nullptr, &overlapped);
                THROW_LAST_ERROR_IF(!done && GetLastError() != ERROR_IO_PENDING);
                if (WaitForSingleObject(overlapped.hEvent, 10'000) != WAIT_OBJECT_0)
                {
                    CancelIoEx(_pipe, &overlapped);
                }
                DWORD transferred = 0;
                THROW_IF_WIN32_BOOL_FALSE(GetOverlappedResult(_pipe, &overlapped, &transferred, TRUE));
                THROW_HR_IF(HRESULT_FROM_WIN32(ERROR_BROKEN_PIPE), transferred == 0);
                position += transferred;
                left -= transferred;
            }
        }

        HANDLE _pipe;
        wil::unique_event _event{ wil::EventOptions::ManualReset };
    };

    inline DWORD IntegrityOf(const HANDLE token)
    {
        const auto label = wil::get_token_information<TOKEN_MANDATORY_LABEL>(token);
        return *GetSidSubAuthority(label->Label.Sid, *GetSidSubAuthorityCount(label->Label.Sid) - 1);
    }

    // Whoever gets the handles of a session can type into it. So the other side has to be the
    // same user, and must not have fewer rights than we do.
    inline bool IsTrusted(const DWORD processId)
    {
        const wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId) };
        wil::unique_handle theirs;
        if (!process || !OpenProcessToken(process.get(), TOKEN_QUERY, &theirs))
        {
            return false;
        }
        const auto ours = wil::open_current_access_token(TOKEN_QUERY);
        const auto theirUser = wil::get_token_information<TOKEN_USER>(theirs.get());
        const auto ourUser = wil::get_token_information<TOKEN_USER>(ours.get());
        return EqualSid(theirUser->User.Sid, ourUser->User.Sid) && IntegrityOf(theirs.get()) >= IntegrityOf(ours.get());
    }

    // One keeper for each user, level of rights, and copy of Mullion.
    inline std::wstring PipeName(const std::wstring_view instance, const Generation generation = Generation::WithHold)
    {
        const auto token = wil::open_current_access_token(TOKEN_QUERY);
        const auto user = wil::get_token_information<TOKEN_USER>(token.get());
        wil::unique_hlocal_string sid;
        THROW_IF_WIN32_BOOL_FALSE(ConvertSidToStringSidW(user->User.Sid, &sid));
        std::wstring name{ generation == Generation::First ? L"\\\\.\\pipe\\mullion-keeper-" : L"\\\\.\\pipe\\mullion-keeper-2-" };
        name.append(sid.get()).append(L"-").append(std::to_wstring(IntegrityOf(token.get()))).append(L"-").append(instance);
        return name;
    }
}
