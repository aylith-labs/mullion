// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Details of web pages for the link card. Whether an address may be asked for is
// decided in inc/WebAddress.h and how it is asked in WebPageFetcher.h; this keeps
// the answers and turns them into a preview.

#include "pch.h"
#include "HyperlinkPreviewService.h"
#include "LinkCardData.h"
#include "WebPageFetcher.h"
#include "../inc/FileIcons.h"
#include "../inc/PictureSize.h"
#include "../Reader/Reader.h"

#include <future>
#include <winrt/Windows.Storage.Streams.h>

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;
using namespace std::chrono_literals;

namespace winrt::TerminalApp::implementation
{
    namespace Control = winrt::Microsoft::Terminal::Control;
    namespace Model = winrt::Microsoft::Terminal::Settings::Model;
    namespace Web = ::Microsoft::Terminal::WebLinks;
    using Control::HyperlinkWebState;
    using winrt::Windows::Storage::Streams::IBuffer;

    namespace
    {
        // Pointing at one link on the way to another asks for nothing.
        constexpr auto HoverDelay = 300ms;
        constexpr auto KeepFor = std::chrono::hours{ 24 };
        constexpr auto KeepFailureFor = 1min;
        // A file is shown as it is, and somebody may be writing it.
        constexpr auto KeepFileFor = 10min;
        constexpr auto FileIsNewFor = 20s;
        constexpr size_t MaxPages = 300;
        constexpr size_t MaxImageBytes = 32 * 1024 * 1024;
        // A small file can hold a picture that takes gigabytes to show.
        constexpr uint64_t MaxPixels = 40'000'000;
        constexpr uint64_t MaxIconPixels = 2048 * 2048;
        // What the card itself decodes, see LinkCard::_fetchPicture.
        constexpr uint64_t MaxFilePixels = 16'000'000;

        struct WebPage
        {
            HyperlinkWebState State{ HyperlinkWebState::NoAnswer };
            Web::Failure Failure{ Web::Failure::Other }; // for NoAnswer
            Web::Address Asked;
            Web::Address Final;
            Web::PageHead Head;
            std::string ContentType;
            uint64_t Length{ 0 };
            // What the address is, when that is a text or a picture and not a page.
            std::wstring Text;
            bool IsText{ false };
            bool Local{ false };
            // For NotAsked, when the address led to Final and nobody said yes to that:
            // the hosts somebody did say yes to on the way, and whether the first was on
            // the user's own network.
            std::vector<std::wstring> Agreed;
            bool AgreedNetwork{ false };
            bool ImagesPending{ false };
            IBuffer Icon{ nullptr };
            IBuffer Picture{ nullptr };
            int32_t PictureWidth{ 0 };
            int32_t PictureHeight{ 0 };
            size_t ImageBytes{ 0 };
            std::chrono::steady_clock::time_point At{ std::chrono::steady_clock::now() };

            bool Fresh() const
            {
                using Duration = std::chrono::steady_clock::duration;
                return Age() < (State == HyperlinkWebState::NoAnswer ? Duration{ KeepFailureFor } : State == HyperlinkWebState::File ? Duration{ KeepFileFor } : Duration{ KeepFor });
            }

            std::chrono::steady_clock::duration Age() const
            {
                return std::chrono::steady_clock::now() - At;
            }
        };
        using WebPagePtr = std::shared_ptr<const WebPage>;

        // For every window, and only in memory: which pages somebody pointed at is
        // not written to disk.
        struct WebPages
        {
            std::mutex Lock;
            std::map<std::wstring, WebPagePtr> Kept;
            // Set when the request under way for a key has ended.
            std::map<std::wstring, std::shared_ptr<wil::unique_event>> Flights;

            WebPagePtr Find(const std::wstring& key)
            {
                const std::scoped_lock guard{ Lock };
                const auto found = Kept.find(key);
                return found != Kept.end() && found->second->Fresh() ? found->second : nullptr;
            }

