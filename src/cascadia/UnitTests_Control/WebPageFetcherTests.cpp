// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include "../TerminalApp/WebPageFetcher.h"

#include <functional>
#include <mutex>
#include <thread>

using namespace WEX::Common;
using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace Microsoft::Terminal::WebLinks;
using namespace std::chrono_literals;

namespace ControlUnitTests
{
    // What the fetcher sends and where it stops, against a server on this machine.
    // Nothing here leaves the machine.
    class WebPageFetcherTests
    {
        BEGIN_TEST_CLASS(WebPageFetcherTests)
        END_TEST_CLASS()

        TEST_METHOD(AsksBeforeTheNetwork);
        TEST_METHOD(ReadsAPageAndSendsNothingElse);
        TEST_METHOD(ConnectsToTheAddressThatWasChecked);
        TEST_METHOD(NeverSignsIn);
        TEST_METHOD(CertificatesCauseNoRequests);
        TEST_METHOD(FollowsFewRedirects);
        TEST_METHOD(RedirectsObeyTheSameRules);
        TEST_METHOD(RedirectsElsewhereAreAskedAbout);
        TEST_METHOD(NeighboursAreNotPublic);
        TEST_METHOD(StopsReadingAfterTheHead);
        TEST_METHOD(StopsAtTheLimit);
        TEST_METHOD(StopsAtTheDeadline);
        TEST_METHOD(SaysWhyThereIsNoAnswer);
        TEST_METHOD(OnlyReadsWhatWasAskedFor);
        TEST_METHOD(ReadsAFileThatCanBeShown);
        TEST_METHOD(KnowsWhatAnAnswerIs);
        TEST_METHOD(PicturesMayHoldAKey);
        TEST_METHOD(PicturesStayOffTheNetwork);
    };

    // Answers every connection with what "answer" makes of the request.
    struct Server
    {
        SOCKET listener{ INVALID_SOCKET };
        uint16_t port{ 0 };
        std::mutex lock;
        std::vector<std::string> requests;
        std::thread thread;
        std::function<void(SOCKET, const std::string&)> answer;

        explicit Server(std::function<void(SOCKET, const std::string&)> how) :
            answer{ std::move(how) }
        {
            WSADATA data{};
            WSAStartup(MAKEWORD(2, 2), &data);
            listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            sockaddr_in local{};
            local.sin_family = AF_INET;
            local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            int size = sizeof(local);
            VERIFY_ARE_EQUAL(0, bind(listener, reinterpret_cast<sockaddr*>(&local), size));
            VERIFY_ARE_EQUAL(0, listen(listener, 16));
            getsockname(listener, reinterpret_cast<sockaddr*>(&local), &size);
            port = ntohs(local.sin_port);
            thread = std::thread{ [this]() {
                while (true)
                {
                    const auto client = accept(listener, nullptr, nullptr);
                    if (client == INVALID_SOCKET)
                    {
                        return;
                    }
                    std::string request;
                    char buffer[4096];
                    while (request.find("\r\n\r\n") == request.npos)
                    {
                        const auto count = recv(client, buffer, sizeof(buffer), 0);
                        if (count <= 0)
                        {
                            break;
                        }
                        request.append(buffer, count);
                    }
                    {
                        const std::scoped_lock guard{ lock };
                        requests.push_back(request);
                    }
                    answer(client, request);
                    shutdown(client, SD_BOTH);
                    closesocket(client);
                }
            } };
        }

        ~Server()
        {
            closesocket(listener);
            thread.join();
        }

        std::vector<std::string> Seen()
        {
            const std::scoped_lock guard{ lock };
            return requests;
        }

        Address At(const std::wstring& path) const
        {
            return *Parse(L"http://127.0.0.1:" + std::to_wstring(port) + path);
        }
    };

    static bool Say(const SOCKET client, const std::string_view text)
    {
        return send(client, text.data(), static_cast<int>(text.size()), 0) == static_cast<int>(text.size());
    }

    static void Page(const SOCKET client, const std::string& body, const std::string& extra = {})
    {
        Say(client, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + extra + "\r\n" + body);
    }

    static Reply Fetch(const Address& address, const bool allowNetwork = true, const std::chrono::milliseconds time = 5000ms, const size_t limit = 384 * 1024, const Want want = Want::Page)
    {
        return Get(address, want, allowNetwork, std::chrono::steady_clock::now() + time, limit);
    }

