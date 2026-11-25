// Shared from Lintel paths/. Run conformance/sync-paths.mjs to update.
#pragma once
#include <string_view>
namespace Lintel {
inline constexpr std::wstring_view windowsPathPattern = LR"lintel((?<=\x27)(?:[A-Za-z]:[\\/]|\\\\[^\s\\/"\x27]+[\\/])(?:[^\s"\x27<>|]| (?! ))*[^\s"\x27<>|](?=\x27)|(?<=")(?:[A-Za-z]:[\\/]|\\\\[^\s\\/"\x27]+[\\/])(?:[^\s"\x27<>|]| (?! ))*[^\s"\x27<>|](?=")|(?<![\w/])(?:[A-Za-z]:[\\/]|\\\\[^\s\\/]+[\\/])[^\s<>"\x27`|;,()\[\]{}]*[^\s<>"\x27`|;,()\[\]{}.:!?])lintel";
inline constexpr std::wstring_view posixPathPattern = LR"lintel((?<=\x27)~?/(?!/)(?:[^\s"\x27<>|]| (?! ))*[^\s"\x27<>|](?=\x27)|(?<=")~?/(?!/)(?:[^\s"\x27<>|]| (?! ))*[^\s"\x27<>|](?=")|(?<![\w:/\\~])~?/(?!/)[^\s<>"\x27`|;,()\[\]{}]*[^\s<>"\x27`|;,()\[\]{}.:!?])lintel";
}
