// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which program is on the other end of the control pipe, as far as Windows can
// tell (doc/control-pipe.md, "Asking first"): the file the process runs, who
// signed it, and the hash of one that nobody signed.
//
// Everything a program could arrange is kept apart from that. Its command line
// and its parent are for show. Its file is checked while a handle keeps the
// file from being changed or moved, and only after Windows has said that the
// process runs that very file. A path alone doesn't say it: a program can start,
// rename the folder it is in, and put a trusted file where it was. Where Windows
// doesn't say it, for whatever reason, the program is unknown, and asks each
// time.
//
// What this does not see: a trusted program that was made to do something else
// - a DLL put beside it, a debugger attached to it, a script host nobody told
// us about. Any program of this user can do that to any other.

#pragma once

#include "OutsideControlGate.h"

#include <wincrypt.h>
#include <winioctl.h>
#include <wintrust.h>
#include <softpub.h>
#include <mscat.h>
#include <shellapi.h>
#include <wtsapi32.h>

#include <mutex>

#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "advapi32.lib")

namespace OutsideGate
{
    // The program a file is, if it is one that runs other people's scripts.
    // `name` is a file name with or without its extension.
    inline Host HostFromName(std::wstring_view name)
    {
        auto lower = details::LowerInvariant(details::Leaf(name));
        for (const auto extension : { L".exe", L".dll", L".com" })
        {
            if (lower.ends_with(extension))
            {
                lower.resize(lower.size() - 4);
                break;
            }
        }

        struct Known
        {
            std::wstring_view name;
            Host host;
        };
        static constexpr Known known[] = {
            { L"powershell", Host::PowerShell },
            { L"powershell_ise", Host::PowerShell },
            { L"pwsh", Host::PowerShell },
            { L"cmd", Host::CommandPrompt },
            { L"py", Host::Python },
            { L"pyw", Host::Python },
            { L"pypy", Host::Python },
            { L"uv", Host::Python },
            { L"uvw", Host::Python },
            { L"uvx", Host::Python },
            { L"node", Host::Node },
            { L"bun", Host::Node },
            { L"deno", Host::Node },
            { L"wscript", Host::WindowsScript },
            { L"cscript", Host::WindowsScript },
            { L"code", Host::VSCode },
            { L"code - insiders", Host::VSCode },
            { L"code-tunnel", Host::VSCode },
            { L"code - oss", Host::VSCode },
            { L"vscodium", Host::VSCode },
            { L"cursor", Host::VSCode },
            { L"windsurf", Host::VSCode },
            { L"wsl", Host::Wsl },
            { L"wslhost", Host::Wsl },
            { L"wslrelay", Host::Wsl },
            { L"ubuntu", Host::Wsl },
            { L"debian", Host::Wsl },
            { L"kali", Host::Wsl },
            // Not in the design's list. Each runs what it is handed, so its
            // file says as little as python.exe's.
            { L"bash", Host::Other },
            { L"sh", Host::Other },
            { L"zsh", Host::Other },
            { L"dash", Host::Other },
            { L"ksh", Host::Other },
            { L"mksh", Host::Other },
            { L"csh", Host::Other },
            { L"tcsh", Host::Other },
            { L"git-bash", Host::Other },
            { L"fish", Host::Other },
            { L"nu", Host::Other },
            { L"busybox", Host::Other },
            { L"env", Host::Other },
            { L"ruby", Host::Other },
            { L"rubyw", Host::Other },
            { L"perl", Host::Other },
            { L"wperl", Host::Other },
            { L"php", Host::Other },
            { L"php-cgi", Host::Other },
            { L"php-win", Host::Other },
            { L"awk", Host::Other },
            { L"gawk", Host::Other },
            { L"julia", Host::Other },
            { L"rscript", Host::Other },
            { L"rterm", Host::Other },
            { L"escript", Host::Other },
            { L"erl", Host::Other },
            { L"lua", Host::Other },
            { L"luajit", Host::Other },
            { L"tcl", Host::Other },
            { L"tclsh", Host::Other },
            { L"java", Host::Other },
            { L"javaw", Host::Other },
            { L"dotnet", Host::Other },
            // By their symbols: what every .NET program is started by.
            { L"apphost", Host::Other },
            { L"singlefilehost", Host::Other },
            { L"csi", Host::Other },
            { L"fsi", Host::Other },
            { L"fsianycpu", Host::Other },
            { L"ghci", Host::Other },
            { L"xonsh", Host::Other },
            { L"elvish", Host::Other },
            // Editors and debuggers that take commands from whoever starts them.
            { L"vim", Host::Other },
            { L"gvim", Host::Other },
            { L"nvim", Host::Other },
            { L"nvim-qt", Host::Other },
            { L"emacs", Host::Other },
            { L"runemacs", Host::Other },
            { L"emacsclient", Host::Other },
            { L"gdb", Host::Other },
            { L"lldb", Host::Other },
            { L"cdb", Host::Other },
            { L"ntsd", Host::Other },
            { L"windbg", Host::Other },
            { L"docker", Host::Other },
            { L"electron", Host::Other },
            { L"autohotkey", Host::Other },
            { L"autohotkey32", Host::Other },
            { L"autohotkey64", Host::Other },
            { L"autohotkeyu32", Host::Other },
            { L"autohotkeyu64", Host::Other },
            { L"autohotkeyux", Host::Other },
            { L"autohotkey32_uia", Host::Other },
            { L"autohotkey64_uia", Host::Other },
            { L"autohotkeyu32_uia", Host::Other },
            { L"autohotkeyu64_uia", Host::Other },
            { L"autoit3", Host::Other },
            { L"autoit3_x64", Host::Other },
            { L"mshta", Host::Other },
            { L"rundll32", Host::Other },
            { L"regsvr32", Host::Other },
            { L"msbuild", Host::Other },
            { L"installutil", Host::Other },
            { L"conhost", Host::Other },
            { L"openconsole", Host::Other },
            { L"ssh", Host::Other },
            { L"socat", Host::Other },
            { L"ncat", Host::Other },
            { L"nc", Host::Other },
            { L"plink", Host::Other },
        };
        // As it is, and without a version: tclsh86, perl5.38.2, lua54.
        const auto version = lower.find_last_not_of(L"0123456789.-_");
        const auto plain = std::wstring_view{ lower }.substr(0, version == std::wstring::npos ? 0 : version + 1);
        for (const auto& one : known)
        {
            if (lower == one.name || plain == one.name)
            {
                return one.host;
            }
        }
        // python3.13, pythonw, python3-intel64
        if (lower.starts_with(L"python") || lower.starts_with(L"pypy3"))
        {
            return Host::Python;
        }
        return Host::None;
    }

