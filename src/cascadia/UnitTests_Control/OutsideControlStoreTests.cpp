// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../inc/OutsideControlStore.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace OutsideGate;

namespace ControlUnitTests
{
    // outside-control.json says who may type into somebody's shells, so what
    // matters most about it is what happens when it isn't what Mullion wrote.
    class OutsideControlStoreTests
    {
        BEGIN_TEST_CLASS(OutsideControlStoreTests)
        END_TEST_CLASS()

        TEST_METHOD(RoundTrips);
        TEST_METHOD(KeepsNothingThatIsForNow);
        TEST_METHOD(AnythingElseIsBroken);
        TEST_METHOD(TheFileComesAndGoes);
        TEST_METHOD(ABrokenFileIsKeptAside);
        TEST_METHOD(MergingLosesNoRefusal);

    private:
        static Saved _sample()
        {
            Saved saved;
            saved.settings.kinds = { Rule::Ask, Rule::Block, Rule::Allow, Rule::Ask };
            saved.settings.noAnswerSeconds = 120;
            saved.settings.behind = Behind::Notify;
            saved.settings.firstStartDone = true;

            Program deck;
            deck.id = 3;
            deck.tie = Tie::Publisher;
            deck.name = L"Stream Deck \x65E5";
            deck.path = L"C:\\Program Files\\Deck\\Deck.exe";
            deck.publisher = L"Example Corp";
            deck.kinds[Gate::Index(Kind::Type)] = Rule::Allow;
            deck.grants.push_back({ Kind::Act, L"{\"action\":\"closeTab\"}", L"Close tab", 0, {} });
            deck.since = 1'800'000'000'000;
            deck.lastRequest = 1'800'000'000'001;
            deck.requests = 7;
            Program file;
            file.id = 4;
            file.tie = Tie::File;
            file.name = L"x.exe";
            file.path = L"C:\\x.exe";
            file.hash = ToHex(*HashKey("file"));
            file.kinds[0] = Rule::Ask;
            Program key;
            key.id = 5;
            key.tie = Tie::Key;
            key.host = Host::PowerShell;
            key.name = L"Claude Code";
            key.keyHash = *HashKey("mk_x");
            key.kinds[1] = Rule::Allow;
            Program name;
            name.id = 6;
            name.tie = Tie::Name;
            name.host = Host::Python;
            name.name = L"deploy.py";
            name.kinds.fill(Rule::Block);
            saved.programs = { deck, file, key, name };
            return saved;
        }

        static std::string _replace(std::string text, std::string_view what, std::string_view with)
        {
            const auto at = text.find(what);
            VERIFY_IS_TRUE(at != std::string::npos);
            return at == std::string::npos ? text : text.replace(at, what.size(), with);
        }

        static std::filesystem::path _folder()
        {
            const auto folder = std::filesystem::temp_directory_path() / (L"outside-control-test-" + std::to_wstring(GetCurrentProcessId()));
            std::filesystem::remove_all(folder);
            std::filesystem::create_directories(folder);
            return folder;
        }

        static void _write(const std::filesystem::path& path, std::string_view text)
        {
            const auto file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            DWORD written = 0;
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
            CloseHandle(file);
        }
    };

    void OutsideControlStoreTests::RoundTrips()
    {
        const auto text = WriteSaved(_sample());
        const auto read = ReadSaved(text);
        VERIFY_IS_TRUE(read.has_value());
        if (!read)
        {
            return;
        }
        VERIFY_ARE_EQUAL(text, WriteSaved(*read));
        VERIFY_ARE_EQUAL(size_t{ 4 }, read->programs.size());
        VERIFY_ARE_EQUAL(std::wstring{ L"Stream Deck \x65E5" }, read->programs[0].name);
        VERIFY_ARE_EQUAL(size_t{ 1 }, read->programs[0].grants.size());
        VERIFY_IS_TRUE(read->settings.kinds == _sample().settings.kinds);
        VERIFY_IS_TRUE(SameHash(read->programs[2].keyHash, *HashKey("mk_x")));
        // No key, only its hash.
        VERIFY_IS_TRUE(text.find("mk_") == std::string::npos);
        VERIFY_IS_TRUE(ReadSaved(WriteSaved({})).has_value());
    }

    void OutsideControlStoreTests::KeepsNothingThatIsForNow()
    {
        auto saved = _sample();
        for (auto& program : saved.programs)
        {
            program.temporary = true;
        }
        const auto read = ReadSaved(WriteSaved(saved));
        VERIFY_ARE_EQUAL(size_t{ 0 }, read->programs.size());

        saved = _sample();
        saved.programs.resize(1);
        saved.programs[0].grants.push_back({ Kind::Type, {}, {}, 5, L"tab" });
        VERIFY_ARE_EQUAL(size_t{ 1 }, ReadSaved(WriteSaved(saved))->programs[0].grants.size());
    }

