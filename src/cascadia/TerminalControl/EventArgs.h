// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "FontSizeChangedArgs.g.h"
#include "TitleChangedEventArgs.g.h"
#include "ContextMenuRequestedEventArgs.g.h"
#include "WriteToClipboardEventArgs.g.h"
#include "OpenHyperlinkEventArgs.g.h"
#include "HyperlinkTooltipActionInvokedEventArgs.g.h"
#include "ShowHyperlinkPreviewRequestedEventArgs.g.h"
#include "EditHyperlinkRuleRequestedEventArgs.g.h"
#include "NoticeEventArgs.g.h"
#include "ScrollPositionChangedArgs.g.h"
#include "RendererWarningArgs.g.h"
#include "TransparencyChangedEventArgs.g.h"
#include "ShowWindowArgs.g.h"
#include "UpdateSelectionMarkersEventArgs.g.h"
#include "CompletionsChangedEventArgs.g.h"
#include "KeySentEventArgs.g.h"
#include "CharSentEventArgs.g.h"
#include "StringSentEventArgs.g.h"
#include "SearchMissingCommandEventArgs.g.h"
#include "ShowNotificationEventArgs.g.h"
#include "CommandFinishedEventArgs.g.h"
#include "TextMatchedEventArgs.g.h"
#include "ProgramStatusInfo.g.h"
#include "WindowSizeChangedEventArgs.g.h"
#include "EnterTmuxControlEventArgs.g.h"

namespace winrt::Microsoft::Terminal::Control::implementation
{

    struct FontSizeChangedArgs : public FontSizeChangedArgsT<FontSizeChangedArgs>
    {
    public:
        FontSizeChangedArgs(int32_t width,
                            int32_t height) :
            Width(width),
            Height(height)
        {
        }

        til::property<int32_t> Width;
        til::property<int32_t> Height;
    };

    struct TitleChangedEventArgs : public TitleChangedEventArgsT<TitleChangedEventArgs>
    {
    public:
        TitleChangedEventArgs(hstring title) :
            _Title(title) {}

        WINRT_PROPERTY(hstring, Title);
    };

    struct ContextMenuRequestedEventArgs : public ContextMenuRequestedEventArgsT<ContextMenuRequestedEventArgs>
    {
    public:
        ContextMenuRequestedEventArgs(winrt::Windows::Foundation::Point pos) :
            _Position(pos) {}

        WINRT_PROPERTY(winrt::Windows::Foundation::Point, Position);
    };

    struct WriteToClipboardEventArgs : WriteToClipboardEventArgsT<WriteToClipboardEventArgs>
    {
        WriteToClipboardEventArgs(winrt::hstring&& plain, std::string&& html, std::string&& rtf, std::string&& png = {}, std::string&& dib = {}) :
            _plain(std::move(plain)),
            _html(std::move(html)),
            _rtf(std::move(rtf)),
            _png(std::move(png)),
            _dib(std::move(dib))
        {
        }

        winrt::hstring Plain() const noexcept { return _plain; }
        winrt::com_array<uint8_t> Html() noexcept { return _cast(_html); }
        winrt::com_array<uint8_t> Rtf() noexcept { return _cast(_rtf); }
        winrt::com_array<uint8_t> Png() noexcept { return _cast(_png); }
        winrt::com_array<uint8_t> Dib() noexcept { return _cast(_dib); }

    private:
        static winrt::com_array<uint8_t> _cast(const std::string& str)
        {
            const auto beg = reinterpret_cast<const uint8_t*>(str.data());
            const auto len = str.size();
            return { beg, beg + len };
        }

        winrt::hstring _plain;
        std::string _html;
        std::string _rtf;
        std::string _png;
        std::string _dib;
    };

    struct OpenHyperlinkEventArgs : public OpenHyperlinkEventArgsT<OpenHyperlinkEventArgs>
    {
    public:
        OpenHyperlinkEventArgs(hstring uri, bool isAlternative = false) :
            _uri(uri), _isAlternative(isAlternative) {}

        hstring Uri() { return _uri; };
        bool IsAlternative() { return _isAlternative; };

    private:
        hstring _uri;
        bool _isAlternative{ false };
    };

    struct HyperlinkTooltipActionInvokedEventArgs : public HyperlinkTooltipActionInvokedEventArgsT<HyperlinkTooltipActionInvokedEventArgs>
    {
    public:
        HyperlinkTooltipActionInvokedEventArgs(hstring actionId, hstring uri) :
            _actionId(actionId), _uri(uri) {}

        hstring ActionId() { return _actionId; };
        hstring Uri() { return _uri; };

    private:
        hstring _actionId;
        hstring _uri;
    };

    struct ShowHyperlinkPreviewRequestedEventArgs : public ShowHyperlinkPreviewRequestedEventArgsT<ShowHyperlinkPreviewRequestedEventArgs>
    {
    public:
        ShowHyperlinkPreviewRequestedEventArgs(hstring uri, hstring integrationHint, hstring resolvedFilePath) :
            _uri(uri), _integrationHint(integrationHint), _resolvedFilePath(resolvedFilePath) {}

