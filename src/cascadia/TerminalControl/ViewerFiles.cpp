// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ViewerFiles.h"

#include <wrl/ftm.h>
#include <wrl/implements.h>

#include <ViewerInput.h>

#include "../../types/inc/utils.hpp"

namespace Orzma = ::Microsoft::Terminal::Orzma;
namespace ViewerInput = ::Microsoft::Terminal::ViewerInput;
using namespace ::Microsoft::Terminal::WebViews;

namespace
{
    // A piece of a file, or of what a program sent, as a stream. WebView2 reads it from a
    // thread of its own, and only as far as the page gets: a film of many gigabytes is never
    // in memory.
    class FilePiece final : public ::Microsoft::WRL::RuntimeClass<::Microsoft::WRL::RuntimeClassFlags<::Microsoft::WRL::ClassicCom>,
                                                                  ::Microsoft::WRL::ChainInterfaces<IStream, ISequentialStream>,
                                                                  ::Microsoft::WRL::FtmBase>
    {
    public:
        FilePiece(wil::unique_hfile file, const uint64_t first, const uint64_t size) :
            _file{ std::move(file) },
            _first{ first },
            _size{ size }
        {
        }

        FilePiece(std::shared_ptr<const std::string> sent, const uint64_t first, const uint64_t size) :
            _sent{ std::move(sent) },
            _first{ first },
            _size{ size }
        {
        }

        STDMETHODIMP Read(void* buffer, const ULONG count, ULONG* read) noexcept override
        {
            RETURN_HR_IF_NULL(STG_E_INVALIDPOINTER, buffer);
            const std::scoped_lock lock{ _mutex };
            const auto wanted = static_cast<DWORD>(std::min<uint64_t>(count, _size - _position));
            DWORD got = 0;
            if (wanted && _sent)
            {
                memcpy(buffer, _sent->data() + _first + _position, wanted);
                got = wanted;
                _position += got;
            }
            else if (wanted)
            {
                const auto from = _first + _position;
                OVERLAPPED at{};
                at.Offset = static_cast<DWORD>(from);
                at.OffsetHigh = static_cast<DWORD>(from >> 32);
                if (!::ReadFile(_file.get(), buffer, wanted, &got, &at))
                {
                    const auto error = ::GetLastError();
                    // Somebody made the file shorter.
                    RETURN_HR_IF(HRESULT_FROM_WIN32(error), error != ERROR_HANDLE_EOF);
                }
                _position += got;
            }
            if (read)
            {
                *read = got;
            }
            // Nothing read is the end, and WebView2 takes S_FALSE for a failure.
            return S_OK;
        }

        STDMETHODIMP Seek(const LARGE_INTEGER move, const DWORD origin, ULARGE_INTEGER* position) noexcept override
        {
            const std::scoped_lock lock{ _mutex };
            const auto base = origin == STREAM_SEEK_SET ? 0 :
                              origin == STREAM_SEEK_CUR ? static_cast<int64_t>(_position) :
                                                          static_cast<int64_t>(_size);
            const auto to = base + move.QuadPart;
            RETURN_HR_IF(STG_E_INVALIDFUNCTION, origin > STREAM_SEEK_END || to < 0);
            _position = std::min(static_cast<uint64_t>(to), _size);
            if (position)
            {
                position->QuadPart = _position;
            }
            return S_OK;
        }

        STDMETHODIMP Stat(STATSTG* stat, DWORD) noexcept override
        {
            RETURN_HR_IF_NULL(STG_E_INVALIDPOINTER, stat);
            *stat = {};
            stat->type = STGTY_STREAM;
            stat->cbSize.QuadPart = _size;
            return S_OK;
        }

        STDMETHODIMP CopyTo(IStream*, ULARGE_INTEGER, ULARGE_INTEGER*, ULARGE_INTEGER*) noexcept override { return E_NOTIMPL; }
        STDMETHODIMP Write(const void*, ULONG, ULONG*) noexcept override { return STG_E_ACCESSDENIED; }
        STDMETHODIMP SetSize(ULARGE_INTEGER) noexcept override { return STG_E_ACCESSDENIED; }
        STDMETHODIMP Commit(DWORD) noexcept override { return S_OK; }
        STDMETHODIMP Revert() noexcept override { return S_OK; }
        STDMETHODIMP LockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) noexcept override { return STG_E_INVALIDFUNCTION; }
        STDMETHODIMP UnlockRegion(ULARGE_INTEGER, ULARGE_INTEGER, DWORD) noexcept override { return STG_E_INVALIDFUNCTION; }
        STDMETHODIMP Clone(IStream**) noexcept override { return E_NOTIMPL; }

