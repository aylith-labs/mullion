// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Programs written for orzma: what goes over the socket, and where their pages lie.

#include "pch.h"

#include <OrzmaPages.h>
#include "../TerminalControl/OrzmaScript.h"

#include "../TerminalCore/Terminal.hpp"
#include "../../renderer/inc/DummyRenderer.hpp"

using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;
using namespace ::Microsoft::Terminal::Orzma;
using namespace std::string_literals;
using Microsoft::Terminal::Core::Terminal;
namespace RP = ::Microsoft::Terminal::RichPlacement;

namespace
{
    // Writes down what a program does to its pane.
    struct FakePane final : IPane
    {
        std::vector<std::wstring> done;
        std::vector<std::shared_ptr<const Registration>> added;
        bool open = true;

        static std::wstring all(const std::vector<std::wstring>& list)
        {
            std::wstring out;
            for (const auto& item : list)
            {
                out.append(L" ").append(item);
            }
            return out;
        }

        bool Add(const std::shared_ptr<Program>&, const std::shared_ptr<const Registration>& registration, const std::wstring& instance) override
        {
            added.push_back(registration);
            done.push_back(L"add " + instance);
            return open;
        }
        void Remove(const std::vector<std::wstring>& instances) override { done.push_back(L"remove" + all(instances)); }
        void Mount(const std::wstring& instance, const Place& p) override { done.push_back(fmt::format(L"mount {} {},{} {}x{}", instance, p.row, p.column, p.rows, p.columns)); }
        void Unmount(const std::wstring& instance) override { done.push_back(L"unmount " + instance); }
        void Focus(const std::optional<std::wstring>& instance) override { done.push_back(L"focus " + instance.value_or(L"-")); }
        void Navigate(const std::wstring& instance, const Navigation& n) override { done.push_back(fmt::format(L"navigate {} {} {}", instance, static_cast<int>(n.action), n.url)); }
        void Tell(const std::vector<std::wstring>& instances, const std::string& message) override { done.push_back(L"tell" + all(instances) + L" " + til::u8u16(message)); }
    };

    struct Talk
    {
        std::shared_ptr<FakePane> pane = std::make_shared<FakePane>();
        std::vector<std::string> said;
        std::shared_ptr<Program> program = std::make_shared<Program>([this](const std::wstring& token) { return token == L"orzma:right" ? std::shared_ptr<IPane>{ pane } : nullptr; },
                                                                     [this](std::string line) { said.push_back(std::move(line)); },
                                                                     LR"(C:\bin\one.exe)");

        bool Say(const std::string& line) { return program->Receive(line + "\n"); }

        void Hello() { VERIFY_IS_TRUE(Say(R"({"op":"hello","token":"orzma:right"})")); }

        // The last answer, as JSON.
        Json::Value Answer()
        {
            VERIFY_IS_FALSE(said.empty());
            const auto json = details::parse(said.back());
            said.clear();
            VERIFY_IS_TRUE(json.has_value());
            return *json;
        }

        // An inline page, and then its handle and its instance.
        std::pair<std::string, std::string> Page(const std::string& more = {})
        {
            VERIFY_IS_TRUE(Say(R"({"op":"register","kind":"inline","html":"<p>hi")" + more + "}"));
            const auto answer = Answer();
            VERIFY_IS_TRUE(answer["ok"].asBool());
            pane->done.clear();
            return { answer["handle"].asString(), answer["instance"].asString() };
        }

        std::wstring Done()
        {
            std::wstring out;
            for (const auto& one : std::exchange(pane->done, {}))
            {
                out.append(out.empty() ? L"" : L"\n").append(one);
            }
            return out;
        }
    };
}

