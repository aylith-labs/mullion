// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Reads what a stranger may have made, for Mullion. See ReaderProtocol.h for how, and
// doc/process-isolation.md for why.
//
// It is meant to fail alone: whatever goes wrong in here ends this program, and Mullion
// says that it can't show the item.

#include <windows.h>

#include <wil/resource.h>
#include <winrt/base.h>

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

#include "Items.h"

using namespace Mullion::Reader;

namespace
{
    bool transfer(const HANDLE pipe, const bool write, void* data, size_t size) noexcept
    {
        auto at = static_cast<std::byte*>(data);
        while (size)
        {
            DWORD done = 0;
            const auto part = static_cast<DWORD>(std::min<size_t>(size, 0x10000));
            if (!(write ? WriteFile(pipe, at, part, &done, nullptr) : ReadFile(pipe, at, part, &done, nullptr)) || !done)
            {
                return false;
            }
            at += done;
            size -= done;
        }
        return true;
    }

    // The item, in memory. A file is read rather than mapped: it may be on a network drive
    // that goes away, or get shorter.
    class Item
    {
    public:
        explicit Item(const Request& request)
        {
            _handle.reset(reinterpret_cast<HANDLE>(static_cast<uintptr_t>(request.input)));
            if (!_handle || !request.inputSize)
            {
                return;
            }
            winrt::check_hresult(request.inputSize <= MaxInput ? S_OK : E_BOUNDS);
            const auto size = static_cast<size_t>(request.inputSize);
            if (request.flags & Flags::InputIsFile)
            {
                _bytes.resize(size);
                // The handle may have been read from before.
                winrt::check_bool(SetFilePointerEx(_handle.get(), {}, nullptr, FILE_BEGIN));
                winrt::check_bool(transfer(_handle.get(), false, _bytes.data(), size));
                input = _bytes;
            }
            else
            {
                _view.reset(static_cast<std::byte*>(MapViewOfFile(_handle.get(), FILE_MAP_READ, 0, 0, size)));
                winrt::check_bool(static_cast<bool>(_view));
                input = { _view.get(), size };
            }
        }

        Input input;

    private:
        wil::unique_handle _handle;
        std::vector<std::byte> _bytes;
        wil::unique_mapview_ptr<std::byte> _view;
    };

#pragma region Going wrong on purpose

    // The tests need an item that no decoder can take. With MULLION_READER_TEST set, one
    // that has these words in it is such an item, and everything else is read as usual.
    void hang()
    {
        for (;;)
        {
            Sleep(INFINITE);
        }
    }

    bool s_nonsense = false;
    bool s_late = false;