    // Whether the chain of parents runs through WSL. A program can choose its
    // parent, but all this does is take away the trust in its own file.
    inline bool IsUnderWsl(std::wstring_view ancestry)
    {
        for (size_t at = 0; at < ancestry.size();)
        {
            auto end = ancestry.find(L" < ", at);
            end = end == std::wstring_view::npos ? ancestry.size() : end;
            auto name = ancestry.substr(at, end - at);
            name = name.substr(0, name.rfind(L' '));
            if (HostFromName(name) == Host::Wsl)
            {
                return true;
            }
            at = end + 3;
        }
        return false;
    }

    // What a file says about itself, with somebody's word for it or without.
    struct FileFacts
    {
        std::wstring path;
        std::wstring publisher;
        std::string hash;
        std::wstring product;
        // What it is by its contents and all of its names, when the name it
        // was started by says nothing.
        Host host{ Host::None };
    };

    namespace details
    {
        class Handle
        {
        public:
            explicit Handle(HANDLE handle = nullptr) noexcept :
                _handle{ handle == INVALID_HANDLE_VALUE ? nullptr : handle } {}
            ~Handle()
            {
                if (_handle)
                {
                    CloseHandle(_handle);
                }
            }
            Handle(const Handle&) = delete;
            Handle& operator=(const Handle&) = delete;
            HANDLE Get() const noexcept { return _handle; }
            explicit operator bool() const noexcept { return _handle != nullptr; }

        private:
            HANDLE _handle;
        };

        inline std::wstring ImagePath(HANDLE process)
        {
            std::wstring path(32 * 1024, L'\0');
            auto length = static_cast<DWORD>(path.size());
            if (!QueryFullProcessImageNameW(process, 0, path.data(), &length))
            {
                return {};
            }
            path.resize(length);
            return path;
        }

