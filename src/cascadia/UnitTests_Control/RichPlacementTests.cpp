// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "RichPlacementFixtures.h"

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;

namespace ControlUnitTests
{
    namespace RP = ::Microsoft::Terminal::RichPlacement;
    using namespace RichPlacementFixtures;

    namespace
    {
        // Lines, a cursor, and the few sequences that the fixtures use beside the protocol's own.
        class SmallTerminal final : public Subject, private RP::Grid
        {
        public:
            explicit SmallTerminal(const Setup& setup) :
                _rows{ setup.rows }, _columns{ setup.columns }, _scrollback{ setup.scrollback }
            {
                _host.settings = setup.settings;
                _main.resize(_rows);
            }

            void Feed(const std::wstring_view output) override
            {
                for (size_t i = 0; i < output.size();)
                {
                    const auto rest = output.substr(i);
                    if (rest[0] != L'\x1b')
                    {
                        _print(rest[0]);
                        i++;
                        continue;
                    }
                    const auto osc = rest.starts_with(L"\x1b]");
                    if (osc || rest.starts_with(L"\x1bP"))
                    {
                        const auto end = rest.find_first_of(L"\x07\x1b", 2);
                        VERIFY_ARE_NOT_EQUAL(std::wstring_view::npos, end);
                        const auto whole = rest[end] == L'\x07' || rest.substr(end).starts_with(L"\x1b\\");
                        if (osc && whole && rest.starts_with(L"\x1b]6473;"))
                        {
                            if (auto reply = _host.Receive(rest.substr(7, end - 7), *this, ++_now); !reply.empty())
                            {
                                _replies.push_back(std::move(reply));
                            }
                        }
                        i += end + (rest[end] == L'\x07' ? 1 : whole ? 2 : 0);
                        continue;
                    }
                    if (rest.starts_with(L"\x1b["))
                    {
                        const auto end = rest.find_first_not_of(L"?0123456789;", 2);
                        _csi(rest.substr(2, end - 2), rest[end]);
                        i += end + 1;
                        continue;
                    }
                    if (rest.starts_with(L"\x1b" L"c"))
                    {
                        _host.Reset();
                        _main.clear();
                        _main.resize(_rows);
                        _y = _x = 0;
                    }
                    i += 2;
                }
            }

            void Resize(const int rows, const int columns) override
            {
                _rows = rows;
                _columns = columns;
            }

            std::vector<std::wstring> Replies() override { return std::exchange(_replies, {}); }
            std::vector<RP::Shown> Visible() override { return _host.Visible(*this); }
            std::vector<RP::Shown> Visible(const int scrolled) { return _host.Visible(*this, scrolled); }
            RP::Host& Host() override { return _host; }
            std::pair<int, int> Cursor() override { return { _y, _x }; }
            std::wstring Text() override { return _text; }

        private:
            struct Line
            {
                std::map<int, wchar_t> cells;
                std::vector<std::shared_ptr<PageAnchor>> anchors;
            };

            int _rows;
            int _columns;
            int _scrollback;
            int _y = 0;
            int _x = 0;
            uint64_t _now = 0;
            std::vector<Line> _main;
            std::optional<std::vector<Line>> _alternate;
            std::pair<int, int> _saved;
            std::wstring _text;
            std::vector<std::wstring> _replies;
            RP::Host _host;

            std::vector<Line>& _lines() { return _alternate ? *_alternate : _main; }
            const std::vector<Line>& _lines() const { return _alternate ? *_alternate : _main; }
            int _top() const { return gsl::narrow_cast<int>(_lines().size()) - _rows; }

            void _print(const wchar_t ch)
            {
                if (ch == L'\r')
                {
                    _x = 0;
                }
                else if (ch == L'\n')
                {
                    if (_y < _rows - 1)
                    {
                        _y++;
                        return;
                    }
                    _lines().emplace_back();
                    if (_top() > (_alternate ? 0 : _scrollback))
                    {
                        _lines().erase(_lines().begin());
                    }
                }
                else if (ch >= L' ')
                {
                    _text.push_back(ch);
                    if (_x == _columns)
                    {
                        _x = 0;
                        _print(L'\n');
                    }
                    _lines().at(_top() + _y).cells[_x++] = ch;
                }
            }

