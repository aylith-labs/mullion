// Embedded links use the same rule resolver and provider as buffer links.
#pragma once
#include "HyperlinkRules.h"
#include "LinkCard.h"
#include "../inc/LinkCardFacts.h"
#include "../../inc/LintelPaths.h"
#include "../../inc/LintelPathPatterns.h"
#include "../../types/inc/utils.hpp"
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.System.h>
#include <memory>
#include <vector>

namespace winrt::Microsoft::Terminal::Control::implementation
{
    namespace Embedded
    {
        namespace X = winrt::Windows::UI::Xaml;
        namespace D = X::Documents;
        namespace C = X::Controls;
        inline bool IsFileText(std::wstring_view text) { return Lintel::ClassifyPath(text) != Lintel::PathKind::None || til::starts_with_insensitive_ascii(text, L"file://"); }

        struct Hover;

        // One preview per level, and every level below it closed.
        //
        // A counter alone could not enforce that. Each link-bearing element in a
        // card - the body RichTextBlock, a table cell, the footer - owns its own
        // Hover with its own Popup, so "close mine before I open" leaves a
        // sibling's popup on screen at the same depth. Two of those then made
        // the count 2 at depth 0, and the hide timer's "am I the deepest?" test
        // (activePopups <= depth + 1) refused to close either, so the pile stayed
        // up. This registry is the whole set of open popups on this thread, and
        // opening one closes every popup at its depth or deeper, wherever it
        // came from.
        inline thread_local std::vector<std::weak_ptr<Hover>> openHovers;

        // Defined after Hover, which needs to call them.
        inline void RegisterHover(const std::shared_ptr<Hover>& hover);
        inline void UnregisterHover(const Hover* hover);
        inline void CloseHoversFrom(int32_t depth, const Hover* keep);
        inline bool AnyHoverDeeperThan(int32_t depth);
        inline bool AnyInUseFrom(int32_t depth);

        // A link in the window: the part of it that is on the line under the pointer.
        struct Spot
        {
            ::Microsoft::Terminal::LinkCard::Box link{};
            // Without one the keyboard asked.
            std::optional<double> pointer;
        };

        // The card of a link that is in a card, a pane or a tab's card itself. The same card
        // as in a terminal, in a popup, so it can be larger than what it was opened from.
        struct Hover : std::enable_shared_from_this<Hover>
        {
            Control::IHyperlinkPreviewProvider provider{ nullptr };
            Control::IControlSettings settings{ nullptr };
            winrt::weak_ref<X::FrameworkElement> owner;
            // The link in the text of the owner, for the keyboard to go back to.
            winrt::weak_ref<D::Hyperlink> from;
            C::Primitives::Popup popup;
            winrt::com_ptr<LinkCard> card;
            X::DispatcherTimer showTimer, hideTimer;
            winrt::hstring current;
            Spot spot;
            uint64_t window{};
            int32_t depth{};
            bool inside{}, counted{};

            void Close()
            {
                showTimer.Stop(); hideTimer.Stop();
                // Dropping the card destroys the elements the deeper hovers are
                // attached to, so nothing else would ever close their popups.
                CloseHoversFrom(depth + 1, this);
                if (const auto old = std::exchange(card, nullptr))
                {
                    // Gives the keyboard back if it had it, so before it is taken out.
                    try { old->Close(); } CATCH_LOG();
                }
                popup.IsOpen(false);
                popup.Child(nullptr);
                if (counted) { UnregisterHover(this); counted = false; }
                current = {};
                inside = false;
            }
            ~Hover() { try { Close(); } catch (...) {} }

            void Leave()
            {
                showTimer.Stop();
                if (inside) return;
                const auto effective = ResolveHyperlinkRules(settings, std::wstring_view{ current }, IsFileText(std::wstring_view{ current }));
                hideTimer.Interval(std::chrono::milliseconds{ std::max(150, effective.hideDelay) });
                hideTimer.Start();
            }

