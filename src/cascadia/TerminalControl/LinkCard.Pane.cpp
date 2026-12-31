// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The card that fills the link preview pane. It is built of the same parts as one that
// floats in a terminal, and has room for what those leave out: it is always unfolded, it is
// as large as whatever it is put in, and it goes from one link to the next.

#include "pch.h"
#include "LinkCard.h"
#include "EventArgs.h"
#include "../../inc/LintelHomes.h"
#include "../../inc/LintelPaths.h"
#include "../../types/inc/utils.hpp"
#include "../inc/WebAddress.h"
#include <LibraryResources.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.UI.Xaml.Automation.h>

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::LinkCard;
namespace WF = winrt::Windows::Foundation;
namespace WUXI = winrt::Windows::UI::Xaml::Input;
namespace Previews = winrt::Microsoft::Terminal::Control;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // About a hundred letters. Nobody reads lines that are longer than that.
    static constexpr double ReadableWidth = 760;

#pragma region What a link stands for

    // For an ordinary link that is the link itself. For a text match it is not: what was
    // found is a bare piece of terminal text -- an issue key, a session id -- and only an
    // integration knows which URL it stands for. Prefer what the preview already resolved,
    // and fall back to asking the provider directly, which is both how the buttons work
    // before the fetch completes and how they work when there is no preview to fetch at all.
    winrt::hstring LinkTarget(const LinkContext& link, const winrt::hstring& file, const Previews::IHyperlinkPreviewProvider& provider)
    {
        if (link.uri.empty())
        {
            return {};
        }
        if (::Microsoft::Console::Utils::SplitRemoteFileUri(file))
        {
            return file;
        }

        if (Lintel::ClassifyPath(std::wstring_view{ link.uri }) != Lintel::PathKind::None)
        {
            const auto kind = Lintel::ClassifyPath(std::wstring_view{ file });
            if (file.empty() || kind == Lintel::PathKind::Posix || kind == Lintel::PathKind::Home)
            {
                // Still unresolved or ambiguous.
                return {};
            }
            return winrt::hstring{ ::Microsoft::Console::Utils::FilePathToUri(file) };
        }

        if (link.preview)
        {
            if (const auto resolved = link.preview.ResolvedUri(); !resolved.empty())
            {
                return resolved;
            }
        }

        // Asked for a link match too, not only a text one. A manifest that owns
        // a scheme declares the http(s) form of it, and that form is what Open
        // and Copy link should act on -- stith://session/<id> is not something
        // the shell can be handed. A matcher that declares no `link` resolves
        // to nothing and the URI is used unchanged, which is every ordinary
        // http link.
        if (provider)
        {
            try
            {
                if (auto resolved = provider.ResolveLink(link.uri, link.settings.integration); !resolved.empty())
                {
                    return resolved;
                }
            }
            CATCH_LOG();
        }

        // A text match nothing claims has no target at all. Returning the raw
        // run would put "ACME-8209" where a URL belongs, and everything
        // downstream would go on to treat it as one.
        return link.settings.isTextMatch ? winrt::hstring{} : link.uri;
    }

    // The link the way you would paste it anywhere else. A URL is its address. A path is the
    // path as it is written on screen -- /home/me/notes.md stays a POSIX path, C:\src stays
    // C:\src -- and never the file:// URI that Open is handed, which nothing a person pastes
    // a path into wants. A file:// link has no on-screen path to keep, so it gives up the
    // path it names.
    winrt::hstring LinkCopyText(const LinkContext& link, const winrt::hstring& file, const Previews::IHyperlinkPreviewProvider& provider)
    {
        if (link.uri.empty())
        {
            return {};
        }
        if (Lintel::ClassifyPath(std::wstring_view{ link.uri }) != Lintel::PathKind::None)
        {
            return link.uri;
        }
        if (til::starts_with_insensitive_ascii(std::wstring_view{ link.uri }, L"file:"))
        {
            return LinkCopyPath(file);
        }
        return LinkTarget(link, file, provider);
    }

    // The path the link resolves to, the one Windows opens -- a WSL path becomes
    // \\wsl.localhost\<distro>\... -- or, for a file on another machine, the path as that
    // machine knows it. Empty for anything that is not a file.
    winrt::hstring LinkCopyPath(const winrt::hstring& file)
    {
        const auto remote = ::Microsoft::Console::Utils::SplitRemoteFileUri(file);
        return remote ? winrt::hstring{ remote->second } : file;
    }

    // Resolves a file:// link -- or a bare absolute POSIX path with no scheme at
    // all, which a tool running inside WSL prints far more often than an actual
    // file:// URI -- to the path it will actually open. Empty string for
    // anything else. The distro lookup is shared with TerminalPage rather than
    // repeated, so what the card promises and what a click delivers cannot
    // drift apart.
    winrt::hstring LinkFile(const LinkContext& link, const std::wstring_view distribution)
    {
        if (link.uri.empty())
        {
            return {};
        }
        if (link.preview && link.preview.SourceText() == link.uri && !link.preview.FilePath().empty())
        {
            return link.preview.FilePath();
        }
        const std::wstring_view text{ link.uri };
        if (text.starts_with(L"\\\\") || (text.size() > 2 && text[1] == L':' && (text[2] == L'\\' || text[2] == L'/')))
        {
            return link.uri;
        }
        const auto isFileUri = til::starts_with_insensitive_ascii(text, L"file:");
        const auto isBarePosixPath = text[0] == L'/' || text.starts_with(L"~/");
        if (!isFileUri && !isBarePosixPath)
        {
            return {};
        }
        const std::wstring distro{ distribution };
        if (!isFileUri)
        {
            // UI thread, so a WSL home is only what is cached; TermControl::_ApplyUISettings
            // warms it.
            const auto candidates = Lintel::PathCandidates(text, true, distro, {}, Mullion::PathHomesFor(distro, false));
            if (candidates.empty() && Lintel::ClassifyPath(text) == Lintel::PathKind::Home)
            {
                // Home not known yet. Better no target than "/.claude/..." resolved
                // against the distribution's root, which is what this used to show.
                return {};
            }
            // An unknown distribution is resolved asynchronously by the file provider.
            return candidates.empty() ? link.uri : winrt::hstring{ candidates.front().path };
        }
        return winrt::hstring{ ::Microsoft::Console::Utils::ResolveFileUriTarget(::Microsoft::Console::Utils::StripUriFragment(link.uri), distro) };
    }

    bool CopyToClipboard(const winrt::hstring& text)
    {
        try
        {
            namespace Transfer = Windows::ApplicationModel::DataTransfer;
            Transfer::DataPackage data;
            data.SetText(text);
            Transfer::Clipboard::SetContent(data);
            return true;
        }
        CATCH_LOG();
        return false;
    }

    // Whether something other than this card opens it.
    bool LinkCard::_canOpen() const
    {
        if (_refused())
        {
            return false;
        }
        if (!_inPane)
        {
            return true;
        }
        // A file that is read over a connection opens in this pane and nowhere else, and a
        // text nobody knows is no address.
        return _isFile() ? !::Microsoft::Console::Utils::SplitRemoteFileUri(_host.file(_link)) : !_host.target(_link).empty();
    }

