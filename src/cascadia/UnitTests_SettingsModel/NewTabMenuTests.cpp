// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalSettingsModel/NewTabMenuEntry.h"
#include "../TerminalSettingsModel/FolderEntry.h"
#include "../TerminalSettingsModel/CascadiaSettings.h"
#include "../TerminalSettingsModel/resource.h"
#include "../types/inc/colorTable.hpp"
#include "JsonTestClass.h"

using namespace Microsoft::Console;
using namespace winrt::Microsoft::Terminal;
using namespace winrt::Microsoft::Terminal::Settings::Model::implementation;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;

namespace SettingsModelUnitTests
{
    class NewTabMenuTests : public JsonTestClass
    {
        TEST_CLASS(NewTabMenuTests);

        TEST_METHOD(DefaultsToRemainingProfiles);
        TEST_METHOD(ParseEmptyFolder);
        TEST_METHOD(ListsAreNeverNull);
        TEST_METHOD(EntryWithoutType);
    };

    void NewTabMenuTests::ListsAreNeverNull()
    {
        Log::Comment(L"GH#20124 - A second remainingProfiles has no profiles, and a folder may have no entries");

        static constexpr std::string_view settingsString{ R"json({
            "newTabMenu": [
                { "type": "folder", "entries": [
                    { "type": "remainingProfiles" },
                    { "type": "remainingProfiles" }
                ] },
                { "type": "folder" }
            ]
        })json" };

        const auto settings{ winrt::make_self<CascadiaSettings>(settingsString, LoadStringResource(IDR_DEFAULTS)) };
        const auto entries = settings->WindowSettingsDefaults().NewTabMenu();
        VERIFY_ARE_EQUAL(2u, entries.Size());

        const auto full = entries.GetAt(0).as<winrt::Microsoft::Terminal::Settings::Model::FolderEntry>();
        VERIFY_ARE_EQUAL(2u, full.RawEntries().Size());
        VERIFY_ARE_EQUAL(1u, full.Entries().Size());

        const auto empty = entries.GetAt(1).as<winrt::Microsoft::Terminal::Settings::Model::FolderEntry>();
        VERIFY_ARE_EQUAL(0u, empty.RawEntries().Size());
    }

    void NewTabMenuTests::EntryWithoutType()
    {
        Log::Comment(L"An entry without a type is an error in the settings, not a null in the menu");

        static constexpr std::string_view settingsString{ R"json({
            "newTabMenu": [ { "profile": "PowerShell" } ]
        })json" };

        VERIFY_THROWS(winrt::make_self<CascadiaSettings>(settingsString, LoadStringResource(IDR_DEFAULTS)), SettingsTypedDeserializationException);
    }

    void NewTabMenuTests::DefaultsToRemainingProfiles()
    {
        Log::Comment(L"If the user doesn't customize the menu, put one entry for each profile");

        static constexpr std::string_view settingsString{ R"json({
        })json" };

        try
        {
            const auto settings{ winrt::make_self<CascadiaSettings>(settingsString, LoadStringResource(IDR_DEFAULTS)) };

            VERIFY_ARE_EQUAL(0u, settings->Warnings().Size());

            const auto& entries = settings->WindowSettingsDefaults().NewTabMenu();
            VERIFY_ARE_EQUAL(1u, entries.Size());
            VERIFY_ARE_EQUAL(winrt::Microsoft::Terminal::Settings::Model::NewTabMenuEntryType::RemainingProfiles, entries.GetAt(0).Type());
        }
        catch (const SettingsException& ex)
        {
            auto loadError = ex.Error();
            loadError;
            throw ex;
        }
        catch (const SettingsTypedDeserializationException& e)
        {
            auto deserializationErrorMessage = til::u8u16(e.what());
            Log::Comment(NoThrowString().Format(deserializationErrorMessage.c_str()));
            throw e;
        }
    }

    void NewTabMenuTests::ParseEmptyFolder()
    {
        Log::Comment(L"GH #14557 - An empty folder entry shouldn't crash");

        static constexpr std::string_view settingsString{ R"json({
            "newTabMenu": [
                { "type": "folder" }
            ]
        })json" };

        try
        {
            const auto settings{ winrt::make_self<CascadiaSettings>(settingsString, LoadStringResource(IDR_DEFAULTS)) };

            VERIFY_ARE_EQUAL(0u, settings->Warnings().Size());

            const auto& entries = settings->WindowSettingsDefaults().NewTabMenu();
            VERIFY_ARE_EQUAL(1u, entries.Size());
        }
        catch (const SettingsException& ex)
        {
            auto loadError = ex.Error();
            loadError;
            throw ex;
        }
        catch (const SettingsTypedDeserializationException& e)
        {
            auto deserializationErrorMessage = til::u8u16(e.what());
            Log::Comment(NoThrowString().Format(deserializationErrorMessage.c_str()));
            throw e;
        }
    }
}
