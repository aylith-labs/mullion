// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Keys for programs on the control pipe that Windows cannot tell apart: a
// script is powershell.exe or python.exe whoever wrote it (doc/control-pipe.md,
// "Asking first"). Mullion makes a key, hands it over once, and keeps its hash.
//
// A key says that its holder was given it, or could read it where the holder
// keeps it. It says nothing about which program that is.

#pragma once

#include <windows.h>
#include <appmodel.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#pragma comment(lib, "bcrypt.lib")

namespace OutsideGate
{
    using Hash = std::array<uint8_t, 32>;

    // Fed in pieces, so a file does not have to fit in memory.
    class Sha256
    {
    public:
        Sha256() noexcept
        {
            if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &_hash, nullptr, 0, nullptr, 0, 0) < 0)
            {
                _hash = nullptr;
            }
        }
        ~Sha256()
        {
            if (_hash)
            {
                BCryptDestroyHash(_hash);
            }
        }
        Sha256(const Sha256&) = delete;
        Sha256& operator=(const Sha256&) = delete;

        void Add(const void* data, size_t size) noexcept
        {
            if (_hash && BCryptHashData(_hash, const_cast<PUCHAR>(static_cast<const UCHAR*>(data)), static_cast<ULONG>(size), 0) < 0)
            {
                BCryptDestroyHash(_hash);
                _hash = nullptr;
            }
        }

        // Nothing if any step failed: a hash of half a file must never be
        // taken for the hash of a file.
        std::optional<Hash> Finish() noexcept
        {
            Hash out{};
            if (!_hash || BCryptFinishHash(_hash, out.data(), static_cast<ULONG>(out.size()), 0) < 0)
            {
                return std::nullopt;
            }
            return out;
        }

    private:
        BCRYPT_HASH_HANDLE _hash{ nullptr };
    };

    inline std::string ToHex(const Hash& hash)
    {
        static constexpr char digits[] = "0123456789abcdef";
        std::string out;
        out.reserve(hash.size() * 2);
        for (const auto byte : hash)
        {
            out.push_back(digits[byte >> 4]);
            out.push_back(digits[byte & 15]);
        }
        return out;
    }

    inline std::optional<Hash> FromHex(std::string_view text) noexcept
    {
        Hash out{};
        if (text.size() != out.size() * 2)
        {
            return std::nullopt;
        }
        for (size_t i = 0; i < text.size(); i++)
        {
            const auto ch = text[i];
            const auto value = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 :
                                                                                            -1;
            if (value < 0)
            {
                return std::nullopt;
            }
            out[i / 2] = static_cast<uint8_t>((out[i / 2] << 4) | value);
        }
        return out;
    }

    // 160 random bits as "mk_" and 32 letters and digits. Nothing in it needs
    // quoting in a shell. Empty if Windows has no random bits to give, and then
    // there is no key: never a weaker one.
    inline std::string MakeKey()
    {
        static constexpr char alphabet[] = "abcdefghijklmnopqrstuvwxyz234567";
        std::array<uint8_t, 20> bytes{};
        if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0)
        {
            return {};
        }
        std::string key{ "mk_" };
        uint32_t buffer = 0;
        auto bits = 0;
        for (const auto byte : bytes)
        {
            buffer = (buffer << 8) | byte;
            bits += 8;
            while (bits >= 5)
            {
                bits -= 5;
                key.push_back(alphabet[(buffer >> bits) & 31]);
            }
        }
        SecureZeroMemory(bytes.data(), bytes.size());
        return key;
    }

    inline bool LooksLikeKey(std::string_view text) noexcept
    {
        if (text.size() != 35 || !text.starts_with("mk_"))
        {
            return false;
        }
        for (const auto ch : text.substr(3))
        {
            if (!((ch >= 'a' && ch <= 'z') || (ch >= '2' && ch <= '7')))
            {
                return false;
            }
        }
        return true;
    }

    // A key as it is handed out: with the Mullion that made it, so that a
    // script can tell whether the program on the other end of a pipe is the one
    // the key is for, before it sends it. Any program can make a pipe with the
    // right name. `issuer`: a package family name, or the path of the exe.
    inline std::string KeyFrom(std::string_view key, std::string_view issuer)
    {
        std::string out{ key };
        if (!key.empty() && !issuer.empty())
        {
            out.push_back('@');
            out.append(issuer);
        }
        return out;
    }

    // This Mullion's name in that sense.
    inline std::string ThisIssuer()
    {
        std::wstring name(32 * 1024, L'\0');
        auto length = static_cast<UINT32>(name.size());
        if (GetCurrentPackageFamilyName(&length, name.data()) == ERROR_SUCCESS && length > 0)
        {
            name.resize(length - 1);
        }
        else
        {
            name.resize(GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size())));
        }
        std::string out;
        if (!name.empty())
        {
            const auto size = static_cast<int>(name.size());
            out.resize(std::max(0, WideCharToMultiByte(CP_UTF8, 0, name.data(), size, nullptr, 0, nullptr, nullptr)));
            WideCharToMultiByte(CP_UTF8, 0, name.data(), size, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        }
        return out;
    }

    // The key without that. A script may send it either way.
    inline std::string_view BareKey(std::string_view text) noexcept
    {
        return text.substr(0, text.find('@'));
    }

    // What is kept of a key. 160 random bits need no salt and no slow hash.
    inline std::optional<Hash> HashKey(std::string_view key) noexcept
    {
        Sha256 hash;
        hash.Add(key.data(), key.size());
        return hash.Finish();
    }

    // Takes as long for a near miss as for a far one.
    inline bool SameHash(const Hash& a, const Hash& b) noexcept
    {
        volatile uint8_t difference = 0;
        for (size_t i = 0; i < a.size(); i++)
        {
            difference = static_cast<uint8_t>(difference | (a[i] ^ b[i]));
        }
        return difference == 0;
    }
}
