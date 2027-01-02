// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <filesystem>
#include <fstream>

#include "../../renderer/atlas/ShaderTrials.h"

using Microsoft::Console::Render::Atlas::ShaderTrials;

namespace ControlUnitTests
{
    class ShaderTrialsTests
    {
        BEGIN_TEST_CLASS(ShaderTrialsTests)
            TEST_CLASS_PROPERTY(L"TestTimeout", L"0:0:30")
        END_TEST_CLASS()

        TEST_METHOD_SETUP(Setup)
        {
            _root = std::filesystem::temp_directory_path() / (L"ShaderTrialsTests." + std::to_wstring(GetCurrentProcessId()));
            std::filesystem::remove_all(_root);
            std::filesystem::create_directories(_root);
            _notes = _root / L"notes";
            _one = _shader(L"one.slangp", "1");
            _two = _shader(L"two.glsl", "2");
            return true;
        }
        TEST_METHOD_CLEANUP(Cleanup)
        {
            std::error_code ec;
            std::filesystem::remove_all(_root, ec);
            return true;
        }

        TEST_METHOD(OneThatEndsTheProgramIsLeftOut)
        {
            _endWhileTrying(_one);
            // At every start after that, not only at each second one.
            for (auto start = 0; start < 3; ++start)
            {
                ShaderTrials trials;
                trials.Folder(_notes.native());
                VERIFY_IS_TRUE(_isLeftOut(trials, _one));
                VERIFY_IS_TRUE(_isLeftOut(trials, _one), L"in another pane as well");
                VERIFY_IS_FALSE(_isLeftOut(trials, _two), L"but no other shader");
            }
        }

        TEST_METHOD(OneThatWorksIsForgotten)
        {
            ShaderTrials trials;
            trials.Folder(_notes.native());
            auto leaveOut = false;
            auto note = trials.Begin(_one, leaveOut);
            VERIFY_IS_NOT_NULL(note.get());
            VERIFY_ARE_EQUAL(size_t{ 1 }, _countNotes());
            note->Passed();
            VERIFY_ARE_EQUAL(size_t{ 0 }, _countNotes());
            note.reset();

            // And there are no more notes until the program ends.
            VERIFY_IS_NULL(trials.Begin(_one, leaveOut).get());
            VERIFY_IS_FALSE(leaveOut);
            VERIFY_ARE_EQUAL(size_t{ 0 }, _countNotes());
        }

        TEST_METHOD(ClosingThePaneIsNoCrash)
        {
            ShaderTrials trials;
            trials.Folder(_notes.native());
            auto leaveOut = false;
            auto first = trials.Begin(_one, leaveOut);
            auto second = trials.Begin(_one, leaveOut);
            VERIFY_IS_TRUE(first == second);
            first.reset();
            VERIFY_ARE_EQUAL(size_t{ 1 }, _countNotes(), L"another pane still tries it");
            second.reset();
            VERIFY_ARE_EQUAL(size_t{ 0 }, _countNotes());
            VERIFY_IS_NOT_NULL(trials.Begin(_one, leaveOut).get(), L"nobody knows yet whether it works");
        }

        TEST_METHOD(EndingAsItShouldIsNoCrash)
        {
            ShaderTrials trials;
            trials.Folder(_notes.native());
            auto leaveOut = false;
            const auto one = trials.Begin(_one, leaveOut);
            const auto two = trials.Begin(_two, leaveOut);
            VERIFY_ARE_EQUAL(size_t{ 2 }, _countNotes());
            trials.Folder({});
            VERIFY_ARE_EQUAL(size_t{ 0 }, _countNotes());
            VERIFY_IS_NULL(trials.Begin(_one, leaveOut).get());
            one->Passed();
        }

        TEST_METHOD(AnotherProcessThatTriesItIsNoCrash)
        {
            ShaderTrials here;
            ShaderTrials there;
            here.Folder(_notes.native());
            there.Folder(_notes.native());
            auto leaveOut = false;
            auto note = there.Begin(_one, leaveOut);
            VERIFY_IS_FALSE(_isLeftOut(here, _one));
            VERIFY_ARE_EQUAL(size_t{ 1 }, _countNotes());
            note.reset();
            VERIFY_IS_NOT_NULL(here.Begin(_one, leaveOut).get());
        }