#pragma endregion

#pragma region The pane

    void LinkCard::FillPane(const Previews::IHyperlinkPreviewProvider& provider, const uint64_t window)
    {
        if (_inPane || _sample || _opened)
        {
            return;
        }
        _inPane.emplace();

        HorizontalAlignment(HorizontalAlignment::Stretch);
        VerticalAlignment(VerticalAlignment::Stretch);
        Shadow().Visibility(Visibility::Collapsed);
        Grips().Visibility(Visibility::Collapsed);
        Frame().Margin({});
        Frame().BorderThickness({});
        Frame().CornerRadius({});
        Plate().CornerRadius({});

        const auto weakThis = get_weak();
        const auto alive = [weakThis]() {
            auto self = weakThis.get();
            return self && !self->_closed ? self : nullptr;
        };
        _host.provider = provider;
        _host.window = window;
        _host.settings = [alive]() -> Previews::IControlSettings {
            const auto self = alive();
            return self ? self->_inPane->settings : nullptr;
        };
        _host.distribution = [alive]() {
            const auto self = alive();
            const auto settings = self ? self->_inPane->settings : nullptr;
            return settings ? winrt::hstring{ ::Microsoft::Console::Utils::WslDistroForCommandline(settings.Commandline(), settings.PathTranslationStyle() == Previews::PathTranslationStyle::WSL) } : winrt::hstring{};
        };
        _host.file = [alive](const LinkContext&) {
            const auto self = alive();
            return self ? self->_inPane->file : winrt::hstring{};
        };
        _host.target = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? LinkTarget(link, self->_inPane->file, self->_host.provider) : winrt::hstring{};
        };
        _host.copyLink = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? LinkCopyText(link, self->_inPane->file, self->_host.provider) : winrt::hstring{};
        };
        _host.copyPath = [alive](const LinkContext&) {
            const auto self = alive();
            return self ? LinkCopyPath(self->_inPane->file) : winrt::hstring{};
        };
        _host.open = [alive](const winrt::hstring& address) {
            if (const auto self = alive(); self && self->_host.provider && self->_inPane->settings && !address.empty())
            {
                self->_host.provider.InvokeLinkAction(address, self->_inPane->settings, L"open");
            }
        };
        _host.act = [alive](const LinkContext& link, const winrt::hstring& action) {
            if (const auto self = alive(); self && self->_host.provider && self->_inPane->settings)
            {
                self->_host.provider.InvokeLinkAction(link.uri, self->_inPane->settings, action);
            }
        };
        _host.copy = CopyToClipboard;
        _host.editRule = [alive](const LinkContext& link) {
            if (const auto self = alive())
            {
                self->EditRuleRequested.raise(*self, winrt::make<EditHyperlinkRuleRequestedEventArgs>(link.settings.ruleIndex, link.settings.ruleName));
            }
        };
        // A card goes away when it is done with, a pane when it is closed.
        _host.close = []() {};
        _host.focusTerminal = []() {};
        _host.hover = [](bool) {};
        _host.keyTaken = [](Windows::System::VirtualKey) {};
        _hookEvents();

        // There is no theme before it is on screen, and it can be moved to another window.
        Loaded(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_draw();
            }
        }));
        SizeChanged(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                // Fields go to the next line where the pane ends.
                self->_layout();
                if (self->_editor)
                {
                    self->_draw();
                }
            }
        }));
        // A click on nothing in particular still is a click in this pane.
        PointerPressed(Guarded([weakThis](auto&&, const PointerArgs&) {
            if (const auto self = weakThis.get(); self && !self->_closed && !self->ContainsFocus())
            {
                self->_focusLine(FocusState::Pointer);
            }
        }));

        _open = true;
        _mode = Mode::Ready;
        _opened = true;
        _draw();
    }

    void LinkCard::LinkSettings(const Previews::IControlSettings& settings)
    {
        if (!_inPane || _closed || _inPane->settings == settings)
        {
            return;
        }
        _inPane->settings = settings;
        if (_link.uri.empty() || !settings)
        {
            return;
        }
        // The rules may have changed, and so may the rows of fields.
        const auto old = _link.settings;
        _link.settings = ResolveHyperlinkRules(settings, _link.uri, !_inPane->file.empty());
        _link.settings.integration = old.integration;
        _link.settings.showPreview = old.showPreview;
        _link.settings.isTextMatch = old.isTextMatch;
        if (!HasWork())
        {
            _drawArrived();
        }
    }

    void LinkCard::ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath)
    {
        if (!_inPane || _closed || text.empty())
        {
            return;
        }
        // Somebody asked for this one, so it takes the place of the pinned one as well.
        _inPane->held.reset();
        _inPane->pinned = false;
        _showLink(text, integrationHint, filePath);
    }

    void LinkCard::HoverLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath, const bool preferred)
    {
        if (!_inPane || _closed || text.empty() || !(_inPane->following || _inPane->pinned || preferred))
        {
            return;
        }
        if (HasWork())
        {
            // Something half typed is worth more than a look at another link.
            return;
        }
        if (_inPane->held && _inPane->held->link.uri == text)
        {
            EndHover();
            return;
        }
        if (_inPane->pinned && !_inPane->held && _link.uri != text)
        {
            Held held;
            held.link = _link;
            held.file = _inPane->file;
            held.mode = _mode;
            held.warning = _warning;
            held.notice = _notice;
            held.tabKey = _tabKey;
            held.undo = _undo;
            held.leadsAway = _leadsAway;
            _inPane->held = std::move(held);
        }
        _showLink(text, integrationHint, filePath);
    }

    // Back to the pinned link, as it was, and without asking for it again.
    void LinkCard::EndHover()
    {
        if (!_inPane || _closed || !_inPane->held || HasWork())
        {
            return;
        }
        auto held = std::move(*_inPane->held);
        _inPane->held.reset();
        _leaveLink();
        _link = std::move(held.link);
        _inPane->file = held.file;
        const auto& preview = _link.preview;
        const auto page = preview ? preview.WebPage() : nullptr;
        if (held.mode == Mode::Loading || (preview && preview.IsPartial()) || (page && page.State() == Previews::HyperlinkWebState::Loading))
        {
            // It was still on its way when it had to go.
            _mode = Mode::Loading;
            _opened = false;
            _request();
            _opened = true;
        }
        else
        {
            _mode = held.mode;
            _warning = held.warning;
            _notice = held.notice;
            _undo = held.undo;
            _leadsAway = held.leadsAway;
            if (page && page.ImagesPending())
            {
                _fetchWebImages();
            }
        }
        _tabKey = held.tabKey;
        // It was open when the other link came.
        _pageAsked = _tabKey == L"page";
        _draw();
    }

    void LinkCard::_showLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& filePath)
    {
        if (text == _link.uri && filePath == _inPane->file && integrationHint == _link.settings.integration)
        {
            // Already here. Asking again would only make it flicker.
            _drawArrived();
            return;
        }

        _leaveLink();
        _link = {};
        _link.uri = text;
        _inPane->file = filePath;
        _link.settings = ResolveHyperlinkRules(_inPane->settings, text, !filePath.empty());
        // What the terminal it comes from made of it.
        _link.settings.integration = integrationHint;
        _link.settings.showPreview = integrationHint != L"none";
        _link.settings.isTextMatch = filePath.empty() && std::wstring_view{ text }.find(L':') == std::wstring_view::npos;
        _mode = Mode::Loading;
        _open = true;
        _opened = false;
        _request();
        _opened = true;
        _draw();
    }

    // Nothing of the old link may turn up on the next one, and nothing that was asked for it.
    void LinkCard::_leaveLink()
    {
        ++_generation;
        ++_inPane->link;
        _inPane->refreshing = false;
        _cancel();
        if (const auto flyout = _flyout.get())
        {
            flyout.Hide();
        }
        _hidePage();
        _warning = {};
        _notice = {};
        Announcer().Text({});
        _undo.reset();
        _form.reset();
        _editor.reset();
        _fieldDrag.reset();
        _askDiscard = false;
        _saveFailed = false;
        _acting = false;
        _leadsAway = false;
        _tabViews.clear();
        _tabsAsked.clear();
        _tabsFailed.clear();
        _tabKey = _inPane->page ? L"page" : winrt::hstring{};
        _pageAsked = false;
        _pageFailed = false;
    }

    // What the pane is called: the thing itself, or which link it is while nothing is known.
    // Never a whole address. That is in the card, once.
    winrt::hstring LinkCard::Title() const
    {
        const auto& preview = _link.preview;
        std::wstring title;
        if (preview && (_mode == Mode::Ready || _isFile()))
        {
            title = preview.Title();
        }
        if (title.empty() && !_link.uri.empty())
        {
            title = _crumb();
            if (const auto address = ::Microsoft::Terminal::WebLinks::Parse(title))
            {
                title = address->host;
            }
        }
        std::replace_if(title.begin(), title.end(), [](const auto ch) { return ch == L'\n' || ch == L'\r' || ch == L'\t'; }, L' ');
        return title.empty() ? RS_(L"LinkCard_Name") : winrt::hstring{ title };
    }

    void LinkCard::_tellTitle()
    {
        if (!_inPane)
        {
            return;
        }
        if (auto title = Title(); title != _inPane->title)
        {
            _inPane->title = std::move(title);
            TitleChanged.raise(*this, nullptr);
        }
    }