            void Keep(const std::wstring& key, WebPagePtr page)
            {
                const std::scoped_lock guard{ Lock };
                if (Kept.size() >= MaxPages)
                {
                    Kept.clear();
                }
                if (page->ImageBytes)
                {
                    auto total = page->ImageBytes;
                    for (const auto& [other, kept] : Kept)
                    {
                        total += other == key ? 0 : kept->ImageBytes;
                    }
                    if (total > MaxImageBytes)
                    {
                        std::erase_if(Kept, [](const auto& kept) { return kept.second->ImageBytes > 0; });
                    }
                }
                Kept[key] = std::move(page);
            }

            // True for the one that has to ask. Everybody else waits on the event.
            std::pair<bool, std::shared_ptr<wil::unique_event>> Join(const std::wstring& key)
            {
                const std::scoped_lock guard{ Lock };
                auto& flight = Flights[key];
                if (flight)
                {
                    return { false, flight };
                }
                flight = std::make_shared<wil::unique_event>(wil::EventOptions::ManualReset);
                return { true, flight };
            }

            void Land(const std::wstring& key)
            {
                const std::scoped_lock guard{ Lock };
                if (const auto found = Flights.find(key); found != Flights.end())
                {
                    found->second->SetEvent();
                    Flights.erase(found);
                }
            }
        };

        WebPages& Pages()
        {
            static WebPages pages;
            return pages;
        }

        // Known without looking anything up.
        bool PlainlyLocal(const Web::Address& address)
        {
            if (Web::IsLocalName(address.host))
            {
                return true;
            }
            in_addr v4{};
            in6_addr v6{};
            if (InetPtonW(AF_INET, address.host.c_str(), &v4) == 1)
            {
                return !Web::IsPublic({ reinterpret_cast<const uint8_t*>(&v4), 4 });
            }
            if (InetPtonW(AF_INET6, address.host.c_str(), &v6) == 1)
            {
                return !Web::IsPublic({ reinterpret_cast<const uint8_t*>(&v6), 16 });
            }
            return false;
        }

        std::wstring FileNameOf(const Web::Address& address)
        {
            const auto path = Web::details::Unescape(address.path);
            auto name = Web::details::Tidy(path.substr(path.find_last_of(L"/\\") + 1), 120);
            return name.empty() ? address.host : name;
        }

        // Whether a page itself can be shown, in the card.
        bool CanShowPages()
        {
            return Control::WebEmbedHost::IsAvailable();
        }

        // The name decides, and what the server says only when the name says nothing.
        std::wstring TypedName(const std::wstring& name, const std::string& contentType)
        {
            static constexpr std::array<std::pair<std::string_view, std::wstring_view>, 19> known{ {
                { "application/pdf", L"a.pdf" }, { "application/zip", L"a.zip" }, { "application/x-zip-compressed", L"a.zip" }, { "application/gzip", L"a.gz" }, { "application/json", L"a.json" }, { "text/plain", L"a.txt" }, { "text/csv", L"a.csv" }, { "text/css", L"a.css" }, { "text/xml", L"a.xml" }, { "application/xml", L"a.xml" }, { "image/png", L"a.png" }, { "image/jpeg", L"a.jpg" }, { "image/svg+xml", L"a.svg" }, { "video/mp4", L"a.mp4" }, { "text/markdown", L"a.md" }, { "application/yaml", L"a.yaml" }, { "text/yaml", L"a.yaml" }, { "text/javascript", L"a.js" }, { "application/javascript", L"a.js" },
            } };
            if (Lintel::FindFileType(name).id != L"file" || name.find(L'.') != name.npos)
            {
                return name;
            }
            for (const auto& [type, stand] : known)
            {
                if (type == contentType)
                {
                    return std::wstring{ stand };
                }
            }
            return name;
        }

        IBuffer ToBuffer(const std::string& bytes)
        {
            const winrt::Windows::Storage::Streams::Buffer buffer{ static_cast<uint32_t>(bytes.size()) };
            buffer.Length(static_cast<uint32_t>(bytes.size()));
            std::memcpy(buffer.data(), bytes.data(), bytes.size());
            return buffer;
        }

