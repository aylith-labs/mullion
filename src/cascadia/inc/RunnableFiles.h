// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The files that Windows runs, or acts on, when they are "opened". A link to one
// is shown in Explorer and never opened: the terminal prints what any program
// wants, and a click on its output must not start anything. This is the only list.

#pragma once

#include <algorithm>
#include <cwctype>
#include <string>
#include <string_view>

namespace Microsoft::Terminal::RunnableFiles
{
    // Between bars, so one find() answers for a whole extension.
    inline constexpr std::wstring_view Extensions{
        // Programs and what installs them
        L"|exe|com|scr|pif|cpl|msc|msi|msp|mst|msix|msixbundle|appx|appxbundle|appinstaller|application|appref-ms|gadget|xbap|xll"
        // Shell scripts
        L"|bat|cmd|ps1|ps2|ps1xml|ps2xml|psc1|psc2|msh|msh1|msh2|mshxml|sh|bash|zsh|fish|nu"
        // Script hosts and languages whose installer takes over the extension
        L"|vbs|vbe|vb|js|jse|ws|wsf|wsc|wsh|sct|hta|py|pyw|pyc|pyo|pyz|pyzw|pl|rb|rbw|tcl|lua|jar|jnlp|ahk|au3"
        // Files that stand for something else, which can be any of the above
        L"|lnk|url|website|scf|library-ms|search-ms|searchconnector-ms|settingcontent-ms|desktop"
        // Files that change this computer or reach out from it when opened
        L"|reg|inf|chm|hlp|diagcab|diagpkg|diagcfg|rdp|theme|themepack|deskthemepack|"
    };

    // The extension Windows would act on, in lower case and without the dot.
    inline std::wstring ExtensionOf(std::wstring_view path)
    {
        // "evil.exe." and "evil.exe " both name evil.exe.
        while (!path.empty() && (path.back() == L'.' || path.back() == L' '))
        {
            path.remove_suffix(1);
        }
        if (const auto slash = path.find_last_of(L"/\\"); slash != path.npos)
        {
            path.remove_prefix(slash + 1);
        }
        const auto dot = path.find_last_of(L'.');
        if (dot == path.npos)
        {
            return {};
        }
        std::wstring extension{ path.substr(dot + 1) };
        // A stream name comes after a colon: "notes.exe:zone".
        if (const auto colon = extension.find(L':'); colon != extension.npos)
        {
            extension.resize(colon);
        }
        while (!extension.empty() && (extension.back() == L'.' || extension.back() == L' '))
        {
            extension.pop_back();
        }
        std::transform(extension.begin(), extension.end(), extension.begin(), [](const wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        return extension;
    }

    // pathExt is %PATHEXT%, which programs add their own extensions to.
    inline bool Runs(const std::wstring_view path, const std::wstring_view pathExt = {})
    {
        // A stream can carry its own extension: "notes.txt:run.exe".
        const auto name = path.substr(path.find_last_of(L"/\\") == path.npos ? 0 : path.find_last_of(L"/\\") + 1);
        if (const auto colon = name.find(L':'); colon != name.npos && colon > 1 && Runs(name.substr(colon + 1), pathExt))
        {
            return true;
        }

        const auto extension = ExtensionOf(path);
        if (extension.empty() || extension.find(L'|') != extension.npos)
        {
            return false;
        }
        if (Extensions.find(L"|" + extension + L"|") != Extensions.npos)
        {
            return true;
        }
        for (size_t start = 0; start < pathExt.size();)
        {
            const auto end = std::min(pathExt.find(L';', start), pathExt.size());
            if (ExtensionOf(pathExt.substr(start, end - start)) == extension)
            {
                return true;
            }
            start = end + 1;
        }
        return false;
    }
}