            void Enter(const winrt::hstring& text, const Spot& at, const D::Hyperlink& link)
            {
                hideTimer.Stop();
                if (current == text && (popup.IsOpen() || showTimer.IsEnabled())) return;
                // Something half typed is worth more than a look at another link.
                if (AnyInUseFrom(depth)) return;
                Close(); current = text; spot = at; from = winrt::make_weak(link);
                const auto effective = ResolveHyperlinkRules(settings, std::wstring_view{ text }, IsFileText(std::wstring_view{ text }));
                showTimer.Interval(std::chrono::milliseconds{ std::max(1, effective.showDelay) });
                showTimer.Start();
            }

            // The keyboard is on the link. It goes into the card, and Esc brings it back.
            void EnterByKey(const winrt::hstring& text, const Spot& at, const D::Hyperlink& link)
            {
                if (AnyInUseFrom(depth)) return;
                Close(); current = text; spot = at; from = winrt::make_weak(link);
                Show();
                if (card) card->FocusFirst();
            }

            void GiveKeyboardBack()
            {
                const auto how = spot.pointer ? X::FocusState::Pointer : X::FocusState::Keyboard;
                if (const auto link = from.get(); link && !spot.pointer && link.Focus(how)) return;
                const auto root = owner.get();
                if (const auto rich = root.try_as<C::RichTextBlock>()) rich.Focus(how);
                else if (const auto control = root.try_as<C::Control>()) control.Focus(how);
            }

            LinkCardHost Host()
            {
                const auto weak = weak_from_this();
                LinkCardHost host;
                host.provider = provider;
                // Whatever has the keyboard on this thread is in the window this is in.
                host.window = window ? window : reinterpret_cast<uint64_t>(GetActiveWindow());
                host.nested = true;
                host.depth = depth + 1;
                const auto distribution = [settings = settings]() {
                    return winrt::hstring{ ::Microsoft::Console::Utils::WslDistroForCommandline(settings.Commandline(), settings.PathTranslationStyle() == Control::PathTranslationStyle::WSL) };
                };
                const auto file = [distribution](const LinkContext& link) { return LinkFile(link, distribution()); };
                host.settings = [settings = settings]() { return settings; };
                host.distribution = distribution;
                host.file = file;
                host.target = [file, provider = provider](const LinkContext& link) { return LinkTarget(link, file(link), provider); };
                host.copyLink = [file, provider = provider](const LinkContext& link) { return LinkCopyText(link, file(link), provider); };
                host.copyPath = [file](const LinkContext& link) { return LinkCopyPath(file(link)); };
                host.open = [settings = settings, provider = provider](const winrt::hstring& address) {
                    if (!address.empty()) provider.InvokeLinkAction(address, settings, L"open");
                };
                host.act = [settings = settings, provider = provider](const LinkContext& link, const winrt::hstring& action) {
                    provider.InvokeLinkAction(link.uri, settings, action);
                };
                host.copy = CopyToClipboard;
                host.close = [weak]() { if (const auto self = weak.lock()) self->Close(); };
                host.focusTerminal = [weak]() { if (const auto self = weak.lock()) self->GiveKeyboardBack(); };
                host.hover = [weak](const bool over) {
                    if (const auto self = weak.lock())
                    {
                        self->inside = over;
                        over ? self->hideTimer.Stop() : self->Leave();
                    }
                };
                host.keyTaken = [](winrt::Windows::System::VirtualKey) {};
                return host;
            }

            void Show()
            {
                showTimer.Stop();
                const auto root = owner.get();
                if (!root || !root.XamlRoot() || current.empty() || AnyInUseFrom(depth)) return;
                // Take this level for ourselves before building anything.
                CloseHoversFrom(depth, this);
                const auto size = root.XamlRoot().Size();
                LinkContext link;
                link.uri = current;
                link.settings = ResolveHyperlinkRules(settings, std::wstring_view{ current }, IsFileText(std::wstring_view{ current }));

                // As large as the window, for the card to find its place in. Only the card in
                // it is there for the pointer: nothing is drawn in the rest.
                C::Canvas canvas;
                canvas.Width(size.Width);
                canvas.Height(size.Height);
                canvas.RequestedTheme(root.ActualTheme());
                popup.XamlRoot(root.XamlRoot());
                popup.Child(canvas);
                popup.IsOpen(true);
                RegisterHover(shared_from_this()); counted = true;
                try
                {
                    // In the window first: it takes its theme from there and is measured with it.
                    const auto next = winrt::make_self<LinkCard>();
                    card = next;
                    canvas.Children().Append(*next);
                    LinkPlace place;
                    place.link = spot.link;
                    place.pane = { size.Width, size.Height };
                    place.pointer = spot.pointer;
                    next->Open(std::move(link), Host(), place);
                }
                catch (...)
                {
                    LOG_CAUGHT_EXCEPTION();
                    // No card is better than half of one.
                    Close();
                }
            }
        };