    void OutsideControlStoreTests::AnythingElseIsBroken()
    {
        const auto text = WriteSaved(_sample());
        const auto broken = [&](std::string_view what, std::string_view with) {
            VERIFY_IS_FALSE(ReadSaved(_replace(text, what, with)).has_value());
        };
        broken("\"version\" : 1", "\"version\" : 2");
        broken("\"version\" : 1", "\"version\" : \"1\"");
        broken("\"firstStartDone\" : true", "\"firstStartDone\" : 1");
        broken("\"noAnswerSeconds\" : 120", "\"noAnswerSeconds\" : 7");
        broken("\"noAnswerSeconds\" : 120", "\"noAnswerSeconds\" : -1");
        broken("\"notInFront\" : \"notify\"", "\"notInFront\" : \"\"");
        broken("\"type\" : \"allow\"", "\"type\" : \"Allow\"");
        broken("\"type\" : \"allow\"", "\"type\" : true");
        broken("\"type\" : \"allow\"", "\"type\" : null");
        broken("\"knownBy\" : \"publisher\"", "\"knownBy\" : \"anyone\"");
        // Ties without what they tie to would fit more than one program.
        broken("\"publisher\" : \"Example Corp\"", "\"publisher\" : \"\"");
        broken("\"path\" : \"C:\\\\Program Files\\\\Deck\\\\Deck.exe\"", "\"path\" : \"\"");
        broken("\"knownBy\" : \"key\"", "\"knownBy\" : \"file\"");
        broken("\"sha256\" : \"", "\"sha256\" : \"zz");
        broken("\"host\" : \"none\"", "\"host\" : \"python\"");
        broken("\"id\" : 3", "\"id\" : 0");
        broken("\"id\" : 3", "\"id\" : 3, \"id\" : 4");
        // A name that is allowed something.
        const auto last = text.rfind("\"block\"");
        VERIFY_IS_FALSE(ReadSaved(std::string{ text }.replace(last, 7, "\"allow\"")).has_value());

        for (const auto& other : std::vector<std::string>{ "", "{}", "[]", "null", "{", "\"x\"", text.substr(0, text.size() / 2), text + "x", std::string(100000, '['), std::string(5000, '\0'), "\xff\xfe" + text })
        {
            VERIFY_IS_FALSE(ReadSaved(other).has_value());
        }
    }