    static void VerifyOutcome(const Outcome expected, const Reply& reply)
    {
        VERIFY_ARE_EQUAL(static_cast<int>(expected), static_cast<int>(reply.outcome));
    }

    void WebPageFetcherTests::AsksBeforeTheNetwork()
    {
        Server server{ [](const SOCKET client, const std::string&) { Page(client, "<title>x</title>"); } };
        VerifyOutcome(Outcome::OnNetwork, Fetch(server.At(L"/"), false));
        // Other ways to write the same machine.
        for (const auto host : { L"localhost", L"2130706433", L"0x7f000001", L"127.1", L"[::1]", L"[::ffff:127.0.0.1]" })
        {
            const auto address = Parse(L"http://" + std::wstring{ host } + L":" + std::to_wstring(server.port) + L"/");
            VerifyOutcome(Outcome::OnNetwork, Fetch(*address, false));
        }
        VERIFY_ARE_EQUAL(size_t{ 0 }, server.Seen().size());
    }

    void WebPageFetcherTests::ReadsAPageAndSendsNothingElse()
    {
        Server server{ [](const SOCKET client, const std::string&) { Page(client, "<head><title>Hello</title></head>", "Set-Cookie: a=b; Path=/\r\n"); } };
        const auto reply = Fetch(server.At(L"/journal?p=1#part"));
        VerifyOutcome(Outcome::Answered, reply);
        VERIFY_ARE_EQUAL(200, static_cast<int>(reply.status));
        VERIFY_ARE_EQUAL(std::string{ "text/html" }, reply.contentType);
        VERIFY_ARE_EQUAL(std::wstring{ L"Hello" }, ParseHead(DecodePage(reply.body, reply.contentTypeFull)).title);

        // The cookie from the first answer does not come back.
        Fetch(server.At(L"/journal?p=1"));
        const auto seen = server.Seen();
        VERIFY_ARE_EQUAL(size_t{ 2 }, seen.size());
        for (const auto& request : seen)
        {
            const auto lower = details::LowerAscii(request);
            VERIFY_IS_TRUE(lower.starts_with("get /journal?p=1 http/1.1\r\n"));
            VERIFY_IS_TRUE(lower.find("\r\ncookie:") == lower.npos);
            VERIFY_IS_TRUE(lower.find("\r\nreferer:") == lower.npos);
            VERIFY_IS_TRUE(lower.find("authorization:") == lower.npos);
            VERIFY_IS_TRUE(lower.find("part") == lower.npos);
        }
    }

    void WebPageFetcherTests::ConnectsToTheAddressThatWasChecked()
    {
        Server server{ [](const SOCKET client, const std::string&) { Page(client, "<title>x</title>"); } };
        // The name does not exist, so reaching the server proves that the name was
        // not looked up again.
        const auto address = *Parse(L"http://pages.example.invalid:" + std::to_wstring(server.port) + L"/");
        const auto hop = details::Ask(address, L"127.0.0.1", Want::Page, 1024, {}, std::chrono::steady_clock::now() + 5s);
        VERIFY_IS_TRUE(hop.answered);
        const auto seen = server.Seen();
        VERIFY_ARE_EQUAL(size_t{ 1 }, seen.size());
        VERIFY_IS_TRUE(seen[0].find("Host: pages.example.invalid") != std::string::npos);
    }

    void WebPageFetcherTests::NeverSignsIn()
    {
        for (const auto scheme : { "NTLM", "Negotiate", "Basic realm=\"x\"" })
        {
            Server server{ [&](const SOCKET client, const std::string&) {
                Say(client, "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: " + std::string{ scheme } + "\r\nContent-Length: 0\r\n\r\n");
            } };
            const auto reply = Fetch(server.At(L"/"));
            VERIFY_ARE_EQUAL(401, static_cast<int>(reply.status));
            VERIFY_ARE_EQUAL(size_t{ 1 }, server.Seen().size());
        }
    }