        inline void RegisterHover(const std::shared_ptr<Hover>& hover)
        {
            UnregisterHover(hover.get());
            openHovers.push_back(hover);
        }

        inline void UnregisterHover(const Hover* hover)
        {
            std::erase_if(openHovers, [hover](const std::weak_ptr<Hover>& entry) {
                const auto held = entry.lock();
                return !held || held.get() == hover;
            });
        }

        inline void CloseHoversFrom(int32_t depth, const Hover* keep)
        {
            // Snapshot first: Close() unregisters, and closing one level closes
            // the next, so the registry is rewritten underneath this loop.
            const auto snapshot = openHovers;
            for (const auto& entry : snapshot)
            {
                if (const auto held = entry.lock(); held && held.get() != keep && held->depth >= depth)
                {
                    held->Close();
                }
            }
        }

        inline bool AnyHoverDeeperThan(int32_t depth)
        {
            for (const auto& entry : openHovers)
            {
                if (const auto held = entry.lock(); held && held->depth > depth)
                {
                    return true;
                }
            }
            return false;
        }

        // Whether one at this depth or deeper would lose something if it were closed.
        inline bool AnyInUseFrom(int32_t depth)
        {
            return std::any_of(openHovers.begin(), openHovers.end(), [depth](const auto& entry) {
                const auto held = entry.lock();
                return held && held->depth >= depth && held->card && held->card->IsInUse();
            });
        }

        // The hovers whose link is in this element.
        inline std::vector<std::shared_ptr<Hover>> HoversIn(const X::DependencyObject& root)
        {
            std::vector<std::shared_ptr<Hover>> found;
            for (const auto& entry : openHovers)
            {
                const auto held = entry.lock();
                X::DependencyObject at = held ? held->owner.get() : nullptr;
                while (at && at != root) at = X::Media::VisualTreeHelper::GetParent(at);
                if (at) found.push_back(held);
            }
            return found;
        }

        inline Spot SpotOf(const C::RichTextBlock& text, const D::Hyperlink& link, const winrt::Windows::Foundation::Rect& line, std::optional<double> pointer)
        {
            // A link that goes on in the next line has an end on another one.
            const auto first = link.ContentStart().GetCharacterRect(D::LogicalDirection::Forward);
            const auto last = link.ContentEnd().GetCharacterRect(D::LogicalDirection::Backward);
            const auto same = [&](const auto& rect) { return std::abs(rect.Y - line.Y) < line.Height / 2; };
            const auto left = same(first) ? first.X : 0.0f;
            const auto right = same(last) ? last.X + last.Width : static_cast<float>(text.ActualWidth());
            const auto toWindow = text.TransformToVisual(nullptr);
            const auto start = toWindow.TransformPoint({ left, line.Y });
            const auto end = toWindow.TransformPoint({ std::max(left + 1, right), line.Y + line.Height });
            return { { start.X, start.Y, end.X, end.Y }, pointer };
        }

        inline std::shared_ptr<Hover> MakeHover(const X::FrameworkElement& root, const Control::IHyperlinkPreviewProvider& provider, const Control::IControlSettings& settings, int32_t depth, uint64_t window)
        {
            const auto state = std::make_shared<Hover>();
            state->owner = winrt::make_weak(root); state->provider = provider; state->settings = settings; state->depth = depth; state->window = window;
            const std::weak_ptr<Hover> weak = state;
            state->showTimer.Tick([weak](auto&&, auto&&) { try { if (const auto self = weak.lock()) self->Show(); } CATCH_LOG(); });
            state->hideTimer.Tick([weak](auto&&, auto&&) { if (const auto self = weak.lock(); self && !self->inside && !AnyHoverDeeperThan(self->depth) && (!self->card || self->card->CanHide())) self->Close(); });
            root.Unloaded([state](auto&&, auto&&) { state->Close(); });
            return state;
        }