            void _csi(const std::wstring_view parameters, const wchar_t final)
            {
                const auto separator = parameters.find(L';');
                const auto first = RP::details::number(parameters.substr(0, separator)).value_or(0);
                const auto second = separator == std::wstring_view::npos ? 0 : RP::details::number(parameters.substr(separator + 1)).value_or(0);
                if (final == L'H')
                {
                    _y = std::clamp(first - 1, 0, _rows - 1);
                    _x = std::clamp(second - 1, 0, _columns - 1);
                }
                else if (final == L'J' && first == 3)
                {
                    _lines().erase(_lines().begin(), _lines().begin() + _top());
                }
                else if (final == L'J')
                {
                    _host.Erasing(first, *this);
                }
                else if (parameters == L"?1049" && final == L'h' && !_alternate)
                {
                    _alternate.emplace(_rows);
                    _saved = { _y, _x };
                }
                else if (parameters == L"?1049" && final == L'l' && _alternate)
                {
                    _alternate.reset();
                    _host.ClearAlternate();
                    std::tie(_y, _x) = _saved;
                }
            }

            int Rows() const override { return _rows; }
            int Columns() const override { return _columns; }
            std::pair<int, int> Cursor() const override { return { _y, _x }; }
            bool IsAlternate() const override { return _alternate.has_value(); }

            bool IsBlank(const int row, const int column, const int rows, const int columns) const override
            {
                for (auto y = row; y < row + rows; y++)
                {
                    for (const auto& [x, ch] : _lines().at(_top() + y).cells)
                    {
                        if (x >= column && x < column + columns && ch != L' ')
                        {
                            return false;
                        }
                    }
                }
                return true;
            }

            std::shared_ptr<PageAnchor> Attach(const int row, const int column) override
            {
                return _lines().at(_top() + row).anchors.emplace_back(std::make_shared<PageAnchor>(column));
            }

            void EachAnchor(const int first, const int last, const std::function<void(const PageAnchor*, int)>& each) const override
            {
                for (auto y = std::max(first, -_top()); y <= last; y++)
                {
                    for (const auto& anchor : _lines().at(_top() + y).anchors)
                    {
                        each(anchor.get(), y);
                    }
                }
            }
        };

        constexpr auto id = L"0b5e1d7a9c3f48266e1d90b7a4c2f853";

        std::wstring encode(const std::string_view text)
        {
            static constexpr std::wstring_view letters{ L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/" };
            std::wstring out;
            for (size_t i = 0; i < text.size(); i += 3)
            {
                const auto at = [&](const size_t n) { return i + n < text.size() ? static_cast<uint8_t>(text[i + n]) : 0u; };
                const auto bits = at(0) << 16 | at(1) << 8 | at(2);
                out.push_back(letters[bits >> 18]);
                out.push_back(letters[bits >> 12 & 63]);
                out.push_back(i + 1 < text.size() ? letters[bits >> 6 & 63] : L'=');
                out.push_back(i + 2 < text.size() ? letters[bits & 63] : L'=');
            }
            return out;
        }

        std::wstring registers(const std::wstring_view which, const std::string& meta, const std::string& body = {})
        {
            const auto start = std::wstring{ L"\x1b]6473;0;r;i=" }.append(which);
            return body.empty() ? start + L";n=0;s=meta;a=1:" + encode(meta) + L"\x1b\\" :
                                  start + L";n=0;s=meta;m=1;a=1:" + encode(meta) + L"\x1b\\" + start + L";n=1;s=body;a=1:" + encode(body) + L"\x1b\\";
        }
    }

    class RichPlacementTests
    {
        BEGIN_TEST_CLASS(RichPlacementTests)
        END_TEST_CLASS()

        TEST_METHOD(ParsesTheFixtures);
        TEST_METHOD(ReadsTheMetadataFixtures);
        TEST_METHOD(CleansTheFixtures);
        TEST_METHOD(RoutesTheFixtures);
        TEST_METHOD(AnswersTheSessionFixtures);
        TEST_METHOD(FollowsTheGridFixtures);
        TEST_METHOD(KnowsLocalAddresses);
        TEST_METHOD(FindsThePlaceThePersonScrolledTo);
        TEST_METHOD(KeepsWhatIsOnTheOtherScreen);
        TEST_METHOD(DrawsNoPictureThatIsTooLarge);
        TEST_METHOD(ShowsOnlyPlainAddresses);
        TEST_METHOD(ForgetsTheOldestThatIsNotPlaced);
        TEST_METHOD(DropsWhatIsNeverFinished);
        TEST_METHOD(ClosedOnesStayClosed);
    };