        TEST_METHOD(AChangedFileIsTriedAgain)
        {
            _endWhileTrying(_one);
            _shader(L"one.slangp", "a better one");
            ShaderTrials trials;
            trials.Folder(_notes.native());
            auto leaveOut = false;
            const auto note = trials.Begin(_one, leaveOut);
            VERIFY_IS_FALSE(leaveOut);
            VERIFY_IS_NOT_NULL(note.get());
        }

        TEST_METHOD(SomebodyWantsItBack)
        {
            _endWhileTrying(_one);
            _endWhileTrying(_two);
            ShaderTrials trials;
            trials.Folder(_notes.native());
            VERIFY_IS_TRUE(_isLeftOut(trials, _one));
            trials.TryAgain({});
            trials.TryAgain(_one);
            VERIFY_IS_TRUE(_isLeftOut(trials, _two));
            auto leaveOut = false;
            const auto note = trials.Begin(_one, leaveOut);
            VERIFY_IS_NOT_NULL(note.get());
            VERIFY_IS_FALSE(leaveOut);

            // While it is being tried, its note stays.
            trials.TryAgain(_one);
            VERIFY_ARE_EQUAL(size_t{ 2 }, _countNotes());
        }

        TEST_METHOD(NothingWithoutAFolder)
        {
            auto leaveOut = false;
            ShaderTrials nowhere;
            VERIFY_IS_NULL(nowhere.Begin(_one, leaveOut).get());
            VERIFY_IS_FALSE(leaveOut);
            nowhere.TryAgain(_one);

            // One that can't be made, and a shader that isn't there.
            ShaderTrials trials;
            trials.Folder(_one + L"\\notes");
            VERIFY_IS_NULL(trials.Begin(_one, leaveOut).get());
            VERIFY_IS_FALSE(leaveOut);
            trials.Folder(_notes.native());
            VERIFY_IS_NULL(trials.Begin((_root / L"nothing.glsl").native(), leaveOut).get());
            VERIFY_IS_FALSE(leaveOut);
        }

    private:
        std::wstring _shader(const wchar_t* name, const std::string_view text) const
        {
            const auto path = _root / name;
            std::ofstream{ path, std::ios::binary } << text;
            return path.native();
        }

        size_t _countNotes() const
        {
            std::error_code ec;
            size_t count = 0;
            for (std::filesystem::directory_iterator it{ _notes, ec }, end; !ec && it != end; it.increment(ec))
            {
                ++count;
            }
            return count;
        }

        static bool _isLeftOut(ShaderTrials& trials, const std::wstring& path)
        {
            auto leaveOut = false;
            const auto note = trials.Begin(path, leaveOut);
            return leaveOut && !note;
        }

        // Windows closes the files of a program that crashes, and nobody deletes the note.
        void _endWhileTrying(const std::wstring& path) const
        {
            std::filesystem::path name;
            std::string text;
            {
                ShaderTrials trials;
                trials.Folder(_notes.native());
                auto leaveOut = false;
                const auto note = trials.Begin(path, leaveOut);
                VERIFY_IS_NOT_NULL(note.get());
                for (const auto& entry : std::filesystem::directory_iterator{ _notes })
                {
                    const wil::unique_hfile file{ CreateFileW(entry.path().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
                    char buffer[4096];
                    DWORD read = 0;
                    VERIFY_IS_TRUE(file && ReadFile(file.get(), &buffer[0], sizeof(buffer), &read, nullptr));
                    const std::string_view content{ &buffer[0], read };
                    if (content.starts_with(til::u16u8(path)))
                    {
                        name = entry.path();
                        text = content;
                    }
                }
            }
            VERIFY_IS_FALSE(name.empty());
            VERIFY_IS_FALSE(std::filesystem::exists(name));
            std::ofstream{ name, std::ios::binary } << text;
        }

        std::filesystem::path _root;
        std::filesystem::path _notes;
        std::wstring _one;
        std::wstring _two;
    };
}
