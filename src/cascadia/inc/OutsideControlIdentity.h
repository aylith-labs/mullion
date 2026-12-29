// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Which program is on the other end of the control pipe, as far as Windows can
// tell (doc/control-pipe.md, "Asking first"): the file the process runs, who
// signed it, and the hash of one that nobody signed.
//
// Everything a program could arrange is kept apart from that. Its command line
// and its parent are for show. Its file is checked while a handle keeps the
// file from being changed or moved, and only after Windows has named that same
// file as the one the process runs, so a program can't start, move itself away
// and leave a trusted file in its place.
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
            { L"uvx", Host::Python },
            { L"node", Host::Node },
            { L"bun", Host::Node },
            { L"deno", Host::Node },
            { L"wscript", Host::WindowsScript },
            { L"cscript", Host::WindowsScript },
            { L"code", Host::VSCode },
            { L"code - insiders", Host::VSCode },
            { L"code - oss", Host::VSCode },
            { L"vscodium", Host::VSCode },
            { L"cursor", Host::VSCode },
            { L"windsurf", Host::VSCode },
            { L"wsl", Host::Wsl },
            { L"wslhost", Host::Wsl },
            { L"wslrelay", Host::Wsl },
            // Not in the design's list. Each runs what it is handed, so its
            // file says as little as python.exe's.
            { L"bash", Host::Other },
            { L"sh", Host::Other },
            { L"zsh", Host::Other },
            { L"fish", Host::Other },
            { L"nu", Host::Other },
            { L"busybox", Host::Other },
            { L"env", Host::Other },
            { L"ruby", Host::Other },
            { L"rubyw", Host::Other },
            { L"perl", Host::Other },
            { L"wperl", Host::Other },
            { L"php", Host::Other },
            { L"lua", Host::Other },
            { L"luajit", Host::Other },
            { L"tclsh", Host::Other },
            { L"java", Host::Other },
            { L"javaw", Host::Other },
            { L"dotnet", Host::Other },
            { L"electron", Host::Other },
            { L"autohotkey", Host::Other },
            { L"autohotkey32", Host::Other },
            { L"autohotkey64", Host::Other },
            { L"autohotkeyu32", Host::Other },
            { L"autohotkeyu64", Host::Other },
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
        };
        for (const auto& one : known)
        {
            if (lower == one.name)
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
        std::wstring originalName;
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

        inline void ReadVersion(FileFacts& facts)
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
            facts.originalName = read(L"OriginalFilename");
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
            // No sharing for writing or deleting: from here until the handle
            // closes, this file can't be changed, moved or replaced.
            const details::Handle file{ CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr) };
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
            // Asked again now that the file can't move. Windows follows the
            // running file when it is renamed, so if it still has this name,
            // it is this file.
            if (process && !details::SameNoCase(details::ImagePath(process), facts.path))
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
            details::ReadVersion(facts);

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

        // The program at a path, for one chosen in Settings or found in the
        // log. Says nothing about any process.
        Client IdentifyFile(const std::wstring& path)
        {
            Client client;
            client.path = path;
            client.host = HostFromName(path);
            if (auto facts = Read(path))
            {
                _apply(client, std::move(*facts));
            }
            else if (client.host == Host::None)
            {
                client.host = Host::Unknown;
            }
            return client;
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
            client.path = details::ImagePath(process);
            if (client.path.empty())
            {
                return client;
            }

            client.host = HostFromName(client.path);
            if (auto facts = Read(client.path, process))
            {
                _apply(client, std::move(*facts));
            }
            else if (client.host == Host::None)
            {
                client.host = Host::Unknown;
            }
            if (IsUnderWsl(ancestry))
            {
                client.host = Host::Wsl;
            }

            const auto parent = ancestry.substr(0, std::min(ancestry.find(L" < "), ancestry.size()));
            const auto parentName = CleanLine(parent.substr(0, parent.rfind(L' ')), MaxNameChars);
            const auto script = client.IsOwnProgram() ? std::wstring{} : ScriptOf(details::CommandLineOf(process));
            client.looksLike = CleanLine(details::Leaf(client.path), MaxNameChars);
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
        static void _apply(Client& client, FileFacts facts)
        {
            client.path = std::move(facts.path);
            client.publisher = std::move(facts.publisher);
            client.hash = std::move(facts.hash);
            client.product = std::move(facts.product);
            // A copy of python.exe under another name is still Python. Its
            // publisher signed the name it was built with.
            if (client.host == Host::None)
            {
                client.host = HostFromName(client.path);
            }
            if (client.host == Host::None && !facts.originalName.empty())
            {
                client.host = HostFromName(facts.originalName);
            }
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
