// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include <til.h>
#include <til/hash.h>
#include <wil/resource.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace Microsoft::Console::Render::Atlas
{
    // A shader is in the settings. So one that ends the program, in librashader or in the
    // graphics driver, does it again at every start. To end that, there is a file for each
    // shader that is being tried. It goes away once the shader has drawn for some seconds, and
    // when the pane closes. One that is still there when nobody has it open was left by a
    // program that ended in between, and its shader is left out from then on, until somebody
    // wants it back (TryAgain), the shader's file changes, or there is another build.
    //
    // Without a folder nothing is written, and nothing is left out.
    class ShaderTrials
    {
    public:
        // All panes that try the same shader share one.
        class Note
        {
        public:
            Note(ShaderTrials& trials, wil::unique_hfile file, std::string text) noexcept :
                _trials{ trials }, _file{ std::move(file) }, _text{ std::move(text) }
            {
            }
            ~Note()
            {
                _forget();
            }
            Note(const Note&) = delete;
            Note& operator=(const Note&) = delete;

            // It works. There are no more notes about it while the program runs.
            void Passed()
            {
                const std::lock_guard lock{ _trials._mutex };
                _trials._passed.insert(_text);
                _forget();
            }

        private:
            friend class ShaderTrials;

            void _forget() noexcept
            {
                if (_file)
                {
                    FILE_DISPOSITION_INFO info{ TRUE };
                    SetFileInformationByHandle(_file.get(), FileDispositionInfo, &info, sizeof(info));
                    _file.reset();
                }
            }

            ShaderTrials& _trials;
            wil::unique_hfile _file;
            std::string _text;
        };

        // An empty one is for a program that is about to end as it should.
        void Folder(std::wstring folder)
        {
            const std::lock_guard lock{ _mutex };
            _folder = std::move(folder);
            if (_folder.empty())
            {
                for (const auto& [path, known] : _notes)
                {
                    if (const auto note = known.lock())
                    {
                        note->_forget();
                    }
                }
            }
        }

        // The note is there for as long as somebody has it. There is none if it isn't needed or
        // can't be written. If this shader is to be left out, "leaveOut" is true.
        std::shared_ptr<Note> Begin(const std::wstring& path, bool& leaveOut)
        {
            leaveOut = false;

            const std::lock_guard lock{ _mutex };
            if (_folder.empty())
            {
                return nullptr;
            }
            auto text = _describe(path);
            if (text.empty() || _passed.contains(text))
            {
                return nullptr;
            }
            auto& known = _notes[path];
            if (auto note = known.lock())
            {
                return note;
            }

            const auto name = _noteOf(path);
            CreateDirectoryW(_folder.c_str(), nullptr);
            // If another process is trying it right now, then this can't open it.
            wil::unique_hfile file{ CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) };
            const auto existed = GetLastError() == ERROR_ALREADY_EXISTS;
            if (!file)
            {
                return nullptr;
            }
            if (existed && _read(file.get()) == text)
            {
                leaveOut = true;
                return nullptr;
            }

            DWORD written = 0;
            SetFilePointer(file.get(), 0, nullptr, FILE_BEGIN);
            WriteFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            SetEndOfFile(file.get());
            auto note = std::make_shared<Note>(*this, std::move(file), std::move(text));
            known = note;
            return note;
        }

        void TryAgain(const std::wstring& path)
        {
            const std::lock_guard lock{ _mutex };
            if (!_folder.empty() && !path.empty())
            {
                // Not possible while it is being tried, and then there is no need.
                DeleteFileW(_noteOf(path).c_str());
            }
        }

    private:
        std::wstring _noteOf(const std::wstring& path) const
        {
            return _folder + L"\\" + std::to_wstring(til::hash(path.data(), path.size() * sizeof(wchar_t))) + L".txt";
        }

        // What it is that was tried: this file as it is now, with this build.
        static std::string _describe(const std::wstring& path)
        {
            WIN32_FILE_ATTRIBUTE_DATA data{};
            if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
            {
                return {};
            }
            const auto base = reinterpret_cast<const char*>(&__ImageBase);
            const auto build = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + __ImageBase.e_lfanew)->FileHeader.TimeDateStamp;
            const auto number = [](const DWORD high, const DWORD low) { return std::to_string(uint64_t{ high } << 32 | low); };
            return til::u16u8(path) + "\n" +
                   number(data.ftLastWriteTime.dwHighDateTime, data.ftLastWriteTime.dwLowDateTime) + "\n" +
                   number(data.nFileSizeHigh, data.nFileSizeLow) + "\n" +
                   std::to_string(build) + "\n";
        }

        static std::string _read(const HANDLE file)
        {
            std::string text(128 * 1024, '\0');
            DWORD read = 0;
            if (!ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr))
            {
                read = 0;
            }
            text.resize(read);
            return text;
        }

        std::mutex _mutex;
        std::wstring _folder;
        std::unordered_map<std::wstring, std::weak_ptr<Note>> _notes;
        std::unordered_set<std::string> _passed;
    };

    inline ShaderTrials shaderTrials;
}