    // A certificate names an address where Windows may look for its issuer, and that can
    // be any machine. A request that cannot be told to leave it alone is not sent, so what
    // is tested is that this Windows can be told.
    void WebPageFetcherTests::CertificatesCauseNoRequests()
    {
        const details::Handle session{ WinHttpOpen(L"test", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC) };
        const details::Handle connection{ WinHttpConnect(session.value, L"pages.example.invalid", 443, 0) };
        const details::Handle request{ WinHttpOpenRequest(connection.value, L"GET", L"/", nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) };
        VERIFY_IS_NOT_NULL(request.value);
        VERIFY_IS_TRUE(details::Restrict(request.value, true, L"127.0.0.1"));
        VERIFY_IS_FALSE(details::Restrict(nullptr, true, L"127.0.0.1"));
    }

    void WebPageFetcherTests::FollowsFewRedirects()
    {
        // "/3" goes to "/2", then "/1", then the page.
        Server server{ [](const SOCKET client, const std::string& request) {
            const auto step = std::atoi(request.c_str() + 5);
            if (step == 0)
            {
                Page(client, "<title>End</title>");
                return;
            }
            Say(client, "HTTP/1.1 302 Found\r\nSet-Cookie: a=b\r\nLocation: /" + std::to_string(step - 1) + "\r\nContent-Length: 0\r\n\r\n");
        } };
        const auto reply = Fetch(server.At(L"/5"));
        VerifyOutcome(Outcome::Answered, reply);
        VERIFY_ARE_EQUAL(std::wstring{ L"/0" }, reply.address.path);
        VERIFY_ARE_EQUAL(size_t{ 6 }, server.Seen().size());
        for (const auto& request : server.Seen())
        {
            VERIFY_IS_TRUE(request.find("Cookie") == request.npos);
        }
        VerifyOutcome(Outcome::Refused, Fetch(server.At(L"/6")));
    }

    void WebPageFetcherTests::PicturesMayHoldAKey()
    {
        std::string target;
        Server server{ [&](const SOCKET client, const std::string& request) {
            Say(client, request.starts_with("GET /go") ? "HTTP/1.1 302 Found\r\nLocation: " + target + "\r\nContent-Length: 0\r\n\r\n" : std::string{ "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 4\r\n\r\n1234" });
        } };
        const auto picture = [&](const Address& address) { return Fetch(address, true, 5000ms, 1000, Want::Picture); };
        const auto signedAddress = server.At(L"/p/9f86d081884c7d659a2feaa0c55ad015.png?token=abc&signature=xyz");
        VerifyOutcome(Outcome::Refused, Fetch(signedAddress));
        VERIFY_ARE_EQUAL(size_t{ 0 }, server.Seen().size());
        VERIFY_ARE_EQUAL(std::string{ "1234" }, picture(signedAddress).body);
        target = "/p.png?token=abc";
        VERIFY_ARE_EQUAL(std::string{ "1234" }, picture(server.At(L"/go")).body);

        // A name and password are never sent, wherever they come from.
        const auto seen = server.Seen().size();
        VerifyOutcome(Outcome::Refused, picture(*Parse(L"http://name:word@127.0.0.1:" + std::to_wstring(server.port) + L"/p.png")));
        VERIFY_ARE_EQUAL(seen, server.Seen().size());
        target = "//name:word@127.0.0.1:" + std::to_string(server.port) + "/p.png";
        VerifyOutcome(Outcome::Refused, picture(server.At(L"/go")));
        VERIFY_ARE_EQUAL(seen + 1, server.Seen().size());
    }

    void WebPageFetcherTests::PicturesStayOffTheNetwork()
    {
        Server other{ [](const SOCKET client, const std::string&) { Say(client, "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 4\r\n\r\n1234"); } };
        const auto there = std::to_string(other.port);
        Server server{ [&](const SOCKET client, const std::string&) {
            Say(client, "HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:" + there + "/p.png\r\nContent-Length: 0\r\n\r\n");
        } };
        VerifyOutcome(Outcome::OnNetwork, Fetch(other.At(L"/p.png"), false, 5000ms, 1000, Want::Picture));
        VerifyOutcome(Outcome::Refused, Fetch(server.At(L"/p.png"), true, 5000ms, 1000, Want::Picture));
        VERIFY_ARE_EQUAL(size_t{ 0 }, other.Seen().size());

        const auto page = *Parse(L"http://nas.local:8080/album");
        const auto away = *Parse(L"https://example.com/album");
        const auto own = *Parse(L"http://nas.local:8080/1.png");
        VERIFY_IS_TRUE(PictureMayUseNetwork(true, page, page, own));
        VERIFY_IS_FALSE(PictureMayUseNetwork(false, page, page, own));
        VERIFY_IS_FALSE(PictureMayUseNetwork(true, page, page, *Parse(L"http://router.local:8080/1.png")));
        VERIFY_IS_FALSE(PictureMayUseNetwork(true, page, page, *Parse(L"http://nas.local/1.png")));
        // The page moved to the internet, and the yes does not move with it.
        VERIFY_IS_FALSE(PictureMayUseNetwork(true, page, away, *Parse(L"https://example.com/1.png")));
        VERIFY_IS_FALSE(PictureMayUseNetwork(true, page, away, own));
    }