        Control::HyperlinkPreview Show(const hstring& uri, const std::optional<Web::Address>& address, const HyperlinkWebState state, const WebPagePtr& page)
        {
            Control::HyperlinkPreview preview;
            preview.SourceText(uri);
            preview.ResolvedUri(uri);
            preview.TitleUri(uri);
            preview.CardKind(Control::HyperlinkCardKind::Link);
            preview.Fields(winrt::single_threaded_vector<Control::HyperlinkPreviewField>());

            Control::HyperlinkPreviewWebPage web;
            web.State(state);
            if (state == HyperlinkWebState::NoAnswer)
            {
                web.Failure(page ? static_cast<Control::HyperlinkWebFailure>(page->Failure) : Control::HyperlinkWebFailure::Other);
            }
            const auto& at = page && state == HyperlinkWebState::NotAsked ? std::optional{ page->Final } : address;
            web.Host(at ? hstring{ at->host } : hstring{});
            web.IsLocal(state == HyperlinkWebState::OnYourNetwork || (page && page->Local));
            web.CanAllowSite(web.IsLocal() ? at.has_value() : state == HyperlinkWebState::NotAsked || state == HyperlinkWebState::NoAnswer);
            preview.WebPage(web);

            LinkCard::Values values{ { L"address", std::wstring{ uri } } };
            if (page && (state == HyperlinkWebState::Details || state == HyperlinkWebState::TitleOnly))
            {
                web.Title(hstring{ page->Head.title });
                web.SiteName(hstring{ page->Head.siteName.empty() ? page->Final.host : page->Head.siteName });
                web.Description(hstring{ page->Head.description });
                web.Icon(page->Icon);
                web.Picture(page->Picture);
                web.PictureWidth(page->PictureWidth);
                web.PictureHeight(page->PictureHeight);
                web.ImagesPending(page->ImagesPending);
                preview.Title(web.Title());
                if (CanShowPages())
                {
                    // As it was typed when that is where it is: with the part after "#".
                    preview.EmbedUrl(page->Final.Text() == page->Asked.Text() ? uri : hstring{ page->Final.Text() });
                }
                preview.CardKind(state == HyperlinkWebState::Details || !preview.EmbedUrl().empty() ? Control::HyperlinkCardKind::Page : Control::HyperlinkCardKind::Link);
                values[L"title"] = page->Head.title;
                values[L"site"] = std::wstring{ web.SiteName() };
                values[L"description"] = page->Head.description;
                values[L"type"] = L"Web page";
            }
            else if (page && state == HyperlinkWebState::File)
            {
                Control::HyperlinkPreviewFile file;
                const auto name = FileNameOf(page->Final);
                const auto typed = TypedName(name, page->ContentType);
                file.Name(hstring{ name });
                file.Folder(hstring{ page->Final.host });
                file.TypeId(hstring{ Lintel::FindFileType(typed).id });
                file.TypeName(hstring{ LinkCard::FileTypeName(typed) });
                if (page->Length)
                {
                    file.Size(page->Length);
                }
                if (page->IsText)
                {
                    Control::HyperlinkPreviewTab section;
                    section.Label(L"Text");
                    section.Body(hstring{ page->Text });
                    preview.FileSections(winrt::single_threaded_vector<Control::HyperlinkPreviewTab>({ section }));
                    preview.FileKind(Lintel::FindFileType(typed).language == L"markdown" ? L"markdown" : L"text");
                    preview.CardKind(Control::HyperlinkCardKind::File);
                }
                else if (page->Picture)
                {
                    web.Picture(page->Picture);
                    web.PictureWidth(page->PictureWidth);
                    web.PictureHeight(page->PictureHeight);
                    file.PixelWidth(page->PictureWidth);
                    file.PixelHeight(page->PictureHeight);
                    preview.FileKind(L"image");
                    preview.CardKind(Control::HyperlinkCardKind::Image);
                }
                preview.File(file);
                preview.Title(file.Name());
                values[L"title"] = name;
                values[L"site"] = page->Final.host;
                values[L"type"] = std::wstring{ file.TypeName() };
            }
            LinkCard::FillFields(preview, L"webPage", values);
            return preview;
        }