#pragma endregion

#pragma region Size

    double LinkCard::_textWidth(const double width) const
    {
        return _inPane ? std::min(width, ReadableWidth) : width;
    }

    // As large as the pane, whatever is in it. Only the text scrolls.
    void LinkCard::_layoutInPane()
    {
        const auto width = ActualWidth();
        const auto height = ActualHeight();
        if (width <= 0 || height <= 0)
        {
            return;
        }
        _width = width;
        _height = height;
        _layoutLine(width);
        if (_editor)
        {
            return;
        }
        _layoutFull(width);
        _fitRows(_textWidth(width));
        for (const auto& element : _full.readable)
        {
            element.HorizontalAlignment(HorizontalAlignment::Left);
            element.Width(Length(_textWidth(width)));
        }
        _afterLayout();
    }

#pragma endregion

#pragma region What the pane adds to a card

    bool LinkCard::_canRefresh() const
    {
        const auto& preview = _link.preview;
        if (!_inPane || !preview || !_host.provider || HasWork() || _inPane->refreshing || _mode == Mode::Loading)
        {
            return false;
        }
        // What a page said is kept until Mullion closes, however often it is asked for.
        const auto page = preview.WebPage();
        return !page || page.State() == Previews::HyperlinkWebState::NoAnswer;
    }

    void LinkCard::_refresh()
    {
        if (!_canRefresh())
        {
            return;
        }
        if (_link.preview.WebPage())
        {
            _fetchWebPage(Previews::HyperlinkWebAllow::Once);
            return;
        }
        _notice = {};
        // After a failure the whole card says that it is waiting.
        _inPane->refreshing = _mode == Mode::Ready;
        _fetchPreview(true);
        _draw();
    }

    void LinkCard::_pinLink()
    {
        _inPane->pinned = !_inPane->pinned && !_link.uri.empty();
        _inPane->held.reset();
        _draw();
        _say(_inPane->pinned ? RS_(L"LinkCard_PinnedTip") : RS_(L"LinkCard_Unpinned"));
    }

    void LinkCard::_follow()
    {
        _inPane->following = !_inPane->following;
        _draw();
        _say(_inPane->following ? RS_(L"LinkCard_Following") : RS_(L"LinkCard_NotFollowing"));
        FollowingChanged.raise(*this, nullptr);
    }

    // From the page of the service to what the card itself knows.
    void LinkCard::_leavePage()
    {
        if (!ShowsPage())
        {
            return;
        }
        for (const auto& tab : _tabs())
        {
            if (tab.key != L"page")
            {
                _showTab(tab.key, true);
                return;
            }
        }
    }

    FrameworkElement LinkCard::_paneToggle(const std::wstring_view key, const Glyph glyph, const bool on, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click)
    {
        Controls::Primitives::ToggleButton button;
        button.Style(_style(L"LinkCardToggle"));
        button.IsChecked(on);
        button.Content(_icon(glyph, on ? Tone::OnAccent : Tone::Text));
        _name(button, name);
        _tip(button, tip);
        _onClick(button, key, std::move(click));
        return button;
    }

    // At the end of the first line, where a card has its own pin.
    void LinkCard::_addPaneButtons()
    {
        const auto following = _inPane->following;
        const auto pinned = _inPane->pinned;
        _line.acts.Children().Append(_paneToggle(L"follow", Glyph::Follow, following, RS_(L"LinkCard_FollowLinks"), following ? RS_(L"LinkCard_StopFollowing") : RS_(L"LinkCard_FollowLinksTip"), [](LinkCard& self) { self._follow(); }));
        const auto pin = _paneToggle(L"pin", Glyph::Pin, pinned, RS_(L"LinkCard_PinLink"), pinned ? RS_(L"LinkCard_PinnedTip") : RS_(L"LinkCard_PinLinkTip"), [](LinkCard& self) { self._pinLink(); });
        pin.as<Controls::Control>().IsEnabled(!_link.uri.empty());
        pin.Margin(ThicknessHelper::FromLengths(2, 0, 0, 0));
        _line.acts.Children().Append(pin);
        const auto closePane = _iconButton(L"close", Glyph::Close, RS_(L"LinkCard_ClosePane"), RS_(L"LinkCard_ClosePane"), [](LinkCard& self) {
            // The pane takes this button with it, so not while the button is still being clicked.
            self._later([](LinkCard& card) { card.CloseRequested.raise(card, nullptr); });
        });
        closePane.Margin(ThicknessHelper::FromLengths(2, 0, 0, 0));
        _line.acts.Children().Append(closePane);
        _addTail(_line.acts, 0);
    }

    // A pane that came back with its window, and no link since.
    void LinkCard::_buildEmptyLine()
    {
        _addLead(_icon(Glyph::Link, Tone::Quiet), 8);
        const auto title = _text(RS_(L"LinkCard_NoLinkYet"), Tone::Text, 15, true);
        _line.title = title;
        _addText(title, 1);
        _addPaneButtons();
    }

    FrameworkElement LinkCard::_followingLine()
    {
        const auto text = _text(RS_(L"LinkCard_Following"), Tone::Quiet, 13);
        text.TextWrapping(TextWrapping::Wrap);
        text.Margin(ThicknessHelper::FromLengths(0, 0, 0, 2));
        return text;
    }

    // An address about which there is no more to say than can be said in a line. In a card
    // that is a line; here it is the answer to what the pane was opened for.
    FrameworkElement LinkCard::_linkBody()
    {
        using State = Previews::HyperlinkWebState;
        if (_link.uri.empty())
        {
            // The line above says it already.
            return _sayText(IsFollowing() ? winrt::hstring{} : RS_(L"LinkCard_NoLinkYetText"));
        }
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        if (_isKnownPage())
        {
            return _fields({}, true);
        }

        Controls::StackPanel panel;
        panel.Spacing(12);
        const auto say = [&](const winrt::hstring& text) { panel.Children().Append(_sayText(text)); };
        switch (page ? page.State() : State::TurnedOff)
        {
        case State::NotAsked:
            say(winrt::hstring{ RS_fmt(L"LinkCard_ShowPageDetailsTip", std::wstring_view{ page.Host() }) });
            panel.Children().Append(_askButtons());
            break;
        case State::OnYourNetwork:
            say(RS_(L"LinkCard_OnYourNetworkTip"));
            panel.Children().Append(_askButtons());
            break;
        case State::Loading:
            return _wait(RS_(L"LinkCard_GettingPageDetails"), true);
        case State::NoAnswer:
            say(_webProblem().second);
            panel.Children().Append(_button(L"LinkCardButton", L"details", Glyph::Retry, RS_(L"LinkCard_TryAgain"), RS_(L"LinkCard_AskPageAgain"), [](LinkCard& self) {
                                        self._fetchWebPage(Previews::HyperlinkWebAllow::Once);
                                    }).button);
            break;
        case State::HoldsKey:
            say(RS_(L"LinkCard_HoldsKey"));
            break;
        case State::NoDetails:
            say(RS_(L"LinkCard_NoDetailsLong"));
            break;
        default:
            say(RS_(L"LinkCard_NoPreview"));
            break;
        }
        return panel;
    }

    // A picture or a document with its own tools, and text with its own ways to scroll. Kept
    // while everything around it is drawn anew, or it would be read from disk every time.
    FrameworkElement LinkCard::_fileView()
    {
        static constexpr auto Key = L"file";
        const auto& preview = _link.preview;
        if (_mode != Mode::Ready || !_isFile() || preview.FileKind().empty() || preview.FileKind() == L"markdown")
        {
            return nullptr;
        }
        if (const auto kept = _tabViews.find(Key); kept != _tabViews.end())
        {
            return kept->second;
        }
        const auto view = Previews::HyperlinkPreviewHelpers::CreateFileView(preview, false);
        if (!view)
        {
            return nullptr;
        }
        const auto isPicture = preview.FileKind() == L"image" || preview.FileKind() == L"pdf";
        for (const auto& part : view.as<Controls::Panel>().Children())
        {
            if (const auto scroll = part.try_as<Controls::ScrollViewer>())
            {
                // The arrow keys move what is longer than the pane.
                scroll.IsTabStop(true);
                scroll.UseSystemFocusVisuals(true);
                _name(scroll, preview.Title());
                if (isPicture)
                {
                    scroll.Background(_brush(Tone::Band));
                }
                continue;
            }
            const auto tools = part.try_as<Controls::StackPanel>();
            if (!tools)
            {
                continue;
            }
            for (const auto& tool : tools.Children())
            {
                if (const auto toggle = tool.try_as<Controls::Primitives::ToggleButton>())
                {
                    toggle.Style(_style(L"LinkCardToggle"));
                    toggle.Padding(ThicknessHelper::FromLengths(8, 0, 8, 0));
                }
                else if (const auto button = tool.try_as<Controls::Button>())
                {
                    button.Style(_style(L"LinkCardSubtle"));
                    button.Padding(ThicknessHelper::FromLengths(8, 0, 8, 0));
                }
            }
        }
        Controls::Border room;
        room.Padding(ThicknessHelper::FromLengths(14, 8, 14, 0));
        room.AllowFocusOnInteraction(true);
        room.Child(view);
        UI::HiddenText::Apply(room);
        _tabViews.insert_or_assign(Key, room);
        return room;
    }

#pragma endregion
}