    private:
        std::mutex _mutex;
        wil::unique_hfile _file;
        std::shared_ptr<const std::string> _sent;
        uint64_t _first;
        uint64_t _size;
        uint64_t _position{ 0 };
    };

    struct Asked
    {
        std::wstring address;
        std::wstring method;
        std::wstring range;
    };

    struct Answer
    {
        int status{ 404 };
        std::wstring reason{ L"Not Found" };
        std::wstring headers;
        winrt::com_ptr<IStream> content;
    };

    const std::filesystem::path& viewersFolder()
    {
        static const auto folder = std::filesystem::path{ wil::GetModuleFileNameW<std::wstring>(wil::GetModuleInstanceHandle()) }.parent_path() / L"Viewers";
        return folder;
    }

    // A file, or what a program sent. All of it, or the part that was asked for.
    Answer answer(const Asked& asked, wil::unique_hfile file, const std::shared_ptr<const std::string>& sent, const uint64_t total, const std::wstring_view type)
    {
        const auto range = ViewerInput::ReadRange(asked.range, total);
        Answer out{ 200, L"OK" };
        // A file that is opened again may have changed.
        out.headers = L"Accept-Ranges: bytes\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
        switch (range.kind)
        {
        case ViewerInput::Range::Kind::Outside:
            out.status = 416;
            out.reason = L"Range Not Satisfiable";
            out.headers += fmt::format(FMT_COMPILE(L"Content-Range: bytes */{}"), total);
            return out;
        case ViewerInput::Range::Kind::Part:
            out.status = 206;
            out.reason = L"Partial Content";
            out.headers += fmt::format(FMT_COMPILE(L"Content-Range: bytes {}-{}/{}\r\n"), range.first, range.first + range.size - 1, total);
            break;
        default:
            break;
        }
        out.headers += fmt::format(FMT_COMPILE(L"Content-Length: {}\r\nContent-Type: {}"), range.size, type);
        if (asked.method == L"GET" && range.size)
        {
            const auto piece = sent ? ::Microsoft::WRL::Make<FilePiece>(sent, range.first, range.size) : ::Microsoft::WRL::Make<FilePiece>(std::move(file), range.first, range.size);
            THROW_IF_NULL_ALLOC(piece);
            out.content.copy_from(piece.Get());
        }
        return out;
    }

    Answer answer(const Asked& asked, const std::filesystem::path& path, const std::wstring_view type, const uint64_t most = UINT64_MAX)
    {
        wil::unique_hfile file{ ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr) };
        if (!file)
        {
            const auto error = ::GetLastError();
            LOG_WIN32(error);
            return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_BAD_NETPATH || error == ERROR_BAD_NET_NAME ?
                       Answer{} :
                       Answer{ 403, L"Forbidden" };
        }
        LARGE_INTEGER size{};
        if (::GetFileType(file.get()) != FILE_TYPE_DISK || !::GetFileSizeEx(file.get(), &size) || static_cast<uint64_t>(size.QuadPart) > most)
        {
            return { 403, L"Forbidden" };
        }
        return answer(asked, std::move(file), nullptr, static_cast<uint64_t>(size.QuadPart), type);
    }

    bool isRead(const Asked& asked)
    {
        return asked.method == L"GET" || asked.method == L"HEAD";
    }

    Answer answer(const Asked& asked, const Viewed& viewed)
    {
        if (!isRead(asked))
        {
            return { 405, L"Method Not Allowed" };
        }

        auto wanted = ViewerInput::Find(asked.address, viewed.file);
        switch (wanted.from)
        {
        case ViewerInput::Wanted::From::Viewers:
            wanted.path = (viewersFolder() / wanted.path).wstring();
            break;
        case ViewerInput::Wanted::From::File:
            if (viewed.sent)
            {
                // Its name leads nowhere. The parts of a model that would lie beside it don't exist.
                return wanted.path == viewed.file ? answer(asked, {}, viewed.sent, viewed.sent->size(), ViewerInput::TypeOf(wanted.path)) : Answer{};
            }
            // Also through a link in the file system, which only the disk knows of.
            if (::Microsoft::Console::Utils::LeadsToRemotePath(wanted.path))
            {
                return { 403, L"Forbidden" };
            }
            break;
        default:
            return { 403, L"Forbidden" };
        }
        return answer(asked, wanted.path, ViewerInput::TypeOf(wanted.path));
    }

    Answer answer(const Asked& asked, const std::shared_ptr<const Orzma::Registration>& registration)
    {
        const auto origin = registration->Origin();
        if (origin.empty() || !asked.address.starts_with(origin))
        {
            return { 403, L"Forbidden" };
        }
        if (!isRead(asked))
        {
            return { 405, L"Method Not Allowed" };
        }
        const auto path = std::wstring_view{ asked.address }.substr(origin.size());
        if (registration->kind == Orzma::Kind::Html)
        {
            const auto name = path.substr(0, path.find_first_of(L"?#"));
            const std::shared_ptr<const std::string> html{ registration, &registration->html };
            return name.empty() || name == L"index.html" ? answer(asked, {}, html, html->size(), L"text/html; charset=utf-8") : Answer{};
        }
        const auto file = Orzma::PathInAddress(registration->root, path);
        return file ? answer(asked, *file, Orzma::TypeOf(file->native()), Orzma::MaxFile) : Answer{ 403, L"Forbidden" };
    }

    // `which` is what to answer from. Reads files away from the UI thread, which is the one this is called on.
    template<typename T>
    safe_void_coroutine answerLater(winrt::com_ptr<ICoreWebView2Environment> environment, winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args, const T which, winrt::Windows::UI::Core::CoreDispatcher dispatcher)
    {
        winrt::com_ptr<ICoreWebView2Deferral> deferral;
        THROW_IF_FAILED(args->GetDeferral(deferral.put()));

        Asked asked;
        {
            winrt::com_ptr<ICoreWebView2WebResourceRequest> request;
            winrt::com_ptr<ICoreWebView2HttpRequestHeaders> headers;
            wil::unique_cotaskmem_string address, method, range;
            if (SUCCEEDED_LOG(args->get_Request(request.put())) && SUCCEEDED_LOG(request->get_Uri(&address)) && SUCCEEDED_LOG(request->get_Method(&method)))
            {
                asked.address = address.get();
                asked.method = method.get();
                if (SUCCEEDED_LOG(request->get_Headers(headers.put())) && SUCCEEDED(headers->GetHeader(L"Range", &range)))
                {
                    asked.range = range.get();
                }
            }
        }

        co_await winrt::resume_background();
        Answer found;
        try
        {
            found = answer(asked, which);
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            found = { 500, L"Internal Server Error" };
        }

        co_await wil::resume_foreground(dispatcher);
        winrt::com_ptr<ICoreWebView2WebResourceResponse> response;
        if (SUCCEEDED_LOG(environment->CreateWebResourceResponse(found.content.get(), found.status, found.reason.c_str(), found.headers.c_str(), response.put())))
        {
            LOG_IF_FAILED(args->put_Response(response.get()));
        }
        LOG_IF_FAILED(deferral->Complete());
    }
}