        inline std::wstring FinalPath(HANDLE file)
        {
            std::wstring path(32 * 1024, L'\0');
            const auto length = GetFinalPathNameByHandleW(file, path.data(), static_cast<DWORD>(path.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
            if (length == 0 || length >= path.size())
            {
                return {};
            }
            path.resize(length);
            if (path.starts_with(L"\\\\?\\UNC\\"))
            {
                path.replace(0, 8, L"\\\\");
            }
            else if (path.starts_with(L"\\\\?\\"))
            {
                path.erase(0, 4);
            }
            return path;
        }

        // Roots of this machine only. A program can add a root of its own for
        // this user, and then sign as anybody.
        inline bool ChainsToMachineRoot(PCCERT_CONTEXT certificate, HCERTSTORE store, FILETIME* signedAt)
        {
            CERT_CHAIN_PARA parameters{ sizeof(parameters) };
            PCCERT_CHAIN_CONTEXT chain = nullptr;
            if (!CertGetCertificateChain(HCCE_LOCAL_MACHINE, certificate, signedAt, store, &parameters, CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL | CERT_CHAIN_DISABLE_AIA, nullptr, &chain))
            {
                return false;
            }
            static constexpr DWORD fatal = CERT_TRUST_IS_UNTRUSTED_ROOT | CERT_TRUST_IS_PARTIAL_CHAIN | CERT_TRUST_IS_NOT_SIGNATURE_VALID | CERT_TRUST_IS_EXPLICIT_DISTRUST | CERT_TRUST_IS_CYCLIC;
            const auto good = (chain->TrustStatus.dwErrorStatus & fatal) == 0;
            CertFreeCertificateChain(chain);
            return good;
        }

        inline std::wstring Verify(WINTRUST_DATA& data)
        {
            static GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
            data.cbStruct = sizeof(data);
            data.dwUIChoice = WTD_UI_NONE;
            data.fdwRevocationChecks = WTD_REVOKE_NONE;
            data.dwStateAction = WTD_STATEACTION_VERIFY;
            // Nothing is fetched because a program connected.
            data.dwProvFlags = WTD_REVOCATION_CHECK_NONE | WTD_CACHE_ONLY_URL_RETRIEVAL | WTD_DISABLE_MD2_MD4;

            std::wstring publisher;
            const auto window = static_cast<HWND>(INVALID_HANDLE_VALUE);
            if (WinVerifyTrust(window, &action, &data) == ERROR_SUCCESS)
            {
                const auto provider = WTHelperProvDataFromStateData(data.hWVTStateData);
                const auto signer = provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
                const auto entry = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
                if (entry && entry->pCert && ChainsToMachineRoot(entry->pCert, provider->hMsg ? entry->pCert->hCertStore : nullptr, &signer->sftVerifyAsOf))
                {
                    wchar_t name[256]{};
                    if (CertGetNameStringW(entry->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name, ARRAYSIZE(name)) > 1)
                    {
                        publisher = CleanLine(name, 128);
                    }
                }
            }
            data.dwStateAction = WTD_STATEACTION_CLOSE;
            WinVerifyTrust(window, &action, &data);
            return publisher;
        }

        // Who signed the file, if the signature holds. Most of Windows is
        // signed in a catalog and carries no signature of its own.
        inline std::wstring PublisherOf(HANDLE file, const std::wstring& path)
        {
            {
                WINTRUST_FILE_INFO info{ sizeof(info) };
                info.pcwszFilePath = path.c_str();
                info.hFile = file;
                WINTRUST_DATA data{};
                data.dwUnionChoice = WTD_CHOICE_FILE;
                data.pFile = &info;
                if (auto publisher = Verify(data); !publisher.empty())
                {
                    return publisher;
                }
            }

            HCATADMIN admin = nullptr;
            if (!CryptCATAdminAcquireContext2(&admin, nullptr, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
            {
                return {};
            }
            std::wstring publisher;
            BYTE hash[64]{};
            DWORD size = sizeof(hash);
            SetFilePointer(file, 0, nullptr, FILE_BEGIN);
            if (CryptCATAdminCalcHashFromFileHandle2(admin, file, &size, hash, 0))
            {
                if (const auto found = CryptCATAdminEnumCatalogFromHash(admin, hash, size, 0, nullptr))
                {
                    CATALOG_INFO catalog{ sizeof(catalog) };
                    if (CryptCATCatalogInfoFromContext(found, &catalog, 0))
                    {
                        std::wstring tag;
                        for (DWORD i = 0; i < size; i++)
                        {
                            wchar_t digits[3]{};
                            swprintf_s(digits, L"%02X", hash[i]);
                            tag += digits;
                        }
                        WINTRUST_CATALOG_INFO info{ sizeof(info) };
                        info.pcwszCatalogFilePath = catalog.wszCatalogFile;
                        info.pcwszMemberFilePath = path.c_str();
                        info.pcwszMemberTag = tag.c_str();
                        info.hMemberFile = file;
                        info.pbCalculatedFileHash = hash;
                        info.cbCalculatedFileHash = size;
                        info.hCatAdmin = admin;
                        WINTRUST_DATA data{};
                        data.dwUnionChoice = WTD_CHOICE_CATALOG;
                        data.pCatalog = &info;
                        publisher = Verify(data);
                    }
                    CryptCATAdminReleaseCatalogContext(admin, found, 0);
                }
            }
            CryptCATAdminReleaseContext(admin, 0);
            return publisher;
        }

        inline std::string HashOf(HANDLE file)
        {
            LARGE_INTEGER start{};
            if (!SetFilePointerEx(file, start, nullptr, FILE_BEGIN))
            {
                return {};
            }
            Sha256 hash;
            std::vector<uint8_t> buffer(256 * 1024);
            for (;;)
            {
                DWORD read = 0;
                if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr))
                {
                    return {};
                }
                if (read == 0)
                {
                    break;
                }
                hash.Add(buffer.data(), read);
            }
            const auto whole = hash.Finish();
            return whole ? ToHex(*whole) : std::string{};
        }

        // Whether the process runs this file, and not one that had its path
        // once or has it now. The handle needs PROCESS_QUERY_INFORMATION, the
        // file GENERIC_EXECUTE.
        //
        // ProcessImageFileMapping isn't documented. Windows compares the
        // section the process was started from with the one of the file, so
        // names play no part. It says nothing about the file's contents: a
        // file written over while a process runs it still counts as the same,
        // which Windows makes hard but not impossible. Should it ever go away or mean something else,
        // the answer is no, and every program is unknown: never the other way.
        inline bool RunsFile(HANDLE process, HANDLE file) noexcept
        {
            using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
            static const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
            static constexpr auto processImageFileMapping = 44;
            return query && process && file && query(process, processImageFileMapping, &file, sizeof(file), nullptr) == 0;
        }

        // The names a program file carries inside: that of its debug symbols,
        // which most compilers leave in it, and those of the libraries it
        // needs. A renamed ssh.exe or uv.exe has no other sign of what it is.
        // For show and for less trust only, never for more.
        class ImageNames
        {
        public:
            explicit ImageNames(HANDLE file) noexcept :
                _file{ file }
            {
                try
                {
                    _read();
                }
                catch (...)
                {
                }
            }

            std::string symbols;
            std::vector<std::string> libraries;

        private:
            template<typename T>
            bool _at(uint64_t offset, T& out) const noexcept
            {
                OVERLAPPED where{};
                where.Offset = static_cast<DWORD>(offset);
                where.OffsetHigh = static_cast<DWORD>(offset >> 32);
                DWORD read = 0;
                return ReadFile(_file, &out, sizeof(out), &read, &where) && read == sizeof(out);
            }

            std::string _text(uint64_t offset) const
            {
                std::string out;
                std::array<char, 64> part{};
                while (offset != 0 && out.size() < 512)
                {
                    OVERLAPPED where{};
                    where.Offset = static_cast<DWORD>(offset);
                    where.OffsetHigh = static_cast<DWORD>(offset >> 32);
                    DWORD read = 0;
                    if (!ReadFile(_file, part.data(), static_cast<DWORD>(part.size()), &read, &where) || read == 0)
                    {
                        break;
                    }
                    const std::string_view got{ part.data(), read };
                    const auto end = got.find('\0');
                    out.append(got.substr(0, end));
                    if (end != std::string_view::npos)
                    {
                        break;
                    }
                    offset += read;
                }
                return out;
            }

            uint64_t _offsetOf(uint32_t address) const noexcept
            {
                for (const auto& section : _sections)
                {
                    if (address >= section.VirtualAddress && address - section.VirtualAddress < section.SizeOfRawData)
                    {
                        return static_cast<uint64_t>(section.PointerToRawData) + (address - section.VirtualAddress);
                    }
                }
                return 0;
            }

            void _read()
            {
                IMAGE_DOS_HEADER dos{};
                DWORD signature = 0;
                IMAGE_FILE_HEADER header{};
                WORD magic = 0;
                if (!_at(0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
                    !_at(dos.e_lfanew, signature) || signature != IMAGE_NT_SIGNATURE)
                {
                    return;
                }
                const auto headerAt = static_cast<uint64_t>(dos.e_lfanew) + sizeof(signature);
                const auto optionalAt = headerAt + sizeof(header);
                if (!_at(headerAt, header) || !_at(optionalAt, magic))
                {
                    return;
                }
                std::array<IMAGE_DATA_DIRECTORY, IMAGE_NUMBEROF_DIRECTORY_ENTRIES> directories{};
                const auto directoriesAt = optionalAt + (magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC ? offsetof(IMAGE_OPTIONAL_HEADER64, DataDirectory) : offsetof(IMAGE_OPTIONAL_HEADER32, DataDirectory));
                if (!_at(directoriesAt, directories))
                {
                    return;
                }
                for (WORD i = 0; i < std::min<WORD>(header.NumberOfSections, 96); i++)
                {
                    IMAGE_SECTION_HEADER section{};
                    if (!_at(optionalAt + header.SizeOfOptionalHeader + i * sizeof(section), section))
                    {
                        break;
                    }
                    _sections.push_back(section);
                }

                const auto imports = _offsetOf(directories[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
                for (size_t i = 0; imports != 0 && i < 256; i++)
                {
                    IMAGE_IMPORT_DESCRIPTOR import{};
                    if (!_at(imports + i * sizeof(import), import) || import.Name == 0)
                    {
                        break;
                    }
                    libraries.push_back(_text(_offsetOf(import.Name)));
                }

                const auto debug = _offsetOf(directories[IMAGE_DIRECTORY_ENTRY_DEBUG].VirtualAddress);
                const auto count = std::min<size_t>(directories[IMAGE_DIRECTORY_ENTRY_DEBUG].Size / sizeof(IMAGE_DEBUG_DIRECTORY), 32);
                for (size_t i = 0; debug != 0 && i < count; i++)
                {
                    IMAGE_DEBUG_DIRECTORY entry{};
                    DWORD kind = 0;
                    static constexpr DWORD rsds = 0x53445352;
                    // "RSDS", a GUID and a number, then the path.
                    if (_at(debug + i * sizeof(entry), entry) && entry.Type == IMAGE_DEBUG_TYPE_CODEVIEW &&
                        _at(entry.PointerToRawData, kind) && kind == rsds)
                    {
                        symbols = _text(static_cast<uint64_t>(entry.PointerToRawData) + 24);
                        break;
                    }
                }
            }

            HANDLE _file;
            std::vector<IMAGE_SECTION_HEADER> _sections;
        };

        // Whether the file has this text in it, as ASCII or as UTF-16.
        inline bool HoldsText(HANDLE file, std::string_view text)
        {
            std::string wide;
            for (const auto ch : text)
            {
                wide.push_back(ch);
                wide.push_back('\0');
            }
            // The end of the part before stays, so that nothing falls between.
            std::string buffer;
            std::string part(1024 * 1024, '\0');
            for (uint64_t offset = 0;;)
            {
                OVERLAPPED where{};
                where.Offset = static_cast<DWORD>(offset);
                where.OffsetHigh = static_cast<DWORD>(offset >> 32);
                DWORD read = 0;
                if (!ReadFile(file, part.data(), static_cast<DWORD>(part.size()), &read, &where) || read == 0)
                {
                    return false;
                }
                offset += read;
                buffer.append(part, 0, read);
                if (buffer.find(text) != std::string::npos || buffer.find(wide) != std::string::npos)
                {
                    return true;
                }
                buffer.erase(0, buffer.size() - std::min(buffer.size(), wide.size()));
            }
        }

        // The exe of a .NET program is the same few kilobytes for all of them
        // and starts the library beside it. That can be another one tomorrow, and
        // the exe, its hash and its signature stay what they were.
        inline bool StartsWhatLiesBeside(const std::wstring& path)
        {
            const auto dot = path.find_last_of(L"./\\");
            const auto stem = dot != std::wstring::npos && path[dot] == L'.' ? path.substr(0, dot) : path;
            for (const auto ending : { L".dll", L".runtimeconfig.json" })
            {
                if (GetFileAttributesW((stem + ending).c_str()) != INVALID_FILE_ATTRIBUTES)
                {
                    return true;
                }
            }
            return false;
        }

        // A host by anything the file shows, or None.
        inline Host HostFromFile(HANDLE file, const std::wstring& path, std::initializer_list<std::wstring_view> versionNames)
        {
            const auto wide = [](std::string_view text) { return std::wstring{ text.begin(), text.end() }; };
            for (const auto name : versionNames)
            {
                if (const auto host = name.empty() ? Host::None : HostFromName(name); host != Host::None)
                {
                    return host;
                }
            }

            const ImageNames image{ file };
            auto symbols = wide(image.symbols);
            symbols.resize(symbols.size() - (LowerInvariant(symbols).ends_with(L".pdb") ? 4 : 0));
            if (const auto host = symbols.empty() ? Host::None : HostFromName(symbols); host != Host::None)
            {
                return host;
            }
            for (const auto& library : image.libraries)
            {
                // Git's and Cygwin's: bash, perl, ssh, env and what else comes
                // with them. And an interpreter built as a library.
                const auto name = LowerInvariant(wide(library));
                if (name == L"msys-2.0.dll" || name == L"cygwin1.dll")
                {
                    return Host::Other;
                }
                if (const auto host = HostFromName(name); host != Host::None)
                {
                    return host;
                }
            }

            // It looks for .NET to run something with.
            if (HoldsText(file, "hostfxr"))
            {
                return Host::Other;
            }

            // Every other name of the same file.
            std::wstring link(32 * 1024, L'\0');
            auto length = static_cast<DWORD>(link.size());
            const auto find = FindFirstFileNameW(path.c_str(), 0, &length, link.data());
            if (find == INVALID_HANDLE_VALUE)
            {
                return Host::None;
            }
            auto out = Host::None;
            do
            {
                out = HostFromName(std::wstring_view{ link.c_str() });
                length = static_cast<DWORD>(link.size());
            } while (out == Host::None && FindNextFileNameW(find, &length, link.data()));
            FindClose(find);
            return out;
        }

        // Whether opening this path stays on this PC. A name in a log can be
        // anything, and only looking at \\server\share sends that server this
        // user's name and a hash made from the password.
        inline bool IsOnThisPc(const std::wstring& path)
        {
            if (path.size() < 4 || path.size() >= 32 * 1024 || !IsAlnum(path[0]) || path[1] != L':' || path[2] != L'\\' || path.find(L'/') != std::wstring::npos)
            {
                return false;
            }
            const auto kind = GetDriveTypeW(path.substr(0, 3).c_str());
            if (kind != DRIVE_FIXED && kind != DRIVE_REMOVABLE && kind != DRIVE_RAMDISK)
            {
                return false;
            }
            // subst can point a letter at a share.
            std::array<wchar_t, 1024> device{};
            if (!QueryDosDeviceW(path.substr(0, 2).c_str(), device.data(), static_cast<DWORD>(device.size())) || !std::wstring_view{ device.data() }.starts_with(L"\\Device\\"))
            {
                return false;
            }
            // So can a link, in any folder on the way. Each one is looked at
            // before anything behind it is.
            for (auto end = path.find(L'\\', 3);; end = path.find(L'\\', end + 1))
            {
                const auto part = path.substr(0, end);
                const Handle there{ CreateFileW(part.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr) };
                FILE_ATTRIBUTE_TAG_INFO tag{};
                if (!there || !GetFileInformationByHandleEx(there.Get(), FileAttributeTagInfo, &tag, sizeof(tag)) ||
                    ((tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(tag.ReparseTag)))
                {
                    return false;
                }
                if (end == std::wstring::npos)
                {
                    return true;
                }
            }
        }

        // `originalName` and `internalName`: what it was built as.
        inline void ReadVersion(FileFacts& facts, std::wstring& originalName, std::wstring& internalName)
        {
            DWORD ignored = 0;
            const auto size = GetFileVersionInfoSizeExW(FILE_VER_GET_NEUTRAL, facts.path.c_str(), &ignored);
            if (size == 0 || size > 1024 * 1024)
            {
                return;
            }
            std::vector<std::byte> block(size);
            if (!GetFileVersionInfoExW(FILE_VER_GET_NEUTRAL, facts.path.c_str(), 0, size, block.data()))
            {
                return;
            }
            struct Language
            {
                WORD language;
                WORD codePage;
            };
            Language* languages = nullptr;
            UINT bytes = 0;
            if (!VerQueryValueW(block.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&languages), &bytes) || bytes < sizeof(Language))
            {
                return;
            }
            const auto read = [&](const wchar_t* what) -> std::wstring {
                wchar_t query[80]{};
                swprintf_s(query, L"\\StringFileInfo\\%04x%04x\\%s", languages->language, languages->codePage, what);
                wchar_t* text = nullptr;
                UINT length = 0;
                if (!VerQueryValueW(block.data(), query, reinterpret_cast<void**>(&text), &length) || length == 0)
                {
                    return {};
                }
                const std::wstring_view value{ text, length };
                return CleanLine(value.substr(0, value.find(L'\0')), 128);
            };
            facts.product = read(L"ProductName");
            originalName = read(L"OriginalFilename");
            internalName = read(L"InternalName");
        }

        // The number of the file's last change in the volume's journal. A
        // program can set a file's times to anything; it can't set this. 0 if
        // the volume keeps no journal.
        inline std::wstring ChangeNumber(HANDLE file)
        {
            alignas(8) std::byte buffer[1024]{};
            DWORD bytes = 0;
            if (!DeviceIoControl(file, FSCTL_READ_FILE_USN_DATA, nullptr, 0, buffer, sizeof(buffer), &bytes, nullptr) || bytes < sizeof(USN_RECORD_V2))
            {
                return {};
            }
            const auto header = reinterpret_cast<const USN_RECORD_COMMON_HEADER*>(buffer);
            const auto usn = header->MajorVersion == 2 ? reinterpret_cast<const USN_RECORD_V2*>(buffer)->Usn :
                             header->MajorVersion == 3 ? reinterpret_cast<const USN_RECORD_V3*>(buffer)->Usn :
                                                         0;
            FILE_ID_INFO id{};
            if (usn == 0 || !GetFileInformationByHandleEx(file, FileIdInfo, &id, sizeof(id)))
            {
                return {};
            }
            auto out = std::to_wstring(usn) + L"|" + std::to_wstring(id.VolumeSerialNumber);
            for (const auto byte : id.FileId.Identifier)
            {
                out += L"." + std::to_wstring(byte);
            }
            return out;
        }

        inline std::wstring CommandLineOf(HANDLE process)
        {
            using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
            static const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
            static constexpr auto processCommandLineInformation = 60;
            struct Text
            {
                USHORT length;
                USHORT maximumLength;
                const wchar_t* buffer;
            };
            alignas(8) std::array<std::byte, 0x10000 + 64> buffer;
            ULONG length = 0;
            if (!query || query(process, processCommandLineInformation, buffer.data(), static_cast<ULONG>(buffer.size()), &length) < 0)
            {
                return {};
            }
            const auto text = reinterpret_cast<const Text*>(buffer.data());
            return text->buffer ? std::wstring{ text->buffer, text->length / sizeof(wchar_t) } : std::wstring{};
        }
    }

    // The script on a command line: the first argument that is named like one.
    // A guess about something the program can write itself, for show only.
    inline std::wstring ScriptOf(std::wstring_view commandLine)
    {
        if (commandLine.empty())
        {
            return {};
        }
        auto count = 0;
        const auto arguments = CommandLineToArgvW(std::wstring{ commandLine }.c_str(), &count);
        if (!arguments)
        {
            return {};
        }
        std::wstring out;
        for (auto i = 1; i < count && out.empty(); i++)
        {
            const auto leaf = details::LowerInvariant(details::Leaf(arguments[i]));
            for (const auto extension : { L".ps1", L".py", L".pyw", L".js", L".mjs", L".cjs", L".ts", L".mts", L".cmd", L".bat", L".vbs", L".wsf", L".sh", L".rb", L".pl", L".php", L".ahk", L".jar" })
            {
                if (leaf.ends_with(extension))
                {
                    out = CleanLine(details::Leaf(arguments[i]), MaxNameChars);
                    break;
                }
            }
        }
        LocalFree(arguments);
        return out;
    }

    // Reads and checks files, and remembers what it found for as long as the
    // file does not change.
    class FileReader
    {
    public:
        // `process`: the file is only accepted as the one this process runs.
        std::optional<FileFacts> Read(const std::wstring& path, HANDLE process = nullptr)
        {
            auto facts = _read(path, process);
            // Not remembered with the rest: it isn't in the file, and can change
            // while the file stays as it is.
            if (facts && facts->host == Host::None && details::StartsWhatLiesBeside(facts->path))
            {
                facts->host = Host::Other;
            }
            return facts;
        }

        // The program at a path, for one chosen in Settings or found in the
        // log. Says nothing about any process.
        Client IdentifyFile(const std::wstring& path)
        {
            Client client;
            client.path = path;
            if (auto facts = Read(path))
            {
                _apply(client, std::move(*facts));
            }
            return client;
        }

        // The same for a path nobody has chosen. One that leads off this PC
        // isn't touched.
        Client IdentifyFileHere(const std::wstring& path)
        {
            if (!details::IsOnThisPc(path))
            {
                Client client;
                client.path = path;
                return client;
            }
            return IdentifyFile(path);
        }

        // The program behind a process handle that has been open since the
        // pipe was connected, so that its pid can't have passed to another.
        // `connectedAt`, a FILETIME, is when it connected: a process younger
        // than its own connection took over the pid of the one that made it.
        Client IdentifyProcess(HANDLE process, uint32_t pid, uint64_t connectedAt, std::wstring_view ancestry)
        {
            Client client;
            client.pid = pid;
            client.ancestry = ancestry;
            FILETIME created{}, exited{}, kernel{}, user{};
            if (!process || !GetProcessTimes(process, &created, &exited, &kernel, &user))
            {
                return client;
            }
            client.started = (static_cast<uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
            if (client.started > connectedAt)
            {
                return client;
            }
            const auto path = details::ImagePath(process);
            if (path.empty())
            {
                return client;
            }

            if (auto facts = Read(path, process))
            {
                _apply(client, std::move(*facts));
                if (IsUnderWsl(ancestry))
                {
                    client.host = Host::Wsl;
                }
            }

            const auto parent = ancestry.substr(0, std::min(ancestry.find(L" < "), ancestry.size()));
            const auto parentName = CleanLine(parent.substr(0, parent.rfind(L' ')), MaxNameChars);
            const auto script = client.IsOwnProgram() ? std::wstring{} : ScriptOf(details::CommandLineOf(process));
            // The path stays empty for one that is unknown: it is only what it
            // looks like.
            client.looksLike = CleanLine(details::Leaf(path), MaxNameChars);
            if (!script.empty())
            {
                client.looksLike += L" running " + script;
            }
            if (!parentName.empty())
            {
                client.looksLike += L", started by " + parentName;
            }
            return client;
        }

    private:
        std::optional<FileFacts> _read(const std::wstring& path, HANDLE process)
        {
            // No sharing for writing or deleting: from here until the handle
            // closes, this file can't be changed, moved or replaced.
            const details::Handle file{ CreateFileW(path.c_str(), process ? GENERIC_READ | GENERIC_EXECUTE : GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr) };
            if (!file)
            {
                return std::nullopt;
            }
            FileFacts facts;
            facts.path = details::FinalPath(file.Get());
            if (facts.path.empty())
            {
                return std::nullopt;
            }
            // Now that the file can't move: is it what the process runs? The
            // path has to be right as well, because permissions name it.
            if (process && (!details::RunsFile(process, file.Get()) || !details::SameNoCase(details::ImagePath(process), facts.path)))
            {
                return std::nullopt;
            }

            auto change = details::ChangeNumber(file.Get());
            if (!change.empty())
            {
                const std::scoped_lock lock{ _lock };
                const auto found = std::find_if(_known.begin(), _known.end(), [&](const auto& one) { return one.first == change && one.second.path == facts.path; });
                if (found != _known.end())
                {
                    return found->second;
                }
            }

            facts.publisher = details::PublisherOf(file.Get(), facts.path);
            if (facts.publisher.empty())
            {
                facts.hash = details::HashOf(file.Get());
                if (facts.hash.empty())
                {
                    return std::nullopt;
                }
            }
            std::wstring originalName;
            std::wstring internalName;
            details::ReadVersion(facts, originalName, internalName);
            facts.host = details::HostFromFile(file.Get(), facts.path, { facts.path, originalName, internalName, facts.product });

            if (!change.empty())
            {
                const std::scoped_lock lock{ _lock };
                _known.emplace_front(std::move(change), facts);
                if (_known.size() > 64)
                {
                    _known.pop_back();
                }
            }
            return facts;
        }

        static void _apply(Client& client, FileFacts facts)
        {
            client.path = std::move(facts.path);
            client.publisher = std::move(facts.publisher);
            client.hash = std::move(facts.hash);
            client.product = std::move(facts.product);
            // A copy of python.exe under another name is still Python, and a
            // program made with Electron runs any script it is handed
            // (ELECTRON_RUN_AS_NODE), whoever signed it.
            client.host = facts.host;
        }

        std::mutex _lock;
        std::deque<std::pair<std::wstring, FileFacts>> _known;
    };

    // Nobody there: no key and no mouse for five minutes, or a locked session.
    inline bool IsAway() noexcept
    {
        static constexpr DWORD idle = 5 * 60 * 1000;

        LASTINPUTINFO last{ sizeof(last) };
        if (GetLastInputInfo(&last) && GetTickCount() - last.dwTime >= idle)
        {
            return true;
        }
        LPWSTR buffer = nullptr;
        DWORD bytes = 0;
        auto locked = false;
        if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfoEx, &buffer, &bytes) && buffer)
        {
            const auto info = reinterpret_cast<const WTSINFOEXW*>(buffer);
            locked = bytes >= sizeof(*info) && info->Level == 1 && info->Data.WTSInfoExLevel1.SessionFlags == WTS_SESSIONSTATE_LOCK;
            WTSFreeMemory(buffer);
        }
        return locked;
    }
}
