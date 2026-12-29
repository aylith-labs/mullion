/*++
Copyright (c) Microsoft Corporation

Module Name:
- utils.hpp

Abstract:
- Helpful cross-lib utilities

Author(s):
- Mike Griese (migrie) 12-Jun-2018
--*/

#pragma once

namespace Microsoft::Console::Utils
{
    struct Pipe
    {
        wil::unique_hfile server;
        wil::unique_hfile client;
    };

    // Function Description:
    // - Returns -1, 0 or +1 to indicate the sign of the passed-in value.
    template<typename T>
    constexpr int Sign(T val) noexcept
    {
        return (T{ 0 } < val) - (val < T{ 0 });
    }

    bool IsValidHandle(const HANDLE handle) noexcept;
    bool HandleWantsOverlappedIo(HANDLE handle) noexcept;
    Pipe CreatePipe(DWORD bufferSize);
    Pipe CreateOverlappedPipe(DWORD openMode, DWORD bufferSize);
    HRESULT GetOverlappedResultSameThread(const OVERLAPPED* overlapped, DWORD* bytesTransferred) noexcept;

    // Function Description:
    // - Clamps a long in between `min` and `SHRT_MAX`
    // Arguments:
    // - value: the value to clamp
    // - min: the minimum value to clamp to
    // Return Value:
    // - The clamped value as a short.
    constexpr short ClampToShortMax(const long value, const short min) noexcept
    {
        return static_cast<short>(std::clamp(value,
                                             static_cast<long>(min),
                                             static_cast<long>(SHRT_MAX)));
    }

    std::wstring GuidToString(const GUID& guid);
    std::wstring GuidToPlainString(const GUID& guid);
    GUID GuidFromString(_Null_terminated_ const wchar_t* str);
    GUID GuidFromPlainString(_Null_terminated_ const wchar_t* str);
    GUID CreateGuid();

    std::string ColorToHexString(const til::color color);
    til::color ColorFromHexString(const std::string_view wstr);
    std::optional<til::color> ColorFromXTermColor(const std::wstring_view wstr) noexcept;
    std::optional<til::color> ColorFromXParseColorSpec(const std::wstring_view wstr) noexcept;
    til::color ColorFromHLS(const int h, const int l, const int s) noexcept;
    std::tuple<int, int, int> ColorToHLS(const til::color color) noexcept;
    til::color ColorFromRGB100(const int r, const int g, const int b) noexcept;
    std::tuple<int, int, int> ColorToRGB100(const til::color color) noexcept;

    bool HexToUint(const wchar_t wch, unsigned int& value) noexcept;
    bool StringToUint(const std::wstring_view wstr, unsigned int& value);
    std::vector<std::wstring_view> SplitString(const std::wstring_view wstr, const wchar_t delimiter) noexcept;

    enum FilterOption
    {
        None = 0,
        // Convert CR+LF and LF-only line endings to CR-only.
        CarriageReturnNewline = 1u << 0,
        // For security reasons, remove most control characters.
        ControlCodes = 1u << 1,
    };

    DEFINE_ENUM_FLAG_OPERATORS(FilterOption)

    std::wstring FilterStringForPaste(const std::wstring_view wstr, const FilterOption option);

    constexpr uint16_t EndianSwap(uint16_t value)
    {
        return (value & 0xFF00) >> 8 |
               (value & 0x00FF) << 8;
    }

    constexpr uint32_t EndianSwap(uint32_t value)
    {
        return (value & 0xFF000000) >> 24 |
               (value & 0x00FF0000) >> 8 |
               (value & 0x0000FF00) << 8 |
               (value & 0x000000FF) << 24;
    }

    constexpr unsigned long EndianSwap(unsigned long value)
    {
        return gsl::narrow_cast<unsigned long>(EndianSwap(gsl::narrow_cast<uint32_t>(value)));
    }

    constexpr GUID EndianSwap(GUID value)
    {
        value.Data1 = EndianSwap(value.Data1);
        value.Data2 = EndianSwap(value.Data2);
        value.Data3 = EndianSwap(value.Data3);
        return value;
    }

    GUID CreateV5Uuid(const GUID& namespaceGuid, const std::span<const std::byte> name);

    bool CanUwpDragDrop();
    bool IsRunningElevated();

    // This function is only ever used by the ConPTY connection in
    // TerminalConnection. However, that library does not have a good system of
    // tests set up. Since this function has a plethora of edge cases that would
    // be beneficial to have tests for, we're hosting it in this lib, so it can
    // be easily tested.
    std::tuple<std::wstring, std::wstring> MangleStartingDirectoryForWSL(std::wstring_view commandLine,
                                                                         std::wstring_view startingDirectory);

    // Similar to MangleStartingDirectoryForWSL, this function is only ever used
    // in TerminalPage::_PasteFromClipboardHandler, but putting it here makes
    // testing easier.
    std::wstring_view TrimPaste(std::wstring_view textView) noexcept;

    const wchar_t* FindActionableControlCharacter(const wchar_t* beg, const size_t len) noexcept;

    bool IsValidDirectory(const wchar_t* path) noexcept;