    void OutsideControlStoreTests::TheFileComesAndGoes()
    {
        const auto folder = _folder();
        SavedFile file{ folder / L"outside-control.json" };
        Saved saved;
        VERIFY_IS_TRUE(file.Read(saved) == SavedFile::State::Missing);
        VERIFY_IS_TRUE(file.Read(saved) == SavedFile::State::Same);
        VERIFY_IS_TRUE(file.Write(_sample()));
        VERIFY_IS_TRUE(file.Read(saved) == SavedFile::State::Same);

        // The other Mullion.
        SavedFile other{ file.Path() };
        VERIFY_IS_TRUE(other.Read(saved) == SavedFile::State::Read);
        VERIFY_ARE_EQUAL(size_t{ 4 }, saved.programs.size());
        saved.programs.pop_back();
        VERIFY_IS_TRUE(other.Write(saved));
        Saved seen;
        VERIFY_IS_TRUE(file.Read(seen) == SavedFile::State::Read);
        VERIFY_ARE_EQUAL(size_t{ 3 }, seen.programs.size());

        // Held open by somebody: not the same as empty.
        {
            const auto held = CreateFileW(file.Path().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            SavedFile third{ file.Path() };
            VERIFY_IS_TRUE(third.Read(seen) == SavedFile::State::Busy);
            VERIFY_IS_FALSE(third.Write(saved));
            CloseHandle(held);
            VERIFY_IS_TRUE(third.Read(seen) == SavedFile::State::Read);
        }

        // Nothing is left beside it.
        VERIFY_ARE_EQUAL(std::ptrdiff_t{ 1 }, std::distance(std::filesystem::directory_iterator{ folder }, std::filesystem::directory_iterator{}));
        DeleteFileW(file.Path().c_str());
        VERIFY_IS_TRUE(file.Read(seen) == SavedFile::State::Missing);
        std::filesystem::remove_all(folder);
    }

    void OutsideControlStoreTests::MergingLosesNoRefusal()
    {
        const auto base = _sample();
        const auto find = [](const Saved& saved, const Program& program) { return store::FindSame(saved.programs, program); };
        const auto& [deck, file, key, name] = std::tie(base.programs[0], base.programs[1], base.programs[2], base.programs[3]);
        VERIFY_ARE_EQUAL(WriteSaved(base), WriteSaved(MergeSaved(base, base, base)));

        // Taken back here, unchanged there; and the other way round.
        auto changed = base;
        changed.programs.erase(changed.programs.begin() + 2);
        VERIFY_IS_NULL(find(MergeSaved(base, changed, base), key));
        VERIFY_IS_NULL(find(MergeSaved(base, base, changed), key));
        // Allowed more there in the meantime is still taken back.
        auto more = base;
        more.programs[2].kinds.fill(Rule::Allow);
        VERIFY_IS_NULL(find(MergeSaved(base, changed, more), key));
        VERIFY_IS_NULL(find(MergeSaved(base, more, changed), key));

        // Blocked on one side, allowed or taken away on the other.
        auto blocked = base;
        blocked.programs[0].kinds.fill(Rule::Block);
        blocked.programs[0].grants.clear();
        auto allowed = base;
        allowed.programs[0].kinds.fill(Rule::Allow);
        auto gone = base;
        gone.programs.erase(gone.programs.begin());
        for (const auto& other : { base, allowed, gone })
        {
            VERIFY_IS_TRUE(find(MergeSaved(base, blocked, other), deck)->IsBlocked());
            VERIFY_IS_TRUE(find(MergeSaved(base, other, blocked), deck)->IsBlocked());
        }
        // Only typing was blocked, on one side, and the other took the entry
        // away: that much stays, and nothing it was allowed.
        auto part = base;
        part.programs[0].kinds.fill(Rule::Allow);
        part.programs[0].kinds[Gate::Index(Kind::Type)] = Rule::Block;
        for (const auto& merged : { MergeSaved(base, part, gone), MergeSaved(base, gone, part) })
        {
            const auto left = find(merged, deck);
            VERIFY_IS_NOT_NULL(left);
            VERIFY_IS_TRUE(left->kinds[Gate::Index(Kind::Type)] == Rule::Block);
            VERIFY_IS_TRUE(left->kinds[Gate::Index(Kind::Act)] == Rule::Unset);
            VERIFY_IS_TRUE(left->grants.empty());
        }
        // The same for one that had no permission at all, only a row that says
        // "ask": it was taken away here and blocked there.
        for (const auto rule : { Rule::Ask, Rule::Allow, Rule::Unset })
        {
            auto asks = base;
            asks.programs[0].kinds.fill(Rule::Unset);
            asks.programs[0].kinds[Gate::Index(Kind::Type)] = rule;
            auto blocks = asks;
            blocks.programs[0].kinds[Gate::Index(Kind::Type)] = Rule::Block;
            for (const auto& merged : { MergeSaved(asks, blocks, gone), MergeSaved(asks, gone, blocks) })
            {
                const auto left = find(merged, deck);
                VERIFY_IS_NOT_NULL(left);
                VERIFY_IS_TRUE(left && left->kinds[Gate::Index(Kind::Type)] == Rule::Block);
            }
        }
        // Unblocked here is unblocked.
        auto unblocked = base;
        unblocked.programs.pop_back();
        VERIFY_IS_NULL(find(MergeSaved(base, unblocked, base), name));

        // Each started something new, with the same number.
        auto mine = base;
        auto theirs = base;
        mine.programs.push_back(file);
        mine.programs.back().id = 7;
        mine.programs.back().hash = ToHex(*HashKey("mine"));
        theirs.programs.push_back(file);
        theirs.programs.back().id = 7;
        theirs.programs.back().hash = ToHex(*HashKey("theirs"));
        const auto both = MergeSaved(base, mine, theirs);
        VERIFY_ARE_EQUAL(size_t{ 6 }, both.programs.size());
        VERIFY_ARE_EQUAL(uint64_t{ 7 }, find(both, theirs.programs.back())->id);
        VERIFY_ARE_NOT_EQUAL(uint64_t{ 7 }, find(both, mine.programs.back())->id);

        // Settings: whoever changed one.
        mine = base;
        mine.settings.kinds[0] = Rule::Block;
        theirs = base;
        theirs.settings.kinds[2] = Rule::Ask;
        theirs.settings.noAnswerSeconds = 30;
        const auto settings = MergeSaved(base, mine, theirs).settings;
        VERIFY_IS_TRUE(settings.kinds[0] == Rule::Block && settings.kinds[2] == Rule::Ask);
        VERIFY_ARE_EQUAL(30u, settings.noAnswerSeconds);
        theirs.settings.kinds[0] = Rule::Allow;
        VERIFY_IS_TRUE(MergeSaved(base, mine, theirs).settings.kinds[0] == Rule::Block);
    }

    void OutsideControlStoreTests::ABrokenFileIsKeptAside()
    {
        const auto folder = _folder();
        SavedFile file{ folder / L"outside-control.json" };
        _write(file.Path(), "{ \"version\": 1, \"programs\": [");
        Saved saved;
        VERIFY_IS_TRUE(file.Read(saved) == SavedFile::State::Broken);
        VERIFY_IS_TRUE(file.KeepAside());
        VERIFY_IS_TRUE(std::filesystem::exists(file.Aside()));
        VERIFY_IS_FALSE(std::filesystem::exists(file.Path()));
        VERIFY_ARE_EQUAL(std::uintmax_t{ 29 }, std::filesystem::file_size(file.Aside()));

        _write(file.Path(), "\xEF\xBB\xBF" + WriteSaved(_sample()));
        VERIFY_IS_TRUE(file.Read(saved) == SavedFile::State::Read);
        std::filesystem::remove_all(folder);
    }
}
