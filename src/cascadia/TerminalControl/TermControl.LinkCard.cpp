// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Links in the terminal: what one stands for, what can be done with it, and when a card
// for it opens and goes away. What a card looks like and does is LinkCard's.

#include "pch.h"
#include "TermControl.h"

#include <LibraryResources.h>
#include <Utils.h>

#include "ControlInteractivity.h"
#include "HyperlinkPreview.h"
#include "LinkCard.h"
#include "RestoredLine.h"
#include "../../inc/LintelHomes.h"
#include "../../inc/LintelPaths.h"
#include "../../types/inc/utils.hpp"

using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::Control::implementation
{
#pragma region What a link stands for

    // The rules and the integration that apply to a link. With a card up for it, everything
    // that card has found out as well.
    LinkContext TermControl::_linkFor(const winrt::hstring& uri) const
    {
        for (const auto& card : _linkCards)
        {
            if (card->Link().uri == uri)
            {
                return card->Link();
            }
        }

        LinkContext link;
        link.uri = uri;
        link.settings = ResolveHyperlinkRules(_core->Settings(), uri, !_linkFile(link).empty());
        if (::Microsoft::Terminal::RestoredLine::Parse(uri))
        {
            // Not a link to anywhere. It has none of a link's buttons, preview or clicks,
            // and is never shown in a pane.
            EffectiveHyperlinkTooltipSettings plain;
            plain.showDelay = link.settings.showDelay;
            plain.hideDelay = link.settings.hideDelay;
            plain.maxWidth = link.settings.maxWidth;
            plain.actionsEnabled = false;
            plain.showHint = false;
            plain.showPreview = false;
            plain.integration = L"none";
            link.settings = plain;
        }
        return link;
    }

    // file://<host>/<path> when this text names a file on the machine this pane's OSC 7
    // says it is on, and that is not this one. A bare path there is that machine's, never
    // WSL's. A file:// link counts only when it names the same machine, so a program in the
    // pane cannot point a hover at a third one. Empty with hyperlink.remoteFilePreviews off.
    std::wstring TermControl::_remoteFileTargetFor(std::wstring_view text) const
    {
        const auto settings = _core->Settings();
        if (text.empty() || !settings || !settings.HyperlinkRemoteFilePreviews())
        {
            return {};
        }
        const auto host = _core->WorkingDirectoryHost();
        if (host.empty())
        {
            return {};
        }
        if ((text.starts_with(L'/') && !text.starts_with(L"//")) || text.starts_with(L"~/"))
        {
            return ::Microsoft::Console::Utils::RemoteFileUri(host, text);
        }
        if (const auto parts = ::Microsoft::Console::Utils::SplitRemoteFileUri(text); parts && til::equals_insensitive_ascii(parts->first, std::wstring_view{ host }))
        {
            return ::Microsoft::Console::Utils::RemoteFileUri(host, parts->second);
        }
        return {};
    }

    // The WSL distribution this pane runs, or empty.
    std::wstring TermControl::_wslDistribution() const
    {
        const auto settings = _core->Settings();
        return settings ? ::Microsoft::Console::Utils::WslDistroForCommandline(
                              settings.Commandline(),
                              settings.PathTranslationStyle() == PathTranslationStyle::WSL) :
                          std::wstring{};
    }

    // Resolves a file:// link -- or a bare absolute POSIX path with no scheme at
    // all, which a tool running inside WSL prints far more often than an actual
    // file:// URI -- to the path it will actually open. Empty string for
    // anything else. The distro lookup is shared with TerminalPage rather than
    // repeated, so what the card promises and what a click delivers cannot
    // drift apart.
    std::wstring TermControl::_linkFile(const LinkContext& link) const
    {
        if (link.uri.empty())
        {
            return {};
        }
        if (auto remote = _remoteFileTargetFor(link.uri); !remote.empty())
        {
            return remote;
        }

        if (link.preview && link.preview.SourceText() == link.uri && !link.preview.FilePath().empty())
        {
            return std::wstring{ link.preview.FilePath() };
        }
        const std::wstring_view text{ link.uri };
        if (text.starts_with(L"\\\\") || (text.size() > 2 && text[1] == L':' && (text[2] == L'\\' || text[2] == L'/')))
        {
            return std::wstring{ text };
        }
        const auto isFileUri = til::starts_with_insensitive_ascii(text, L"file:");
        const auto isBarePosixPath = text[0] == L'/' || text.starts_with(L"~/");
        if ((!isFileUri && !isBarePosixPath) || !_core->Settings())
        {
            return {};
        }

        const auto distro = _wslDistribution();
        if (!isFileUri)
        {
            // UI thread, so a WSL home is only what is cached; _ApplyUISettings warms it.
            const auto candidates = Lintel::PathCandidates(text, true, distro, {}, Mullion::PathHomesFor(distro, false));
            if (candidates.empty() && Lintel::ClassifyPath(text) == Lintel::PathKind::Home)
            {
                // Home not known yet. Better no target than "/.claude/..." resolved
                // against the distribution's root, which is what this used to show.
                return {};
            }
            // An unknown distribution is resolved asynchronously by the file provider.
            return candidates.empty() ? std::wstring{ text } : candidates.front().path;
        }
        return ::Microsoft::Console::Utils::ResolveFileUriTarget(
            ::Microsoft::Console::Utils::StripUriFragment(link.uri), distro);
    }

    // What Open, Copy link and a click should actually act on. For an ordinary link that is
    // the link itself. For a text match it is not: what was found is a bare piece of
    // terminal text -- an issue key, a session id -- and only an integration knows which URL
    // it stands for. Prefer what the preview already resolved, and fall back to asking the
    // provider directly, which is both how the buttons work before the fetch completes and
    // how they work when there is no preview to fetch at all.
    winrt::hstring TermControl::_linkTarget(const LinkContext& link) const
    {
        if (link.uri.empty())
        {
            return {};
        }
        if (auto remote = _remoteFileTargetFor(link.uri); !remote.empty())
        {
            return winrt::hstring{ remote };
        }

        if (Lintel::ClassifyPath(std::wstring_view{ link.uri }) != Lintel::PathKind::None)
        {
            const auto path = _linkFile(link);
            const auto kind = Lintel::ClassifyPath(path);
            if (path.empty() || kind == Lintel::PathKind::Posix || kind == Lintel::PathKind::Home)
            {
                // Still unresolved or ambiguous.
                return {};
            }
            return winrt::hstring{ ::Microsoft::Console::Utils::FilePathToUri(path) };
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
        if (_hyperlinkPreviewProvider)
        {
            try
            {
                if (auto resolved = _hyperlinkPreviewProvider.ResolveLink(link.uri, link.settings.integration);
                    !resolved.empty())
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

    // What Copy link puts on the clipboard: the link the way you would paste it anywhere
    // else. A URL is its address. A path is the path as it is written on screen --
    // /home/me/notes.md stays a POSIX path, C:\src stays C:\src -- and never the
    // file:// URI that Open is handed, which nothing a person pastes a path into wants.
    // A file:// link has no on-screen path to keep, so it gives up the path it names.
    winrt::hstring TermControl::_linkCopyText(const LinkContext& link) const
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
            return _linkCopyPath(link);
        }
        return _linkTarget(link);
    }

    // What Copy path puts on the clipboard: the path the link resolves to, the one Windows
    // opens -- a WSL path becomes \\wsl.localhost\<distro>\... -- or, for a file on another
    // machine, the path as that machine knows it. Empty for anything that is not a file.
    winrt::hstring TermControl::_linkCopyPath(const LinkContext& link) const
    {
        const auto file = _linkFile(link);
        if (const auto remote = ::Microsoft::Console::Utils::SplitRemoteFileUri(file))
        {
            return winrt::hstring{ remote->second };
        }
        return winrt::hstring{ file };
    }

#pragma endregion

#pragma region What can be done with one

    // Method description:
    // - Checks if the uri is valid and sends an event if so
    // Arguments:
    // - The uri
    safe_void_coroutine TermControl::_HyperlinkHandler(Windows::Foundation::IInspectable /*sender*/,
                                                       Control::OpenHyperlinkEventArgs args)
    {
        // Save things we need to resume later.
        auto strongThis{ get_strong() };

        // Pop the rest of this function to the tail of the UI thread
        // Just in case someone was holding a lock when they called us and
        // the handlers decide to do something that take another lock
        // (like ShellExecute pumping our messaging thread...GH#7994)
        co_await winrt::resume_foreground(Dispatcher());

        // Which action this chord runs for this link: the rule that matches it decides.
        const auto link = _linkFor(args.Uri());
        const auto actionId = args.IsAlternative() ? link.settings.alternativeAction : link.settings.primaryAction;

        // "open" falls through to the resolve-and-raise below, which is the only path
        // that can turn a text match into a real URI. Everything else is dispatched.
        if (!actionId.empty() && actionId != L"open")
        {
            _invokeHyperlinkActionById(link, actionId);
            _hideLinkCard();
            co_return;
        }

        // A text match arrives here as the plain text it matched -- "ACME-8209", not a URI --
        // because that is what the buffer scanner found and what ControlCore reported. Only
        // an integration knows what it stands for, so give it the chance to say before the
        // event carries on to TerminalPage, which would otherwise refuse it as an invalid
        // URI. An ordinary link resolves to nothing here and passes through untouched.
        if (_hyperlinkPreviewProvider)
        {
            // Before asking what the match means, ask what opening it should DO.
            // Some things are not usefully "opened" at all: a multiplexer pane id
            // names a pane to bring to the front, and a page describing that pane
            // is a consolation prize. A matcher says so with `open`, and the
            // manifest's own action does the work -- no OS protocol handler, and
            // the same behaviour on every platform the manifest is read on.
            hstring openAction;
            try
            {
                openAction = _hyperlinkPreviewProvider.ResolveOpenAction(args.Uri(), link.settings.integration);
            }
            CATCH_LOG();

            hstring resolved;
            try
            {
                resolved = _hyperlinkPreviewProvider.ResolveLink(args.Uri(), link.settings.integration);
                if (resolved.empty() && link.settings.isTextMatch && openAction.empty())
                {
                    if (const auto preview = co_await _hyperlinkPreviewProvider.GetPreviewAsync(args.Uri(), link.settings.integration))
                    {
                        resolved = preview.ResolvedUri();
                    }
                }
            }
            CATCH_LOG();

            if (!openAction.empty())
            {
                // The link goes along as the fallback. An action that cannot
                // reach its far end -- the server is down, the pane is gone --
                // should not leave the click having done nothing at all, and
                // the page about the thing is a worse answer than focusing it
                // but a much better one than silence.
                _invokeHyperlinkOpenAction(args.Uri(), link.settings.integration, openAction, resolved);
                _hideLinkCard();
                co_return;
            }

            if (!resolved.empty())
            {
                args = winrt::make<OpenHyperlinkEventArgs>(resolved);
            }
            else if (link.settings.isTextMatch)
            {
                // Nothing claimed it. Handing the raw run on means
                // Uri("ce786f3f-6fdc-4165-b9bd-20ff858844db") throws in
                // TerminalPage and the reader is told "This link is invalid",
                // which blames the text for a rule that matched more than any
                // integration knows how to resolve. Do nothing instead; the
                // card's own buttons are still there.
                _hideLinkCard();
                co_return;
            }
        }

        // A path on another machine must not open the WSL file that happens to share its name.
        if (!_remoteFileTargetFor(args.Uri()).empty())
        {
            _raiseShowHyperlinkPreviewRequested(link);
            _hideLinkCard();
            co_return;
        }

        OpenHyperlink.raise(*strongThis, args);
    }

    // Runs the action a matcher bound to opening. `openAction` is either one of
    // the card's built-in button ids, in which case it means exactly what
    // pressing that button means, or the key of an `actions` entry in the owning
    // manifest, which is invoked the same way the card invokes it.
    //
    // Nothing is refreshed afterwards, unlike the card's own action buttons: the
    // card is dismissed by the click that got here, so there is no preview left
    // on screen for a refresh to correct. A hover after the action fetches
    // again anyway, and these actions are the ones whose effect is somewhere
    // else -- a pane comes forward, a window is raised -- rather than a status
    // badge on the card itself.
    safe_void_coroutine TermControl::_invokeHyperlinkOpenAction(hstring text, hstring integration, hstring openAction, hstring fallbackUri)
    {
        auto strongThis{ get_strong() };

        const std::wstring_view id{ openAction };
        if (til::equals_insensitive_ascii(id, L"open") ||
            til::equals_insensitive_ascii(id, L"copyLink") ||
            til::equals_insensitive_ascii(id, L"copyPath") ||
            til::equals_insensitive_ascii(id, L"reveal") ||
            til::equals_insensitive_ascii(id, L"showInPane"))
        {
            _invokeHyperlinkActionById(_linkFor(text), openAction);
            co_return;
        }

        Control::HyperlinkActionResult result{ nullptr };
        if (_hyperlinkPreviewProvider)
        {
            try
            {
                const auto fields = winrt::single_threaded_map<hstring, hstring>();
                result = co_await _hyperlinkPreviewProvider.InvokeActionAsync(text, integration, openAction, {}, fields);
            }
            CATCH_LOG();
        }

        if (result && result.Ok())
        {
            co_return;
        }

        if (fallbackUri.empty())
        {
            co_return;
        }

        co_await wil::resume_foreground(Dispatcher());
        OpenHyperlink.raise(*strongThis, winrt::make<OpenHyperlinkEventArgs>(fallbackUri));
    }

    // Runs one of the built-in action ids -- "open", "copyLink", "copyPath",
    // "reveal", "showInPane" -- or hands anything else to TerminalPage as an entry
    // under "actions". The card's buttons, the link labels and the two click chords
    // come through here, so binding a chord to a button's id does exactly what the
    // button does. "" and "none" are no-ops: the former is an unresolved inherit,
    // the latter a rule saying this link has no such click.
    void TermControl::_invokeHyperlinkActionById(const LinkContext& link, const winrt::hstring& actionId)
    {
        if (link.uri.empty() || actionId.empty() || actionId == L"none")
        {
            return;
        }

        // A file on another machine has no local copy to open, show or reveal: Open puts it
        // in the preview pane, which reads it the same way the card does, and Copy path
        // copies the path as that machine knows it.
        const auto file = _linkFile(link);
        if (const auto remote = ::Microsoft::Console::Utils::SplitRemoteFileUri(file))
        {
            if (actionId == L"open" || actionId == L"showInPane")
            {
                _raiseShowHyperlinkPreviewRequested(link);
                return;
            }
            if (actionId == L"copyPath")
            {
                _core->CopyTextToClipboard(winrt::hstring{ remote->second });
                return;
            }
            if (actionId == L"reveal")
            {
                return;
            }
        }

        if (actionId == L"open")
        {
            // The link, not the text on screen: for a text match the two differ, and it is
            // the link the user means. Down the same path a click takes, so the
            // unsafe-URL prompt and the file:// resolution in TerminalPage still apply.
            if (const auto target = _linkTarget(link); !target.empty())
            {
                OpenHyperlink.raise(*this, winrt::make<OpenHyperlinkEventArgs>(target));
            }
            else if (_hyperlinkPreviewProvider)
            {
                // No address, but the integration may still know what opening it does.
                try
                {
                    const auto openAction = _hyperlinkPreviewProvider.ResolveOpenAction(link.uri, link.settings.integration);
                    if (!openAction.empty() && !til::equals_insensitive_ascii(std::wstring_view{ openAction }, L"open"))
                    {
                        _invokeHyperlinkOpenAction(link.uri, link.settings.integration, openAction, {});
                    }
                }
                CATCH_LOG();
            }
            return;
        }
        if (actionId == L"copyLink")
        {
            if (const auto text = _linkCopyText(link); !text.empty())
            {
                _core->CopyTextToClipboard(text);
            }
            return;
        }
        if (actionId == L"copyPath")
        {
            if (const auto text = _linkCopyPath(link); !text.empty())
            {
                _core->CopyTextToClipboard(text);
            }
            return;
        }
        if (actionId == L"reveal")
        {
            if (::Microsoft::Console::Utils::IsRemoteUncPath(file))
            {
                // Explorer would connect to that machine. Open refuses the same path, and says so.
                if (const auto target = _linkTarget(link); !target.empty())
                {
                    OpenHyperlink.raise(*this, winrt::make<OpenHyperlinkEventArgs>(target));
                }
            }
            else if (!file.empty())
            {
                // /select, so the file itself comes up selected rather than just its folder.
                const auto args = fmt::format(LR"(/select,"{}")", file);
                ShellExecuteW(nullptr, nullptr, L"explorer", args.c_str(), nullptr, SW_SHOW);
            }
            return;
        }
        if (actionId == L"showInPane")
        {
            _raiseShowHyperlinkPreviewRequested(link);
            return;
        }

        // An entry under "actions"; the dispatch, including the %u URI
        // substitution, happens up in TerminalPage.
        HyperlinkTooltipActionInvoked.raise(*this, winrt::make<HyperlinkTooltipActionInvokedEventArgs>(actionId, link.uri));
    }

    // Ask the app to put this link's preview in a pane. The integration hint travels with
    // the request so the pane resolves the same link with the same integration the card used.
    void TermControl::_raiseShowHyperlinkPreviewRequested(const LinkContext& link, const bool hover, const bool createPane)
    {
        if (link.uri.empty())
        {
            return;
        }

        auto args = winrt::make<ShowHyperlinkPreviewRequestedEventArgs>(link.uri,
                                                                         link.settings.showPreview ? link.settings.integration : winrt::hstring{ L"none" },
                                                                         winrt::hstring{ _linkFile(link) });
        args.IsHover(hover);
        args.CreatePane(createPane);
        ShowHyperlinkPreviewRequested.raise(*this, args);
    }

#pragma endregion

#pragma region When a card opens and goes away

    void TermControl::_hoveredHyperlinkChanged(const Windows::Foundation::IInspectable& /*sender*/, const Windows::Foundation::IInspectable& /*args*/)
    {
        _linkCardRefused = false;
        const auto cell = _core->HoveredCell();
        const auto uri = cell ? _core->HoveredUriText() : winrt::hstring{};
        if (uri.empty())
        {
            // Off the link. Don't hide at once -- the pointer may be on its way to the card.
            _lastPanePreviewUri = {};
            auto ended = winrt::make<ShowHyperlinkPreviewRequestedEventArgs>(L"", L"", L"");
            ended.IsHover(true);
            ended.CreatePane(false);
            ShowHyperlinkPreviewRequested.raise(*this, ended);
            _scheduleLinkCardHide();
            return;
        }

        // The pointer is on a card, or on one that was opened from it. The core is only
        // reporting what is in the cells behind that.
        const auto card = _temporaryLinkCard();
        if (_linkCardUnderPointer || (card && Control::HyperlinkPreviewHelpers::HasNestedPreview()))
        {
            return;
        }

        // Back on the link whose card this is.
        if (card && card->Link().uri == uri && _core->IsSameHyperlink(_linkCardCell, cell.Value(), uri))
        {
            _linkCardShowTimer.Stop();
            _linkCardHideTimer.Stop();
            return;
        }

        const auto link = _linkFor(uri);
        const auto restored = ::Microsoft::Terminal::RestoredLine::Parse(uri).has_value();

        // When the pane is the preferred surface, hovering opens one instead of the
        // card, and the pane fetches its own copy of the preview from the same provider.
        // The last-raised check matters because this fires again and again across the
        // link, and re-asking would refetch the same thing dozens of times.
        if (!restored && (link.settings.preferPane || _hyperlinkTooltipsSuppressed))
        {
            _hideUnusedLinkCard();
            if (_lastPanePreviewUri != uri)
            {
                _lastPanePreviewUri = uri;
                _raiseShowHyperlinkPreviewRequested(link, true, link.settings.preferPane);
            }
            return;
        }
        _lastPanePreviewUri = {};
        // Pinned panes also accept temporary hovers when popovers remain enabled.
        if (!restored)
        {
            _raiseShowHyperlinkPreviewRequested(link, true, false);
        }

        // The pointer has left whatever link the card that is up belongs to. That card
        // stays until this one is due, so crossing a link on the way to it changes nothing.
        _scheduleLinkCardHide();

        // One card for a link. The one that is pinned is right there.
        const auto pinned = std::any_of(_linkCards.begin(), _linkCards.end(), [&](const auto& c) { return c->IsPinned() && c->Link().uri == uri; });
        // Somebody who works in a card with the keyboard loses it to a link they point at, and
        // not to one that new output has put under a pointer at rest.
        const auto pointedAt = _pointerMoving || _hoveredByKeyboard;
        if (pinned || (card && (!card->CanReplace() || (card->HasKeyboard() && !pointedAt))))
        {
            _linkCardRefused = !pinned;
            return;
        }

        _hoveredLink = link;
        _hoveredLinkCell = cell.Value();
        const auto delay = _hoveredByKeyboard ? 0 : link.settings.showDelay;
        if (delay <= 0)
        {
            _showLinkCard();
            return;
        }

        if (!_linkCardShowTimer)
        {
            _linkCardShowTimer.Tick(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && !self->_IsClosing())
                {
                    self->_showLinkCard();
                }
            }));
        }
        _linkCardShowTimer.Stop();
        _linkCardShowTimer.Interval(std::chrono::milliseconds{ delay });
        _linkCardShowTimer.Start();
    }

    // Where the link at this cell is, in the coordinates of the canvas the cards are in.
    std::optional<LinkPlace> TermControl::_linkPlace(const Core::Point cell, const winrt::hstring& uri, const bool byPointer)
    {
        const auto panel = SwapChainPanel();
        const ::Microsoft::Terminal::LinkCard::Extent pane{ panel.ActualWidth(), panel.ActualHeight() };
        const auto size = CharacterDimensions();
        if (pane.width <= 0 || pane.height <= 0 || size.Width <= 0 || size.Height <= 0)
        {
            return std::nullopt;
        }

        const auto [first, last] = _core->GetHyperlinkColumns(cell, uri);
        const auto offset = panel.ActualOffset();
        const auto start = _toPosInDips({ first, cell.Y });
        const auto left = static_cast<double>(start.X) - offset.x;
        const auto top = static_cast<double>(start.Y) - offset.y;
        LinkPlace place;
        place.link = { left, top, left + (last - first + 1) * static_cast<double>(size.Width), top + size.Height };
        place.pane = pane;
        if (byPointer)
        {
            place.pointer = left + (cell.X - first + 0.5) * size.Width;
        }
        return place;
    }

    void TermControl::_showLinkCard()
    {
        _linkCardShowTimer.Stop();

        // The text may have moved on, or the pointer, since the wait began.
        const auto cell = _core->HoveredCell();
        if (_hoveredLink.uri.empty() || !cell || _core->HoveredUriText() != _hoveredLink.uri || _linkCardUnderPointer)
        {
            return;
        }

        if (const auto times = ::Microsoft::Terminal::RestoredLine::Parse(_hoveredLink.uri))
        {
            _hideUnusedLinkCard();
            _showRestoredTip(*times, cell.Value());
            return;
        }

        const auto place = _linkPlace(_hoveredLinkCell, _hoveredLink.uri, !_hoveredByKeyboard);
        if (const auto card = _temporaryLinkCard(); !place || (card && !card->CanReplace()))
        {
            _linkCardRefused = place.has_value();
            return;
        }
        _hideLinkCard();

        const auto card = winrt::make_self<LinkCard>();
        const auto weakThis = get_weak();
        const auto weakCard = card->get_weak();
        // Nothing that is asked for here comes when the pane is on its way out.
        const auto alive = [weakThis]() {
            auto self = weakThis.get();
            return self && !self->_closing ? self : nullptr;
        };

        LinkCardHost host;
        host.provider = _hyperlinkPreviewProvider;
        host.window = OwningHwnd();
        host.settings = [alive]() -> Control::IControlSettings {
            const auto self = alive();
            return self ? self->_core->Settings() : nullptr;
        };
        host.distribution = [alive]() {
            const auto self = alive();
            return self ? winrt::hstring{ self->_wslDistribution() } : winrt::hstring{};
        };
        host.file = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? winrt::hstring{ self->_linkFile(link) } : winrt::hstring{};
        };
        host.target = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? self->_linkTarget(link) : winrt::hstring{};
        };
        host.copyLink = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? self->_linkCopyText(link) : winrt::hstring{};
        };
        host.copyPath = [alive](const LinkContext& link) {
            const auto self = alive();
            return self ? self->_linkCopyPath(link) : winrt::hstring{};
        };
        host.open = [alive](const winrt::hstring& address) {
            if (const auto self = alive(); self && !address.empty())
            {
                self->OpenHyperlink.raise(*self, winrt::make<OpenHyperlinkEventArgs>(address));
            }
        };
        host.act = [alive](const LinkContext& link, const winrt::hstring& action) {
            if (const auto self = alive())
            {
                self->_invokeHyperlinkActionById(link, action);
            }
        };
        host.copy = [alive](const winrt::hstring& text) {
            const auto self = alive();
            if (self && !text.empty())
            {
                self->_core->CopyTextToClipboard(text);
                return true;
            }
            return false;
        };
        host.editRule = [alive](const LinkContext& link) {
            if (const auto self = alive())
            {
                self->EditHyperlinkRuleRequested.raise(*self, winrt::make<EditHyperlinkRuleRequestedEventArgs>(link.settings.ruleIndex, link.settings.ruleName));
            }
        };
        host.close = [alive, weakCard]() {
            const auto self = alive();
            const auto card = weakCard.get();
            if (self && card)
            {
                self->_removeLinkCard(card.get());
            }
        };
        host.focusTerminal = [alive]() {
            if (const auto self = alive())
            {
                self->Focus(FocusState::Programmatic);
            }
        };
        host.hover = [alive, weakCard](const bool over) {
            const auto self = alive();
            const auto card = weakCard.get();
            if (self && card)
            {
                self->_linkCardHovered(card.get(), over);
            }
        };
        host.keyTaken = [alive](const Windows::System::VirtualKey key) {
            if (const auto self = alive())
            {
                self->_linkCardKey = gsl::narrow_cast<WORD>(key);
            }
        };

        _linkCards.push_back(card);
        _linkCardCell = _hoveredLinkCell;
        // In the pane first: it takes its theme from there and is measured with it.
        try
        {
            OverlayCanvas().Children().Append(*card);
            card->Open(_hoveredLink, std::move(host), *place);
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            // No card is better than half of one that nothing puts away.
            _removeLinkCard(card.get());
        }
    }

    // The one card that comes and goes with the pointer. The others are pinned.
    winrt::com_ptr<LinkCard> TermControl::_temporaryLinkCard() const
    {
        const auto found = std::find_if(_linkCards.begin(), _linkCards.end(), [](const auto& card) { return !card->IsPinned(); });
        return found == _linkCards.end() ? nullptr : *found;
    }

    void TermControl::_removeLinkCard(const LinkCard* const which)
    {
        const auto found = std::find_if(_linkCards.begin(), _linkCards.end(), [&](const auto& card) { return card.get() == which; });
        if (found == _linkCards.end())
        {
            return;
        }
        // The card itself may be what asked for this.
        const auto card = *found;
        _linkCards.erase(found);
        if (_linkCardUnderPointer == which)
        {
            _linkCardUnderPointer = nullptr;
        }
        // Gives the keyboard back if it had it, so this has to come before it is taken out.
        try
        {
            card->Close();
        }
        CATCH_LOG();
        const auto children = OverlayCanvas().Children();
        if (uint32_t index = 0; children.IndexOf(*card, index))
        {
            children.RemoveAt(index);
        }
    }

    // Puts away the card that came with the pointer, and the one that was about to.
    void TermControl::_hideLinkCard()
    {
        _linkCardShowTimer.Stop();
        _linkCardHideTimer.Stop();
        RestoredTip().Visibility(Visibility::Collapsed);
        if (const auto card = _temporaryLinkCard())
        {
            _removeLinkCard(card.get());
        }
    }

    // The same, but a card that is being used stays until it is not.
    void TermControl::_hideUnusedLinkCard()
    {
        if (const auto card = _temporaryLinkCard(); card && !card->CanReplace())
        {
            _scheduleLinkCardHide();
            return;
        }
        _hideLinkCard();
    }

    void TermControl::_scheduleLinkCardHide()
    {
        _linkCardShowTimer.Stop();
        RestoredTip().Visibility(Visibility::Collapsed);

        const auto card = _temporaryLinkCard();
        if (!card || _linkCardUnderPointer == card.get())
        {
            return;
        }

        const auto delay = std::max(0, card->Link().settings.hideDelay);
        if (delay == 0 && card->CanHide())
        {
            _hideLinkCard();
            return;
        }

        if (!_linkCardHideTimer)
        {
            _linkCardHideTimer.Tick(Guarded([weakThis = get_weak()](auto&&, auto&&) {
                const auto self = weakThis.get();
                if (!self || self->_IsClosing())
                {
                    return;
                }
                const auto card = self->_temporaryLinkCard();
                // Back on the card, or on its link.
                if (!card || self->_linkCardUnderPointer == card.get() ||
                    (!self->_linkCardUnderPointer && self->_core->HoveredCell() && self->_core->HoveredUriText() == card->Link().uri))
                {
                    self->_linkCardHideTimer.Stop();
                    return;
                }
                // One that is being used -- a menu is open, a change is on its way -- is
                // asked again until it is not.
                if (card->CanHide())
                {
                    self->_removeLinkCard(card.get());
                    self->_linkCardHideTimer.Stop();
                }
                // The pointer rests on another link and will not tell again.
                if (self->_linkCardRefused && !self->_linkCardUnderPointer && card->CanReplace() && !card->HasKeyboard())
                {
                    self->_hoveredHyperlinkChanged(nullptr, nullptr);
                }
            }));
        }
        _linkCardHideTimer.Stop();
        _linkCardHideTimer.Interval(std::chrono::milliseconds{ std::max(150, delay) });
        _linkCardHideTimer.Start();
    }

    void TermControl::_linkCardHovered(const LinkCard* const card, const bool over)
    {
        if (!over)
        {
            if (_linkCardUnderPointer == card)
            {
                _linkCardUnderPointer = nullptr;
            }
            _scheduleLinkCardHide();
            return;
        }

        _linkCardUnderPointer = card;
        _linkCardShowTimer.Stop();
        if (card->IsPinned())
        {
            // To the link, going to a card that is not its own is the same as leaving.
            _core->ClearHoveredCell();
            _scheduleLinkCardHide();
        }
        else
        {
            _linkCardHideTimer.Stop();
        }
    }

    bool TermControl::_linkCardContainsFocus() const
    {
        return std::any_of(_linkCards.begin(), _linkCards.end(), [](const auto& card) { return card->ContainsFocus(); });
    }

    // A card took a key and saw it pressed, but it was let go elsewhere: in a menu, or in
    // another window. Nothing more will come of it, and what is typed next is the shell's.
    void TermControl::_forgetLinkCardKey()
    {
        if (_linkCardKey && GetKeyState(_linkCardKey) >= 0)
        {
            _linkCardKey = 0;
        }
    }

    // Words in a card were selected with the mouse, and now somebody types. Mostly the key has
    // taken the keyboard back by now. This is for what comes without one, or by another way,
    // like a dead key or the emoji panel.
    bool TermControl::_typingPastLinkCard(const wchar_t character)
    {
        if (!::Microsoft::Terminal::LinkCard::IsTyped(character) ||
            std::none_of(_linkCards.begin(), _linkCards.end(), [](const auto& card) { return card->TypingIsForShell(); }))
        {
            return false;
        }
        _linkCardKey = 0;
        return Focus(FocusState::Programmatic);
    }

    // The pane is out of the tree: another tab is in front, or panes are being rearranged. The
    // card at the pointer goes, unless there is something in it that would be lost. Then it is
    // there again with the pane, as a pinned one is. A page in a card is closed either way: it
    // would hold the keyboard behind a tab nobody is looking at.
    void TermControl::_linkCardsLeft()
    {
        _linkCardUnderPointer = nullptr;
        _linkCardRefused = false;
        if (const auto card = _temporaryLinkCard(); card && card->HasWork())
        {
            _linkCardShowTimer.Stop();
            _linkCardHideTimer.Stop();
            RestoredTip().Visibility(Visibility::Collapsed);
        }
        else
        {
            _hideLinkCard();
        }
        for (const auto& card : std::vector{ _linkCards })
        {
            card->PaneLeft();
        }
    }

    // Esc with the keyboard still in the terminal. It belongs to the shell, except while a
    // card is being dragged or shows a page.
    bool TermControl::_escapeLinkCard()
    {
        // A copy: closing one changes the list.
        for (const auto& card : std::vector{ _linkCards })
        {
            if (card->CancelDrag())
            {
                return true;
            }
        }
        if (const auto card = _temporaryLinkCard(); card && card->ShowsPage())
        {
            _hideLinkCard();
            return true;
        }
        return false;
    }

    // A click in the terminal, outside every card. Returns true when putting the card away
    // is all it does, as with any window that is open over another.
    bool TermControl::_clickedOutsideLinkCard()
    {
        _linkCardShowTimer.Stop();
        const auto card = _temporaryLinkCard();
        if (!card || !card->CanDismiss())
        {
            return false;
        }
        if (card->ShowsPage())
        {
            _hideLinkCard();
            return true;
        }
        // On a link, the click is about the link.
        if (!_core->HoveredCell() || _core->HoveredUriText().empty())
        {
            _hideLinkCard();
        }
        return false;
    }

    // The pane has another size, or its text has.
    void TermControl::_moveLinkCards()
    {
        _linkCardShowTimer.Stop();
        RestoredTip().Visibility(Visibility::Collapsed);
        // The link is somewhere else now.
        if (const auto card = _temporaryLinkCard(); card && card->CanHide())
        {
            _hideLinkCard();
        }
        const auto panel = SwapChainPanel();
        const ::Microsoft::Terminal::LinkCard::Extent pane{ panel.ActualWidth(), panel.ActualHeight() };
        if (pane.width <= 0 || pane.height <= 0)
        {
            return;
        }
        for (const auto& card : std::vector{ _linkCards })
        {
            try
            {
                card->PaneChanged(pane);
            }
            CATCH_LOG();
        }
    }

    void TermControl::_closeLinkCards()
    {
        _linkCardShowTimer.Stop();
        _linkCardHideTimer.Stop();
        _linkCardUnderPointer = nullptr;
        for (const auto& card : std::exchange(_linkCards, {}))
        {
            try
            {
                card->Close();
            }
            CATCH_LOG();
        }
    }

    // Method Description:
    // - Moves the keyboard into the link card that is on screen.
    // Return Value:
    // - false when there is no card, so the key can go to the terminal instead.
    bool TermControl::FocusLinkCard()
    {
        if (const auto card = _temporaryLinkCard())
        {
            return card->FocusFirst();
        }
        // The last one that was pinned is on top.
        return !_linkCards.empty() && _linkCards.back()->FocusFirst();
    }

    // The pane's "pane only" switch. Nothing is torn down: the card simply stops
    // being shown, and starts again the moment this is cleared.
    void TermControl::HyperlinkTooltipsSuppressed(bool suppressed)
    {
        _hyperlinkTooltipsSuppressed = suppressed;
        if (suppressed)
        {
            _hideLinkCard();
        }
    }

    // The line a restored pane begins with is no link: this only says when it was saved.
    void TermControl::_showRestoredTip(const ::Microsoft::Terminal::RestoredLine::Times& times, const Core::Point cell)
    {
        namespace RestoredLine = ::Microsoft::Terminal::RestoredLine;

        const auto panel = SwapChainPanel();
        const auto width = panel.ActualWidth();
        const auto height = panel.ActualHeight();
        if (width <= 0 || height <= 0)
        {
            return;
        }

        const auto now = _time64(nullptr);
        RestoredTipAge().Text(winrt::hstring{ RS_fmt(L"RestoredLineTooltip", RestoredLine::Age(times.saved, now), RestoredLine::Age(times.restored, now)) });
        RestoredTipDates().Text(winrt::hstring{ RS_fmt(L"RestoredLineDates", RestoredLine::DateAndTime(times.saved), RestoredLine::DateAndTime(times.restored)) });

        // Visible before it is measured: a collapsed element has no size.
        const auto tip = RestoredTip();
        tip.MaxWidth(_hoveredLink.settings.maxWidth > 0 ? std::min<double>(_hoveredLink.settings.maxWidth, width) : width);
        tip.Visibility(Visibility::Visible);
        tip.Measure({ gsl::narrow_cast<float>(width), gsl::narrow_cast<float>(height) });
        const auto size = tip.DesiredSize();

        // Under the line, or above it when there is no room.
        const auto offset = panel.ActualOffset();
        const auto at = _toPosInDips(cell);
        const auto line = static_cast<double>(CharacterDimensions().Height);
        const auto left = std::max(0.0, std::min(static_cast<double>(at.X) - offset.x, width - size.Width));
        auto top = static_cast<double>(at.Y) - offset.y + line;
        if (top + size.Height > height)
        {
            top = std::max(0.0, top - line - size.Height);
        }
        Controls::Canvas::SetLeft(tip, left);
        Controls::Canvas::SetTop(tip, top);
    }

#pragma endregion
}
