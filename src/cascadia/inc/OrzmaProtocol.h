// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Programs that were written for orzma (https://github.com/not-elm/orzma) put live pages into
// the terminal too, and talk to them. This is the host's side of its control socket as of
// orzma 0.6.1: one JSON object per line. See doc/inline-pages.md.
//
//   {"op":"register","kind":"inline","html":"<p>hi"}  ->  {"ok":true,"handle":"…","instance":"…"}
//   {"op":"mount","instance":"…","row":0,"col":0,"rows":10,"cols":40}
//
// Nothing here needs a socket, a window or a WebView2, so that it can be tested without them.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json/json.h>
#include <til.h>
#include <til/string.h>
#include <til/u8u16convert.h>

namespace Microsoft::Terminal::Orzma
{
    // What a line may have. The first one only carries the token.
    inline constexpr size_t MaxFirstLine = 4 * 1024;
    inline constexpr size_t MaxLine = 32 * 1024 * 1024;
    inline constexpr size_t MaxHtml = 4 * 1024 * 1024;
    inline constexpr uint64_t MaxFile = 64ull * 1024 * 1024;
    inline constexpr int MaxRows = 200;
    inline constexpr int MaxColumns = 400;
    // orzma has no limit for these two. A program that needs more of them is broken.
    inline constexpr size_t MaxRegistrations = 64;
    inline constexpr size_t MaxInstances = 256;

    enum class Kind
    {
        Folder,
        Html,
        Url,
    };

    // What is held down with a key.
    enum Held : int
    {
        Alt = 1,
        Ctrl = 2,
        Shift = 4,
        Meta = 8,
    };

    // A key that the program wants for itself while the page has the keyboard: one on the
    // keyboard, or a sign that some key makes.
    struct Chord
    {
        int vkey = 0;
        wchar_t sign = 0;
        int held = 0;

        bool operator==(const Chord&) const = default;
    };

    using Chords = std::vector<Chord>;

    // One that somebody pressed while a page had the keyboard.
    struct PressedKey
    {
        int vkey = 0;
        int held = 0;
        // Typed with AltGr, which isn't one of those that are held.
        bool typed = false;
        std::wstring key;

        wchar_t Sign() const noexcept { return key.size() == 1 ? key.front() : L'\0'; }
    };

    struct Registration
    {
        // Also the host in the address of its pages.
        std::wstring handle;
        Kind kind = Kind::Html;
        std::filesystem::path root;
        std::wstring entry;
        std::string html;
        std::wstring url;
        // Whether it takes the mouse and the keyboard.
        bool interactive = true;
        // Whether the page gets window.orzma.
        bool bridge = true;
        // Scripts that run before its own.
        std::vector<std::wstring> preload;
        // The one thing that can change.
        std::atomic<std::shared_ptr<const Chords>> keys;

        // Where its own pages live. Nothing for one from the web.
        std::wstring Origin() const
        {
            return kind == Kind::Url ? std::wstring{} : L"orzma://" + handle + L"/";
        }
    };

    // Counted from 0, and from the top of the screen.
    struct Place
    {
        int row = 0;
        int column = 0;
        int rows = 0;
        int columns = 0;

        bool operator==(const Place&) const = default;
    };

    struct Navigation
    {
        enum class Action
        {
            Back,
            Forward,
            Reload,
            To,
        };
        Action action = Action::Reload;
        std::wstring url;
    };

    namespace details
    {
        inline std::array<uint8_t, 16> random()
        {
            GUID first{}, second{};
            THROW_IF_FAILED(CoCreateGuid(&first));
            THROW_IF_FAILED(CoCreateGuid(&second));
            // Six bits of a GUID say what kind it is. So each gives half.
            std::array<uint8_t, 16> bytes{};
            const auto a = reinterpret_cast<const uint8_t*>(&first);
            const auto b = reinterpret_cast<const uint8_t*>(&second);
            for (size_t i = 0; i < 6; i++)
            {
                bytes[i] = a[i];
                bytes[i + 6] = b[i];
            }
            for (size_t i = 12; i < 16; i++)
            {
                bytes[i] = gsl::narrow_cast<uint8_t>(a[i] ^ b[i - 12]);
            }
            return bytes;
        }