        struct Match { int32_t start, end; };
        inline std::vector<Match> Matches(std::wstring_view text, const Control::IControlSettings& settings)
        {
            std::vector<Match> matches;
            const auto scan = [&](std::wstring_view pattern) {
                UErrorCode error = U_ZERO_ERROR;
                const auto re = til::ICU::CreateRegex(pattern, UREGEX_CASE_INSENSITIVE, &error);
                if (!re || U_FAILURE(error)) return;
                uregex_setText(re.get(), reinterpret_cast<const UChar*>(text.data()), static_cast<int32_t>(std::min(text.size(), size_t{ 20000 })), &error);
                while (matches.size() < 64 && uregex_findNext(re.get(), &error) && U_SUCCESS(error))
                {
                    const auto start = uregex_start(re.get(), 0, &error), end = uregex_end(re.get(), 0, &error);
                    if (end > start) matches.push_back({ start, end });
                }
            };
            scan(LR"(\b(?:https?|ftp|file)://[^\s<>"'`]+)");
            scan(Lintel::windowsPathPattern); scan(Lintel::posixPathPattern);
            if (const auto core = settings.try_as<winrt::Microsoft::Terminal::Core::ICoreSettings>())
            {
                if (const auto patterns = core.TextPatterns()) for (const auto& pattern : patterns) scan(std::wstring_view{ pattern });
            }
            std::sort(matches.begin(), matches.end(), [](const auto& a, const auto& b) { return a.start != b.start ? a.start < b.start : a.end > b.end; });
            return matches;
        }

        using Links = std::vector<std::pair<winrt::weak_ref<D::Hyperlink>, winrt::hstring>>;
        // ownPreviews: the links get previews of their own, so the tooltip with the address goes.
        inline void Linkify(const D::InlineCollection& inlines, Links& links, const Control::IHyperlinkPreviewProvider& provider, const Control::IControlSettings& settings, bool ownPreviews)
        {
            std::vector<D::Inline> output;
            for (const auto& item : inlines)
            {
                if (const auto link = item.try_as<D::Hyperlink>())
                {
                    if (link.NavigateUri())
                    {
                        const auto target = link.NavigateUri().AbsoluteUri();
                        links.emplace_back(winrt::make_weak(link), target);
                        link.NavigateUri(nullptr);
                        link.Click([provider, settings, target](auto&&, auto&&) { provider.InvokeLinkAction(target, settings, L"open"); });
                    }
                    output.push_back(item);
                }
                else if (const auto span = item.try_as<D::Span>()) { Linkify(span.Inlines(), links, provider, settings, ownPreviews); output.push_back(item); }
                else if (const auto run = item.try_as<D::Run>())
                {
                    // A link leads to what is there, not to the dots of streamer mode.
                    const std::wstring text{ winrt::Microsoft::Terminal::UI::HiddenText::Real(run) };
                    int32_t at = 0;
                    const auto makeRun = [&](int32_t start, int32_t end) {
                        D::Run part;
                        part.Text(winrt::hstring{ text.substr(start, end - start) });
                        part.TextDecorations(run.TextDecorations());
                        part.FontWeight(run.FontWeight()); part.FontStyle(run.FontStyle()); part.FontFamily(run.FontFamily()); part.FontSize(run.FontSize());
                        return part;
                    };
                    for (const auto& match : Matches(text, settings))
                    {
                        if (match.start < at) continue;
                        if (match.start > at) output.push_back(makeRun(at, match.start));
                        const winrt::hstring value{ text.substr(match.start, match.end - match.start) };
                        D::Hyperlink link;
                        link.Click([provider, settings, value](auto&&, auto&&) { provider.InvokeLinkAction(value, settings, L"open"); });
                        link.Inlines().Append(makeRun(match.start, match.end));
                        links.emplace_back(winrt::make_weak(link), value); output.push_back(link); at = match.end;
                    }
                    if (at == 0) output.push_back(item);
                    else if (at < static_cast<int32_t>(text.size())) output.push_back(makeRun(at, static_cast<int32_t>(text.size())));
                }
                else output.push_back(item);
            }
            inlines.Clear();
            for (const auto& item : output)
            {
                // Only here, while the link belongs to no text. Windows registers a link's
                // tooltip when its text comes on screen, and reads a null pointer when one is
                // taken from a link that is in a text but was never on screen.
                if (ownPreviews)
                {
                    if (const auto link = item.try_as<D::Hyperlink>())
                    {
                        C::ToolTipService::SetToolTip(link, nullptr);
                    }
                }
                inlines.Append(item);
            }
        }
    }