HRESULT Microsoft::Terminal::WebViews::WatchViewerRequests(ICoreWebView2* webView)
{
    winrt::com_ptr<ICoreWebView2_22> webView22;
    if (SUCCEEDED(webView->QueryInterface(webView22.put())))
    {
        return webView22->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL);
    }
#pragma warning(suppress : 4996) // An older WebView2 has only this one.
    return webView->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
}

safe_void_coroutine Microsoft::Terminal::WebViews::AnswerViewer(winrt::com_ptr<ICoreWebView2Environment> environment,
                                                                winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args,
                                                                Viewed viewed,
                                                                winrt::Windows::UI::Core::CoreDispatcher dispatcher)
{
    return answerLater(std::move(environment), std::move(args), std::move(viewed), std::move(dispatcher));
}

safe_void_coroutine Microsoft::Terminal::WebViews::AnswerProgram(winrt::com_ptr<ICoreWebView2Environment> environment,
                                                                 winrt::com_ptr<ICoreWebView2WebResourceRequestedEventArgs> args,
                                                                 std::shared_ptr<const Orzma::Registration> registration,
                                                                 winrt::Windows::UI::Core::CoreDispatcher dispatcher)
{
    return answerLater(std::move(environment), std::move(args), std::move(registration), std::move(dispatcher));
}

void Microsoft::Terminal::WebViews::AnswerPage(ICoreWebView2Environment* environment, ICoreWebView2WebResourceRequestedEventArgs* args, const std::wstring_view address, const std::shared_ptr<const std::string>& page)
{
    winrt::com_ptr<ICoreWebView2WebResourceRequest> request;
    wil::unique_cotaskmem_string asked;
    const auto found = SUCCEEDED_LOG(args->get_Request(request.put())) && SUCCEEDED_LOG(request->get_Uri(&asked)) && std::wstring_view{ asked.get() }.substr(0, std::wstring_view{ asked.get() }.find(L'#')) == address;

    // Its scripts run, and have nobody to talk to. The browser it is in has no network
    // either, so this is the second of two locks.
    std::wstring headers{ L"Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
                          L"Content-Security-Policy: default-src data: blob: 'unsafe-inline' 'unsafe-eval'; connect-src data: blob:; form-action 'none'; base-uri 'none'\r\n"
                          L"Permissions-Policy: clipboard-read=(), clipboard-write=()\r\n" };
    winrt::com_ptr<IStream> content;
    if (found)
    {
        headers += L"Content-Type: text/html; charset=utf-8";
        const auto piece = ::Microsoft::WRL::Make<FilePiece>(page, 0, page->size());
        THROW_IF_NULL_ALLOC(piece);
        content.copy_from(piece.Get());
    }
    winrt::com_ptr<ICoreWebView2WebResourceResponse> response;
    THROW_IF_FAILED(environment->CreateWebResourceResponse(content.get(), found ? 200 : 404, found ? L"OK" : L"Not Found", headers.c_str(), response.put()));
    THROW_IF_FAILED(args->put_Response(response.get()));
}