        // Reads the answer as what it is. What turns out to be something else is a file of
        // which only the name and the size are said.
        void ReadFile(WebPage& page, Web::Reply& reply)
        {
            const auto content = Web::ContentOf(reply.contentType, page.Final.path);
            if (content == Web::Content::Text)
            {
                auto text = Web::DecodePage(reply.body, reply.contentTypeFull);
                if (reply.cut)
                {
                    // The last character may have come in half.
                    while (!text.empty() && (text.back() == L'\xfffd' || (text.back() >= 0xd800 && text.back() < 0xdc00)))
                    {
                        text.pop_back();
                    }
                    text += L"\n\n[This is the first part. Open it in the browser to read the rest.]";
                }
                if (text.find(L'\0') == text.npos)
                {
                    page.IsText = true;
                    page.ImageBytes = text.size() * sizeof(wchar_t);
                    page.Text = std::move(text);
                }
            }
            else if (content == Web::Content::Picture && !reply.cut && !reply.body.empty())
            {
                const auto size = ::Microsoft::Terminal::PictureSize::Read(std::span{ reinterpret_cast<const uint8_t*>(reply.body.data()), reply.body.size() });
                if (size.width && size.height && size.format != ::Microsoft::Terminal::PictureSize::Format::Mp4 && static_cast<uint64_t>(size.width) * size.height <= MaxFilePixels)
                {
                    page.Picture = ToBuffer(reply.body);
                    page.PictureWidth = static_cast<int32_t>(size.width);
                    page.PictureHeight = static_cast<int32_t>(size.height);
                    page.ImageBytes = reply.body.size();
                }
            }
            // A server that packs what it sends does not say how long it is.
            if (!page.Length && !reply.cut)
            {
                page.Length = reply.body.size();
            }
        }

        // Another process reads the page, see Reader/ReaderProtocol.h. One that it can't get
        // through has nothing to say about itself.
        Web::PageHead ReadHead(const Web::Reply& reply)
        {
            namespace Reader = ::Mullion::Reader;
            const std::wstring type{ winrt::to_hstring(reply.contentTypeFull) };
            std::vector<std::wstring> read;
            const auto answer = Reader::ReadStrings(Reader::Shared(), { .op = Reader::Op::PageHead, .text = type, .bytes = std::as_bytes(std::span{ reply.body.data(), reply.body.size() }) }, read);
            if (answer.outcome != Reader::Outcome::Ok || read.size() != 5)
            {
                return {};
            }
            return { std::move(read[0]), std::move(read[1]), std::move(read[2]), std::move(read[3]), std::move(read[4]) };
        }