        // 128 bits as 26 letters and digits that are lower case already, so that they can be a host.
        inline std::wstring base32(const std::array<uint8_t, 16>& bytes)
        {
            static constexpr std::wstring_view letters{ L"abcdefghijklmnopqrstuvwxyz234567" };
            std::wstring out;
            uint32_t bits = 0;
            auto count = 0;
            for (const auto byte : bytes)
            {
                bits = bits << 8 | byte;
                for (count += 8; count >= 5; count -= 5)
                {
                    out.push_back(letters[bits >> (count - 5) & 31]);
                }
            }
            out.push_back(letters[bits << (5 - count) & 31]);
            return out;
        }

        inline std::wstring hex(const std::array<uint8_t, 16>& bytes)
        {
            static constexpr std::wstring_view letters{ L"0123456789abcdef" };
            std::wstring out;
            for (const auto byte : bytes)
            {
                out.push_back(letters[byte >> 4]);
                out.push_back(letters[byte & 15]);
            }
            return out;
        }

        inline std::optional<Json::Value> parse(const std::string_view text)
        {
            if (text.empty() || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), gsl::narrow_cast<int>(text.size()), nullptr, 0))
            {
                return std::nullopt;
            }
            try
            {
                Json::CharReaderBuilder builder;
                builder["allowComments"] = false;
                builder["allowTrailingCommas"] = false;
                builder["failIfExtra"] = true;
                builder["stackLimit"] = 128;
                const std::unique_ptr<Json::CharReader> reader{ builder.newCharReader() };
                Json::Value json;
                if (reader->parse(text.data(), text.data() + text.size(), &json, nullptr))
                {
                    return json;
                }
            }
            catch (...)
            {
                // Too deep.
            }
            return std::nullopt;
        }

        inline std::string line(const Json::Value& json)
        {
            static const auto builder = []() {
                Json::StreamWriterBuilder b;
                b["indentation"] = "";
                b["emitUTF8"] = true;
                return b;
            }();
            return Json::writeString(builder, json);
        }

        inline std::optional<std::string> text(const Json::Value& json, const char* name)
        {
            const auto& value = json[name];
            return value.isString() ? std::optional{ value.asString() } : std::nullopt;
        }

        inline std::optional<std::wstring> wide(const Json::Value& json, const char* name)
        {
            std::wstring out;
            const auto value = text(json, name);
            return value && SUCCEEDED(til::u8u16(*value, out)) ? std::optional{ std::move(out) } : std::nullopt;
        }

        // Nothing for what has the wrong type, and then the whole line counts for nothing.
        inline std::optional<bool> flag(const Json::Value& json, const char* name, const bool otherwise)
        {
            return !json.isMember(name)   ? std::optional{ otherwise } :
                   json[name].isBool() ? std::optional{ json[name].asBool() } :
                                         std::nullopt;
        }

        inline std::optional<int> number(const Json::Value& json, const char* name)
        {
            const auto& value = json[name];
            return value.isIntegral() && value.isInt() && value.asInt() >= 0 && value.asInt() <= 65535 ? std::optional{ value.asInt() } : std::nullopt;
        }

        // The key that orzma calls this, or nothing.
        inline std::optional<Chord> key(const std::string_view name)
        {
            static constexpr std::array<std::pair<std::string_view, int>, 15> names{ {
                { "tab", VK_TAB },
                { "backtab", VK_TAB },
                { "esc", VK_ESCAPE },
                { " ", VK_SPACE },
                { "up", VK_UP },
                { "down", VK_DOWN },
                { "left", VK_LEFT },
                { "right", VK_RIGHT },
                { "pageup", VK_PRIOR },
                { "pagedown", VK_NEXT },
                { "home", VK_HOME },
                { "end", VK_END },
                { "enter", VK_RETURN },
                { "backspace", VK_BACK },
                { "delete", VK_DELETE },
            } };
            for (const auto& [known, vkey] : names)
            {
                if (name == known)
                {
                    return Chord{ .vkey = vkey };
                }
            }
            if (name.size() == 1)
            {
                const auto ch = name[0];
                return ch >= 'a' && ch <= 'z'   ? std::optional{ Chord{ .vkey = ch - 'a' + 'A' } } :
                       ch >= '0' && ch <= '9'   ? std::optional{ Chord{ .vkey = ch } } :
                       ch >= 'A' && ch <= 'Z'   ? std::nullopt :
                       ch > ' ' && ch <= '~'    ? std::optional{ Chord{ .sign = static_cast<wchar_t>(ch) } } :
                                                  std::nullopt;
            }
            for (auto i = 1; i <= 12; i++)
            {
                if (name == "f" + std::to_string(i))
                {
                    return Chord{ .vkey = VK_F1 + i - 1 };
                }
            }
            return std::nullopt;
        }

        // What orzma doesn't know it leaves out.
        inline std::optional<Chords> chords(const Json::Value& json, const char* name)
        {
            Chords all;
            const auto& list = json[name];
            if (!json.isMember(name))
            {
                return all;
            }
            if (!list.isArray())
            {
                return std::nullopt;
            }
            for (const auto& item : list)
            {
                if (!item.isObject() || !item["key"].isString() || (item.isMember("mods") && !item["mods"].isArray()))
                {
                    return std::nullopt;
                }
                auto chord = key(item["key"].asString());
                for (const auto& mod : item["mods"])
                {
                    const auto which = mod.isString() ? mod.asString() : std::string{};
                    const auto held = which == "alt"   ? Held::Alt :
                                      which == "ctrl"  ? Held::Ctrl :
                                      which == "shift" ? Held::Shift :
                                      which == "meta"  ? Held::Meta :
                                                         0;
                    if (!held)
                    {
                        chord.reset();
                    }
                    else if (chord)
                    {
                        chord->held |= held;
                    }
                }
                if (chord)
                {
                    all.push_back(*chord);
                }
            }
            return all;
        }

        // As the page's script reads them: see OrzmaScript.h.
        inline Json::Value list(const Chords& chords)
        {
            Json::Value all{ Json::arrayValue };
            for (const auto& chord : chords)
            {
                Json::Value one{ Json::arrayValue };
                one.append(chord.vkey);
                one.append(chord.sign ? std::string(1, static_cast<char>(chord.sign)) : std::string{});
                one.append(chord.held);
                all.append(std::move(one));
            }
            return all;
        }

        inline std::wstring escape(const std::wstring_view path)
        {
            std::wstring out;
            for (const auto byte : til::u16u8(path))
            {
                const auto c = static_cast<unsigned char>(byte);
                if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~' || c == '/')
                {
                    out.push_back(c);
                }
                else
                {
                    out.append(fmt::format(FMT_COMPILE(L"%{:02X}"), c));
                }
            }
            return out;
        }

        inline const char* schemeError(const std::wstring_view url)
        {
            const auto colon = url.find(L"://");
            auto scheme = std::wstring{ url.substr(0, colon == std::wstring_view::npos ? 0 : colon) };
            std::ranges::transform(scheme, scheme.begin(), [](const auto ch) { return til::tolower_ascii(ch); });
            if (scheme.empty())
            {
                // "mailto:x" has a scheme as well, and no host.
                return url.find(L':') == std::wstring_view::npos ? "invalid_url" : "unsupported_scheme";
            }
            if (scheme != L"http" && scheme != L"https")
            {
                return "unsupported_scheme";
            }
            const auto rest = url.substr(colon + 3);
            const auto authority = rest.substr(0, rest.find_first_of(L"/?#"));
            const auto host = authority.substr(authority.rfind(L'@') + 1);
            return host.empty() || host.starts_with(L':') || std::ranges::any_of(url, [](const auto ch) { return ch <= L' '; }) ? "invalid_url" : nullptr;
        }
    }

    // Whether the program wants a key that made this sign, or none. A sign may need Shift on one
    // keyboard and not on another, so that one doesn't count for it.
    inline bool Wants(const Chords& chords, const int vkey, const wchar_t sign, const int held)
    {
        return std::ranges::any_of(chords, [&](const auto& chord) {
            return chord.sign ? chord.sign == sign && (chord.held | Held::Shift) == (held | Held::Shift) :
                                chord.vkey == vkey && chord.held == held;
        });
    }

    // For the script in a page that looks for them.
    inline std::string KeysMessage(const Chords& chords)
    {
        Json::Value message{ Json::objectValue };
        message["kind"] = "orzma.keys";
        message["keys"] = details::list(chords);
        return details::line(message);
    }

    // A path in a folder, going by what is asked for: no way out of it, and no other name for
    // a file than its own. What comes back needn't be there.
    inline std::optional<std::filesystem::path> PathIn(const std::filesystem::path& root, const std::wstring_view entry)
    {
        auto path = root;
        size_t at = 0;
        auto any = false;
        while (at <= entry.size())
        {
            const auto end = std::min(entry.find(L'/', at), entry.size());
            const auto part = entry.substr(at, end - at);
            at = end + 1;
            // A colon starts a stream or names a drive. Windows takes a dot or a space off the end.
            if (part.empty() || part.back() == L'.' || part.back() == L' ' ||
                part.find_first_of(L"\\:*?\"<>|") != std::wstring_view::npos || std::ranges::any_of(part, [](const auto ch) { return ch < L' '; }))
            {
                return std::nullopt;
            }
            path /= part;
            any = true;
        }
        return any ? std::optional{ std::move(path) } : std::nullopt;
    }

    inline std::wstring AddressOf(const Registration& registration)
    {
        return registration.kind == Kind::Url    ? registration.url :
               registration.kind == Kind::Folder ? registration.Origin() + details::escape(registration.entry) :
                                                   registration.Origin() + L"index.html";
    }

    // The same for the path of an address, which comes with %20 and the like.
    inline std::optional<std::filesystem::path> PathInAddress(const std::filesystem::path& root, std::wstring_view path)
    {
        path = path.substr(0, path.find_first_of(L"?#"));
        if (path.starts_with(L'/'))
        {
            path.remove_prefix(1);
        }
        if (path.empty())
        {
            return PathIn(root, L"index.html");
        }

        std::string bytes;
        for (size_t i = 0; i < path.size(); i++)
        {
            const auto digit = [&](const size_t n) {
                const auto ch = n < path.size() ? til::tolower_ascii(path[n]) : L'\0';
                return ch >= L'0' && ch <= L'9' ? ch - L'0' : ch >= L'a' && ch <= L'f' ? ch - L'a' + 10 : -1;
            };
            if (path[i] == L'%')
            {
                if (digit(i + 1) < 0 || digit(i + 2) < 0)
                {
                    return std::nullopt;
                }
                bytes.push_back(static_cast<char>(digit(i + 1) * 16 + digit(i + 2)));
                i += 2;
            }
            else if (path[i] > L'~')
            {
                // A browser writes none of those.
                return std::nullopt;
            }
            else
            {
                bytes.push_back(static_cast<char>(path[i]));
            }
        }
        std::wstring decoded;
        // A slash that was written as %2F is part of a name, and no name has one.
        // And what isn't UTF-8 is no name at all.
        if (std::ranges::count(bytes, '/') != std::ranges::count(path, L'/') || FAILED(til::u8u16(bytes, decoded)) || decoded.find(L'\xFFFD') != std::wstring::npos)
        {
            return std::nullopt;
        }
        return PathIn(root, decoded);
    }

    // What a page is told that a file is, going by its name.
    inline std::wstring_view TypeOf(const std::wstring_view path)
    {
        static constexpr std::array<std::pair<std::wstring_view, std::wstring_view>, 35> types{ {
            { L"html", L"text/html; charset=utf-8" },
            { L"htm", L"text/html; charset=utf-8" },
            { L"css", L"text/css; charset=utf-8" },
            { L"js", L"text/javascript; charset=utf-8" },
            { L"mjs", L"text/javascript; charset=utf-8" },
            { L"json", L"application/json" },
            { L"map", L"application/json" },
            { L"webmanifest", L"application/manifest+json" },
            { L"wasm", L"application/wasm" },
            { L"txt", L"text/plain; charset=utf-8" },
            { L"md", L"text/markdown; charset=utf-8" },
            { L"csv", L"text/csv; charset=utf-8" },
            { L"xml", L"application/xml" },
            { L"pdf", L"application/pdf" },
            { L"svg", L"image/svg+xml" },
            { L"png", L"image/png" },
            { L"jpg", L"image/jpeg" },
            { L"jpeg", L"image/jpeg" },
            { L"gif", L"image/gif" },
            { L"webp", L"image/webp" },
            { L"avif", L"image/avif" },
            { L"bmp", L"image/bmp" },
            { L"ico", L"image/x-icon" },
            { L"woff", L"font/woff" },
            { L"woff2", L"font/woff2" },
            { L"ttf", L"font/ttf" },
            { L"otf", L"font/otf" },
            { L"mp4", L"video/mp4" },
            { L"webm", L"video/webm" },
            { L"mp3", L"audio/mpeg" },
            { L"m4a", L"audio/mp4" },
            { L"ogg", L"audio/ogg" },
            { L"wav", L"audio/wav" },
            { L"glb", L"model/gltf-binary" },
            { L"gltf", L"model/gltf+json" },
        } };
        const auto extension = path.substr(std::min(path.rfind(L'.'), path.size() - 1) + 1);
        const auto it = std::ranges::find_if(types, [&](const auto& type) { return til::equals_insensitive_ascii(type.first, extension); });
        return it == types.end() ? std::wstring_view{ L"application/octet-stream" } : it->second;
    }

    // The pane that a program runs in. Called on the thread of its connection.
    struct IPane
    {
        virtual ~IPane() = default;
        // Returns false when the pane has closed.
        virtual bool Add(const std::shared_ptr<class Program>& program, const std::shared_ptr<const Registration>& registration, const std::wstring& instance) = 0;
        virtual void Remove(const std::vector<std::wstring>& instances) = 0;
        virtual void Mount(const std::wstring& instance, const Place& place) = 0;
        virtual void Unmount(const std::wstring& instance) = 0;
        // Nothing: back to the terminal.
        virtual void Focus(const std::optional<std::wstring>& instance) = 0;
        virtual void Navigate(const std::wstring& instance, const Navigation& navigation) = 0;
        // A message for the script in those pages that is window.orzma.
        virtual void Tell(const std::vector<std::wstring>& instances, const std::string& message) = 0;
    };

    // A connection, from its first line to its end.
    class Program : public std::enable_shared_from_this<Program>
    {
    public:
        using Find = std::function<std::shared_ptr<IPane>(const std::wstring& token)>;
        // Takes a line without its end, from any thread.
        using Send = std::function<void(std::string line)>;

        Program(Find find, Send send, std::wstring path) :
            _find{ std::move(find) },
            _send{ std::move(send) },
            _path{ std::move(path) }
        {
        }

        // The file that runs, or nothing when Windows didn't say.
        const std::wstring& Path() const noexcept { return _path; }

        // Takes what arrived. Returns false when the connection has to be closed.
        bool Receive(const std::string_view bytes)
        {
            size_t at = 0;
            while (at < bytes.size())
            {
                const auto end = bytes.find('\n', at);
                const auto part = bytes.substr(at, end == std::string_view::npos ? end : end - at);
                if (_line.size() + part.size() > (_greeted ? MaxLine : MaxFirstLine))
                {
                    return false;
                }
                _line.append(part);
                if (end == std::string_view::npos)
                {
                    return true;
                }
                at = end + 1;
                auto line = std::exchange(_line, {});
                if (line.ends_with('\r'))
                {
                    line.pop_back();
                }
                if (!_take(line))
                {
                    return false;
                }
            }
            return true;
        }

        // The program is gone, and its pages with it.
        void Close()
        {
            std::vector<std::wstring> instances;
            {
                const std::lock_guard lock{ _mutex };
                for (const auto& [handle, entry] : _entries)
                {
                    instances.insert(instances.end(), entry.instances.begin(), entry.instances.end());
                }
                _entries.clear();
                _calls.clear();
            }
            if (const auto pane = _pane.lock(); pane && !instances.empty())
            {
                pane->Remove(instances);
            }
            _pane = {};
        }

        // ---- From a page. Any thread.

        void Call(const std::wstring& handle, const std::wstring& instance, const std::string& id, const std::string& method, const Json::Value& params)
        {
            // The count is for all programs, and none of them can answer for another.
            static std::atomic<uint64_t> counter;
            const auto own = std::to_string(counter++);
            if (!id.empty())
            {
                const std::lock_guard lock{ _mutex };
                _calls.insert_or_assign(own, std::pair{ instance, id });
            }
            _push("call", handle, [&](auto& json) {
                json["instance"] = til::u16u8(instance);
                json["reqId"] = own;
                json["method"] = method;
                json["params"] = params;
            });
        }

        // It looks like a call, and nobody waits for the answer.
        void AddressChanged(const std::wstring& handle, const std::wstring& instance, const std::wstring& address)
        {
            Json::Value params{ Json::objectValue };
            params["url"] = til::u16u8(address);
            Call(handle, instance, {}, "urlChanged", params);
        }

        void Event(const std::wstring& handle, const std::string& event, const Json::Value& payload)
        {
            _push("event", handle, [&](auto& json) {
                json["event"] = event;
                json["payload"] = payload;
            });
        }

        void Showing(const std::wstring& handle, const std::wstring& instance, const bool active)
        {
            _push("compositing", handle, [&](auto& json) {
                json["instance"] = til::u16u8(instance);
                json["active"] = active;
            });
        }

        void FocusChanged(const std::wstring& handle, const std::wstring& instance, const bool focused)
        {
            _push("focus_changed", handle, [&](auto& json) {
                json["instance"] = til::u16u8(instance);
                json["focused"] = focused;
            });
        }

    private:
        struct Entry
        {
            std::shared_ptr<Registration> registration;
            std::vector<std::wstring> instances;
        };

        Find _find;
        Send _send;
        std::wstring _path;
        std::string _line;
        bool _greeted = false;
        std::weak_ptr<IPane> _pane;

        std::mutex _mutex;
        std::map<std::wstring, Entry> _entries;
        // What a page waits for: by our number, its instance and its own.
        std::map<std::string, std::pair<std::wstring, std::string>> _calls;

        template<typename T>
        void _push(const char* op, const std::wstring& handle, T&& fill)
        {
            Json::Value json{ Json::objectValue };
            json["op"] = op;
            json["handle"] = til::u16u8(handle);
            fill(json);
            _send(details::line(json));
        }

        void _refuse(const char* error)
        {
            Json::Value json{ Json::objectValue };
            json["ok"] = false;
            json["error"] = error;
            _send(details::line(json));
        }

        // Every instance that is asked for has to be one of this connection.
        bool _owns(const std::wstring& instance)
        {
            const std::lock_guard lock{ _mutex };
            return std::ranges::any_of(_entries, [&](const auto& entry) { return std::ranges::find(entry.second.instances, instance) != entry.second.instances.end(); });
        }

        std::vector<std::wstring> _instancesOf(const std::wstring& handle)
        {
            const std::lock_guard lock{ _mutex };
            const auto it = _entries.find(handle);
            return it == _entries.end() ? std::vector<std::wstring>{} : it->second.instances;
        }

        bool _take(const std::string_view line)
        {
            const auto json = details::parse(line);
            const auto op = json && json->isObject() ? details::text(*json, "op").value_or("") : std::string{};
            if (!_greeted)
            {
                const auto token = op == "hello" ? details::wide(*json, "token") : std::nullopt;
                const auto pane = token ? _find(*token) : nullptr;
                _pane = pane;
                _greeted = pane != nullptr;
                return _greeted;
            }

            if (op == "register")
            {
                _register(*json);
            }
            else if (op == "new_instance")
            {
                if (const auto handle = details::wide(*json, "handle"))
                {
                    _newInstance(*handle);
                }
            }
            else if (op == "unregister")
            {
                if (const auto handle = details::wide(*json, "handle"))
                {
                    const auto instances = _instancesOf(*handle);
                    {
                        const std::lock_guard lock{ _mutex };
                        _entries.erase(*handle);
                        std::erase_if(_calls, [&](const auto& call) { return std::ranges::find(instances, call.second.first) != instances.end(); });
                    }
                    if (const auto pane = _pane.lock(); pane && !instances.empty())
                    {
                        pane->Remove(instances);
                    }
                }
            }
            else if (op == "reply")
            {
                _reply(*json);
            }
            else if (op == "emit")
            {
                const auto handle = details::wide(*json, "handle");
                const auto event = details::text(*json, "event");
                const auto pane = _pane.lock();
                if (pane && handle && event)
                {
                    Json::Value message{ Json::objectValue };
                    message["kind"] = "orzma.event";
                    message["event"] = *event;
                    message["payload"] = (*json)["payload"];
                    if (const auto instances = _instancesOf(*handle); !instances.empty())
                    {
                        pane->Tell(instances, details::line(message));
                    }
                }
            }
            else if (op == "set_forward_keys")
            {
                const auto handle = details::wide(*json, "handle");
                auto keys = details::chords(*json, "keys");
                if (handle && keys && json->isMember("keys"))
                {
                    const auto message = KeysMessage(*keys);
                    {
                        const std::lock_guard lock{ _mutex };
                        const auto it = _entries.find(*handle);
                        if (it == _entries.end())
                        {
                            return true;
                        }
                        it->second.registration->keys = std::make_shared<const Chords>(std::move(*keys));
                    }
                    if (const auto pane = _pane.lock())
                    {
                        pane->Tell(_instancesOf(*handle), message);
                    }
                }
            }
            else if (op == "focus")
            {
                const auto instance = details::wide(*json, "instance");
                const auto pane = _pane.lock();
                if (pane && (instance ? _owns(*instance) : (*json)["instance"].isNull()))
                {
                    pane->Focus(instance);
                }
            }
            else if (op == "mount" || op == "unmount" || op == "navigate")
            {
                const auto instance = details::wide(*json, "instance");
                const auto pane = _pane.lock();
                if (pane && instance && _owns(*instance))
                {
                    op == "mount"   ? _mount(*json, *pane, *instance) :
                    op == "unmount" ? pane->Unmount(*instance) :
                                      _navigate(*json, *pane, *instance);
                }
            }
            return true;
        }

        void _register(const Json::Value& json)
        {
            const auto kind = details::text(json, "kind").value_or("");
            const auto interactive = details::flag(json, "interactive", true);
            auto keys = details::chords(json, "forward_keys");
            const auto& preload = json["preload"];
            if (!interactive || !keys || (json.isMember("preload") && !preload.isArray()))
            {
                return;
            }

            auto registration = std::make_shared<Registration>();
            registration->interactive = *interactive;
            registration->keys = std::make_shared<const Chords>(std::move(*keys));
            for (const auto& script : preload)
            {
                std::wstring text;
                if (!script.isString() || FAILED(til::u8u16(script.asString(), text)))
                {
                    return;
                }
                registration->preload.push_back(std::move(text));
            }

            const char* error = nullptr;
            if (kind == "dir")
            {
                const auto root = details::wide(json, "root");
                const auto entry = details::wide(json, "entry");
                if (!root || !entry)
                {
                    return;
                }
                registration->kind = Kind::Folder;
                registration->root = *root;
                registration->entry = *entry;
                std::ranges::replace(registration->entry, L'\\', L'/');
                std::error_code ec;
                error = !registration->root.is_absolute() || !std::filesystem::is_directory(registration->root, ec) ? "invalid_root" :
                        !PathIn(registration->root, registration->entry)                                           ? "unsafe_entry" :
                                                                                                                      nullptr;
            }
            else if (kind == "inline")
            {
                auto html = details::text(json, "html");
                if (!html)
                {
                    return;
                }
                registration->kind = Kind::Html;
                registration->html = std::move(*html);
                error = registration->html.size() > MaxHtml ? "html_too_large" : nullptr;
            }
            else if (kind == "url")
            {
                const auto url = details::wide(json, "url");
                const auto bridge = details::flag(json, "bridge", false);
                if (!url || !bridge)
                {
                    return;
                }
                registration->kind = Kind::Url;
                registration->url = *url;
                registration->bridge = *bridge;
                error = details::schemeError(*url);
            }
            else
            {
                return;
            }

            if (error)
            {
                _refuse(error);
                return;
            }

            registration->handle = details::base32(details::random());
            const auto instance = details::hex(details::random());
            {
                const std::lock_guard lock{ _mutex };
                if (_entries.size() >= MaxRegistrations)
                {
                    error = "internal";
                }
            }
            const auto pane = _pane.lock();
            if (error || !pane || !pane->Add(shared_from_this(), registration, instance))
            {
                _refuse(error ? error : "owner_gone");
                return;
            }
            {
                const std::lock_guard lock{ _mutex };
                _entries.emplace(registration->handle, Entry{ registration, { instance } });
            }

            Json::Value answer{ Json::objectValue };
            answer["ok"] = true;
            answer["handle"] = til::u16u8(registration->handle);
            answer["instance"] = til::u16u8(instance);
            _send(details::line(answer));
        }

        void _newInstance(const std::wstring& handle)
        {
            std::shared_ptr<Registration> registration;
            size_t count = 0;
            {
                const std::lock_guard lock{ _mutex };
                for (const auto& [name, entry] : _entries)
                {
                    count += entry.instances.size();
                    if (name == handle)
                    {
                        registration = entry.registration;
                    }
                }
            }
            const auto instance = details::hex(details::random());
            const auto pane = _pane.lock();
            // orzma says "not_owner" for one of another connection, and so tells that it's there.
            const auto error = !registration                                                 ? "unknown_handle" :
                               count >= MaxInstances                                         ? "internal" :
                               !pane || !pane->Add(shared_from_this(), registration, instance) ? "owner_gone" :
                                                                                               nullptr;
            if (error)
            {
                _refuse(error);
                return;
            }
            {
                const std::lock_guard lock{ _mutex };
                _entries.at(handle).instances.push_back(instance);
            }
            Json::Value answer{ Json::objectValue };
            answer["ok"] = true;
            answer["instance"] = til::u16u8(instance);
            _send(details::line(answer));
        }

        void _reply(const Json::Value& json)
        {
            const auto id = details::text(json, "reqId");
            const auto ok = details::flag(json, "ok", false);
            if (!id || !ok || !json.isMember("ok"))
            {
                return;
            }
            std::pair<std::wstring, std::string> call;
            {
                const std::lock_guard lock{ _mutex };
                const auto it = _calls.find(*id);
                if (it == _calls.end())
                {
                    return;
                }
                call = std::move(it->second);
                _calls.erase(it);
            }
            const auto pane = _pane.lock();
            if (!pane)
            {
                return;
            }
            Json::Value message{ Json::objectValue };
            message["kind"] = "orzma";
            message["reqId"] = call.second;
            message["ok"] = *ok;
            if (*ok)
            {
                message["value"] = json["value"];
            }
            else
            {
                message["error"] = details::text(json, "error").value_or("");
            }
            pane->Tell({ call.first }, details::line(message));
        }

        static void _mount(const Json::Value& json, IPane& pane, const std::wstring& instance)
        {
            const auto row = details::number(json, "row");
            const auto column = details::number(json, "col");
            const auto rows = details::number(json, "rows");
            const auto columns = details::number(json, "cols");
            if (row && column && rows && columns && *rows >= 1 && *rows <= MaxRows && *columns >= 1 && *columns <= MaxColumns)
            {
                pane.Mount(instance, { *row, *column, *rows, *columns });
            }
        }

        static void _navigate(const Json::Value& json, IPane& pane, const std::wstring& instance)
        {
            const auto& action = json["action"];
            if (action.isObject())
            {
                if (const auto url = details::wide(action, "to"); url && !details::schemeError(*url))
                {
                    pane.Navigate(instance, { Navigation::Action::To, *url });
                }
                return;
            }
            const auto name = action.isString() ? action.asString() : std::string{};
            if (name == "back" || name == "forward" || name == "reload")
            {
                pane.Navigate(instance, { name == "back" ? Navigation::Action::Back : name == "forward" ? Navigation::Action::Forward : Navigation::Action::Reload, {} });
            }
        }
    };
}