        bool IsHover() const noexcept { return _isHover; }
        void IsHover(bool value) noexcept { _isHover = value; }
        bool CreatePane() const noexcept { return _createPane; }
        void CreatePane(bool value) noexcept { _createPane = value; }

        hstring ResolvedFilePath() { return _resolvedFilePath; };

        hstring Uri() { return _uri; };
        hstring IntegrationHint() { return _integrationHint; };

    private:
        hstring _uri;
        hstring _integrationHint;
        hstring _resolvedFilePath;
        bool _isHover{ false };
        bool _createPane{ true };
    };

    struct EditHyperlinkRuleRequestedEventArgs : public EditHyperlinkRuleRequestedEventArgsT<EditHyperlinkRuleRequestedEventArgs>
    {
    public:
        EditHyperlinkRuleRequestedEventArgs(int32_t ruleIndex, hstring ruleName) :
            _ruleIndex(ruleIndex), _ruleName(ruleName) {}

        int32_t RuleIndex() { return _ruleIndex; };
        hstring RuleName() { return _ruleName; };

    private:
        int32_t _ruleIndex;
        hstring _ruleName;
    };

    struct NoticeEventArgs : public NoticeEventArgsT<NoticeEventArgs>
    {
    public:
        NoticeEventArgs(const NoticeLevel level, const hstring& message) :
            _level(level),
            _message(message) {}

        NoticeLevel Level() { return _level; };
        hstring Message() { return _message; };

    private:
        const NoticeLevel _level;
        const hstring _message;
    };

    struct ScrollPositionChangedArgs : public ScrollPositionChangedArgsT<ScrollPositionChangedArgs>
    {
    public:
        ScrollPositionChangedArgs(const int viewTop,
                                  const int viewHeight,
                                  const int bufferSize) :
            _ViewTop(viewTop),
            _ViewHeight(viewHeight),
            _BufferSize(bufferSize)
        {
        }

        WINRT_PROPERTY(int32_t, ViewTop);
        WINRT_PROPERTY(int32_t, ViewHeight);
        WINRT_PROPERTY(int32_t, BufferSize);
    };

    struct RendererWarningArgs : public RendererWarningArgsT<RendererWarningArgs>
    {
    public:
        RendererWarningArgs(const HRESULT hr, winrt::hstring parameter) :
            _Result{ hr },
            _Parameter{ std::move(parameter) }
        {
        }

        WINRT_PROPERTY(HRESULT, Result);
        WINRT_PROPERTY(winrt::hstring, Parameter);
    };

    struct TransparencyChangedEventArgs : public TransparencyChangedEventArgsT<TransparencyChangedEventArgs>
    {
    public:
        TransparencyChangedEventArgs(const float opacity) :
            _Opacity(opacity)
        {
        }

        WINRT_PROPERTY(float, Opacity);
    };

    struct ShowWindowArgs : public ShowWindowArgsT<ShowWindowArgs>
    {
    public:
        ShowWindowArgs(const bool showOrHide) :
            _ShowOrHide(showOrHide)
        {
        }

        WINRT_PROPERTY(bool, ShowOrHide);
    };

    struct UpdateSelectionMarkersEventArgs : public UpdateSelectionMarkersEventArgsT<UpdateSelectionMarkersEventArgs>
    {
    public:
        UpdateSelectionMarkersEventArgs(const bool clearMarkers) :
            _ClearMarkers(clearMarkers)
        {
        }

        WINRT_PROPERTY(bool, ClearMarkers, false);
    };

    struct CompletionsChangedEventArgs : public CompletionsChangedEventArgsT<CompletionsChangedEventArgs>
    {
    public:
        CompletionsChangedEventArgs(const winrt::hstring menuJson, const unsigned int replaceLength) :
            _MenuJson(menuJson),
            _ReplacementLength(replaceLength)
        {
        }

        WINRT_PROPERTY(winrt::hstring, MenuJson, L"");
        WINRT_PROPERTY(uint32_t, ReplacementLength, 0);
    };

    struct KeySentEventArgs : public KeySentEventArgsT<KeySentEventArgs>
    {
    public:
        KeySentEventArgs(const WORD vkey, const WORD scanCode, const winrt::Microsoft::Terminal::Core::ControlKeyStates modifiers, const bool keyDown) :
            _VKey(vkey),
            _ScanCode(scanCode),
            _Modifiers(modifiers),
            _KeyDown(keyDown) {}

        WINRT_PROPERTY(WORD, VKey);
        WINRT_PROPERTY(WORD, ScanCode);
        WINRT_PROPERTY(winrt::Microsoft::Terminal::Core::ControlKeyStates, Modifiers);
        WINRT_PROPERTY(bool, KeyDown, false);
    };