        // Blocks for up to five seconds. Without `agreed` it goes wherever the address leads.
        WebPagePtr FetchPage(const Web::Address& address, const bool allowNetwork, const std::optional<std::vector<std::wstring>>& agreed)
        {
            const Web::Limits limits;
            std::function<bool(const Web::Address&)> mayAsk;
            if (agreed)
            {
                mayAsk = [&agreed](const Web::Address& next) {
                    return std::any_of(agreed->begin(), agreed->end(), [&](const auto& host) { return Web::SameSite(host, next.host); });
                };
            }
            auto reply = Web::Get(address, Web::Want::Page, allowNetwork, std::chrono::steady_clock::now() + limits.total, limits.page, limits, mayAsk);
            const auto page = std::make_shared<WebPage>();
            page->Local = allowNetwork;
            page->Asked = address;
            page->Final = reply.address;
            switch (reply.outcome)
            {
            case Web::Outcome::OnNetwork:
                page->State = HyperlinkWebState::OnYourNetwork;
                page->Local = true;
                return page;
            case Web::Outcome::NotAsked:
                page->State = HyperlinkWebState::NotAsked;
                page->Local = false;
                page->Agreed = *agreed;
                page->AgreedNetwork = allowNetwork;
                return page;
            case Web::Outcome::Refused:
                page->State = HyperlinkWebState::NoDetails;
                return page;
            case Web::Outcome::NoAnswer:
                page->Failure = reply.failure;
                return page;
            case Web::Outcome::Answered:
            default:
                break;
            }

            page->State = HyperlinkWebState::NoDetails;
            if (reply.status != 200)
            {
                return page;
            }
            page->ContentType = reply.contentType;
            if (const auto content = Web::ContentOf(reply.contentType, page->Final.path); content != Web::Content::Html)
            {
                if (!reply.contentType.empty() || content != Web::Content::Other)
                {
                    page->State = HyperlinkWebState::File;
                    page->Length = reply.length;
                    ReadFile(*page, reply);
                }
                return page;
            }
            page->Head = ReadHead(reply);
            if (page->Head.title.empty() && CanShowPages())
            {
                // It can still be looked at.
                page->Head.title = FileNameOf(page->Final);
            }
            if (!page->Head.title.empty())
            {
                page->State = page->Head.description.empty() && page->Head.picture.empty() ? HyperlinkWebState::TitleOnly : HyperlinkWebState::Details;
                page->ImagesPending = true;
            }
            return page;
        }

        struct Image
        {
            std::string Bytes;
            int32_t Width{ 0 };
            int32_t Height{ 0 };
        };

        // Only what the header says is a picture of a sensible size goes to the
        // decoder.
        std::optional<Image> FetchImage(const WebPage& page, const std::wstring& written, const size_t limit, const uint64_t pixels)
        {
            const auto address = Web::Resolve(page.Final, written);
            if (!address || (page.Final.secure && !address->secure))
            {
                return std::nullopt;
            }
            const auto own = Web::PictureMayUseNetwork(page.Local, page.Asked, page.Final, *address);
            const Web::Limits limits;
            auto reply = Web::Get(*address, Web::Want::Picture, own, std::chrono::steady_clock::now() + limits.total, limit, limits);
            if (reply.outcome != Web::Outcome::Answered || reply.status != 200 || reply.cut || reply.body.empty())
            {
                return std::nullopt;
            }
            const auto size = ::Microsoft::Terminal::PictureSize::Read(std::span{ reinterpret_cast<const uint8_t*>(reply.body.data()), reply.body.size() });
            if (size.width == 0 || size.height == 0 || size.format == ::Microsoft::Terminal::PictureSize::Format::Mp4 ||
                static_cast<uint64_t>(size.width) * size.height > pixels)
            {
                return std::nullopt;
            }
            return Image{ std::move(reply.body), static_cast<int32_t>(size.width), static_cast<int32_t>(size.height) };
        }

        WebPagePtr WithImages(const WebPagePtr& page)
        {
            const Web::Limits limits;
            const auto guarded = [&page](const std::wstring& written, const size_t limit, const uint64_t pixels) -> std::optional<Image> {
                try
                {
                    return written.empty() ? std::nullopt : FetchImage(*page, written, limit, pixels);
                }
                CATCH_LOG();
                return std::nullopt;
            };
            auto pictureLater = std::async(std::launch::async, [&]() { return guarded(page->Head.picture, limits.picture, MaxPixels); });
            const auto icon = guarded(page->Head.icon.empty() ? std::wstring{ L"/favicon.ico" } : page->Head.icon, limits.icon, MaxIconPixels);
            const auto picture = pictureLater.get();

            const auto full = std::make_shared<WebPage>(*page);
            full->ImagesPending = false;
            if (icon)
            {
                full->Icon = ToBuffer(icon->Bytes);
                full->ImageBytes += icon->Bytes.size();
            }
            if (picture)
            {
                full->Picture = ToBuffer(picture->Bytes);
                full->PictureWidth = picture->Width;
                full->PictureHeight = picture->Height;
                full->ImageBytes += picture->Bytes.size();
            }
            return full;
        }
    }

