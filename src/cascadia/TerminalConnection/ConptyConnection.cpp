// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "ConptyConnection.h"

#include <conpty-static.h>
#include <winmeta.h>
#include <wil/stl.h>
#include <wil/win32_helpers.h>

#include "CTerminalHandoff.h"
#include "Keeper.h"
#include "../inc/KeptScreen.h"
#include "../../types/inc/utils.hpp"
#include <ActivityLog.h>
#include <ShellIntegration.h>

#include "ConptyConnection.g.cpp"

using namespace ::Microsoft::Console;

// Notes:
// There is a number of ways that the Conpty connection can be terminated (voluntarily or not):
// 1. The connection is Close()d
// 2. The pseudoconsole or process cannot be spawned during Start()
// 3. The read handle is terminated (when OpenConsole exits)
// In each of these termination scenarios, we need to be mindful of tripping the others.
// Close() (1) will cause the automatic triggering of (3).
// In a lot of cases, we use the connection state to stop "flapping."
//
// To figure out where we handle these, search for comments containing "EXIT POINT"

namespace winrt::Microsoft::Terminal::TerminalConnection::implementation
{
    // Every connection's output thread adds to it; see OutputBytes().
    static std::atomic<uint64_t> s_outputBytes{ 0 };

    // Where the shell integration scripts are, beside the binaries. Empty if they
    // aren't there.
    static const std::wstring& _shellIntegrationFolder()
    {
        static const auto folder = []() -> std::wstring {
            try
            {
                std::filesystem::path path{ wil::GetModuleFileNameW<std::wstring>(wil::GetModuleInstanceHandle()) };
                path.replace_filename(L"ShellIntegration");
                if (std::filesystem::exists(path / L"mullion.ps1"))
                {
                    return path.native();
                }
            }
            CATCH_LOG();
            return {};
        }();
        return folder;
    }

    // Function Description:
    // - launches the client application attached to the new pseudoconsole
    void ConptyConnection::_LaunchAttachedClient()
    {
        STARTUPINFOEX siEx{ 0 };
        siEx.StartupInfo.cb = sizeof(STARTUPINFOEX);
        siEx.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        SIZE_T size{};
        // This call will return an error (by design); we are ignoring it.
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
#pragma warning(suppress : 26414) // We don't move/touch this smart pointer, but we have to allocate strangely for the adjustable size list.
        auto attrList{ std::make_unique<std::byte[]>(size) };
#pragma warning(suppress : 26490) // We have to use reinterpret_cast because we allocated a byte array as a proxy for the adjustable size list.
        siEx.lpAttributeList = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(attrList.get());
        THROW_IF_WIN32_BOOL_FALSE(InitializeProcThreadAttributeList(siEx.lpAttributeList, 1, 0, &size));

        THROW_IF_WIN32_BOOL_FALSE(UpdateProcThreadAttribute(
            siEx.lpAttributeList,
            0,
            PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
            _hPC.get(),
            sizeof(HPCON),
            nullptr,
            nullptr));

        auto cmdline{ wil::ExpandEnvironmentStringsW<std::wstring>(_commandline.c_str()) }; // mutable copy -- required for CreateProcessW
        auto environment = _initialEnv;

        {
            // Ensure every connection has the unique identifier in the environment.
            // Convert connection Guid to string and ignore the enclosing '{}'.
            environment.as_map().insert_or_assign(L"WT_SESSION", Utils::GuidToPlainString(_sessionId));

            // The same identifier under our own name, for programs that need to tell us apart from
            // Windows Terminal. A Windows Terminal that is started from here inherits this one but
            // sets its own WT_SESSION, so the two are only equal inside of Mullion.
            // We don't set TERM_PROGRAM, because it takes precedence over WT_SESSION: Programs that
            // don't know our name would stop using the features they use in Windows Terminal.
            environment.as_map().insert_or_assign(L"MULLION_SESSION", Utils::GuidToPlainString(_sessionId));

            // GH#11057: This is how terminals say that they support 24-bit color.
            environment.as_map().try_emplace(L"COLORTERM", L"truecolor");

            // The profile Guid does include the enclosing '{}'
            environment.as_map().insert_or_assign(L"WT_PROFILE_ID", Utils::GuidToString(_profileGuid));

            // WSLENV is a colon-delimited list of environment variables (+flags) that should appear inside WSL
            // https://devblogs.microsoft.com/commandline/share-environment-vars-between-wsl-and-windows/

            // WSLENV.1: Get a handle to the WSLENV environment variable.
            auto& wslEnv = environment.as_map()[L"WSLENV"];
            std::wstring additionalWslEnv;

            // WSLENV.2: Figure out what variables are already in WSLENV.
            std::unordered_set<std::wstring> wslEnvVars{
                // We never want to put a custom Windows PATH variable into WSLENV,
                // because that would override WSL's computation of the NIX PATH.
                L"PATH",
            };
            for (const auto& part : til::split_iterator{ std::wstring_view{ wslEnv }, L':' })
            {
                // Each part may contain a variable name and flags (e.g., /p, /l, etc.)
                // We only care about the variable name for WSLENV.
                const auto key = til::safe_slice_len(part, 0, part.rfind(L'/'));
                wslEnvVars.emplace(key);
            }

            // WSLENV.3: Add our terminal-specific environment variables to WSLENV.
            static constexpr std::wstring_view builtinWslEnvVars[] = {
                L"WT_SESSION",
                L"WT_PROFILE_ID",
                L"MULLION_SESSION",
                L"COLORTERM",
            };
            // Misdiagnosis in MSVC 14.44.35207. No pointer arithmetic in sight.
#pragma warning(suppress : 26481) // Don't use pointer arithmetic. Use span instead (bounds.1).
            for (const auto& key : builtinWslEnvVars)
            {
                if (wslEnvVars.emplace(key).second)
                {
                    additionalWslEnv.append(key);
                    additionalWslEnv.push_back(L':');
                }
            }

            std::optional<::ShellIntegration::Launch> launch;
            if (const auto& folder = _shellIntegrationFolder(); _shellIntegration && !folder.empty())
            {
                // The profile's own variables are the last to be set, below.
                const auto lookup = [&](const wchar_t* name) -> std::wstring {
                    if (_environment)
                    {
                        if (const auto value = _environment.TryLookup(name))
                        {
                            return std::wstring{ winrt::unbox_value_or<hstring>(value, L"") };
                        }
                    }
                    const auto& map = environment.as_map();
                    const auto it = map.find(name);
                    return it == map.end() ? std::wstring{} : it->second;
                };
                launch = ::ShellIntegration::Prepare(cmdline, folder, lookup(L"PROMPT"), lookup(L"ENV"));
                if (launch && launch->Wsl && wslEnvVars.emplace(::ShellIntegration::FolderVariable).second)
                {
                    additionalWslEnv.append(::ShellIntegration::FolderVariable);
                    additionalWslEnv.append(L"/p:");
                }
            }

            // add additional env vars
            if (_environment)
            {
                for (const auto item : _environment)
                {
                    try
                    {
                        const auto key = item.Key();
                        // This will throw if the value isn't a string. If that
                        // happens, then just skip this entry.
                        const auto value = winrt::unbox_value<hstring>(_environment.Lookup(key));

                        environment.set_user_environment_var(key, value);

                        // WSLENV.4: Add custom user environment variables to WSLENV.
                        if (wslEnvVars.emplace(key).second)
                        {
                            additionalWslEnv.append(key);
                            additionalWslEnv.push_back(L':');
                        }
                    }
                    CATCH_LOG();
                }
            }

            if (launch)
            {
                cmdline = std::move(launch->Commandline);
                for (auto& [name, value] : launch->Environment)
                {
                    environment.as_map().insert_or_assign(name, std::move(value));
                }
            }

            if (!additionalWslEnv.empty())
            {
                // WSLENV.5: In the next step we'll prepend `additionalWslEnv` to `wslEnv`,
                // so make sure that we have a single colon in between them.
                const auto hasColon = additionalWslEnv.ends_with(L':');
                const auto needsColon = !wslEnv.starts_with(L':');
                if (hasColon != needsColon)
                {
                    if (hasColon)
                    {
                        additionalWslEnv.pop_back();
                    }
                    else
                    {
                        additionalWslEnv.push_back(L':');
                    }
                }

                // WSLENV.6: Prepend our additional environment variables to WSLENV.
                wslEnv.insert(0, additionalWslEnv);
            }
        }

        auto newEnvVars = environment.to_string();
        const auto lpEnvironment = newEnvVars.empty() ? nullptr : newEnvVars.data();

        // If we have a startingTitle, create a mutable character buffer to add
        // it to the STARTUPINFO.
        std::wstring mutableTitle{};
        if (!_startingTitle.empty())
        {
            mutableTitle = _startingTitle;
            siEx.StartupInfo.lpTitle = mutableTitle.data();
        }

        auto [newCommandLine, newStartingDirectory] = Utils::MangleStartingDirectoryForWSL(cmdline, _startingDirectory);
        const auto startingDirectory = newStartingDirectory.size() > 0 ? newStartingDirectory.c_str() : nullptr;

        THROW_IF_WIN32_BOOL_FALSE(CreateProcessW(
            nullptr,
            newCommandLine.data(),
            nullptr, // lpProcessAttributes
            nullptr, // lpThreadAttributes
            false, // bInheritHandles
            EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, // dwCreationFlags
            lpEnvironment, // lpEnvironment
            startingDirectory,
            &siEx.StartupInfo, // lpStartupInfo
            &_piClient // lpProcessInformation
            ));

        DeleteProcThreadAttributeList(siEx.lpAttributeList);

        const std::filesystem::path processName = wil::GetModuleFileNameExW<std::wstring>(_piClient.hProcess, nullptr);
        _clientName = processName.filename().wstring();

        // A launch we made ourselves, so unlike the handoff case we know the cwd
        // exactly -- this is the post-WSL-mangling directory actually handed to
        // CreateProcessW, not the profile's configured one, which is the value you
        // want when a shell started somewhere surprising.
        try
        {
            ::Microsoft::Terminal::ActivityLog::Record({
                .kind = ::Microsoft::Terminal::ActivityLog::Kind::ProfileLaunch,
                .exe = processName.wstring(),
                .commandLine = newCommandLine,
                .cwd = startingDirectory ? std::wstring{ startingDirectory } : std::wstring{},
                .pid = gsl::narrow_cast<uint32_t>(_piClient.dwProcessId),
                .parentPid = GetCurrentProcessId(),
                .sessionId = Utils::GuidToString(_sessionId),
                .reason = L"profile launch",
            });
        }
        CATCH_LOG()

#pragma warning(suppress : 26477 26485 26494 26482 26446) // We don't control TraceLoggingWrite
        TraceLoggingWrite(
            g_hTerminalConnectionProvider,
            "ConPtyConnected",
            TraceLoggingDescription("Event emitted when ConPTY connection is started"),
            TraceLoggingGuid(_sessionId, "SessionGuid", "The WT_SESSION's GUID"),
            TraceLoggingWideString(_clientName.c_str(), "Client", "The attached client process"),
            TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
            TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));
    }

    // Who decided that?