    Windows::UI::Xaml::Controls::RichTextBlock HyperlinkPreviewHelpers::CreateTextView(const hstring& text, const Control::IHyperlinkPreviewProvider& provider, const Control::IControlSettings& settings, bool compact, int32_t depth, uint64_t window)
    {
        Embedded::C::RichTextBlock view;
        Embedded::D::Paragraph paragraph;
        Embedded::D::Run run; run.Text(text);
        paragraph.Inlines().Append(run); view.Blocks().Append(paragraph);
        view.TextWrapping(Embedded::X::TextWrapping::Wrap);
        view.IsTextSelectionEnabled(true);
        AttachLinkTooltips(view, provider, settings, compact, depth, window);
        return view;
    }

    Windows::UI::Xaml::Controls::RichTextBlock HyperlinkPreviewHelpers::CreateSlackView(const hstring& text, const Control::IHyperlinkPreviewProvider& provider, const Control::IControlSettings& settings, bool compact, int32_t depth, uint64_t window)
    {
        Embedded::C::RichTextBlock view;
        Embedded::D::Paragraph paragraph;
        for (const auto& span : ::Microsoft::Terminal::LinkCards::SlackSpans(text))
        {
            Embedded::D::Run run;
            run.Text(hstring{ span.text });
            if (span.bold)
            {
                run.FontWeight(Windows::UI::Text::FontWeights::Bold());
            }
            if (span.italic)
            {
                run.FontStyle(Windows::UI::Text::FontStyle::Italic);
            }
            if (span.strike)
            {
                run.TextDecorations(Windows::UI::Text::TextDecorations::Strikethrough);
            }
            if (span.code)
            {
                run.FontFamily(Embedded::X::Media::FontFamily{ L"Cascadia Mono, Consolas" });
            }
            paragraph.Inlines().Append(run);
        }
        view.Blocks().Append(paragraph);
        view.TextWrapping(Embedded::X::TextWrapping::Wrap);
        view.IsTextSelectionEnabled(true);
        AttachLinkTooltips(view, provider, settings, compact, depth, window);
        return view;
    }

    bool HyperlinkPreviewHelpers::HasNestedPreview() { return Embedded::AnyHoverDeeperThan(-1); }

    bool HyperlinkPreviewHelpers::HasPreviewFrom(const Windows::UI::Xaml::DependencyObject& root) { return !Embedded::HoversIn(root).empty(); }

    void HyperlinkPreviewHelpers::ClosePreviewsFrom(const Windows::UI::Xaml::DependencyObject& root, const bool alsoInUse)
    {
        for (const auto& hover : Embedded::HoversIn(root))
        {
            if (alsoInUse || !Embedded::AnyInUseFrom(hover->depth) || (hover->card && hover->card->ShowsPage()))
            {
                hover->Close();
            }
        }
    }