    Control::HyperlinkPreview HyperlinkPreviewService::GetWebPreview(const hstring& uri)
    {
        const auto lower = Web::details::LowerText(std::wstring_view{ uri }.substr(0, 8));
        if (!lower.starts_with(L"http://") && !lower.starts_with(L"https://"))
        {
            return nullptr;
        }
        const auto address = Web::Parse(uri);
        if (!address)
        {
            return Show(uri, address, _webDetails == Model::HyperlinkWebDetails::Never ? HyperlinkWebState::TurnedOff : HyperlinkWebState::NoDetails, nullptr);
        }
        if (_webDetails == Model::HyperlinkWebDetails::Never)
        {
            return Show(uri, address, HyperlinkWebState::TurnedOff, nullptr);
        }
        if (Web::HoldsKey(*address))
        {
            return Show(uri, address, HyperlinkWebState::HoldsKey, nullptr);
        }
        if (!Web::PortAllowed(address->port))
        {
            return Show(uri, address, HyperlinkWebState::NoDetails, nullptr);
        }
        const auto always = _webDetails == Model::HyperlinkWebDetails::Always;
        const auto network = IsWebSiteAllowed(hstring{ Web::NetworkSite(address->host) });
        const auto local = PlainlyLocal(*address);
        const auto may = network || (!local && (always || IsWebSiteAllowed(hstring{ address->host })));
        if (const auto page = Pages().Find(address->Text()))
        {
            // Where it led may have been allowed since. A file nobody has to be asked about
            // is read again, or it would be the one of ten minutes ago.
            const auto again = page->State == HyperlinkWebState::NotAsked      ? always || IsWebSiteAllowed(hstring{ page->Final.host }) :
                               page->State == HyperlinkWebState::OnYourNetwork ? network :
                               page->State == HyperlinkWebState::File          ? page->Age() > FileIsNewFor && (page->Local ? network : may) :
                                                                                 false;
            if (!again)
            {
                return Show(uri, address, page->State, page);
            }
        }
        if (local && !network)
        {
            return Show(uri, address, HyperlinkWebState::OnYourNetwork, nullptr);
        }
        return Show(uri, address, may ? HyperlinkWebState::Loading : HyperlinkWebState::NotAsked, nullptr);
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetWebPreviewAsync(hstring uri, Control::HyperlinkWebAllow allow, Control::HyperlinkPreviewWebPage shown)
    {
        const auto strongThis = get_strong();
        const auto cancellation = co_await winrt::get_cancellation_token();
        cancellation.enable_propagation();

        const auto now = GetWebPreview(uri);
        if (!now)
        {
            co_return nullptr;
        }
        const auto state = now.WebPage().State();
        const auto clicked = allow != Control::HyperlinkWebAllow::BySetting;
        const auto ask = clicked ? state == HyperlinkWebState::NotAsked || state == HyperlinkWebState::Loading || state == HyperlinkWebState::NoAnswer || state == HyperlinkWebState::OnYourNetwork :
                                   state == HyperlinkWebState::Loading;
        const auto address = Web::Parse(uri);
        if (!ask || !address)
        {
            co_return now;
        }
        // A yes is to the site the card named, which is where the address led and may not be
        // the address itself. What is kept about the page can be newer than that card.
        const auto host = clicked && shown ? shown.Host() : hstring{};
        const std::wstring named{ host.empty() ? std::wstring_view{ address->host } : std::wstring_view{ host } };
        auto ledAway = state == HyperlinkWebState::NotAsked ? Pages().Find(address->Text()) : nullptr;
        if (ledAway && ledAway->Final.host != named)
        {
            ledAway = nullptr;
        }
        // Saying yes to the user's own network takes a card that said it is that.
        const auto yesToNetwork = clicked && state == HyperlinkWebState::OnYourNetwork && shown && shown.IsLocal();
        const auto alwaysNetwork = IsWebSiteAllowed(hstring{ Web::NetworkSite(address->host) });
        const auto allowNetwork = yesToNetwork || alwaysNetwork || (clicked && ledAway && ledAway->AgreedNetwork);
        if (allow == Control::HyperlinkWebAllow::Site && shown)
        {
            if (yesToNetwork)
            {
                SetWebSiteAllowed(hstring{ Web::NetworkSite(named) }, true);
            }
            else if (state != HyperlinkWebState::OnYourNetwork && !shown.IsLocal())
            {
                SetWebSiteAllowed(hstring{ named }, true);
            }
        }
        std::optional<std::vector<std::wstring>> agreed;
        // A machine on the network that is always allowed is that machine, and not wherever
        // it sends its visitors.
        if (_webDetails != Model::HyperlinkWebDetails::Always || alwaysNetwork)
        {
            agreed.emplace(ledAway ? ledAway->Agreed : std::vector<std::wstring>{});
            agreed->push_back(address->host);
            agreed->push_back(named);
            if (const auto sites = _globals ? _globals.HyperlinkWebDetailsSites() : nullptr)
            {
                for (const auto& site : sites)
                {
                    agreed->push_back(Web::details::LowerText(site));
                }
            }
        }

        if (clicked)
        {
            co_await winrt::resume_background();
        }
        else
        {
            co_await winrt::resume_after(HoverDelay);
        }
        if (cancellation())
        {
            throw winrt::hresult_canceled();
        }

        auto& pages = Pages();
        const auto key = address->Text();
        const auto flightKey = key + (allowNetwork ? L" network" : L"");
        const auto [mine, flight] = pages.Join(flightKey);
        if (!mine)
        {
            co_await winrt::resume_on_signal(flight->get(), 12s);
            const auto page = pages.Find(key);
            co_return Show(uri, address, page ? page->State : HyperlinkWebState::NoAnswer, page);
        }

        const auto land = wil::scope_exit([&]() noexcept { pages.Land(flightKey); });
        WebPagePtr page;
        try
        {
            page = FetchPage(*address, allowNetwork, agreed);
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            page = std::make_shared<WebPage>();
        }
        pages.Keep(key, page);
        co_return Show(uri, address, page->State, page);
    }

    IAsyncOperation<Control::HyperlinkPreview> HyperlinkPreviewService::GetWebImagesAsync(hstring uri)
    {
        const auto strongThis = get_strong();
        const auto now = GetWebPreview(uri);
        const auto address = Web::Parse(uri);
        if (!now || !address || !now.WebPage().ImagesPending())
        {
            co_return now;
        }
        co_await winrt::resume_background();

        auto& pages = Pages();
        const auto key = address->Text();
        const auto flightKey = key + L" images";
        const auto [mine, flight] = pages.Join(flightKey);
        if (!mine)
        {
            co_await winrt::resume_on_signal(flight->get(), 12s);
            const auto page = pages.Find(key);
            co_return page ? Show(uri, address, page->State, page) : now;
        }

        const auto land = wil::scope_exit([&]() noexcept { pages.Land(flightKey); });
        auto page = pages.Find(key);
        if (!page)
        {
            co_return now;
        }
        if (page->ImagesPending)
        {
            page = WithImages(page);
            pages.Keep(key, page);
        }
        co_return Show(uri, address, page->State, page);
    }

    bool HyperlinkPreviewService::IsWebSiteAllowed(const hstring& host)
    {
        if (const auto sites = _globals ? _globals.HyperlinkWebDetailsSites() : nullptr)
        {
            for (const auto& site : sites)
            {
                if (til::equals_insensitive_ascii(site, host))
                {
                    return true;
                }
            }
        }
        return false;
    }

    void HyperlinkPreviewService::SetWebSiteAllowed(const hstring& host, const bool allowed)
    {
        if (!host.empty() && IsWebSiteAllowed(host) != allowed && PersistWebSite)
        {
            PersistWebSite(host, allowed);
        }
    }
}