    // What a terminal's parser makes of the bytes around a message is not in here, but in
    // RichPlacementTerminalTests. This is what the messages themselves are.
    void RichPlacementTests::ParsesTheFixtures()
    {
        RunParse([](const auto bytes) {
            Split split;
            for (auto at = bytes.find(L"\x1b]6473;"); at != std::wstring::npos; at = bytes.find(L"\x1b]6473;", at + 1))
            {
                const auto end = bytes.find_first_of(L"\x07\x18\x1b", at + 1);
                if (bytes[end] == L'\x07' || bytes.substr(end, 2) == L"\x1b\\")
                {
                    split.bodies.emplace_back(bytes.substr(at + 7, end - at - 7));
                }
            }
            return split;
        });
    }

    void RichPlacementTests::ReadsTheMetadataFixtures()
    {
        const auto all = Load();
        for (const auto& fixture : all["metadata"])
        {
            VERIFY_ARE_EQUAL(fixture["valid"].asBool(), RP::ReadMetadata(fixture["value"]).has_value(), Wide(fixture["name"]).c_str());
        }
    }

    void RichPlacementTests::CleansTheFixtures()
    {
        const auto all = Load();
        for (const auto& fixture : all["clean"])
        {
            VERIFY_ARE_EQUAL(Wide(fixture["out"]), RP::Clean(Wide(fixture["in"]), fixture["max"].asUInt()), Wide(fixture["name"]).c_str());
        }
    }

    void RichPlacementTests::RoutesTheFixtures()
    {
        const auto all = Load();
        std::vector<std::wstring> routes;
        for (const auto& route : all["routeHost"]["routes"])
        {
            routes.push_back(Wide(route));
        }
        for (const auto& fixture : all["route"])
        {
            static constexpr std::array<const wchar_t*, 4> names{ L"own", L"route", L"direct", L"EROUTE" };
            const auto way = RP::WayTo({ .type = L"url", .host = Wide(fixture["host"]), .url = Wide(fixture["url"]) }, Wide(all["routeHost"]["self"]), routes);
            VERIFY_ARE_EQUAL(Wide(fixture["route"]), std::wstring{ names.at(static_cast<size_t>(way)) }, Wide(fixture["name"]).c_str());
        }
    }

    void RichPlacementTests::AnswersTheSessionFixtures()
    {
        RunSession([](const auto& setup) { return std::make_unique<SmallTerminal>(setup); });
    }

    void RichPlacementTests::FollowsTheGridFixtures()
    {
        RunGrid([](const auto& setup) { return std::make_unique<SmallTerminal>(setup); });
    }

    void RichPlacementTests::KnowsLocalAddresses()
    {
        for (const auto host : {
                 L"localhost", L"LOCALHOST.", L"a.b.localhost", L"nas", L"nas.local", L"router.lan", L"box.home.arpa", L"db.internal",
                 L"0", L"127.1", L"127.0.0.1.", L"0177.0.0.1", L"0x7F000001", L"017700000001", L"10.1.2.3", L"100.64.0.1", L"172.16.0.1",
                 L"192.168.0.1", L"169.254.1.1", L"198.18.0.1", L"192.0.0.1", L"224.0.0.1", L"255.255.255.255", L"300.1.1.1", L"1.2.3.4.5", L"08.1.1.1",
                 L"[::]", L"[::1]", L"[::127.0.0.1]", L"[::ffff:10.0.0.1]", L"[::FFFF:a00:1]", L"[64:ff9b::7f00:1]", L"[2002:7f00:1::]", L"[fe80::1]", L"[FEC0::1]",
                 L"[fc00::1]", L"[fdff::1]", L"[ff02::1]", L"[1:2:3]", L"[::1", L"[1::2::3]", L"[fe80::1%25eth0]", L"[1:2:3:4:5:6:7:8:9]", L"[g::1]",
                 L"a%2eb", L"", L"." })
        {
            VERIFY_IS_TRUE(RP::IsLocalHost(host), host);
        }
        for (const auto host : {
                 L"example.com", L"example.com.", L"xn--bcher-kva.example", L"1.1.1.1", L"0x01010101", L"16843009", L"100.63.0.1", L"100.128.0.1", L"172.15.0.1",
                 L"172.32.0.1", L"192.169.0.1", L"223.255.255.255", L"1.2.3.4.example", L"localhost.example.com", L"0x7f.example",
                 L"[2606:4700:4700::1111]", L"[2001:db8::1:2]", L"[::ffff:1.1.1.1]", L"[64:ff9b::101:101]", L"[2002:101:101::]", L"[1:2:3:4:5:6:7:8]" })
        {
            VERIFY_IS_FALSE(RP::IsLocalHost(host), host);
        }

        VERIFY_ARE_EQUAL(std::wstring_view{ L"example.com" }, RP::HostOf(L"https://example.com:8080/a:b"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"[::1]" }, RP::HostOf(L"http://[::1]:8080"));
        VERIFY_ARE_EQUAL(std::wstring_view{ L"[::1]" }, RP::HostOf(L"http://[::1]?a"));
        VERIFY_ARE_EQUAL(std::wstring{ L"https://example.com:8080" }, RP::OriginOf(L"https://Example.com:8080/A?b#c"));
    }