    void WebPageFetcherTests::RedirectsObeyTheSameRules()
    {
        Server other{ [](const SOCKET client, const std::string&) { Page(client, "<title>secret</title>"); } };
        std::string target;
        Server server{ [&](const SOCKET client, const std::string&) {
            Say(client, "HTTP/1.1 302 Found\r\nLocation: " + target + "\r\nContent-Length: 0\r\n\r\n");
        } };
        const auto port = std::to_string(other.port);
        // Saying yes to one machine on the network is not a yes to the next.
        for (const auto& to : { "http://127.0.0.1:" + port + "/", "http://127.0.0.2:" + port + "/", "http://localhost:" + port + "/", "http://[::1]:" + port + "/", std::string{ "http://169.254.169.254/latest" }, std::string{ "/?token=abc" }, std::string{ "file:///C:/a.txt" }, std::string{ "//name:word@example.com/" } })
        {
            target = to;
            VerifyOutcome(Outcome::Refused, Fetch(server.At(L"/")));
        }
        VERIFY_ARE_EQUAL(size_t{ 0 }, other.Seen().size());
    }

    void WebPageFetcherTests::RedirectsElsewhereAreAskedAbout()
    {
        // The name does not exist, so only being asked about it can stop this.
        Server server{ [](const SOCKET client, const std::string&) {
            Say(client, "HTTP/1.1 302 Found\r\nLocation: http://pages.example.invalid.example/x\r\nContent-Length: 0\r\n\r\n");
        } };
        std::vector<std::wstring> asked;
        const auto reply = Get(server.At(L"/"), Want::Page, true, std::chrono::steady_clock::now() + 5s, 1024, {}, [&](const Address& next) {
            asked.push_back(next.host);
            return false;
        });
        VerifyOutcome(Outcome::NotAsked, reply);
        VERIFY_ARE_EQUAL(std::wstring{ L"pages.example.invalid.example" }, reply.address.host);
        VERIFY_ARE_EQUAL(size_t{ 1 }, asked.size());

        VERIFY_IS_TRUE(SameSite(L"example.com", L"www.example.com"));
        VERIFY_IS_TRUE(SameSite(L"www.example.com", L"example.com"));
        VERIFY_IS_FALSE(SameSite(L"example.com", L"cdn.example.com"));
        VERIFY_IS_FALSE(SameSite(L"example.com", L"wwwexample.com"));
    }

    void WebPageFetcherTests::NeighboursAreNotPublic()
    {
        const auto route = [](const bool v6, const uint8_t length, const bool router) {
            MIB_IPFORWARD_ROW2 row{};
            row.NextHop.si_family = v6 ? AF_INET6 : AF_INET;
            row.DestinationPrefix.PrefixLength = length;
            if (router && v6)
            {
                row.NextHop.Ipv6.sin6_addr.u.Byte[0] = 0xfe;
            }
            else if (router)
            {
                row.NextHop.Ipv4.sin_addr.s_addr = htonl(0xc0a80101);
            }
            return details::NextDoor(row);
        };
        VERIFY_IS_TRUE(route(true, 64, false));
        VERIFY_IS_TRUE(route(true, 128, false)); // this machine
        VERIFY_IS_TRUE(route(false, 24, false));
        VERIFY_IS_FALSE(route(true, 0, true));
        VERIFY_IS_FALSE(route(false, 0, true));
        VERIFY_IS_FALSE(route(false, 24, true));
        // A VPN that takes everything.
        VERIFY_IS_FALSE(route(false, 0, false));
        VERIFY_IS_FALSE(route(false, 1, false));
        VERIFY_IS_FALSE(route(true, 3, false));

        sockaddr_in self{};
        self.sin_family = AF_INET;
        self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        VERIFY_IS_TRUE(details::IsNeighbour(reinterpret_cast<const sockaddr*>(&self)));
    }