    struct CharSentEventArgs : public CharSentEventArgsT<CharSentEventArgs>
    {
    public:
        CharSentEventArgs(const wchar_t character, const WORD scanCode, const winrt::Microsoft::Terminal::Core::ControlKeyStates modifiers) :
            _Character(character),
            _ScanCode(scanCode),
            _Modifiers(modifiers) {}

        WINRT_PROPERTY(wchar_t, Character);
        WINRT_PROPERTY(WORD, ScanCode);
        WINRT_PROPERTY(winrt::Microsoft::Terminal::Core::ControlKeyStates, Modifiers);
    };

    struct StringSentEventArgs : public StringSentEventArgsT<StringSentEventArgs>
    {
    public:
        StringSentEventArgs(const winrt::hstring& text, uint32_t type) :
            _Text(text), _Type(type) {}

        WINRT_PROPERTY(winrt::hstring, Text);
        WINRT_PROPERTY(uint32_t, Type);
    };

    struct SearchMissingCommandEventArgs : public SearchMissingCommandEventArgsT<SearchMissingCommandEventArgs>
    {
    public:
        SearchMissingCommandEventArgs(const winrt::hstring& missingCommand, const til::CoordType& bufferRow) :
            MissingCommand(missingCommand),
            BufferRow(bufferRow) {}

        til::property<winrt::hstring> MissingCommand;
        til::property<til::CoordType> BufferRow;
    };

    struct ShowNotificationEventArgs : public ShowNotificationEventArgsT<ShowNotificationEventArgs>
    {
    public:
        ShowNotificationEventArgs(const winrt::hstring& title, const winrt::hstring& body) :
            Title(title),
            Body(body) {}

        til::property<winrt::hstring> Title;
        til::property<winrt::hstring> Body;
    };

    struct ProgramStatusInfo : public ProgramStatusInfoT<ProgramStatusInfo>
    {
    public:
        ProgramStatusInfo(const Control::ProgramState state, const Control::ProgramNeed need, const Windows::Foundation::IReference<uint32_t>& progress, const winrt::hstring& app, const winrt::hstring& message, const winrt::hstring& reason, const Windows::Foundation::IReference<uint64_t>& until, const Windows::Foundation::IReference<uint32_t>& count) :
            State(state),
            Need(need),
            Progress(progress),
            App(app),
            Message(message),
            Reason(reason),
            Until(until),
            Count(count) {}

        til::property<Control::ProgramState> State;
        til::property<Control::ProgramNeed> Need;
        til::property<Windows::Foundation::IReference<uint32_t>> Progress;
        til::property<winrt::hstring> App;
        til::property<winrt::hstring> Message;
        til::property<winrt::hstring> Reason;
        til::property<Windows::Foundation::IReference<uint64_t>> Until;
        til::property<Windows::Foundation::IReference<uint32_t>> Count;
    };

    struct CommandFinishedEventArgs : public CommandFinishedEventArgsT<CommandFinishedEventArgs>
    {
    public:
        CommandFinishedEventArgs(const winrt::hstring& command, const Windows::Foundation::TimeSpan& duration, const Windows::Foundation::IReference<uint32_t>& exitCode) :
            Command(command),
            Duration(duration),
            ExitCode(exitCode) {}

        til::property<winrt::hstring> Command;
        til::property<Windows::Foundation::TimeSpan> Duration;
        til::property<Windows::Foundation::IReference<uint32_t>> ExitCode;
    };

    struct TextMatchedEventArgs : public TextMatchedEventArgsT<TextMatchedEventArgs>
    {
    public:
        til::property<uint32_t> Count;
        til::property<winrt::hstring> Text;
        til::property<winrt::hstring> Line;

        // Where the text is, for ControlCore::GoToMatch.
        uint64_t Row{ 0 };
        til::point Start;
        til::point End;
    };

    struct WindowSizeChangedEventArgs : public WindowSizeChangedEventArgsT<WindowSizeChangedEventArgs>
    {
    public:
        WindowSizeChangedEventArgs(int32_t width,
                                   int32_t height) :
            _Width(width),
            _Height(height)
        {
        }

        WINRT_PROPERTY(int32_t, Width);
        WINRT_PROPERTY(int32_t, Height);
    };

    struct EnterTmuxControlEventArgs : public EnterTmuxControlEventArgsT<EnterTmuxControlEventArgs>
    {
        til::property<TmuxControlInputCallback> InputCallback;
    };
}

namespace winrt::Microsoft::Terminal::Control::factory_implementation
{
    BASIC_FACTORY(OpenHyperlinkEventArgs);
    BASIC_FACTORY(HyperlinkTooltipActionInvokedEventArgs);
    BASIC_FACTORY(ShowHyperlinkPreviewRequestedEventArgs);
    BASIC_FACTORY(EditHyperlinkRuleRequestedEventArgs);
}