#pragma warning(suppress : 26455) // Default constructor should not throw. Declare it 'noexcept' (f.6).
    ConptyConnection::ConptyConnection() :
        _writeOverlappedEvent{ CreateEventExW(nullptr, nullptr, CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS) }
    {
        THROW_LAST_ERROR_IF(!_writeOverlappedEvent);
        _writeOverlapped.hEvent = _writeOverlappedEvent.get();
    }

    // Function Description:
    // - Helper function for constructing a ValueSet that we can use to get our settings from.
    Windows::Foundation::Collections::ValueSet ConptyConnection::CreateSettings(const winrt::hstring& cmdline,
                                                                                const winrt::hstring& startingDirectory,
                                                                                const winrt::hstring& startingTitle,
                                                                                bool reloadEnvironmentVariables,
                                                                                const winrt::hstring& initialEnvironment,
                                                                                const Windows::Foundation::Collections::IMapView<hstring, hstring>& environmentOverrides,
                                                                                uint32_t rows,
                                                                                uint32_t columns,
                                                                                const winrt::guid& guid,
                                                                                const winrt::guid& profileGuid)
    {
        Windows::Foundation::Collections::ValueSet vs{};

        vs.Insert(L"commandline", Windows::Foundation::PropertyValue::CreateString(cmdline));
        vs.Insert(L"startingDirectory", Windows::Foundation::PropertyValue::CreateString(startingDirectory));
        vs.Insert(L"startingTitle", Windows::Foundation::PropertyValue::CreateString(startingTitle));
        vs.Insert(L"reloadEnvironmentVariables", Windows::Foundation::PropertyValue::CreateBoolean(reloadEnvironmentVariables));
        vs.Insert(L"initialRows", Windows::Foundation::PropertyValue::CreateUInt32(rows));
        vs.Insert(L"initialCols", Windows::Foundation::PropertyValue::CreateUInt32(columns));
        vs.Insert(L"guid", Windows::Foundation::PropertyValue::CreateGuid(guid));
        vs.Insert(L"profileGuid", Windows::Foundation::PropertyValue::CreateGuid(profileGuid));

        if (environmentOverrides)
        {
            Windows::Foundation::Collections::ValueSet env{};
            for (const auto& [k, v] : environmentOverrides)
            {
                env.Insert(k, Windows::Foundation::PropertyValue::CreateString(v));
            }
            vs.Insert(L"environment", env);
        }

        if (!initialEnvironment.empty())
        {
            vs.Insert(L"initialEnvironment", Windows::Foundation::PropertyValue::CreateString(initialEnvironment));
        }
        return vs;
    }

    void ConptyConnection::Initialize(const Windows::Foundation::Collections::ValueSet& settings)
    {
        if (settings)
        {
            // For the record, the following won't crash:
            // auto bad = unbox_value_or<hstring>(settings.TryLookup(L"foo").try_as<IPropertyValue>(), nullptr);
            // It'll just return null

            _commandline = unbox_prop_or<winrt::hstring>(settings, L"commandline", _commandline);
            _startingDirectory = unbox_prop_or<winrt::hstring>(settings, L"startingDirectory", _startingDirectory);
            _startingTitle = unbox_prop_or<winrt::hstring>(settings, L"startingTitle", _startingTitle);
            _rows = unbox_prop_or<uint32_t>(settings, L"initialRows", _rows);
            _cols = unbox_prop_or<uint32_t>(settings, L"initialCols", _cols);
            _sessionId = unbox_prop_or<winrt::guid>(settings, L"sessionId", _sessionId);
            _environment = settings.TryLookup(L"environment").try_as<Windows::Foundation::Collections::ValueSet>();
            _profileGuid = unbox_prop_or<winrt::guid>(settings, L"profileGuid", _profileGuid);
            _shellIntegration = unbox_prop_or<bool>(settings, L"shellIntegration", false);
            _keepRunning = unbox_prop_or<bool>(settings, L"keepRunning", false);

            _flags = 0;

            // If we're using an existing buffer, we want the new connection
            // to reuse the existing cursor. When not setting this flag, the
            // PseudoConsole sends a clear screen VT code which our renderer
            // interprets into making all the previous lines be outside the
            // current viewport.
            const auto inheritCursor = unbox_prop_or<bool>(settings, L"inheritCursor", false);
            if (inheritCursor)
            {
                _flags |= PSEUDOCONSOLE_INHERIT_CURSOR;
            }

            const auto textMeasurement = unbox_prop_or<winrt::hstring>(settings, L"textMeasurement", winrt::hstring{});
            if (!textMeasurement.empty())
            {
                if (textMeasurement == L"graphemes")
                {
                    _flags |= PSEUDOCONSOLE_GLYPH_WIDTH_GRAPHEMES;
                }
                else if (textMeasurement == L"wcswidth")
                {
                    _flags |= PSEUDOCONSOLE_GLYPH_WIDTH_WCSWIDTH;
                }
                else if (textMeasurement == L"console")
                {
                    _flags |= PSEUDOCONSOLE_GLYPH_WIDTH_CONSOLE;
                }
            }

            if (unbox_prop_or<bool>(settings, L"ambiguousIsWide", false))
            {
                _flags |= PSEUDOCONSOLE_AMBIGUOUS_IS_WIDE;
            }

            const auto& initialEnvironment{ unbox_prop_or<winrt::hstring>(settings, L"initialEnvironment", L"") };
            const bool reloadEnvironmentVariables = unbox_prop_or<bool>(settings, L"reloadEnvironmentVariables", false);

            if (reloadEnvironmentVariables)
            {
                _initialEnv.regenerate();
            }
            else
            {
                if (!initialEnvironment.empty())
                {
                    _initialEnv = til::env{ initialEnvironment.c_str() };
                }
                else
                {
                    // If we were not explicitly provided an "initial" env block to
                    // treat as our original one, then just use our actual current
                    // env block.
                    _initialEnv = til::env::from_current_environment();
                }
            }
        }

        if (_sessionId == guid{})
        {
            _sessionId = Utils::CreateGuid();
        }
    }

    static wil::unique_hfile duplicateHandle(const HANDLE in)
    {
        wil::unique_hfile h;
        THROW_IF_WIN32_BOOL_FALSE(DuplicateHandle(GetCurrentProcess(), in, GetCurrentProcess(), h.addressof(), 0, FALSE, DUPLICATE_SAME_ACCESS));
        return h;
    }

    // Best-effort image path for a pid, for the activity log's "who started this".
    //
    // Two honest limits, which is why this returns an empty string rather than
    // guessing: a parent frequently exits before its child (a script that
    // launched something and returned), and Windows reuses pids, so a pid that
    // does resolve is not guaranteed to be the process that actually did the
    // launching. An empty or surprising parentExe is therefore information, not a
    // bug -- better than a confident wrong name.
    static std::wstring _imageNameForPid(uint32_t pid) noexcept
    try
    {
        if (pid == 0)
        {
            return {};
        }

        wil::unique_handle process{ OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) };
        if (!process)
        {
            return {};
        }
        return wil::QueryFullProcessImageNameW<std::wstring>(process.get());
    }
    catch (...)
    {
        return {};
    }

    // Misdiagnosis: out is being tested right in the first line.
