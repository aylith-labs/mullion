// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "ConptyConnection.g.h"
#include "BaseTerminalConnection.h"
#include "ITerminalHandoff.h"

#include <til/env.h>
#include <til/ticket_lock.h>

namespace winrt::Microsoft::Terminal::TerminalConnection::implementation
{
    struct ConptyConnection : ConptyConnectionT<ConptyConnection>, BaseTerminalConnection<ConptyConnection>
    {
        explicit ConptyConnection();
        void Initialize(const Windows::Foundation::Collections::ValueSet& settings);
        void InitializeFromHandoff(HANDLE* in, HANDLE* out, HANDLE signal, HANDLE reference, HANDLE server, HANDLE client, const TERMINAL_STARTUP_INFO* startupInfo);

        static safe_void_coroutine final_release(std::unique_ptr<ConptyConnection> connection);

        void Start();
        void WriteInput(const winrt::array_view<const char16_t> buffer);
        void Resize(uint32_t rows, uint32_t columns);
        void ResetSize();
        void Close() noexcept;
        void ClearBuffer(bool keepCursorRow);

        void ShowHide(const bool show);

        void ReparentWindow(const uint64_t newParent);
        void SetCellSize(uint32_t width, uint32_t height);
        uint64_t RootProcessHandle() noexcept;
        uint64_t HostProcessHandle() noexcept;

        static void SetKeeperDirectory(const winrt::hstring& directory);
        bool StopReading();
        bool Keep(const winrt::hstring& description, const winrt::hstring& screen);
        static TerminalConnection::ConptyConnection FindKept(const winrt::guid& sessionId);
        static winrt::com_array<KeptSession> KeptSessions();
        static void EndKept(const winrt::guid& sessionId);
        static void StartAgainAfterCrash(const winrt::hstring& record, const winrt::hstring& program);

        winrt::hstring Commandline() const;
        winrt::hstring StartingTitle() const;
        WORD ShowWindow() const noexcept;

        static void StartInboundListener();
        static void FlushActivityLog() noexcept;
        static uint64_t OutputBytes() noexcept;

        static winrt::event_token NewConnection(const NewConnectionHandler& handler);
        static void NewConnection(const winrt::event_token& token);

        static Windows::Foundation::Collections::ValueSet CreateSettings(const winrt::hstring& cmdline,
                                                                         const winrt::hstring& startingDirectory,
                                                                         const winrt::hstring& startingTitle,
                                                                         bool reloadEnvironmentVariables,
                                                                         const winrt::hstring& initialEnvironment,
                                                                         const Windows::Foundation::Collections::IMapView<hstring, hstring>& environmentOverrides,
                                                                         uint32_t rows,
                                                                         uint32_t columns,
                                                                         const winrt::guid& guid,
                                                                         const winrt::guid& profileGuid);

        til::event<TerminalOutputHandler> TerminalOutput;
        til::event<Windows::Foundation::EventHandler<winrt::hstring>> ScreenFollows;

    private:
        static void closePseudoConsoleAsync(HPCON hPC) noexcept;
        static HRESULT NewHandoff(HANDLE* in, HANDLE* out, HANDLE signal, HANDLE reference, HANDLE server, HANDLE client, const TERMINAL_STARTUP_INFO* startupInfo) noexcept;
        static winrt::hstring _commandlineFromProcess(HANDLE process, uint32_t* parentPid = nullptr);

        void _LaunchAttachedClient();
        void _sendCellSize() const;
        void _indicateExitWithStatus(unsigned int status) noexcept;
        static std::wstring _formatStatus(uint32_t status);
        void _LastConPtyClientDisconnected() noexcept;

        til::CoordType _rows = 120;
        til::CoordType _cols = 30;
        til::size _cellSize;
        uint64_t _initialParentHwnd{ 0 };
        hstring _commandline{};
        hstring _startingDirectory{};
        hstring _startingTitle{};
        bool _initialVisibility{ true };
        Windows::Foundation::Collections::ValueSet _environment{ nullptr };
        hstring _clientName{}; // The name of the process hosted by this ConPTY connection (as of launch).

        bool _receivedFirstByte{ false };
        std::chrono::high_resolution_clock::time_point _startTime{};

        wil::unique_hfile _pipe;
        wil::unique_handle _hOutputThread;
        wil::unique_process_information _piClient;
        wil::unique_any<HPCON, decltype(closePseudoConsoleAsync), closePseudoConsoleAsync> _hPC;
        wil::unique_handle _hostProcess;

        til::ticket_lock _writeLock;
        wil::unique_event _writeOverlappedEvent;
        OVERLAPPED _writeOverlapped{};
        std::string _writeBuffer;
        bool _writePending = false;

        DWORD _flags{ 0 };

        til::env _initialEnv{};
        guid _profileGuid{};
        bool _shellIntegration{ false };

        // For "Keep running"
        bool _keepRunning{ false };
        std::atomic<bool> _stopReading{ false };
        std::atomic<bool> _stoppedReading{ false }; // ...and the program still runs
        std::string _unread; // The first bytes of a character that didn't arrive whole yet.
        bool _withKeeper{ false };
        bool _leaveWithKeeper{ false };
        bool _taken{ false };
        bool _endedWhileKept{ false };
        std::string _keptOutput;
        std::atomic<DWORD> _replayThread{ 0 };

        // The keeper has copies of our handles, in case we crash. Shared with what is on its queue,
        // which may outlive this connection.
        struct Hold
        {
            std::mutex lock;
            bool allowed{ false };
            bool held{ false }; // Only for the queue
        };
        std::shared_ptr<Hold> _holdState{ std::make_shared<Hold>() };

        struct StartupInfoFromDefTerm
        {
            winrt::hstring title{};
            winrt::hstring iconPath{};
            int32_t iconIndex{};
            WORD showWindow{};

        } _startupInfo{};

        DWORD _OutputThread();
        void _replayKeptOutput(til::u8state& u8State);
        bool _takeFromKeeper();
        void _hold();
        static void _holdEverythingAgain();
        void _endHold() noexcept;
    };
}

namespace winrt::Microsoft::Terminal::TerminalConnection::factory_implementation
{
    BASIC_FACTORY(ConptyConnection);
}