    void RichPlacementTests::FindsThePlaceThePersonScrolledTo()
    {
        SmallTerminal terminal{ { .rows = 6, .columns = 20, .scrollback = 300 } };
        terminal.Feed(registers(id, R"({"type":"url","text":"x","host":"desk","url":"http://a.example/"})"));
        terminal.Feed(std::wstring{ L"\x1b]6473;0;p;i=" } + id + L";r=4;c=10\x1b\\\x1b[6;1H");
        terminal.Feed(std::wstring(10, L'\n'));

        VERIFY_IS_FALSE(terminal.Visible(0).at(0).part.has_value());
        VERIFY_ARE_EQUAL(-10, terminal.Visible(0).at(0).top);
        // Its last row, and then all of it.
        const auto shows = [&](const int scrolled, const RP::Window part) { return terminal.Visible(scrolled).at(0).part == part; };
        VERIFY_IS_TRUE((shows(7, { 3, 0, 1, 10 })));
        VERIFY_IS_TRUE((shows(10, { 0, 0, 4, 10 })));
        terminal.Feed(std::wstring(280, L'\n'));
        VERIFY_IS_FALSE(terminal.Visible(0).at(0).part.has_value());
        VERIFY_IS_TRUE((shows(290, { 0, 0, 4, 10 })));
        VERIFY_IS_FALSE(terminal.Visible(280).at(0).part.has_value());
    }

    // A page below a full-screen program is not gone, or it would load again afterwards.
    void RichPlacementTests::KeepsWhatIsOnTheOtherScreen()
    {
        SmallTerminal terminal{ { .rows = 6, .columns = 20 } };
        terminal.Feed(registers(id, R"({"type":"url","text":"x","host":"desk","url":"http://a.example/"})"));
        terminal.Feed(std::wstring{ L"\x1b]6473;0;p;i=" } + id + L";r=4;c=10\x1b\\");
        const auto serial = terminal.Visible().at(0).serial;
        VERIFY_IS_TRUE(terminal.Visible().at(0).part.has_value());

        terminal.Feed(L"\x1b[?1049h\x1b[2J");
        VERIFY_ARE_EQUAL(1u, terminal.Visible().size());
        VERIFY_ARE_EQUAL(serial, terminal.Visible().at(0).serial);
        VERIFY_IS_TRUE(terminal.Visible().at(0).away);
        VERIFY_IS_FALSE(terminal.Visible().at(0).part.has_value());

        terminal.Feed(L"\x1b[?1049l");
        VERIFY_ARE_EQUAL(serial, terminal.Visible().at(0).serial);
        VERIFY_IS_FALSE(terminal.Visible().at(0).away);
        VERIFY_IS_TRUE(terminal.Visible().at(0).part.has_value());
    }

    void RichPlacementTests::DrawsNoPictureThatIsTooLarge()
    {
        const auto png = [](const uint32_t width, const uint32_t height) {
            std::string out{ "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16 };
            for (const auto side : { width, height })
            {
                for (const auto shift : { 24, 16, 8, 0 })
                {
                    out.push_back(static_cast<char>(side >> shift & 0xFF));
                }
            }
            return out;
        };
        VERIFY_IS_TRUE(RP::PngFits(png(1, 1)));
        VERIFY_IS_TRUE(RP::PngFits(png(3840, 2160)));
        VERIFY_IS_TRUE(RP::PngFits(png(4096, 2304)));
        VERIFY_IS_FALSE(RP::PngFits(png(4096, 2305)));
        VERIFY_IS_FALSE(RP::PngFits(png(16000, 16000)));
        VERIFY_IS_FALSE(RP::PngFits(png(0xFFFFFFFF, 0xFFFFFFFF)));
        VERIFY_IS_FALSE(RP::PngFits(png(0, 100)));
        VERIFY_IS_FALSE(RP::PngFits(png(100, 100).substr(0, 20)));
        VERIFY_IS_FALSE(RP::PngFits("GIF89a, and then some more of it"));
        VERIFY_IS_FALSE(RP::PngFits(""));
    }

    // What a page asks to open is shown in a question, like what a program sends.
    void RichPlacementTests::ShowsOnlyPlainAddresses()
    {
        for (const auto url : { L"https://example.com/", L"http://localhost:3000/a?b=c#d", L"https://xn--bcher-kva.example/%C3%BC", L"http://[::1]:8080" })
        {
            VERIFY_IS_TRUE(RP::IsPlainAddress(url), url);
        }
        for (const auto url : { L"", L"example.com", L"ftp://example.com/", L"https://", L"https:///a", L"https://bank.example@evil.example/", L"https://b\u00fccher.example/", L"https://example.com/\u202egnp.exe", L"https://example.com/a b" })
        {
            VERIFY_IS_FALSE(RP::IsPlainAddress(url), url);
        }
        VERIFY_IS_FALSE(RP::IsPlainAddress(L"https://example.com/" + std::wstring(2048, L'a')));
    }

    void RichPlacementTests::ForgetsTheOldestThatIsNotPlaced()
    {
        SmallTerminal terminal{ {} };
        const auto name = [](const int n) { return fmt::format(L"{:032x}", n); };
        for (auto i = 0; i < 33; i++)
        {
            terminal.Feed(registers(name(i), R"({"type":"url","text":"x","host":"desk","url":"http://a.example/"})"));
            if (i == 0)
            {
                terminal.Feed(L"\x1b]6473;0;p;i=" + name(0) + L";r=1;c=1\x1b\\");
            }
        }
        const auto registered = terminal.Host().Registered();
        VERIFY_ARE_EQUAL(32u, gsl::narrow_cast<unsigned>(registered.size()));
        VERIFY_IS_TRUE(registered.contains(name(0)), L"it is placed");
        VERIFY_IS_FALSE(registered.contains(name(1)));
        VERIFY_IS_TRUE(registered.contains(name(2)));
    }

    void RichPlacementTests::DropsWhatIsNeverFinished()
    {
        SmallTerminal terminal{ {} };
        auto& host = terminal.Host();
        struct NoGrid final : RP::Grid
        {
            int Rows() const override { return 24; }
            int Columns() const override { return 80; }
            std::pair<int, int> Cursor() const override { return {}; }
            bool IsAlternate() const override { return false; }
            bool IsBlank(int, int, int, int) const override { return true; }
            std::shared_ptr<PageAnchor> Attach(int, int) override { return nullptr; }
            void EachAnchor(int, int, const std::function<void(const PageAnchor*, int)>&) const override {}
        } grid;
        const auto piece = [](const int n) { return std::wstring{ L"0;r;i=" } + id + L";n=" + std::to_wstring(n) + L";s=meta;m=1;a=1:IAAA"; };

        VERIFY_ARE_EQUAL(std::wstring{}, host.Receive(piece(0), grid, 1000));
        VERIFY_ARE_EQUAL(std::wstring{}, host.Receive(piece(1), grid, 31'000));
        VERIFY_ARE_EQUAL(std::wstring{ L"\x1bP6473z0;r;i=" } + id + L";e=ELOST;n=0\x1b\\", host.Receive(piece(2), grid, 61'001));
    }

    void RichPlacementTests::ClosedOnesStayClosed()
    {
        SmallTerminal terminal{ {} };
        terminal.Feed(registers(id, R"({"type":"text/html","text":"x","host":"desk","size":3})", "abc"));
        VERIFY_ARE_EQUAL(std::string{ "abc" }, terminal.Host().Registered().begin()->second->body);
        const auto place = std::wstring{ L"\x1b]6473;0;p;i=" } + id + L";r=4;c=10;a=1\x1b\\";
        terminal.Feed(place);
        terminal.Replies();

        const auto first = terminal.Visible().at(0).serial;
        terminal.Host().SetShowing(first, RP::Showing::Live);
        terminal.Feed(place);
        VERIFY_ARE_EQUAL(first, terminal.Visible().at(0).serial, L"placed again, it is the same page");
        VERIFY_IS_FALSE(terminal.Visible().at(0).blank, L"there is a page over it");
        VERIFY_IS_TRUE(terminal.Replies().at(0).ends_with(L";s=live\x1b\\"));

        terminal.Host().Close(first);
        VERIFY_IS_TRUE(terminal.Host().Empty());
        terminal.Feed(place);
        VERIFY_ARE_NOT_EQUAL(first, terminal.Visible().at(0).serial);
    }
}