namespace ControlUnitTests
{
    class OrzmaTests
    {
        TEST_CLASS(OrzmaTests);
        TEST_METHOD(StartsWithTheRightToken);
        TEST_METHOD(Registers);
        TEST_METHOD(RefusesWhatItShould);
        TEST_METHOD(SkipsWhatItDoesNotKnow);
        TEST_METHOD(PlacesOnlyItsOwn);
        TEST_METHOD(CarriesCallsAndEvents);
        TEST_METHOD(TakesItsPagesAlong);
        TEST_METHOD(StaysInTheFolder);
        TEST_METHOD(KnowsItsKeys);
        TEST_METHOD(BelievesOnlyItsScript);
        TEST_METHOD(LiesOverTheText);
        TEST_METHOD(GoesToTheOtherScreen);
    };

    void OrzmaTests::StartsWithTheRightToken()
    {
        VERIFY_IS_FALSE(Talk{}.Say(R"({"op":"hello","token":"orzma:wrong"})"));
        VERIFY_IS_FALSE(Talk{}.Say(R"({"op":"register","kind":"inline","html":""})"));
        VERIFY_IS_FALSE(Talk{}.Say("nonsense"));
        VERIFY_IS_FALSE(Talk{}.program->Receive(std::string(MaxFirstLine + 1, ' ')));

        Talk talk;
        // In pieces, and with the line end of Windows.
        VERIFY_IS_TRUE(talk.program->Receive(R"({"op":"hello",)"));
        VERIFY_IS_TRUE(talk.program->Receive("\"token\":\"orzma:right\"}\r\n"));
        VERIFY_IS_TRUE(talk.said.empty());
        // A second one counts for nothing.
        VERIFY_IS_TRUE(talk.Say(R"({"op":"hello","token":"orzma:wrong"})"));
        talk.Page();
        // And more than one line at once.
        VERIFY_IS_TRUE(talk.program->Receive("{\"op\":\"register\",\"kind\":\"inline\",\"html\":\"1\"}\n{\"op\":\"register\",\"kind\":\"inline\",\"html\":\"2\"}\n"));
        VERIFY_ARE_EQUAL(2u, talk.said.size());
        VERIFY_ARE_EQUAL("2"s, talk.pane->added.back()->html);
    }

    void OrzmaTests::Registers()
    {
        Talk talk;
        talk.Hello();
        const auto [handle, instance] = talk.Page(R"(,"interactive":false,"preload":["let a"],"forward_keys":[{"mods":["ctrl"],"key":"q"},{"key":"/"},{"key":"?!"},{"mods":["hyper"],"key":"a"}])");
        VERIFY_ARE_EQUAL(26u, handle.size());
        VERIFY_ARE_EQUAL(std::string::npos, handle.find_first_not_of("abcdefghijklmnopqrstuvwxyz234567"));
        VERIFY_ARE_EQUAL(32u, instance.size());
        VERIFY_ARE_EQUAL(std::string::npos, instance.find_first_not_of("0123456789abcdef"));
        const auto page = talk.pane->added.back();
        VERIFY_IS_FALSE(page->interactive);
        VERIFY_IS_TRUE(page->bridge);
        VERIFY_ARE_EQUAL(1u, page->preload.size());
        VERIFY_ARE_EQUAL(L"orzma://" + til::u8u16(handle) + L"/index.html", AddressOf(*page));
        VERIFY_IS_TRUE((Chords{ { .vkey = 'Q', .held = Held::Ctrl }, { .sign = L'/' } }) == *page->keys.load());

        VERIFY_IS_TRUE(talk.Say(R"({"op":"new_instance","handle":")" + handle + "\"}"));
        const auto second = talk.Answer();
        VERIFY_IS_TRUE(second["ok"].asBool());
        VERIFY_IS_FALSE(second.isMember("handle"));
        VERIFY_ARE_NOT_EQUAL(instance, second["instance"].asString());