    std::wstring FileUriToPath(std::wstring_view uri);

    // Same deal, but in TerminalPage::_evaluatePathForCwd
    std::wstring EvaluateStartingDirectory(std::wstring_view cwd, std::wstring_view startingDirectory);

    // Used in TerminalPage::_OpenHyperlinkHandler to resolve file:// URIs (such as POSIX
    // /home/... or /mnt/... paths emitted from WSL) to launchable Windows/UNC targets.
    std::wstring FilePathToUri(std::wstring_view path);
    std::wstring ResolveFileUriTarget(std::wstring_view uriString, std::wstring_view profileDistro);

    // Drops a URI's #fragment. Also used in TerminalPage::_OpenHyperlinkHandler, before
    // the URI is validated, so that the safety checks see the target that will be opened.
    std::wstring_view StripUriFragment(std::wstring_view uriString) noexcept;

    // Whose file a file:// host, or a UNC path's server, names. Only Local and Wsl may be
    // touched by anything that runs without a click: a Remote one is an SMB connection to
    // whatever machine a program in the terminal chose to print.
    enum class FileHostKind
    {
        Local,
        Wsl,
        Remote
    };
    bool IsLocalHostname(std::wstring_view host) noexcept;
    // The authority of a file:// URI ("" for file:///x and for anything that is not one).
    std::wstring_view FileUriHost(std::wstring_view uri) noexcept;
    FileHostKind ClassifyFileHost(std::wstring_view host) noexcept;
    // True for a \\server\... or //server/... path whose server is not Local or Wsl,
    // including the \\.\ device namespace. \\?\C:\... is a local long path and is not.
    bool IsRemoteUncPath(std::wstring_view path) noexcept;
    // The same for the path and every symbolic link and junction on it, read one by one and
    // never followed. A repository can bring such a link along, so a path that looks local
    // may open a share. True as well when a link cannot be read. This reads the disk. A
    // drive letter that the user gave to a share is not one, and is not read.
    bool LeadsToRemotePath(std::wstring_view path) noexcept;

    // Whether a path is there. One on another machine is never asked about: asking already
    // connects to it, so a refusal afterwards would come too late.
    enum class LocalPathState
    {
        Missing,
        Present,
        Remote
    };
    LocalPathState FindLocalPath(std::wstring_view path) noexcept;
    // Whether a directory a program printed (OSC 7, OSC 9;9) may become the pane's own.
    // Saving the layout, splitting and duplicating all open that directory later, some of
    // them on a timer. `startingDirectory` is where the pane was started.
    bool MayReportDirectory(std::wstring_view directory, std::wstring_view startingDirectory) noexcept;
    // Whether such a directory may be opened now. A link on this machine that leads to
    // another one is only followed when the user started the pane there. This reads the disk.
    bool MayOpenReportedDirectory(std::wstring_view directory, std::wstring_view startingDirectory) noexcept;

    // A file on another machine, carried as file://<host>/<path>. The path is POSIX, or
    // ~/... for the remote user's home (file://<host>/~/...).
    std::wstring RemoteFileUri(std::wstring_view host, std::wstring_view posixPath);
    // The host and decoded path of such a URI, or nothing when its host is not Remote.
    std::optional<std::pair<std::wstring, std::wstring>> SplitRemoteFileUri(std::wstring_view uri);
    // One argument for CreateProcess, quoted the way CommandLineToArgvW reads it back.
    std::wstring QuoteCommandLineArgument(std::wstring_view argument);

    // Which WSL distro, if any, a pane launched with this commandline is running, for
    // resolving the POSIX paths it prints. `declaresWslPathTranslation` is the profile's
    // pathTranslationStyle == WSL. Lives here rather than in TerminalPage because both
    // that (to open a link) and TermControl (to show where it will go) need the answer.
    std::wstring WslDistroForCommandline(std::wstring_view commandline, const bool declaresWslPathTranslation);
    std::wstring WslDistroById(const std::wstring& distroId);
    std::wstring DefaultWslDistro();
    std::vector<std::wstring> RegisteredWslDistros();

    // The home directory of a WSL distribution's default user, as a POSIX path, for
    // expanding "~/..." in what that distribution printed. Read from the registration's
    // DefaultUid and the distribution's /etc/passwd over \\wsl.localhost -- never by
    // starting a shell -- and cached. With mayTouchFileSystem false only the cache is
    // consulted, which is what a caller on the UI thread must pass; an empty result then
    // means "not known yet", and PrewarmWslHomeDirectory is how it becomes known.
    std::wstring WslHomeDirectory(std::wstring_view distro, const bool mayTouchFileSystem);
    // Fills WslHomeDirectory's cache for this distribution on the thread pool. Cheap to
    // call repeatedly: a distribution already known or already being read is skipped.
    void PrewarmWslHomeDirectory(std::wstring_view distro);
    // The Windows user profile directory, which is what "~" means to a non-WSL shell.
    std::wstring WindowsHomeDirectory();

    bool IsWindows11() noexcept;

    bool IsLikelyToBeEmojiOrSymbolIcon(std::wstring_view text) noexcept;
}
