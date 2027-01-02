// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"

#include <PublicProxy.h>

using namespace WEX::Logging;
using namespace WEX::TestExecution;
using namespace WEX::Common;
using ::Microsoft::Terminal::PublicProxy::ReadHead;
using ::Microsoft::Terminal::PublicProxy::Request;

namespace ControlUnitTests
{
    class PublicProxyTests
    {
        TEST_CLASS(PublicProxyTests);
        TEST_METHOD(ReadsWhatABrowserAsksFor);
        TEST_METHOD(RefusesWhatIsNone);
    };

    void PublicProxyTests::ReadsWhatABrowserAsksFor()
    {
        const auto same = [](const std::string_view head, const Request& want) {
            const auto got = ReadHead(head);
            VERIFY_IS_TRUE(got.has_value(), til::u8u16(head).c_str());
            VERIFY_ARE_EQUAL(want.tunnel, got->tunnel);
            VERIFY_ARE_EQUAL(want.host, got->host);
            VERIFY_ARE_EQUAL(want.port, got->port);
            VERIFY_ARE_EQUAL(want.head, got->head);
        };
        same("CONNECT example.com:443 HTTP/1.1\r\nHost: example.com:443\r\n\r\n", { true, L"example.com", 443, "" });
        same("CONNECT [2606:4700::1]:8443 HTTP/1.1\r\n\r\n", { true, L"[2606:4700::1]", 8443, "" });
        same("GET http://example.com/a?b=c HTTP/1.1\r\nHost: example.com\r\nProxy-Connection: keep-alive\r\nAccept: */*\r\n\r\n",
             { false, L"example.com", 80, "GET /a?b=c HTTP/1.1\r\nHost: example.com\r\nAccept: */*\r\nConnection: close\r\n\r\n" });
        same("POST HTTP://example.com:8080 HTTP/1.1\r\nconnection: Upgrade\r\nContent-Length: 2\r\n\r\n",
             { false, L"example.com", 8080, "POST / HTTP/1.1\r\nContent-Length: 2\r\nConnection: close\r\n\r\n" });
        same("GET http://example.com?q HTTP/1.1\r\n\r\n", { false, L"example.com", 80, "GET /?q HTTP/1.1\r\nConnection: close\r\n\r\n" });
        same("GET http://[::1]/ HTTP/1.1\r\n\r\n", { false, L"[::1]", 80, "GET / HTTP/1.1\r\nConnection: close\r\n\r\n" });
    }

    void PublicProxyTests::RefusesWhatIsNone()
    {
        for (const auto head : {
                 "",
                 "GET / HTTP/1.1\r\n\r\n",
                 "GET http://example.com/ HTTP/1.1\r\n",
                 "GET https://example.com/ HTTP/1.1\r\n\r\n",
                 "GET ftp://example.com/ HTTP/1.1\r\n\r\n",
                 "GET http:// HTTP/1.1\r\n\r\n",
                 "GET http://a b/ HTTP/1.1\r\n\r\n",
                 "GET http://a\\b/ HTTP/1.1\r\n\r\n",
                 "GET http://user@example.com/ HTTP/1.1\r\n\r\n",
                 "GET http://example.com:0/ HTTP/1.1\r\n\r\n",
                 "GET http://example.com:65536/ HTTP/1.1\r\n\r\n",
                 "GET http://example.com:+80/ HTTP/1.1\r\n\r\n",
                 "GET http://example.com/ SPDY/3\r\n\r\n",
                 "CONNECT example.com HTTP/1.1\r\n\r\n",
                 "CONNECT :443 HTTP/1.1\r\n\r\n",
                 " http://example.com/ HTTP/1.1\r\n\r\n" })
        {
            VERIFY_IS_FALSE(ReadHead(head).has_value(), til::u8u16(head).c_str());
        }
    }
}