    void WebPageFetcherTests::StopsReadingAfterTheHead()
    {
        std::atomic<size_t> sent{ 0 };
        Server server{ [&](const SOCKET client, const std::string&) {
            Say(client, "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<head><title>Hello</title></head>");
            const std::string more(64 * 1024, 'x');
            for (auto i = 0; i < 1024 && Say(client, more); ++i)
            {
                sent += more.size();
            }
        } };
        const auto reply = Fetch(server.At(L"/"));
        VerifyOutcome(Outcome::Answered, reply);
        VERIFY_IS_TRUE(reply.body.size() <= 32 * 1024);
        VERIFY_IS_TRUE(sent < size_t{ 32 } * 1024 * 1024);
    }

    void WebPageFetcherTests::StopsAtTheLimit()
    {
        Server server{ [&](const SOCKET client, const std::string&) {
            Say(client, "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<head>");
            const std::string more(64 * 1024, 'x');
            for (auto i = 0; i < 1024 && Say(client, more); ++i)
            {
            }
        } };
        const auto reply = Fetch(server.At(L"/"), true, 5000ms, 100'000);
        VerifyOutcome(Outcome::Answered, reply);
        VERIFY_IS_TRUE(reply.cut);
        VERIFY_ARE_EQUAL(size_t{ 100'000 }, reply.body.size());
    }

    void WebPageFetcherTests::StopsAtTheDeadline()
    {
        // One byte at a time never makes a single wait too long.
        Server server{ [&](const SOCKET client, const std::string&) {
            for (auto i = 0; i < 100 && Say(client, i ? "x" : "HTTP/1.1 200 OK\r\nX: "); ++i)
            {
                std::this_thread::sleep_for(50ms);
            }
        } };
        const auto start = std::chrono::steady_clock::now();
        VerifyOutcome(Outcome::NoAnswer, Fetch(server.At(L"/"), true, 500ms));
        VERIFY_IS_TRUE(std::chrono::steady_clock::now() - start < 2s);
    }

    void WebPageFetcherTests::SaysWhyThereIsNoAnswer()
    {
        const auto why = [](const Failure expected, const Reply& reply) {
            VerifyOutcome(Outcome::NoAnswer, reply);
            VERIFY_ARE_EQUAL(static_cast<int>(expected), static_cast<int>(reply.failure));
        };

        Server silent{ [](const SOCKET, const std::string&) { std::this_thread::sleep_for(700ms); } };
        why(Failure::TimedOut, Fetch(silent.At(L"/"), true, 300ms));

        Server rude{ [](const SOCKET, const std::string&) {} };
        why(Failure::Other, Fetch(rude.At(L"/")));

        // A part of a name has at most 63 letters, so nobody has to be asked about it.
        why(Failure::NoSuchSite, Fetch(*Parse(L"https://this-name-is-longer-than-the-sixty-three-letters-a-part-may-have.example/")));

        uint16_t closed = 0;
        {
            Server gone{ [](const SOCKET, const std::string&) {} };
            closed = gone.port;
        }
        why(Failure::Refused, Fetch(*Parse(L"http://127.0.0.1:" + std::to_wstring(closed) + L"/")));

        VERIFY_ARE_EQUAL(static_cast<int>(Failure::Certificate), static_cast<int>(details::FailureOf(ERROR_WINHTTP_SECURE_FAILURE)));

        Server open{ [](const SOCKET client, const std::string&) { Page(client, "<title>x</title>"); } };
        VERIFY_ARE_EQUAL(static_cast<int>(Failure::None), static_cast<int>(Fetch(open.At(L"/")).failure));
    }

    void WebPageFetcherTests::OnlyReadsWhatWasAskedFor()
    {
        Server server{ [&](const SOCKET client, const std::string& request) {
            const std::string type = request.starts_with("GET /zip") ? "application/zip" : request.starts_with("GET /big") ? "image/jpeg\r\nContent-Length: 90000000" :
                                                                                                                              "image/png";
            Say(client, "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\n\r\n0123456789");
        } };
        const auto zip = Fetch(server.At(L"/zip"));
        VERIFY_ARE_EQUAL(std::string{ "application/zip" }, zip.contentType);
        VERIFY_ARE_EQUAL(size_t{ 0 }, zip.body.size());

        VERIFY_ARE_EQUAL(size_t{ 10 }, Fetch(server.At(L"/png"), true, 5000ms, 1000, Want::Picture).body.size());
        const auto big = Fetch(server.At(L"/big"), true, 5000ms, 1000, Want::Picture);
        VERIFY_IS_TRUE(big.cut);
        VERIFY_ARE_EQUAL(size_t{ 0 }, big.body.size());
        // A picture that says nothing about its size stops at the limit.
        VERIFY_IS_TRUE(Fetch(server.At(L"/png"), true, 5000ms, 5, Want::Picture).cut);
    }

    void WebPageFetcherTests::ReadsAFileThatCanBeShown()
    {
        // The head of a page ends the reading. In a text the same words are only words.
        const std::string text = "# Links\n\n`</head>` and `<body>` are tags.\n" + std::string(40'000, 'x');
        Server server{ [&](const SOCKET client, const std::string& request) {
            const std::string type = request.starts_with("GET /links.md") ? "text/markdown; charset=utf-8" :
                                     request.starts_with("GET /raw.md")   ? "application/octet-stream" :
                                     request.starts_with("GET /raw.bin")  ? "application/octet-stream" :
                                     request.starts_with("GET /big.png")  ? "image/png\r\nContent-Length: 90000000" :
                                                                            "image/png";
            Say(client, "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\n\r\n" + text);
        } };
        const auto whole = Fetch(server.At(L"/links.md"));
        VerifyOutcome(Outcome::Answered, whole);
        VERIFY_ARE_EQUAL(text.size(), whole.body.size());
        VERIFY_IS_FALSE(whole.cut);
        VERIFY_ARE_EQUAL(text.size(), Fetch(server.At(L"/raw.md")).body.size());
        VERIFY_ARE_EQUAL(size_t{ 0 }, Fetch(server.At(L"/raw.bin")).body.size());

        const auto part = Fetch(server.At(L"/links.md"), true, 5000ms, 1000);
        VERIFY_ARE_EQUAL(size_t{ 1000 }, part.body.size());
        VERIFY_IS_TRUE(part.cut);

        // A picture has a limit of its own, and one that is over it is not begun.
        VERIFY_ARE_EQUAL(text.size(), Fetch(server.At(L"/small.png"), true, 5000ms, 1000).body.size());
        const auto big = Fetch(server.At(L"/big.png"));
        VERIFY_IS_TRUE(big.cut);
        VERIFY_ARE_EQUAL(size_t{ 0 }, big.body.size());

        // The same rules as for a page: nothing is sent into the network without a yes.
        VerifyOutcome(Outcome::OnNetwork, Fetch(server.At(L"/links.md"), false));
    }

    void WebPageFetcherTests::KnowsWhatAnAnswerIs()
    {
        const auto is = [](const Content expected, const std::string_view type, const std::wstring_view path) {
            VERIFY_ARE_EQUAL(static_cast<int>(expected), static_cast<int>(ContentOf(type, path)), WEX::Common::String().Format(L"%hs %s", std::string{ type }.c_str(), std::wstring{ path }.c_str()));
        };
        is(Content::Html, "text/html", L"/notes.md");
        is(Content::Html, "application/xhtml+xml", L"/");
        is(Content::Text, "text/markdown", L"/links.md");
        is(Content::Text, "text/plain", L"/");
        is(Content::Text, "application/json", L"/api/items");
        is(Content::Text, "application/problem+json", L"/api/items");
        is(Content::Text, "image/svg+xml", L"/logo.svg");
        is(Content::Picture, "image/png", L"/a.png");
        is(Content::Text, "application/octet-stream", L"/raw/README.MD");
        is(Content::Text, "", L"/build.log");
        is(Content::Other, "", L"/build");
        is(Content::Other, "application/octet-stream", L"/setup.exe");
        is(Content::Other, "application/zip", L"/notes.md");
        is(Content::Other, "application/pdf", L"/a.pdf");
        is(Content::Other, "video/mp4", L"/a.mp4");
    }
}