    void HyperlinkPreviewHelpers::AttachLinkTooltips(const Windows::UI::Xaml::FrameworkElement& root, const Control::IHyperlinkPreviewProvider& provider, const Control::IControlSettings& settings, bool compact, int32_t depth, uint64_t window)
    {
        if (!root || !provider || !settings) return;
        if (const auto marker = root.Tag().try_as<hstring>(); marker && *marker == L"lintel-embedded-links") return;
        root.Tag(box_value(L"lintel-embedded-links"));
        const auto hoverEnabled = depth < 4 && (!compact || settings.HyperlinkTooltipNested());
        using namespace Embedded;
        if (const auto rich = root.try_as<C::RichTextBlock>())
        {
            Links links;
            for (const auto& block : rich.Blocks()) if (const auto paragraph = block.try_as<D::Paragraph>()) Linkify(paragraph.Inlines(), links, provider, settings, hoverEnabled);
            winrt::Microsoft::Terminal::UI::HiddenText::Apply(rich);
            if (hoverEnabled)
            {
            const auto state = MakeHover(root, provider, settings, depth, window);
            const auto weak = winrt::make_weak(rich);
            rich.PointerMoved([state, weak, links](auto&&, const X::Input::PointerRoutedEventArgs& args) {
                try
                {
                    const auto text = weak.get(); if (!text) return;
                    const auto point = args.GetCurrentPoint(text).Position();
                    const auto position = text.GetPositionFromPoint(point); if (!position) { state->Leave(); return; }
                    for (const auto& [ref, target] : links) if (const auto link = ref.get())
                    {
                        if (position.Offset() >= link.ContentStart().Offset() && position.Offset() < link.ContentEnd().Offset())
                        {
                            const auto line = position.GetCharacterRect(D::LogicalDirection::Forward);
                            state->Enter(target, SpotOf(text, link, line, text.TransformToVisual(nullptr).TransformPoint(point).X), link); return;
                        }
                    }
                    state->Leave();
                } CATCH_LOG();
            });
            rich.PointerExited([state](auto&&, auto&&) { state->Leave(); });
            // Enter follows the link the keyboard is on. Space shows what is behind it.
            rich.PreviewKeyDown([state, weak, links](auto&&, const X::Input::KeyRoutedEventArgs& args) {
                try
                {
                    const auto text = weak.get();
                    if (!text || args.Key() != winrt::Windows::System::VirtualKey::Space || !text.XamlRoot()) return;
                    const auto focused = X::Input::FocusManager::GetFocusedElement(text.XamlRoot()).try_as<D::Hyperlink>();
                    if (!focused) return;
                    for (const auto& [ref, target] : links) if (const auto link = ref.get(); link && link == focused)
                    {
                        args.Handled(true);
                        state->EnterByKey(target, SpotOf(text, link, link.ContentStart().GetCharacterRect(D::LogicalDirection::Forward), std::nullopt), link);
                        return;
                    }
                } CATCH_LOG();
            });
            }
        }
        else if (const auto link = root.try_as<C::HyperlinkButton>(); link && link.NavigateUri())
        {
            const auto target = link.NavigateUri().AbsoluteUri();
            link.NavigateUri(nullptr);
            link.Click([provider, settings, target](auto&&, auto&&) { provider.InvokeLinkAction(target, settings, L"open"); });
            if (hoverEnabled)
            {
                C::ToolTipService::SetToolTip(link, nullptr);
                const auto state = MakeHover(root, provider, settings, depth, window);
                const auto weak = winrt::make_weak(root);
                link.PointerEntered([state, weak, target](auto&&, auto&&) {
                    try
                    {
                        if (const auto element = weak.get())
                        {
                            const auto toWindow = element.TransformToVisual(nullptr);
                            const auto start = toWindow.TransformPoint({ 0, 0 });
                            const auto end = toWindow.TransformPoint({ static_cast<float>(element.ActualWidth()), static_cast<float>(element.ActualHeight()) });
                            state->Enter(target, { { start.X, start.Y, end.X, end.Y }, start.X }, nullptr);
                        }
                    } CATCH_LOG();
                });
                link.PointerExited([state](auto&&, auto&&) { state->Leave(); });
            }
        }
        root.Loaded([weak = winrt::make_weak(root), provider, settings, compact, depth, window](auto&&, auto&&) {
            try
            {
                if (const auto element = weak.get()) for (int32_t i = 0, count = X::Media::VisualTreeHelper::GetChildrenCount(element); i < count; ++i)
                    if (const auto child = X::Media::VisualTreeHelper::GetChild(element, i).try_as<X::FrameworkElement>()) HyperlinkPreviewHelpers::AttachLinkTooltips(child, provider, settings, compact, depth, window);
            } CATCH_LOG();
        });
        // Includes RichTextBlocks embedded in table cells, callouts and code surfaces.
        for (int32_t i = 0, count = X::Media::VisualTreeHelper::GetChildrenCount(root); i < count; ++i)
        {
            if (const auto child = X::Media::VisualTreeHelper::GetChild(root, i).try_as<X::FrameworkElement>()) AttachLinkTooltips(child, provider, settings, compact, depth, window);
        }
    }
}
