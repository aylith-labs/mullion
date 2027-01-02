// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Office files, web pages and shaders: what comes out is text, or the code of a shader.

#include <windows.h>

#include <shlwapi.h>
#include <d3dcompiler.h>

#include <wil/resource.h>
#include <winrt/base.h>

#include <algorithm>

#include "../TerminalApp/FilePreviewReader.h"
#include "../TerminalControl/GlslShader.h"
#include "../inc/WebPageHead.h"
#include "Items.h"

using namespace Mullion::Reader;
using winrt::check_hresult;
using winrt::com_ptr;

namespace
{
    std::string_view asText(const Input input) noexcept
    {
        return { reinterpret_cast<const char*>(input.data()), input.size() };
    }

    Result fromStrings(const std::vector<std::wstring>& strings)
    {
        check_hresult(strings.size() <= MaxStrings ? S_OK : E_BOUNDS);
        return FromBytes(Pack(strings));
    }
}

Result Mullion::Reader::ReadOffice(const std::wstring& extension, const Input input)
{
    com_ptr<IStream> stream;
    stream.attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(input.data()), static_cast<UINT>(input.size())));
    winrt::check_pointer(stream.get());
    std::vector<std::wstring> strings;
    for (auto& [label, text] : Microsoft::Terminal::FilePreview::ReadOfficeSections(stream.get(), extension))
    {
        strings.push_back(std::move(label));
        strings.push_back(std::move(text));
    }
    return fromStrings(strings);
}

Result Mullion::Reader::ReadPageHead(const std::wstring& contentType, const Input input)
{
    namespace WebLinks = Microsoft::Terminal::WebLinks;
    std::string type;
    for (const auto c : contentType)
    {
        type.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }
    const auto head = WebLinks::ParseHead(WebLinks::DecodePage(asText(input), type));
    return fromStrings({ head.title, head.description, head.siteName, head.picture, head.icon });
}

Result Mullion::Reader::TranslateGlsl(const Input input)
{
    const auto translation = GlslShader::ToHlsl(asText(input));
    return fromStrings({ std::wstring{ winrt::to_hstring(translation.hlsl) }, std::wstring{ winrt::to_hstring(translation.error) } });
}

// The answer starts with the HRESULT. After it comes the code, or what the compiler said.
Result Mullion::Reader::CompileHlsl(const std::wstring& target, const Input input)
{
    const auto line = target.find(L'\n');
    std::string profile;
    for (const auto c : target.substr(0, line))
    {
        profile.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }

    com_ptr<ID3DBlob> code;
    com_ptr<ID3DBlob> error;
    HRESULT hr = S_OK;
    if (line != target.npos)
    {
        const auto path = target.substr(line + 1);
#ifdef NDEBUG
        static constexpr UINT flags = D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR | D3DCOMPILE_OPTIMIZATION_LEVEL3;
#else
        // What a debug build of the renderer wants, see BackendD3D.
        static constexpr UINT flags = D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR | D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS | D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif
        hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", profile.c_str(), flags, 0, code.put(), error.put());
    }
    else
    {
        // Nobody wrote this code by hand, and so its warnings are of no use.
        hr = D3DCompile(input.data(), input.size(), nullptr, nullptr, nullptr, "main", profile.c_str(), D3DCOMPILE_PACK_MATRIX_COLUMN_MAJOR | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.put(), error.put());
    }

    const auto blob = SUCCEEDED(hr) ? code : error;
    std::vector<std::byte> bytes(sizeof(hr) + (blob ? blob->GetBufferSize() : 0));
    memcpy(bytes.data(), &hr, sizeof(hr));
    if (blob)
    {
        memcpy(bytes.data() + sizeof(hr), blob->GetBufferPointer(), blob->GetBufferSize());
    }
    return FromBytes(std::move(bytes));
}