        VERIFY_IS_TRUE(talk.Say(R"({"op":"register","kind":"url","url":"https://example.com/a"})"));
        VERIFY_IS_TRUE(talk.Answer()["ok"].asBool());
        VERIFY_IS_FALSE(talk.pane->added.back()->bridge);
        VERIFY_ARE_EQUAL(L"https://example.com/a"s, AddressOf(*talk.pane->added.back()));
        VERIFY_IS_TRUE(talk.pane->added.back()->Origin().empty());
    }

    void OrzmaTests::RefusesWhatItShould()
    {
        Talk talk;
        talk.Hello();
        const auto refuses = [&](const std::string& line, const std::string& error) {
            Log::Comment(til::u8u16(line.substr(0, 200)).c_str());
            VERIFY_IS_TRUE(talk.Say(line));
            const auto answer = talk.Answer();
            VERIFY_IS_FALSE(answer["ok"].asBool());
            VERIFY_ARE_EQUAL(error, answer["error"].asString());
        };
        refuses(R"({"op":"register","kind":"dir","root":"relative","entry":"index.html"})", "invalid_root");
        refuses(R"({"op":"register","kind":"dir","root":"C:\\no\\such\\folder","entry":"index.html"})", "invalid_root");
        refuses(R"({"op":"register","kind":"dir","root":"C:\\Windows","entry":"..\\a.html"})", "unsafe_entry");
        refuses(R"({"op":"register","kind":"dir","root":"C:\\Windows","entry":""})", "unsafe_entry");
        refuses(R"({"op":"register","kind":"inline","html":")" + std::string(MaxHtml + 1, 'a') + "\"}", "html_too_large");
        refuses(R"({"op":"register","kind":"url","url":"file:///C:/a"})", "unsupported_scheme");
        refuses(R"x({"op":"register","kind":"url","url":"javascript:alert(1)"})x", "unsupported_scheme");
        refuses(R"({"op":"register","kind":"url","url":"https://"})", "invalid_url");
        refuses(R"({"op":"register","kind":"url","url":"example"})", "invalid_url");
        refuses(R"({"op":"new_instance","handle":"aaaaaaaaaaaaaaaaaaaaaaaaaa"})", "unknown_handle");
        talk.pane->open = false;
        refuses(R"({"op":"register","kind":"inline","html":""})", "owner_gone");
    }

    void OrzmaTests::SkipsWhatItDoesNotKnow()
    {
        Talk talk;
        talk.Hello();
        const auto [handle, instance] = talk.Page();
        for (const std::string line : {
                 "", "nonsense", "[]", "{}", R"({"op":5})", R"({"op":"dance"})",
                 R"({"op":"register"})", R"({"op":"register","kind":"inline"})", R"({"op":"register","kind":"inline","html":5})",
                 R"({"op":"register","kind":"inline","html":"","interactive":"yes"})", R"({"op":"register","kind":"inline","html":"","preload":"x"})",
                 R"({"op":"register","kind":"inline","html":"","forward_keys":[{"mods":"ctrl","key":"q"}]})", R"({"op":"new_instance"})", "\xff\xfe" })
        {
            VERIFY_IS_TRUE(talk.Say(line));
        }
        const auto mount = R"({"op":"mount","instance":")" + instance + "\"";
        for (const std::string rest : { "}", R"(,"row":0,"col":0,"rows":0,"cols":10})", R"(,"row":0,"col":0,"rows":201,"cols":10})", R"(,"row":0,"col":0,"rows":10,"cols":401})", R"(,"row":-1,"col":0,"rows":10,"cols":10})", R"(,"row":1.5,"col":0,"rows":10,"cols":10})" })
        {
            VERIFY_IS_TRUE(talk.Say(mount + rest));
        }
        VERIFY_IS_TRUE(talk.said.empty());
        VERIFY_ARE_EQUAL(L""s, talk.Done());
        // A field that nobody knows is no reason.
        VERIFY_IS_TRUE(talk.Say(mount + R"(,"row":1,"col":2,"rows":3,"cols":4,"more":true})"));
        VERIFY_ARE_EQUAL(L"mount " + til::u8u16(instance) + L" 1,2 3x4", talk.Done());
    }

    void OrzmaTests::PlacesOnlyItsOwn()
    {
        Talk one, two;
        one.Hello();
        two.Hello();
        const auto [handle, instance] = one.Page();
        const auto about = [&](const std::string& op, const std::string& rest = {}) { return R"({"op":")" + op + R"(","instance":")" + instance + "\"" + rest + "}"; };
        for (auto& line : { about("mount", R"(,"row":0,"col":0,"rows":1,"cols":1)"), about("unmount"), about("focus"), about("navigate", R"(,"action":"back")"), R"({"op":"unregister","handle":")" + handle + "\"}", R"({"op":"emit","handle":")" + handle + R"(","event":"a"})" })
        {
            VERIFY_IS_TRUE(two.Say(line));
            VERIFY_ARE_EQUAL(L""s, two.Done());
        }
        const auto wide = til::u8u16(instance);
        const auto does = [&](const std::string& line, const std::wstring& what) {
            VERIFY_IS_TRUE(one.Say(line));
            VERIFY_ARE_EQUAL(what, one.Done());
        };
        does(about("focus"), L"focus " + wide);
        does(R"({"op":"focus","instance":null})", L"focus -");
        does(about("navigate", R"(,"action":"reload")"), L"navigate " + wide + L" 2 ");
        does(about("navigate", R"(,"action":{"to":"https://example.com/"})"), L"navigate " + wide + L" 3 https://example.com/");
        does(about("navigate", R"(,"action":{"to":"file:///C:/"})"), L"");
        does(R"({"op":"set_forward_keys","handle":")" + handle + R"(","keys":[{"key":"f5"}]})", L"tell " + wide + LR"( {"keys":[[116,"",0]],"kind":"orzma.keys"})");
        does(about("unmount"), L"unmount " + wide);
        does(R"({"op":"unregister","handle":")" + handle + "\"}", L"remove " + wide);
        does(about("unmount"), L"");
    }

    void OrzmaTests::CarriesCallsAndEvents()
    {
        Talk one, two;
        one.Hello();
        two.Hello();
        const auto [handle, instance] = one.Page();
        const auto wideHandle = til::u8u16(handle), wide = til::u8u16(instance);

        Json::Value params{ Json::objectValue };
        params["text"] = "\xc3\xa4";
        one.program->Call(wideHandle, wide, "o7", "save", params);
        const auto call = one.Answer();
        VERIFY_ARE_EQUAL("call"s, call["op"].asString());
        VERIFY_ARE_EQUAL(instance, call["instance"].asString());
        VERIFY_ARE_EQUAL("\xc3\xa4"s, call["params"]["text"].asString());

        const auto reply = R"({"op":"reply","reqId":")" + call["reqId"].asString() + R"(","ok":true,"value":[1]})";
        // Another program can't answer for this one.
        VERIFY_IS_TRUE(two.Say(reply));
        VERIFY_ARE_EQUAL(L""s, two.Done());
        VERIFY_IS_TRUE(one.Say(reply));
        VERIFY_ARE_EQUAL(L"tell " + wide + LR"( {"kind":"orzma","ok":true,"reqId":"o7","value":[1]})", one.Done());
        VERIFY_IS_TRUE(one.Say(reply));
        VERIFY_ARE_EQUAL(L""s, one.Done());

        // Nobody waits for the answer to this one.
        one.program->AddressChanged(wideHandle, wide, L"https://example.com/b");
        const auto moved = one.Answer();
        VERIFY_ARE_EQUAL("urlChanged"s, moved["method"].asString());
        VERIFY_ARE_EQUAL("https://example.com/b"s, moved["params"]["url"].asString());
        VERIFY_IS_TRUE(one.Say(R"({"op":"reply","reqId":")" + moved["reqId"].asString() + R"(","ok":true})"));
        VERIFY_ARE_EQUAL(L""s, one.Done());

        VERIFY_IS_TRUE(one.Say(R"({"op":"emit","handle":")" + handle + R"(","event":"tick","payload":{"n":1}})"));
        VERIFY_ARE_EQUAL(L"tell " + wide + LR"( {"event":"tick","kind":"orzma.event","payload":{"n":1}})", one.Done());

        one.program->Event(wideHandle, "ready", Json::Value{});
        VERIFY_ARE_EQUAL("ready"s, one.Answer()["event"].asString());
        one.program->Showing(wideHandle, wide, true);
        VERIFY_IS_TRUE(one.Answer()["active"].asBool());
        one.program->FocusChanged(wideHandle, wide, false);
        VERIFY_IS_FALSE(one.Answer()["focused"].asBool());
    }

    void OrzmaTests::TakesItsPagesAlong()
    {
        Talk talk;
        talk.Hello();
        const auto [handle, instance] = talk.Page();
        talk.program->Close();
        VERIFY_ARE_EQUAL(L"remove " + til::u8u16(instance), talk.Done());
        talk.program->Close();
        VERIFY_ARE_EQUAL(L""s, talk.Done());
    }

    void OrzmaTests::StaysInTheFolder()
    {
        const std::filesystem::path root{ LR"(C:\pages)" };
        const auto leads = [&](const std::wstring_view address, const wchar_t* to) {
            Log::Comment(std::wstring{ address }.c_str());
            const auto path = PathInAddress(root, address);
            VERIFY_ARE_EQUAL(to != nullptr, path.has_value());
            if (to && path)
            {
                VERIFY_ARE_EQUAL(std::wstring{ to }, path->native());
            }
        };
        leads(L"", LR"(C:\pages\index.html)");
        leads(L"a.js?v=1#x", LR"(C:\pages\a.js)");
        leads(L"b/my%20file%C3%A4.png", LR"(C:\pages\b\my file)" L"\u00e4" L".png");
        leads(L"b/.hidden", LR"(C:\pages\b\.hidden)");
        for (const auto bad : { L"../a", L"b/../../a", L"%2e%2e/a", L"b%2F..%2Fa", L"./a", L"b//a", L"b/", L"C:/a", L"a.js:stream", L"a%5Cb", L"a.js.", L"a.js%20", L"%zz", L"%", L"%ff", L"a%00b" })
        {
            leads(bad, nullptr);
        }
        VERIFY_ARE_EQUAL(L"text/html; charset=utf-8"s, std::wstring{ TypeOf(LR"(C:\a.b\index.HTML)") });
        VERIFY_ARE_EQUAL(L"application/octet-stream"s, std::wstring{ TypeOf(LR"(C:\none)") });
    }

    void OrzmaTests::KnowsItsKeys()
    {
        const Chords chords{ { .vkey = 'B', .held = Held::Alt }, { .sign = L'/' }, { .vkey = VK_TAB, .held = Held::Shift }, { .sign = L'[', .held = Held::Ctrl } };
        VERIFY_IS_TRUE(Wants(chords, 'B', L'b', Held::Alt));
        VERIFY_IS_FALSE(Wants(chords, 'B', L'b', 0));
        VERIFY_IS_FALSE(Wants(chords, 'B', L'B', Held::Alt | Held::Shift));
        VERIFY_IS_TRUE(Wants(chords, VK_OEM_2, L'/', 0));
        VERIFY_IS_TRUE(Wants(chords, '7', L'/', Held::Shift));
        VERIFY_IS_FALSE(Wants(chords, VK_OEM_2, L'/', Held::Ctrl));
        VERIFY_IS_TRUE(Wants(chords, VK_TAB, 0, Held::Shift));
        VERIFY_IS_TRUE(Wants(chords, VK_OEM_4, L'[', Held::Ctrl));
    }

    void OrzmaTests::BelievesOnlyItsScript()
    {
        const auto key = ReadPressedKey(L"secret66 1 0 b", L"secret");
        VERIFY_IS_TRUE(key.has_value());
        VERIFY_ARE_EQUAL(int{ 'B' }, key->vkey);
        VERIFY_ARE_EQUAL(1, key->held);
        VERIFY_ARE_EQUAL(L'b', key->Sign());
        VERIFY_ARE_EQUAL(L'\0', ReadPressedKey(L"secret13 0 0 Enter", L"secret")->Sign());
        VERIFY_ARE_EQUAL(L' ', ReadPressedKey(L"secret32 0 0  ", L"secret")->Sign());
        for (const auto bad : { L"66 1 0 b", L"Secret66 1 0 b", L"secret", L"secret66", L"secret66 1 0", L"secret66 1 0 ", L"secret0 1 0 b", L"secret999 1 0 b", L"secret66 16 0 b", L"secret-1 1 0 b" })
        {
            VERIFY_IS_FALSE(ReadPressedKey(bad, L"secret").has_value());
        }
        VERIFY_IS_FALSE(ReadPressedKey(L"66 1 0 b", L"").has_value());
    }

    static std::shared_ptr<const RP::Content> pageOf(const std::wstring& instance)
    {
        auto content = std::make_shared<RP::Content>();
        content->id = instance;
        content->program = std::make_shared<Source>(Source{ std::make_shared<Registration>(), instance });
        return content;
    }

    void OrzmaTests::LiesOverTheText()
    {
        Terminal terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &terminal };
        const auto lock = terminal.LockForWriting();
        terminal.Create({ 40, 10 }, 100, renderer);

        const auto one = pageOf(L"one");
        terminal.MountPage(one, { 2, 5, 4, 20 });
        auto shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_ARE_EQUAL(2, shown[0].top);
        VERIFY_ARE_EQUAL(5, shown[0].left);
        VERIFY_IS_TRUE((RP::Window{ 0, 0, 4, 20 }) == *shown[0].part);

        // It goes with its line.
        terminal.Write(L"\x1b[10;1H\n\n\n");
        const auto serial = shown[0].serial;
        shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(-1, shown[0].top);
        VERIFY_IS_TRUE((RP::Window{ 1, 0, 3, 20 }) == *shown[0].part);

        // Another mount moves it, and it stays the same.
        terminal.MountPage(one, { 8, 30, 4, 20 });
        shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_ARE_EQUAL(serial, shown[0].serial);
        VERIFY_IS_TRUE((RP::Window{ 0, 0, 2, 10 }) == *shown[0].part);

        // Not outside of the screen.
        terminal.MountPage(one, { 10, 0, 1, 1 });
        VERIFY_ARE_EQUAL(8, terminal.VisiblePlacements()[0].top);

        // Erasing lines doesn't take it away.
        terminal.Write(L"\x1b[9;1H\x1b[J\x1b[2K");
        VERIFY_ARE_EQUAL(1u, terminal.VisiblePlacements().size());

        for (auto i = 0; i < 20; i++)
        {
            terminal.MountPage(pageOf(std::to_wstring(i)), { 0, 0, 1, 1 });
        }
        VERIFY_ARE_EQUAL(MaxPlacements, terminal.VisiblePlacements().size());
        terminal.UnmountPages({ L"one", L"3" });
        VERIFY_ARE_EQUAL(MaxPlacements - 2, terminal.VisiblePlacements().size());
        terminal.Write(L"\x1b" L"c");
        VERIFY_IS_FALSE(terminal.HasPlacements());
    }

    void OrzmaTests::GoesToTheOtherScreen()
    {
        Terminal terminal{ Terminal::TestDummyMarker{} };
        DummyRenderer renderer{ &terminal };
        const auto lock = terminal.LockForWriting();
        terminal.Create({ 40, 10 }, 100, renderer);

        // It came over the socket, and was faster than the switch.
        terminal.MountPage(pageOf(L"one"), { 2, 5, 4, 20 });
        terminal.Write(L"\x1b[?1049h\x1b[2J");
        auto shown = terminal.VisiblePlacements();
        VERIFY_ARE_EQUAL(1u, shown.size());
        VERIFY_IS_FALSE(shown[0].away);
        VERIFY_ARE_EQUAL(2, shown[0].top);
        VERIFY_IS_TRUE(shown[0].part.has_value());

        // Drawing that screen again changes nothing.
        terminal.Write(L"\x1b[2J\x1b[10;1H\n\n");
        VERIFY_ARE_EQUAL(2, terminal.VisiblePlacements()[0].top);

        terminal.Write(L"\x1b[?1049l");
        VERIFY_IS_FALSE(terminal.HasPlacements());
    }
}