#pragma warning(suppress : 26430) // Symbol 'out' is not tested for nullness on all paths (f.23).
    void ConptyConnection::InitializeFromHandoff(HANDLE* in, HANDLE* out, HANDLE signal, HANDLE reference, HANDLE server, HANDLE client, const TERMINAL_STARTUP_INFO* startupInfo)
    {
        THROW_HR_IF(E_UNEXPECTED, !in || !out || !startupInfo);

        _sessionId = Utils::CreateGuid();

        auto pipe = Utils::CreateOverlappedPipe(PIPE_ACCESS_DUPLEX, 128 * 1024);
        auto pipeClientClone = duplicateHandle(pipe.client.get());

        auto ownedSignal = duplicateHandle(signal);
        auto ownedReference = duplicateHandle(reference);
        auto ownedServer = duplicateHandle(server);
        wil::unique_hfile ownedClient;
        LOG_IF_WIN32_BOOL_FALSE(DuplicateHandle(GetCurrentProcess(), client, GetCurrentProcess(), ownedClient.addressof(), PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_SET_INFORMATION | SYNCHRONIZE, FALSE, 0));
        if (!ownedClient)
        {
            // If we couldn't reopen the handle with SET_INFORMATION, which may be required to do things like QoS management, fall back.
            ownedClient = duplicateHandle(client);
        }

        THROW_IF_FAILED(ConptyPackPseudoConsole(ownedServer.get(), ownedReference.get(), ownedSignal.get(), &_hPC));
        ownedServer.release();
        ownedReference.release();
        ownedSignal.release();

        _piClient.hProcess = ownedClient.release();

        _startupInfo.title = winrt::hstring{ startupInfo->pszTitle, SysStringLen(startupInfo->pszTitle) };
        _startupInfo.iconPath = winrt::hstring{ startupInfo->pszIconPath, SysStringLen(startupInfo->pszIconPath) };
        _startupInfo.iconIndex = startupInfo->iconIndex;
        _startupInfo.showWindow = startupInfo->wShowWindow;

        uint32_t clientParentPid{ 0 };
        try
        {
            _commandline = _commandlineFromProcess(_piClient.hProcess, &clientParentPid);
        }
        CATCH_LOG()

        std::wstring clientImageName;
        try
        {
            clientImageName = wil::QueryFullProcessImageNameW<std::wstring>(_piClient.hProcess);
            _clientName = std::filesystem::path{ clientImageName }.filename().wstring();
        }
        CATCH_LOG()

        // This is the case the activity log exists for: a console client we did
        // not start, which Windows handed us because we are the delegation host.
        // A window appears and nothing in the Terminal knows why, so record
        // everything we can reach about the client and about whoever started it.
        try
        {
            // Fully qualified: this file's namespace is
            // winrt::Microsoft::Terminal::TerminalConnection::implementation, so a
            // bare ActivityLog:: would be looked up under winrt::Microsoft::Terminal
            // and not found.
            ::Microsoft::Terminal::ActivityLog::Record({
                .kind = ::Microsoft::Terminal::ActivityLog::Kind::Handoff,
                .exe = clientImageName,
                .commandLine = std::wstring{ _commandline },
                .pid = gsl::narrow_cast<uint32_t>(GetProcessId(_piClient.hProcess)),
                .parentPid = clientParentPid,
                .parentExe = _imageNameForPid(clientParentPid),
                .reason = L"console delegation handoff",
            });
        }
        CATCH_LOG()

        _pipe = std::move(pipe.server);
        *in = pipe.client.release();
        *out = pipeClientClone.release();
    }

    winrt::hstring ConptyConnection::Commandline() const
    {
        return _commandline;
    }

    winrt::hstring ConptyConnection::StartingTitle() const
    {
        return _startupInfo.title;
    }

    WORD ConptyConnection::ShowWindow() const noexcept
    {
        return _startupInfo.showWindow;
    }

    void ConptyConnection::Start()
    try
    {
        _transitionToState(ConnectionState::Connecting);

        const til::size dimensions{ gsl::narrow<til::CoordType>(_cols), gsl::narrow<til::CoordType>(_rows) };

        if (_withKeeper && !_takeFromKeeper())
        {
            // Somebody ended it since the window was opened.
            TerminalOutput.raise(winrt_wstring_to_array_view(RS_(L"KeptSessionGone")));
            _transitionToState(ConnectionState::Failed);
            return;
        }

        // If we do not have pipes already, then this is a fresh connection... not an inbound one that is a received
        // handoff from an already-started PTY process.
        if (!_pipe)
        {
            auto pipe = Utils::CreateOverlappedPipe(PIPE_ACCESS_DUPLEX, 128 * 1024);
            // Every session may outlive us if we crash, and for that it needs a console host that
            // doesn't run from where we are installed.
            const auto host = ::Mullion::Keeper::ConsoleHost();
            _keepRunning = _keepRunning && !host.empty();
            THROW_IF_FAILED(ConptyCreatePseudoConsoleWithHost(host.empty() ? nullptr : host.c_str(), til::unwrap_coord_size(dimensions), pipe.client.get(), pipe.client.get(), _flags, &_hPC));
            _pipe = std::move(pipe.server);

            _sendCellSize();

            if (_initialParentHwnd != 0)
            {
                THROW_IF_FAILED(ConptyReparentPseudoConsole(_hPC.get(), reinterpret_cast<HWND>(_initialParentHwnd)));
            }

            // GH#12515: The conpty assumes it's hidden at the start. If we're visible, let it know now.
            if (_initialVisibility)
            {
                THROW_IF_FAILED(ConptyShowHidePseudoConsole(_hPC.get(), _initialVisibility));
            }

            _LaunchAttachedClient();
        }
        // One that was kept while there was no window. If its program has ended since, then none of
        // this works anymore, but what it printed is still worth showing.
        else if (_taken)
        {
            _sendCellSize();
            LOG_IF_FAILED(ConptyResizePseudoConsole(_hPC.get(), til::unwrap_coord_size(dimensions)));
            LOG_IF_FAILED(ConptyReparentPseudoConsole(_hPC.get(), reinterpret_cast<HWND>(_initialParentHwnd)));
            if (_initialVisibility)
            {
                LOG_IF_FAILED(ConptyShowHidePseudoConsole(_hPC.get(), _initialVisibility));
            }
        }
        // But if it was an inbound handoff... attempt to synchronize the size of it with what our connection
        // window is expecting it to be on the first layout.
        else
        {
#pragma warning(suppress : 26477 26485 26494 26482 26446) // We don't control TraceLoggingWrite
            TraceLoggingWrite(
                g_hTerminalConnectionProvider,
                "ConPtyConnectedToDefterm",
                TraceLoggingDescription("Event emitted when ConPTY connection is started, for a defterm session"),
                TraceLoggingGuid(_sessionId, "SessionGuid", "The WT_SESSION's GUID"),
                TraceLoggingWideString(_clientName.c_str(), "Client", "The attached client process"),
                TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
                TelemetryPrivacyDataTag(PDT_ProductAndServiceUsage));

            _sendCellSize();
            THROW_IF_FAILED(ConptyResizePseudoConsole(_hPC.get(), til::unwrap_coord_size(dimensions)));
            THROW_IF_FAILED(ConptyReparentPseudoConsole(_hPC.get(), reinterpret_cast<HWND>(_initialParentHwnd)));

            if (_initialVisibility)
            {
                THROW_IF_FAILED(ConptyShowHidePseudoConsole(_hPC.get(), _initialVisibility));
            }
        }

        LOG_IF_FAILED(ConptyDuplicateHostProcessHandle(_hPC.get(), PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, _hostProcess.addressof()));
        THROW_IF_FAILED(ConptyReleasePseudoConsole(_hPC.get()));

        _startTime = std::chrono::high_resolution_clock::now();

        // Create our own output handling thread
        // This must be done after the pipes are populated.
        // Each connection needs to make sure to drain the output from its backing host.
        _hOutputThread.reset(CreateThread(
            nullptr,
            0,
            [](LPVOID lpParameter) noexcept {
                const auto pInstance = static_cast<ConptyConnection*>(lpParameter);
                if (pInstance)
                {
                    return pInstance->_OutputThread();
                }
                return gsl::narrow_cast<DWORD>(E_INVALIDARG);
            },
            this,
            0,
            nullptr));

        THROW_LAST_ERROR_IF_NULL(_hOutputThread);

        LOG_IF_FAILED(SetThreadDescription(_hOutputThread.get(), L"ConptyConnection Output Thread"));

        _transitionToState(ConnectionState::Connected);

        if (!_endedWhileKept)
        {
            {
                const std::lock_guard guard{ _holdState->lock };
                _holdState->allowed = true;
            }
            _hold();
        }
    }
    catch (...)
    {
        // EXIT POINT
        const auto hr = wil::ResultFromCaughtException();

        // GH#11556 - make sure to format the error code to this string as an UNSIGNED int
        auto failureText = RS_fmt(L"ProcessFailedToLaunch", _formatStatus(hr), _commandline);

        // If the path was invalid, let's present an informative message to the user
        if (hr == HRESULT_FROM_WIN32(ERROR_DIRECTORY))
        {
            failureText.append(L"\r\n");
            failureText.append(RS_fmt(L"BadPathText", _startingDirectory));
        }
        // If the requested action requires elevation, display appropriate message
        else if (hr == HRESULT_FROM_WIN32(ERROR_ELEVATION_REQUIRED))
        {
            failureText.append(L"\r\n");
            failureText.append(RS_(L"ElevationRequired"));
        }
        // If the requested executable was not found, display appropriate message
        else if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
        {
            failureText.append(L"\r\n");
            failureText.append(RS_(L"FileNotFound"));
        }

        TerminalOutput.raise(winrt_wstring_to_array_view(failureText));
        _transitionToState(ConnectionState::Failed);

        // Tear down any state we may have accumulated.
        _hPC.reset();
    }

    // Method Description:
    // - prints out the "process exited" message formatted with the exit code
    // Arguments:
    // - status: the exit code.
    void ConptyConnection::_indicateExitWithStatus(unsigned int status) noexcept
    {
        try
        {
            // GH#11556 - make sure to format the error code to this string as an UNSIGNED int
            const auto msg1 = RS_fmt(L"ProcessExited", _formatStatus(status));
            const auto msg2 = RS_(L"CtrlDToClose");
            const auto msg = fmt::format(FMT_COMPILE(L"\r\n{}\r\n{}\r\n"), msg1, msg2);
            TerminalOutput.raise(winrt_wstring_to_array_view(msg));
        }
        CATCH_LOG();
    }

    std::wstring ConptyConnection::_formatStatus(uint32_t status)
    {
        return fmt::format(FMT_COMPILE(L"{0} ({0:#010x})"), status);
    }

    // Method Description:
    // - called when the client application (not necessarily its pty) exits for any reason
    void ConptyConnection::_LastConPtyClientDisconnected() noexcept
    try
    {
        DWORD exitCode{ 0 };
        GetExitCodeProcess(_piClient.hProcess, &exitCode);

        // The one place that knows how the pane's process ended. A pane that
        // closes on its own is closeOnExit acting on this; without the code
        // there is no telling "the shell exited 0" from "wsl.exe died" from
        // "we closed its console" (CTRL_CLOSE_EVENT, 0xc000013a).
        if (_piClient.hProcess)
        {
            try
            {
                std::wstring exe;
                try
                {
                    exe = wil::QueryFullProcessImageNameW<std::wstring>(_piClient.hProcess);
                }
                catch (...)
                {
                    exe = std::wstring{ _clientName };
                }
                const auto stillRunning = exitCode == STILL_ACTIVE;
                const auto weClosedIt = _isStateAtOrBeyond(ConnectionState::Closing);
                ::Microsoft::Terminal::ActivityLog::Record({
                    .kind = ::Microsoft::Terminal::ActivityLog::Kind::ProcessExit,
                    .exe = std::move(exe),
                    .pid = gsl::narrow_cast<uint32_t>(GetProcessId(_piClient.hProcess)),
                    .sessionId = Utils::GuidToString(_sessionId),
                    .reason = weClosedIt ? L"the Terminal closed the console" :
                              stillRunning ? L"the process left the console and is still running" :
                                             L"the process exited",
                    .detail = stillRunning ? std::wstring{ L"still running" } : fmt::format(FMT_COMPILE(L"exit code {:#010x}"), exitCode),
                    .exitCode = stillRunning ? std::nullopt : std::optional<uint32_t>{ exitCode },
                });
            }
            CATCH_LOG()
        }

        // There's nothing left to hold on to.
        _endHold();

        _piClient.reset();

        // Signal the closing or failure of the process.
        // exitCode might be STILL_ACTIVE if a client has called FreeConsole() and
        // thus caused the tab to close, even though the CLI app is still running.
        // Nobody has seen the end of a program that ran without a window. A pane only stays open
        // by itself if it failed.
        _transitionToState(!_endedWhileKept && (exitCode == 0 || exitCode == STILL_ACTIVE) ? ConnectionState::Closed : ConnectionState::Failed);
        _indicateExitWithStatus(exitCode);
    }
    CATCH_LOG()

    void ConptyConnection::WriteInput(const winrt::array_view<const char16_t> buffer)
    {
        const auto data = winrt_array_to_wstring_view(buffer);

        if (!_isConnected())
        {
            return;
        }

        // A program's questions to the terminal ("Where is the cursor?") from while there was no
        // window. It has long given up on them, and an answer would look like typed text.
        if (_replayThread.load(std::memory_order_relaxed) == GetCurrentThreadId())
        {
            return;
        }

        // Ensure a linear and predictable write order, even across multiple threads.
        // A ticket lock is the perfect fit for this as it acts as first-come-first-serve.
        std::lock_guard guard{ _writeLock };

        if (_stopReading.load(std::memory_order_relaxed))
        {
            return;
        }

        if (_writePending)
        {
            _writePending = false;

            DWORD read;
            if (!GetOverlappedResult(_pipe.get(), &_writeOverlapped, &read, TRUE))
            {
                // Not much we can do when the wait fails. This will kill the connection.
                LOG_LAST_ERROR();
                _hPC.reset();
                return;
            }
        }

        if (FAILED_LOG(til::u16u8(data, _writeBuffer)))
        {
            return;
        }

        if (!WriteFile(_pipe.get(), _writeBuffer.data(), gsl::narrow_cast<DWORD>(_writeBuffer.length()), nullptr, &_writeOverlapped))
        {
            switch (const auto gle = GetLastError())
            {
            case ERROR_BROKEN_PIPE:
                _hPC.reset();
                break;
            case ERROR_IO_PENDING:
                _writePending = true;
                break;
            default:
                LOG_WIN32(gle);
                break;
            }
        }
    }

    void ConptyConnection::Resize(uint32_t rows, uint32_t columns)
    {
        // Always keep these in case we ever want to disconnect/restart
        _rows = rows;
        _cols = columns;

        if (_isConnected())
        {
            THROW_IF_FAILED(ConptyResizePseudoConsole(_hPC.get(), { Utils::ClampToShortMax(columns, 1), Utils::ClampToShortMax(rows, 1) }));
        }
    }

    void ConptyConnection::ResetSize()
    {
        if (_isConnected())
        {
            THROW_IF_FAILED(ConptyResizePseudoConsole(_hPC.get(), { Utils::ClampToShortMax(_cols, 1), Utils::ClampToShortMax(_rows, 1) }));
        }
    }

    void ConptyConnection::ClearBuffer(bool keepCursorRow)
    {
        // If we haven't connected yet, then we really don't need to do
        // anything. The connection should already start clear!
        if (_isConnected())
        {
            THROW_IF_FAILED(ConptyClearPseudoConsole(_hPC.get(), keepCursorRow));
        }
    }

    void ConptyConnection::ShowHide(const bool show)
    {
        // If we haven't connected yet, then stash for when we do connect.
        if (_isConnected())
        {
            THROW_IF_FAILED(ConptyShowHidePseudoConsole(_hPC.get(), show));
        }
        else
        {
            _initialVisibility = show;
        }
    }

    void ConptyConnection::ReparentWindow(const uint64_t newParent)
    {
        // If we haven't started connecting at all, stash this HWND to use once we have started.
        if (!_isStateAtOrBeyond(ConnectionState::Connecting))
        {
            _initialParentHwnd = newParent;
        }
        // Otherwise, just inform the conpty of the new owner window handle.
        // This shouldn't be hittable until GH#5000 / GH#1256, when it's
        // possible to reparent terminals to different windows.
        else if (_isConnected())
        {
            THROW_IF_FAILED(ConptyReparentPseudoConsole(_hPC.get(), reinterpret_cast<HWND>(newParent)));
        }
    }

    void ConptyConnection::SetCellSize(uint32_t width, uint32_t height)
    {
        const til::size cellSize{ Utils::ClampToShortMax(width, 1), Utils::ClampToShortMax(height, 1) };
        if (_cellSize == cellSize)
        {
            return;
        }

        // If we haven't connected yet, Start() will send it.
        _cellSize = cellSize;
        if (_isConnected())
        {
            _sendCellSize();
        }
    }

    // Images are the only thing that suffers if this fails, so it doesn't throw.
    void ConptyConnection::_sendCellSize() const
    {
        if (_cellSize)
        {
            LOG_IF_FAILED(ConptySetPseudoConsoleCellSize(_hPC.get(), til::unwrap_coord_size(_cellSize)));
        }
    }

    uint64_t ConptyConnection::RootProcessHandle() noexcept
    {
#pragma warning(disable : 26490) // Don't use reinterpret_cast (type.1).
        return reinterpret_cast<uint64_t>(_piClient.hProcess);
    }

    void ConptyConnection::SetKeeperDirectory(const winrt::hstring& directory)
    {
        ::Mullion::Keeper::SetDirectory(std::filesystem::path{ std::wstring_view{ directory } });
    }

    bool ConptyConnection::StopReading()
    {
        if (_withKeeper)
        {
            return true;
        }
        if (!_keepRunning || !_isConnected() || !_hOutputThread)
        {
            return false;
        }

        {
            std::lock_guard guard{ _writeLock };
            _stopReading = true;
            if (_writePending)
            {
                // It's canceled when we exit, and with it what was typed or pasted last.
                // A program that doesn't read its input can't hold us up, though.
                _writePending = false;
                if (WaitForSingleObject(_writeOverlapped.hEvent, 1000) != WAIT_OBJECT_0)
                {
                    CancelIoEx(_pipe.get(), &_writeOverlapped);
                }
                DWORD written;
                GetOverlappedResult(_pipe.get(), &_writeOverlapped, &written, TRUE);
            }
        }

        // The same loop as in Close(), for the same reason.
        do
        {
            CancelIoEx(_pipe.get(), nullptr);
        } while (WaitForSingleObject(_hOutputThread.get(), 100) != WAIT_OBJECT_0);

        return _stoppedReading;
    }

    bool ConptyConnection::Keep(const winrt::hstring& description, const winrt::hstring& screen)
    {
        if (_withKeeper)
        {
            // It has outlived a crash, which doesn't mean that it outlives its window as well.
            _leaveWithKeeper = _keepRunning;
            if (_leaveWithKeeper)
            {
                ::Mullion::Keeper::Release(_sessionId);
            }
            return _leaveWithKeeper;
        }
        if (!_stoppedReading)
        {
            return false;
        }

        HANDLE host = nullptr;
        HANDLE signal = nullptr;
        THROW_IF_FAILED(ConptyUnpackPseudoConsole(_hPC.get(), &host, &signal));
        const auto kept = ::Mullion::Keeper::Put(_sessionId, _pipe.get(), signal, host, _piClient.hProcess, description, til::u16u8(screen) + _unread);
        if (kept)
        {
            // It's the keeper's alone now, and closing this connection must not end it.
            {
                const std::lock_guard guard{ _holdState->lock };
                _holdState->allowed = false;
            }
            ::Mullion::Keeper::Queue([state = _holdState]() { state->held = false; });
        }
        return kept;
    }

    // All that are open, for a new keeper.
    static std::mutex s_connectionsLock;
    static std::vector<winrt::weak_ref<ConptyConnection>> s_connections;

    // Gives the keeper copies of our handles, so that the program survives if we crash. That takes
    // a moment, above all if there is no keeper yet, and nothing has to wait for it.
    void ConptyConnection::_hold()
    {
        {
            const std::lock_guard guard{ s_connectionsLock };
            std::erase_if(s_connections, [](const auto& weak) { return !weak.get(); });
            s_connections.push_back(get_weak());
        }

        ::Mullion::Keeper::Queue([weak = get_weak(), state = _holdState]() {
            ::Mullion::Keeper::Copies copies;
            winrt::guid id;
            std::wstring description;
            auto stays = false;
            {
                const auto strong = weak.get();
                const std::lock_guard guard{ state->lock };
                if (!strong || !state->allowed || state->held || !strong->_hPC || !strong->_piClient.hProcess)
                {
                    return;
                }
                HANDLE host = nullptr;
                HANDLE signal = nullptr;
                THROW_IF_FAILED(ConptyUnpackPseudoConsole(strong->_hPC.get(), &host, &signal));
                copies = { strong->_pipe.get(), signal, host, strong->_piClient.hProcess };
                id = strong->_sessionId;
                stays = strong->_keepRunning;
                // For the list of programs that run without a window, like the one of
                // WindowEmperor::_keepProgramsRunning.
                description = fmt::format(FMT_COMPILE(L"{}\n{}"), strong->_profileGuid, strong->_startingTitle.empty() ? std::wstring_view{ strong->_clientName } : std::wstring_view{ strong->_startingTitle });
            }
            // If it's closed in the meantime, then that is next on the queue.
            state->held = ::Mullion::Keeper::Hold(id, copies, description, stays);
        });
    }

    // The console host closes its programs once nobody has the other end of its signal pipe, and so
    // the keeper has to let go of it as well. If we exit before this was done, it does so by itself.
    void ConptyConnection::_endHold() noexcept
    try
    {
        {
            const std::lock_guard guard{ _holdState->lock };
            _holdState->allowed = false;
        }
        ::Mullion::Keeper::Queue([state = _holdState, id = _sessionId]() {
            if (std::exchange(state->held, false))
            {
                ::Mullion::Keeper::End(id);
            }
        });
    }
    CATCH_LOG()

    // The keeper has crashed, and there's a new one.
    void ConptyConnection::_holdEverythingAgain()
    {
        std::vector<winrt::weak_ref<ConptyConnection>> connections;
        {
            const std::lock_guard guard{ s_connectionsLock };
            connections.swap(s_connections);
        }
        for (const auto& weak : connections)
        {
            if (const auto connection = weak.get())
            {
                ::Mullion::Keeper::Queue([state = connection->_holdState]() { state->held = false; });
                connection->_hold();
            }
        }
    }

    void ConptyConnection::StartAgainAfterCrash(const winrt::hstring& record, const winrt::hstring& program)
    {
        ::Mullion::Keeper::Queue([record = std::wstring{ record }, program = std::wstring{ program }]() {
            ::Mullion::Keeper::Watch(record, program, []() { _holdEverythingAgain(); });
        });
    }

    TerminalConnection::ConptyConnection ConptyConnection::FindKept(const winrt::guid& sessionId)
    {
        const auto stays = ::Mullion::Keeper::Claim(sessionId);
        if (!stays)
        {
            return nullptr;
        }
        // A pane that nobody has looked at yet isn't started. Until then its program is better off
        // with the keeper: we don't read what it prints, and so it would wait.
        auto connection = winrt::make_self<ConptyConnection>();
        connection->_sessionId = sessionId;
        connection->_keepRunning = *stays;
        connection->_withKeeper = true;
        return *connection;
    }

    bool ConptyConnection::_takeFromKeeper()
    {
        _withKeeper = false;
        auto session = ::Mullion::Keeper::Take(_sessionId);
        if (!session)
        {
            return false;
        }

        THROW_IF_FAILED(ConptyPackPseudoConsole(session->host.get(), nullptr, session->signal.get(), &_hPC));
        session->host.release();
        session->signal.release();
        _taken = true;
        _endedWhileKept = !session->running;
        ::Mullion::Keeper::Queue([state = _holdState, held = session->held]() { state->held = held; });
        _keptOutput = std::move(session->output);
        _pipe = std::move(session->pipe);
        _piClient.hProcess = session->client.release();
        if (session->running)
        {
            try
            {
                _commandline = _commandlineFromProcess(_piClient.hProcess);
                _clientName = std::filesystem::path{ wil::QueryFullProcessImageNameW<std::wstring>(_piClient.hProcess) }.filename().wstring();
            }
            CATCH_LOG()
        }
        return true;
    }

    winrt::com_array<KeptSession> ConptyConnection::KeptSessions()
    {
        std::vector<KeptSession> sessions;
        for (const auto& session : ::Mullion::Keeper::List())
        {
            sessions.push_back({ session.id, winrt::hstring{ session.text }, session.since, session.running, session.claimed, session.stays });
        }
        return winrt::com_array<KeptSession>{ std::move(sessions) };
    }

    void ConptyConnection::EndKept(const winrt::guid& sessionId)
    {
        ::Mullion::Keeper::End(sessionId);
    }

    // What the program printed while there was no window.
    void ConptyConnection::_replayKeptOutput(til::u8state& u8State)
    {
        _replayThread = GetCurrentThreadId();
        const auto done = wil::scope_exit([this]() noexcept {
            _replayThread = 0;
            _keptOutput = {};
        });

        std::wstring wstr;
        const auto parts = ::Mullion::KeptScreen::Split(_keptOutput);
        if (parts.found && !_isStateAtOrBeyond(ConnectionState::Closing))
        {
            LOG_IF_FAILED(til::u8u16(parts.rows, wstr));
            ScreenFollows.raise(*this, winrt::hstring{ wstr });
        }

        // In pieces, so that the window doesn't have to wait for all of it.
        for (auto rest = parts.screen; !rest.empty() && !_isStateAtOrBeyond(ConnectionState::Closing);)
        {
            const auto piece = rest.substr(0, 128 * 1024);
            rest.remove_prefix(piece.size());
            if (!FAILED_LOG(til::u8u16(piece, wstr, u8State)) && !wstr.empty())
            {
                TerminalOutput.raise(winrt_wstring_to_array_view(wstr));
            }
        }
    }

    uint64_t ConptyConnection::HostProcessHandle() noexcept
    {
        return _isConnected() ? reinterpret_cast<uint64_t>(_hostProcess.get()) : 0;
    }

    void ConptyConnection::Close() noexcept
    try
    {
        _transitionToState(ConnectionState::Closing);

        // The user closed a tab that was never opened. If it was the window, we were told before.
        if (_withKeeper && !_leaveWithKeeper)
        {
            ::Mullion::Keeper::Queue([id = _sessionId]() { ::Mullion::Keeper::End(id); });
        }
        _withKeeper = false;
        _endHold();

        // This will signal ConPTY to send out a CTRL_CLOSE_EVENT to all attached clients.
        // Once they're all disconnected it'll close its half of the pipes.
        _hPC.reset();

        if (_hOutputThread)
        {
            // Loop around `CancelIoEx()` just in case the signal to shut down was missed.
            for (;;)
            {
                // The output thread may be stuck waiting for the OVERLAPPED to be signaled.
                CancelIoEx(_pipe.get(), nullptr);

                // Waiting for the output thread to exit ensures that all pending TerminalOutput.raise()
                // calls have returned and won't notify our caller (ControlCore) anymore. This ensures that
                // we don't call a destroyed event handler asynchronously from a background thread (GH#13880).
                const auto result = WaitForSingleObject(_hOutputThread.get(), 1000);
                if (result == WAIT_OBJECT_0)
                {
                    break;
                }
            }
        }

        _hOutputThread.reset();
        _piClient.reset();
        _pipe.reset();

        // The output thread should have already transitioned us to Closed.
        // This exists just in case there was no output thread.
        _transitionToState(ConnectionState::Closed);
    }
    CATCH_LOG()

    // Returns the command line of the given process, and optionally who started
    // it -- the PEB walk already reads that, and for a handed-off console client
    // it is the only clue to where the window came from, since delegation tells
    // us nothing about who asked for a console.
    //
    // Deliberately NOT returning the working directory, even though it is in the
    // same structure: winternl.h's RTL_USER_PROCESS_PARAMETERS stops at
    // CommandLine, and the header says in as many words that the field offsets
    // change between Windows releases. Reading past the documented fields to save
    // one log field is not worth a structure walk that breaks on an update.
    //
    // Requires PROCESS_BASIC_INFORMATION | PROCESS_VM_READ privileges.
    winrt::hstring ConptyConnection::_commandlineFromProcess(HANDLE process, uint32_t* parentPid)
    {
        struct PROCESS_BASIC_INFORMATION
        {
            NTSTATUS ExitStatus;
            PPEB PebBaseAddress;
            ULONG_PTR AffinityMask;
            KPRIORITY BasePriority;
            ULONG_PTR UniqueProcessId;
            ULONG_PTR InheritedFromUniqueProcessId;
        } info;
        THROW_IF_NTSTATUS_FAILED(NtQueryInformationProcess(process, ProcessBasicInformation, &info, sizeof(info), nullptr));

        if (parentPid)
        {
            *parentPid = gsl::narrow_cast<uint32_t>(info.InheritedFromUniqueProcessId);
        }

        // PEB: Process Environment Block
        // This is a funny structure allocated by the kernel which contains all sorts of useful
        // information, only a tiny fraction of which are documented publicly unfortunately.
        // Fortunately however it contains a copy of the command line the process launched with.
        PEB peb;
        THROW_IF_WIN32_BOOL_FALSE(ReadProcessMemory(process, info.PebBaseAddress, &peb, sizeof(peb), nullptr));

        RTL_USER_PROCESS_PARAMETERS params;
        THROW_IF_WIN32_BOOL_FALSE(ReadProcessMemory(process, peb.ProcessParameters, &params, sizeof(params), nullptr));

        // Yeah I know... Don't use "impl" stuff... But why do you make something _that_ useful private? :(
        // The hstring_builder allows us to create a hstring without intermediate copies. Neat!
        winrt::impl::hstring_builder commandline{ params.CommandLine.Length / 2u };
        THROW_IF_WIN32_BOOL_FALSE(ReadProcessMemory(process, params.CommandLine.Buffer, commandline.data(), params.CommandLine.Length, nullptr));
        return commandline.to_hstring();
    }

    DWORD ConptyConnection::_OutputThread()
    {
        // Keep us alive until the output thread terminates; the destructor
        // won't wait for us, and the known exit points _do_.
        auto strongThis{ get_strong() };

        const auto cleanup = wil::scope_exit([this]() noexcept {
            if (!_stoppedReading)
            {
                _LastConPtyClientDisconnected();
            }
        });

        const wil::unique_event overlappedEvent{ CreateEventExW(nullptr, nullptr, CREATE_EVENT_MANUAL_RESET, EVENT_ALL_ACCESS) };
        OVERLAPPED overlapped{ .hEvent = overlappedEvent.get() };
        bool overlappedPending = false;
        char buffer[128 * 1024];
        DWORD read = 0;

        til::u8state u8State;
        std::wstring wstr;

        try
        {
            _replayKeptOutput(u8State);
        }
        CATCH_LOG()

        // If we use overlapped IO We want to queue ReadFile() calls before processing the
        // string, because TerminalOutput.raise() may take a while (relatively speaking).
        // That's why the loop looks a little weird as it starts a read, processes the
        // previous string, and finally converts the previous read to the next string.
        for (;;)
        {
            // When we have a `wstr` that's ready for processing we must do so without blocking.
            // Otherwise, whatever the user typed will be delayed until the next IO operation.
            // With overlapped IO that's not a problem because the ReadFile() calls won't block.
            const auto stop = _stopReading.load();
            if (!stop && !ReadFile(_pipe.get(), &buffer[0], sizeof(buffer), &read, &overlapped))
            {
                if (GetLastError() != ERROR_IO_PENDING)
                {
                    break;
                }
                overlappedPending = true;
            }

            // wstr can be empty in two situations:
            // * The previous call to til::u8u16 failed.
            // * We're using overlapped IO, and it's the first iteration.
            if (!wstr.empty())
            {
                if (!_receivedFirstByte)
                {
                    const auto now = std::chrono::high_resolution_clock::now();
                    const std::chrono::duration<double> delta = now - _startTime;

#pragma warning(suppress : 26477 26485 26494 26482 26446) // We don't control TraceLoggingWrite
                    TraceLoggingWrite(g_hTerminalConnectionProvider,
                                      "ReceivedFirstByte",
                                      TraceLoggingDescription("An event emitted when the connection receives the first byte"),
                                      TraceLoggingGuid(_sessionId, "SessionGuid", "The WT_SESSION's GUID"),
                                      TraceLoggingFloat64(delta.count(), "Duration"),
                                      TraceLoggingKeyword(MICROSOFT_KEYWORD_MEASURES),
                                      TelemetryPrivacyDataTag(PDT_ProductAndServicePerformance));
                    _receivedFirstByte = true;
                }

                try
                {
                    TerminalOutput.raise(winrt_wstring_to_array_view(wstr));
                }
                CATCH_LOG();
            }

            if (stop)
            {
                _unread.assign(&u8State.partials[0], u8State.have);
                _stoppedReading = true;
                break;
            }

            // Here's the counterpart to the start of the loop. We processed whatever was in `wstr`,
            // so blocking synchronously on the pipe is now possible.
            // If we used overlapped IO, we need to wait for the ReadFile() to complete.
            // If we didn't, we can now safely block on our ReadFile() call.
            if (overlappedPending)
            {
                overlappedPending = false;
                if (const auto hr = Utils::GetOverlappedResultSameThread(&overlapped, &read); FAILED(hr))
                {
                    if (hr == HRESULT_FROM_NT(0xC0000120 /* STATUS_CANCELLED */) && _stopReading)
                    {
                        // By StopReading(). Whatever comes next stays in the pipe.
                        wstr.clear();
                        continue;
                    }
                    break;
                }
            }

            // winsock2 (WSA) handles of the \Device\Afd type are transparently compatible with
            // ReadFile() and the WSARecv() documentations contains this important information:
            // > For byte streams, zero bytes having been read [..] indicates graceful closure and that no more bytes will ever be read.
            // --> Exit if we've read 0 bytes.
            if (read == 0)
            {
                break;
            }

            s_outputBytes.fetch_add(read, std::memory_order_relaxed);

            if (_isStateAtOrBeyond(ConnectionState::Closing))
            {
                break;
            }

            TraceLoggingWrite(
                g_hTerminalConnectionProvider,
                "ReadFile",
                TraceLoggingCountedUtf8String(&buffer[0], read, "buffer"),
                TraceLoggingGuid(_sessionId, "session"),
                TraceLoggingLevel(WINEVENT_LEVEL_VERBOSE),
                TraceLoggingKeyword(TIL_KEYWORD_TRACE));

            // If we hit a parsing error, eat it. It's bad utf-8, we can't do anything with it.
            FAILED_LOG(til::u8u16({ &buffer[0], gsl::narrow_cast<size_t>(read) }, wstr, u8State));
        }

        return 0;
    }

    static winrt::event<NewConnectionHandler> _newConnectionHandlers;

    winrt::event_token ConptyConnection::NewConnection(const NewConnectionHandler& handler) { return _newConnectionHandlers.add(handler); };
    void ConptyConnection::NewConnection(const winrt::event_token& token) { _newConnectionHandlers.remove(token); };

    void ConptyConnection::closePseudoConsoleAsync(HPCON hPC) noexcept
    {
        ::ConptyClosePseudoConsole(hPC);
    }

    HRESULT ConptyConnection::NewHandoff(HANDLE* in, HANDLE* out, HANDLE signal, HANDLE reference, HANDLE server, HANDLE client, const TERMINAL_STARTUP_INFO* startupInfo) noexcept
    try
    {
        auto conn = winrt::make_self<ConptyConnection>();
        conn->InitializeFromHandoff(in, out, signal, reference, server, client, startupInfo);
        _newConnectionHandlers(*std::move(conn));
        return S_OK;
    }
    CATCH_RETURN()

    void ConptyConnection::FlushActivityLog() noexcept
    {
        ::Microsoft::Terminal::ActivityLog::Flush();
    }

    uint64_t ConptyConnection::OutputBytes() noexcept
    {
        return s_outputBytes.load(std::memory_order_relaxed);
    }

    void ConptyConnection::StartInboundListener()
    {
        static const auto init = []() noexcept {
            CTerminalHandoff::s_setCallback(&ConptyConnection::NewHandoff);
            return true;
        }();

        CTerminalHandoff::s_StartListening();
    }

    // Function Description:
    // - This function will be called (by C++/WinRT) after the final outstanding reference to
    //   any given connection instance is released.
    //   When a client application exits, its termination will wait for the output thread to
    //   run down. However, because our teardown is somewhat complex, our last reference may
    //   be owned by the very output thread that the client wait threadpool is blocked on.
    //   During destruction, we'll try to release any outstanding handles--including the one
    //   we have to the threadpool wait. As you might imagine, this takes us right to deadlock
    //   city.
    //   Deferring the final destruction of the connection to a background thread that can't
    //   be awaiting our destruction breaks the deadlock.
    // Arguments:
    // - connection: the final living reference to an outgoing connection
    safe_void_coroutine ConptyConnection::final_release(std::unique_ptr<ConptyConnection> connection)
    {
        co_await winrt::resume_background(); // move to background
        connection->_endHold(); // in case nobody called Close()
        connection.reset(); // explicitly destruct
    }
}