    void misbehave(const Input input, const std::wstring& text)
    {
        static const auto test = GetEnvironmentVariableW(L"MULLION_READER_TEST", nullptr, 0) != 0;
        s_nonsense = false;
        s_late = false;
        s_slow = false;
        if (!test)
        {
            return;
        }
        // With something behind it that a file name can have as well.
        static constexpr std::string_view mark{ "mullion-reader" };
        std::string narrow;
        for (const auto c : text)
        {
            narrow.push_back(c < 0x80 ? static_cast<char>(c) : '?');
        }
        const auto find = [&](const std::string_view where) -> std::string {
            const auto at = where.find(mark);
            return at == where.npos ? std::string{} : std::string{ where.substr(std::min(at + mark.size() + 1, where.size()), 9) };
        };
        auto what = find({ reinterpret_cast<const char*>(input.data()), input.size() });
        if (what.empty())
        {
            what = find(narrow);
        }
        if (what.starts_with("crash"))
        {
            *reinterpret_cast<volatile int*>(8) = 1;
        }
        else if (what.starts_with("failfast"))
        {
            __fastfail(FAST_FAIL_FATAL_APP_EXIT);
        }
        else if (what.starts_with("hang"))
        {
            hang();
        }
        else if (what.starts_with("memory"))
        {
            for (;;)
            {
                // Not freed: this is the test.
                const auto block = static_cast<char*>(VirtualAlloc(nullptr, 64 * 1024 * 1024, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
                if (!block)
                {
                    throw std::bad_alloc{};
                }
                memset(block, 1, 64 * 1024 * 1024);
            }
        }
        else if (what.starts_with("nonsense"))
        {
            s_nonsense = true;
        }
        else if (what.starts_with("late"))
        {
            s_late = true;
        }
        else if (what.starts_with("slow"))
        {
            s_slow = true;
        }
    }

#pragma endregion

    Result read(const Request& request, const std::wstring& text, const Input input)
    {
        switch (request.op)
        {
        case Op::Ping:
            return {};
        case Op::Picture:
            return ReadPicture(request, input);
        case Op::PdfPage:
            return ReadPdfPage(request, input);
        case Op::Office:
            return ReadOffice(text, input);
        case Op::PageHead:
            return ReadPageHead(text, input);
        case Op::Glsl:
            return TranslateGlsl(input);
        case Op::Hlsl:
            return CompileHlsl(text, input);
        default:
            return { .reply{ .status = Status::Unreadable } };
        }
    }

    Result unreadable(const std::wstring_view message)
    {
        Result result{ .reply{ .status = Status::Unreadable } };
        const auto length = std::min(message.size(), std::size(result.reply.message));
        std::copy_n(message.data(), length, &result.reply.message[0]);
        result.reply.messageLength = static_cast<uint32_t>(length);
        return result;
    }

    // Reads one item. Returns false when Mullion is gone.
    bool serve(const HANDLE pipe)
    {
        Request request;
        if (!transfer(pipe, false, &request, sizeof(request)) || request.magic != Magic || request.textLength > MaxText)
        {
            return false;
        }
        std::wstring text(request.textLength, L'\0');
        if (!transfer(pipe, false, text.data(), text.size() * sizeof(wchar_t)))
        {
            return false;
        }

        // Before the result, which may still read from it.
        std::optional<Item> item;
        Result result;
        try
        {
            item.emplace(request);
            misbehave(item->input, text);
            result = read(request, text, item->input);
        }
        catch (const winrt::hresult_error& e)
        {
            result = unreadable(e.message());
        }
        catch (const std::bad_alloc&)
        {
            result = { .reply{ .status = Status::TooLarge } };
        }
        catch (...)
        {
            result = unreadable({});
        }

        if (s_nonsense)
        {
            // No size that fits the picture, or none that anything has.
            result.reply.width = 0x7fffffff;
            result.reply.bytes = GivesPixels(request.op) ? 16 : MaxResult + 1;
        }
        if (!transfer(pipe, true, &result.reply, sizeof(result.reply)))
        {
            return false;
        }
        if (!result.reply.bytes)
        {
            return true;
        }

        Delivery delivery;
        if (!transfer(pipe, false, &delivery, sizeof(delivery)) || delivery.magic != Magic)
        {
            return false;
        }
        if (s_late)
        {
            *reinterpret_cast<volatile int*>(16) = 1;
        }
        Done done;
        const wil::unique_handle section{ reinterpret_cast<HANDLE>(static_cast<uintptr_t>(delivery.section)) };
        if (section)
        {
            const auto size = static_cast<size_t>(result.reply.bytes);
            const wil::unique_mapview_ptr<std::byte> view{ static_cast<std::byte*>(MapViewOfFile(section.get(), FILE_MAP_WRITE, 0, 0, size)) };
            try
            {
                if (view)
                {
                    result.write({ view.get(), size });
                    done.written = 1;
                }
            }
            catch (...)
            {
                // Mullion hears that there is nothing.
            }
        }
        return transfer(pipe, true, &done, sizeof(done));
    }
}

Result Mullion::Reader::FromBytes(std::vector<std::byte> bytes)
{
    Result result;
    result.reply.bytes = bytes.size();
    result.write = [bytes = std::move(bytes)](const std::span<std::byte> to) {
        std::copy(bytes.begin(), bytes.end(), to.begin());
    };
    return result;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    // A crash in here is expected sooner or later, and no news: Mullion notes it.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);

    wil::unique_hfile pipe{ reinterpret_cast<HANDLE>(static_cast<uintptr_t>(wcstoull(commandLine, nullptr, 10))) };
    if (!pipe || GetFileType(pipe.get()) != FILE_TYPE_PIPE)
    {
        return 1;
    }
    // And for a reader that starts, but never says a word.
    wchar_t test[8]{};
    if (GetEnvironmentVariableW(L"MULLION_READER_TEST", &test[0], ARRAYSIZE(test)) && std::wstring_view{ &test[0] } == L"silent")
    {
        hang();
    }
    winrt::init_apartment();
    while (serve(pipe.get()))
    {
    }
    // Nothing is left to be saved, and what a decoder does at its end doesn't matter.
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
