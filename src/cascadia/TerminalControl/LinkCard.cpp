// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The link card: opening, what it asks for, where it goes and how large it is, dragging,
// and the keyboard. See LinkCard.h for the other parts.

#include "pch.h"
#include "LinkCard.h"
#include "LinkCard.g.cpp"
#include "HyperlinkPreview.h"
#include "../inc/LintelFileTypes.g.h"
#include "../inc/ViewerInput.h"
#include "../../inc/LintelPaths.h"
#include "../../types/inc/utils.hpp"
#include <LibraryResources.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.UI.Xaml.Automation.h>

using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::System;
using namespace ::Microsoft::Terminal::LinkCard;
namespace WF = winrt::Windows::Foundation;
namespace WUXI = winrt::Windows::UI::Xaml::Input;
namespace Previews = winrt::Microsoft::Terminal::Control;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    // Under this a full card saves on the air around its text.
    static constexpr double LowHeight = 296;
    // Less room than this beside the link, and the full card may cover it.
    static constexpr double CrampedHeight = 240;
    static constexpr auto TurnTime = std::chrono::milliseconds{ 200 };
    static constexpr auto FadeTime = std::chrono::milliseconds{ 160 };

    static bool _isDown(const int key)
    {
        return GetKeyState(key) < 0;
    }

    static bool _isWithin(DependencyObject element, const DependencyObject& ancestor)
    {
        while (element)
        {
            if (element == ancestor)
            {
                return true;
            }
            element = Media::VisualTreeHelper::GetParent(element);
        }
        return false;
    }

    static WF::Point _positionInWindow(const WUXI::PointerRoutedEventArgs& e)
    {
        return e.GetCurrentPoint(nullptr).Position();
    }

    // No cursor of our own is set in a window without a CoreWindow.
    static void _setCursor(const Windows::UI::Core::CoreCursorType type)
    {
        if (const auto window = Windows::UI::Core::CoreWindow::GetForCurrentThread())
        {
            window.PointerCursor(Windows::UI::Core::CoreCursor{ type, 0 });
        }
    }

    static bool _isPlainText(const WF::IInspectable& element)
    {
        return element.try_as<Controls::RichTextBlock>() || element.try_as<Controls::TextBlock>();
    }

    LinkCard::LinkCard()
    {
        InitializeComponent();
        _name(*this, RS_(L"LinkCard_Name"));
    }

    void LinkCard::Open(LinkContext link, LinkCardHost host, const LinkPlace& place)
    {
        _link = std::move(link);
        _host = std::move(host);
        _at = place;

        _hookEvents();
        _request();

        _open = _startsOpen();
        _opened = true;
        _draw();
    }

#pragma region On a settings page

    void LinkCard::ShowSample(const Previews::HyperlinkPreview& preview, const bool fullCard)
    {
        _beginSample(preview);
        _editor.reset();
        _open = fullCard && !_isLink();
        _draw();
    }

    void LinkCard::EditSample(const Previews::HyperlinkPreview& preview, const winrt::hstring& kindLabel, const WF::Collections::IVector<WF::Collections::IVector<winrt::hstring>>& rows)
    {
        RowEditor::Rows next;
        if (rows)
        {
            for (const auto& row : rows)
            {
                auto& keys = next.emplace_back();
                for (const auto& key : row)
                {
                    keys.emplace_back(key);
                }
            }
        }
        const auto filled = RowEditor::Filled(next);
        const auto& old = _link.preview;
        // A page that loads its settings anew comes by with the rows it was just told of.
        // The selection and a row that is still empty are not in those, and stay.
        const auto same = _sample && _editor && old && old.LinkService() == preview.LinkService() && old.LinkKind() == preview.LinkKind() && RowEditor::Filled(_editor->rows) == filled;
        _beginSample(preview);
        _sample->kindLabel = kindLabel;
        _open = false;
        if (!same)
        {
            _fieldDrag.reset();
            RestHost().ReleasePointerCaptures();
            _editor = RowEditor{ std::move(next) };
            if (filled.empty())
            {
                // Nothing to fill in until somebody asks for a row.
                _editor->rows.clear();
            }
            _sample->told = filled;
        }
        _draw();
    }

    WF::Collections::IVector<WF::Collections::IVector<winrt::hstring>> LinkCard::SampleRows() const
    {
        return _rowList(_editor ? RowEditor::Filled(_editor->rows) : RowEditor::Rows{});
    }

    // No pane and no provider: every call a card makes to its host ends here.
    void LinkCard::_beginSample(const Previews::HyperlinkPreview& preview)
    {
        _link = {};
        _link.preview = preview;
        _link.settings.showOpen = true;
        _link.settings.showCopyLink = true;
        _link.settings.showInPane = true;
        _mode = Mode::Ready;
        _tabViews.clear();
        if (_sample)
        {
            return;
        }

        _sample.emplace();
        const auto nothing = [](const LinkContext&) { return winrt::hstring{}; };
        _host.settings = []() { return Previews::IControlSettings{ nullptr }; };
        _host.distribution = []() { return winrt::hstring{}; };
        _host.file = nothing;
        _host.target = nothing;
        _host.copyLink = nothing;
        _host.copyPath = nothing;
        _host.open = [](const winrt::hstring&) {};
        _host.act = [](const LinkContext&, const winrt::hstring&) {};
        _host.copy = [](const winrt::hstring&) { return false; };
        _host.editRule = [](const LinkContext&) {};
        _host.close = []() {};
        _host.focusTerminal = []() {};
        _host.hover = [](bool) {};
        _host.keyTaken = [](VirtualKey) {};
        _hookEvents();

        const auto weakThis = get_weak();
        // The page is filled before it is on screen, and there is no theme until then.
        Loaded(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_draw();
            }
        }));
        RegisterPropertyChangedCallback(FrameworkElement::WidthProperty(), Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                // Fields go to the next line where the card ends.
                self->_editor ? self->_draw() : self->_layout();
            }
        }));
        _opened = true;
    }

    double LinkCard::_sampleWidth() const
    {
        const auto width = Width();
        return width > 0 ? width : DefaultSize(_shape(), _isLine(), 0, 0).width;
    }

    // Its owner says how wide it is, and how tall if it is not as tall as what is in it.
    void LinkCard::_layoutSample()
    {
        _width = _sampleWidth();
        if (_isLine())
        {
            _layoutLine(_width);
            _fitRows(_width);
            return;
        }
        _layoutFull(_width);
        if (_full.body)
        {
            const auto low = Height() < LowHeight;
            _full.body.Padding(ThicknessHelper::FromLengths(14, low ? 7 : 12, 14, low ? 7 : 14));
        }
    }

#pragma endregion

    void LinkCard::Close()
    {
        if (_closed)
        {
            return;
        }
        // They give the keyboard back to this card, which knows where it goes from here.
        HyperlinkPreviewHelpers::ClosePreviewsFrom(*this, true);
        const auto focus = ContainsFocus();
        if (_pointerOver || _drag)
        {
            // Nothing says the pointer left what is no longer there.
            _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
        }
        _closed = true;
        ++_generation;
        _cancel();
        if (_nudge)
        {
            _nudge.Stop();
            _nudge = nullptr;
        }
        const auto following = _inPane && std::exchange(_inPane->following, false);
        _badgeTimer.Stop();
        _copiedTimer.Stop();
        if (_storyboard)
        {
            _storyboard.Stop();
            _storyboard = nullptr;
        }
        if (const auto flyout = _flyout.get())
        {
            flyout.Hide();
        }
        if (_pageHost)
        {
            _pageHost.Close();
            _pageHost = nullptr;
        }
        if (focus && _host.focusTerminal)
        {
            _host.focusTerminal();
        }
        if (following)
        {
            // Or no terminal would open a card again, with nothing on screen to say why.
            FollowingChanged.raise(*this, nullptr);
        }
    }

    void LinkCard::FollowStreamerMode()
    {
        if (_closed || !_opened)
        {
            return;
        }
        if (const auto flyout = _flyout.get())
        {
            // Not worth the trouble: it comes back with the next click.
            flyout.Hide();
        }
        UI::HiddenText::Apply(*this);
        // Those of the other tabs are kept for when they are opened again.
        for (const auto& [key, view] : _tabViews)
        {
            UI::HiddenText::Apply(view);
        }
        // A dot is not as wide as a letter.
        _layout();
    }

    void LinkCard::PaneChanged(const Extent& pane)
    {
        if (_closed)
        {
            return;
        }
        _at.pane = pane;
        _endAnimation();
        const auto side = _side;
        _decideSide();
        if (side != _side || _editor)
        {
            _draw();
        }
        else
        {
            _layout();
        }
    }

#pragma region What it shows

    static bool _fullBySetting(const Previews::IControlSettings& settings)
    {
        return settings && settings.HyperlinkOpenAs() == Previews::HyperlinkOpenAs::FullCard;
    }

    // The way the last card of this kind was left. Before anybody folded or unfolded one,
    // files and pictures are the full card, since those are looked at, and the rest says what
    // it is in one line, unless the setting asks for more.
    bool LinkCard::_startsOpen() const
    {
        if (_isLink())
        {
            return false;
        }
        const auto full = _fullBySetting(_host.settings());
        if (_host.provider)
        {
            try
            {
                if (const auto left = _host.provider.GetCardOpen(static_cast<Previews::HyperlinkCardKind>(_shape()), full))
                {
                    return left.Value();
                }
            }
            CATCH_LOG();
        }
        return _isFile() || full;
    }

    void LinkCard::_rememberOpen()
    {
        if (_host.provider && !_isLink())
        {
            try
            {
                _host.provider.SaveCardOpen(static_cast<Previews::HyperlinkCardKind>(_shape()), _open, _fullBySetting(_host.settings()));
            }
            CATCH_LOG();
        }
    }

    Shape LinkCard::_shape() const
    {
        return _link.preview ? static_cast<Shape>(_link.preview.CardKind()) : Shape::Link;
    }

    bool LinkCard::_isSlack() const
    {
        return _link.preview && _link.preview.IntegrationId() == L"slack";
    }

    bool LinkCard::_isFile() const
    {
        const auto shape = _shape();
        return shape == Shape::File || shape == Shape::Image;
    }

    // A file on another machine that nothing here opens, whoever asks. The card does not
    // offer what ends in a refusal. A machine this pane is connected to is another matter:
    // its files are read over that connection.
    bool LinkCard::_refused() const
    {
        if (_leadsAway)
        {
            return true;
        }
        const std::wstring path{ _host.file(_link) };
        if (path.empty())
        {
            return til::starts_with_insensitive_ascii(std::wstring_view{ _address() }, L"file:");
        }
        const auto kind = Lintel::ClassifyPath(path);
        return !::Microsoft::Console::Utils::SplitRemoteFileUri(path) &&
               (kind == Lintel::PathKind::Windows || kind == Lintel::PathKind::Unc) &&
               ::Microsoft::Console::Utils::IsRemoteUncPath(path);
    }

    // A file that can be shown in a pane of its own.
    bool LinkCard::_hasViewer() const
    {
        if (!_isPath() || _mode != Mode::Ready || _refused())
        {
            return false;
        }
        const auto path = _host.file(_link);
        return ::Microsoft::Terminal::ViewerInput::KindOf(path) != ::Microsoft::Terminal::ViewerInput::Kind::None &&
               !::Microsoft::Console::Utils::SplitRemoteFileUri(path);
    }

    void LinkCard::_cancel()
    {
        if (_operation)
        {
            _operation.Cancel();
            _operation = nullptr;
        }
    }

    // What the first line and the full card say went wrong.
    winrt::hstring LinkCard::_problem() const
    {
        const auto& preview = _link.preview;
        if (_isFile() && !_leadsAway && _refused())
        {
            return RS_(L"LinkCard_OnAnotherMachine");
        }
        const auto service = _service();
        if (service.empty())
        {
            return preview.Error();
        }
        const std::wstring_view name{ service };
        switch (preview.ErrorKind())
        {
        case Previews::HyperlinkErrorKind::SignedOut:
            return winrt::hstring{ RS_fmt(L"LinkCard_NeedsNewToken", name) };
        case Previews::HyperlinkErrorKind::TimedOut:
            return winrt::hstring{ RS_fmt(L"LinkCard_NoAnswerFrom", name) };
        case Previews::HyperlinkErrorKind::NoAccess:
            return winrt::hstring{ RS_fmt(L"LinkCard_NoAccessTo", name) };
        case Previews::HyperlinkErrorKind::RateLimited:
            return winrt::hstring{ RS_fmt(L"LinkCard_LimitReached", name) };
        case Previews::HyperlinkErrorKind::ServerError:
            return winrt::hstring{ RS_fmt(L"LinkCard_ServiceProblem", name) };
        default:
            break;
        }
        // Without a number it is a sentence that says more than these.
        if (preview.ErrorStatus() == 0)
        {
            return preview.Error();
        }
        return winrt::hstring{ preview.ErrorKind() == Previews::HyperlinkErrorKind::NotFound ? RS_fmt(L"LinkCard_NotFoundOn", name) : RS_fmt(L"LinkCard_NoDetailsFrom", name) };
    }

    // Why a web page did not answer: a few words, and all of it.
    std::pair<winrt::hstring, winrt::hstring> LinkCard::_webProblem() const
    {
        const auto page = _link.preview.WebPage();
        const std::wstring host{ page.Host() };
        switch (page.Failure())
        {
        case Previews::HyperlinkWebFailure::TimedOut:
            return { RS_(L"LinkCard_NoAnswer"), RS_(L"LinkCard_NoAnswerLong") };
        case Previews::HyperlinkWebFailure::NoSuchSite:
            return { RS_(L"LinkCard_NoSuchSite"), winrt::hstring{ RS_fmt(L"LinkCard_NoSuchSiteLong", host) } };
        case Previews::HyperlinkWebFailure::Refused:
            return { RS_(L"LinkCard_Refused"), winrt::hstring{ RS_fmt(L"LinkCard_RefusedLong", host) } };
        case Previews::HyperlinkWebFailure::Certificate:
            return { RS_(L"LinkCard_NotSecure"), winrt::hstring{ RS_fmt(L"LinkCard_NotSecureLong", host) } };
        default:
            return { RS_(L"LinkCard_NoAnswerShort"), winrt::hstring{ RS_fmt(L"LinkCard_NoAnswerShortLong", host) } };
        }
    }

    // A file is known by its name before anything has read it.
    Previews::HyperlinkPreview LinkCard::_fileShell(const winrt::hstring& path) const
    {
        const auto remote = ::Microsoft::Console::Utils::SplitRemoteFileUri(path);
        const std::wstring whole{ remote ? remote->second : std::wstring{ path } };
        auto end = whole.find_last_not_of(L"/\\");
        end = end == std::wstring::npos ? whole.size() : end + 1;
        const auto slash = whole.find_last_of(L"/\\", end ? end - 1 : 0);
        const auto start = slash == std::wstring::npos ? 0 : slash + 1;
        const auto name = start < end ? whole.substr(start, end - start) : whole;
        const auto& type = Lintel::FindFileType(whole);

        const auto file = winrt::make<implementation::HyperlinkPreviewFile>();
        file.Name(winrt::hstring{ name });
        file.Folder(winrt::hstring{ slash == std::wstring::npos ? std::wstring{} : whole.substr(0, slash) });
        file.Path(winrt::hstring{ whole });
        // Only a folder's name can end in a slash. Any other is known once it was read.
        const auto isFolder = end < whole.size();
        file.TypeId(isFolder ? winrt::hstring{ L"folder" } : winrt::hstring{ type.id });
        file.TypeName(isFolder ? winrt::hstring{ L"Folder" } : winrt::hstring{ type.name });
        file.Runs(Previews::HyperlinkPreviewHelpers::FileRuns(winrt::hstring{ whole }));

        const auto preview = winrt::make<implementation::HyperlinkPreview>();
        preview.CardKind(!isFolder && (type.id == L"image" || type.id == L"video") ? Previews::HyperlinkCardKind::Image : Previews::HyperlinkCardKind::File);
        preview.Title(file.Name());
        preview.SourceText(_link.uri);
        preview.FilePath(path);
        preview.File(file);
        return preview;
    }

    // Decides what this link is and asks for whatever is not known yet. What is known at
    // once is in _link.preview when this returns.
    void LinkCard::_request()
    {
        _link.preview = nullptr;
        const auto& settings = _link.settings;

        // Letters of another alphabet can look just like Latin ones. A browser goes by the
        // encoded form, so that is what has to be readable: next to the one that was
        // printed whenever the two differ.
        if (!settings.isTextMatch && _host.file(_link).empty())
        {
            try
            {
                // AbsoluteCanonicalUri is the only getter that returns the encoded form.
                const WF::Uri uri{ _link.uri };
                const auto unicode = uri.AbsoluteUri();
                const auto encoded = uri.AbsoluteCanonicalUri();
                if (encoded != unicode)
                {
                    _warning = winrt::hstring{ fmt::format(FMT_COMPILE(L"{}\n({})"), encoded, unicode) };
                }
            }
            catch (...)
            {
                _warning = RS_(L"InvalidUri");
            }
        }

        if (_host.provider && settings.showPreview && settings.integration != L"none")
        {
            try
            {
                if (const auto path = _host.file(_link); !path.empty() && settings.integration.empty())
                {
                    _link.preview = _fileShell(path);
                    _fetchPreview(false);
                    return;
                }
                if (_host.provider.CanPreview(_link.uri, settings.integration))
                {
                    const auto shell = _host.provider.GetPreviewShell(_link.uri, settings.integration);
                    if (shell && (!shell.Title().empty() || !shell.Error().empty()))
                    {
                        _arrived(shell);
                        return;
                    }
                    _link.preview = shell ? shell : winrt::make<implementation::HyperlinkPreview>();
                    _fetchPreview(false);
                    return;
                }
            }
            CATCH_LOG();
        }
        _useWebPreview(false);
    }

    // An address no integration claims.
    void LinkCard::_useWebPreview(const bool arrived)
    {
        _mode = Mode::Ready;
        _link.preview = nullptr;
        if (_host.provider && _link.settings.showPreview && _link.settings.integration != L"none")
        {
            try
            {
                const auto target = _host.target(_link);
                if (til::starts_with_insensitive_ascii(std::wstring_view{ target }, L"http"))
                {
                    _link.preview = _host.provider.GetWebPreview(target);
                }
            }
            CATCH_LOG();
        }
        _wantPicture();
        if (const auto page = _link.preview ? _link.preview.WebPage() : nullptr)
        {
            if (page.State() == Previews::HyperlinkWebState::Loading)
            {
                _fetchWebPage(Previews::HyperlinkWebAllow::BySetting);
            }
            else if (page.ImagesPending())
            {
                _fetchWebImages();
            }
        }
        if (arrived)
        {
            _tabViews.clear();
            _open = _open && _unfolds();
            _draw();
        }
    }

    // A result for this link. Null when whoever claimed the link has nothing to say.
    void LinkCard::_arrived(const Previews::HyperlinkPreview& preview)
    {
        if (!preview)
        {
            if (!_isFile())
            {
                _useWebPreview(_opened);
                return;
            }
            _link.preview.Error(RS_(L"LinkCard_CannotRead"));
            _link.preview.ErrorKind(Previews::HyperlinkErrorKind::Other);
        }
        else
        {
            preview.SourceText(_link.uri);
            if (preview.CardKind() == Previews::HyperlinkCardKind::File || preview.CardKind() == Previews::HyperlinkCardKind::Image)
            {
                if (!preview.File() && _link.preview)
                {
                    preview.File(_link.preview.File());
                }
            }
            _link.preview = preview;
        }

        const auto kind = _link.preview.ErrorKind();
        _mode = _link.preview.Error().empty()                                                                              ? Mode::Ready :
                kind == Previews::HyperlinkErrorKind::SignedOut || kind == Previews::HyperlinkErrorKind::NotConfigured || kind == Previews::HyperlinkErrorKind::NoAccess ? Mode::SignedOut :
                                                                                                                             Mode::Failed;
        _tabViews.clear();
        _tabsAsked.clear();
        _tabsFailed.clear();
        _wantPicture();
        if (_opened)
        {
            _open = _open && _unfolds();
            _drawArrived();
        }
    }

    safe_void_coroutine LinkCard::_fetchPreview(const bool refresh)
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _host.provider };
        const auto dispatcher{ Dispatcher() };
        const auto text{ _link.uri };
        const auto integration{ _link.settings.integration };
        const auto path{ integration.empty() ? _host.file(_link) : winrt::hstring{} };

        _cancel();
        const auto generation = ++_generation;
        const auto again = _mode == Mode::Ready;
        if (!again)
        {
            _mode = Mode::Loading;
            if (_opened)
            {
                _draw();
            }
        }

        Previews::HyperlinkPreview preview{ nullptr };
        try
        {
            const auto operation = path.empty() && refresh                             ? provider.RefreshAsync(text, integration) :
                                   path.empty()                                        ? provider.GetFirstPreviewAsync(text, integration) :
                                   ::Microsoft::Console::Utils::SplitRemoteFileUri(path) ? provider.GetRemoteFilePreviewAsync(path, _host.distribution()) :
                                                                                         provider.GetFilePreviewAsync(path);
            _operation = operation;
            preview = co_await operation;
        }
        CATCH_LOG();

        auto leadsAway = false;
        if (preview && !preview.Error().empty() && Lintel::ClassifyPath(std::wstring_view{ path }) == Lintel::PathKind::Windows)
        {
            // This reads the links on the path.
            co_await winrt::resume_background();
            leadsAway = ::Microsoft::Console::Utils::LeadsToRemotePath(path);
        }

        co_await winrt::resume_foreground(dispatcher);
        if (const auto self = weakThis.get(); self && !self->_closed && self->_generation == generation)
        {
            self->_operation = nullptr;
            self->_leadsAway = leadsAway;
            if (self->_inPane)
            {
                self->_inPane->refreshing = false;
            }
            if (again && (!preview || !preview.Error().empty()))
            {
                // A second look that did not work out takes nothing away. Answers that came
                // for a tab in the meantime were dropped, so those are asked for again.
                self->_link.preview.IsPartial(false);
                self->_tabsAsked.clear();
                self->_tabsFailed.clear();
                self->_tabViews.clear();
                self->_draw();
                co_return;
            }
            self->_arrived(preview);
            if (preview && preview.IsPartial())
            {
                self->_fetchRest();
            }
        }
    }

    // The title is there. What takes longer comes later: checks, reviews, comments.
    safe_void_coroutine LinkCard::_fetchRest()
    {
        const auto weakThis{ get_weak() };
        const auto dispatcher{ Dispatcher() };
        const auto generation = _generation;

        Previews::HyperlinkPreview preview{ nullptr };
        try
        {
            const auto operation = _host.provider.GetPreviewAsync(_link.uri, _link.settings.integration);
            _operation = operation;
            preview = co_await operation;
        }
        CATCH_LOG();

        co_await winrt::resume_foreground(dispatcher);
        if (const auto self = weakThis.get(); self && !self->_closed && self->_generation == generation)
        {
            self->_operation = nullptr;
            self->_restArrived(preview);
        }
    }

    void LinkCard::_restArrived(const Previews::HyperlinkPreview& preview)
    {
        const auto first = _link.preview;
        if (!preview || !preview.Error().empty())
        {
            // What is there stays. A tab that is still empty is asked for on its own.
            first.IsPartial(false);
        }
        else
        {
            preview.SourceText(_link.uri);
            _link.preview = preview;
        }

        // A text that did not change is kept: somebody may be reading it.
        const auto find = [](const Previews::HyperlinkPreview& from, const std::wstring_view key) -> Previews::HyperlinkPreviewTab {
            if (const auto tabs = from.Tabs())
            {
                for (const auto& tab : tabs)
                {
                    if (tab && std::wstring_view{ tab.Key() } == key)
                    {
                        return tab;
                    }
                }
            }
            return nullptr;
        };
        std::erase_if(_tabViews, [&](const auto& entry) {
            const auto before = find(first, entry.first);
            const auto now = find(_link.preview, entry.first);
            return !before || !now || before.Pending() || now.Pending() ||
                   before.Kind() != Previews::HyperlinkPreviewTabKind::Body || now.Kind() != before.Kind() ||
                   now.Body() != before.Body() || now.Format() != before.Format() || _shape() == Shape::Message;
        });
        _tabsAsked.clear();
        _tabsFailed.clear();
        if (!HasWork())
        {
            // Otherwise it is drawn when they are done with what they are typing.
            _drawArrived();
        }
    }

    // Cancelled when the card goes away. The provider waits a moment before it sends
    // anything, so a pointer that only passes over a link asks nobody.
    safe_void_coroutine LinkCard::_fetchWebPage(const Previews::HyperlinkWebAllow allow)
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _host.provider };
        const auto dispatcher{ Dispatcher() };
        const auto address{ _host.target(_link) };

        // What somebody said yes to is what they were looking at.
        const auto shown{ allow == Previews::HyperlinkWebAllow::BySetting ? nullptr : _link.preview.WebPage() };

        // Yes was said in a menu, which can be beside the card. The answer is worth waiting for
        // with the pointer still there.
        if (allow != Previews::HyperlinkWebAllow::BySetting && !_pinned && !_inPane && !_pointerOver)
        {
            _stay = Stay::UntilBack;
        }

        _cancel();
        const auto generation = ++_generation;
        if (const auto page = _link.preview.WebPage(); page && page.State() != Previews::HyperlinkWebState::Loading)
        {
            page.State(Previews::HyperlinkWebState::Loading);
            if (_opened)
            {
                _draw();
            }
        }

        Previews::HyperlinkPreview preview{ nullptr };
        try
        {
            const auto operation = provider.GetWebPreviewAsync(address, allow, shown);
            _operation = operation;
            preview = co_await operation;
        }
        CATCH_LOG();

        co_await winrt::resume_foreground(dispatcher);
        const auto self = weakThis.get();
        if (!self || self->_closed || self->_generation != generation)
        {
            co_return;
        }
        self->_operation = nullptr;
        const auto page = preview ? preview.WebPage() : nullptr;
        if (page && page.State() != Previews::HyperlinkWebState::Loading)
        {
            self->_link.preview = preview;
        }
        else if (const auto old = self->_link.preview ? self->_link.preview.WebPage() : nullptr)
        {
            old.State(Previews::HyperlinkWebState::NoAnswer);
            old.Failure(Previews::HyperlinkWebFailure::Other);
        }
        self->_tabViews.clear();
        self->_pageFailed = false;
        self->_wantPicture();
        // A page that says no more than its title has little to unfold for by itself.
        const auto bare = page && page.State() == Previews::HyperlinkWebState::TitleOnly && !self->_startsWithPage();
        // Somebody who just said yes to it wants to see it, however the last one was left.
        const auto asked = allow != Previews::HyperlinkWebAllow::BySetting && (self->_isFile() || self->_startsWithPage());
        if (!self->_isLink() && (asked || (!bare && self->_startsOpen())))
        {
            self->_open = true;
        }
        self->_drawArrived();
        if (const auto other = self->_ledTo(); !other.empty())
        {
            self->_say(winrt::hstring{ RS_fmt(L"LinkCard_LeadsToTip", std::wstring_view{ other }) });
        }
        if (page && page.ImagesPending())
        {
            self->_fetchWebImages();
        }
    }

    safe_void_coroutine LinkCard::_fetchWebImages()
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _host.provider };
        const auto dispatcher{ Dispatcher() };
        const auto address{ _host.target(_link) };
        const auto generation = _generation;

        Previews::HyperlinkPreview preview{ nullptr };
        try
        {
            const auto operation = provider.GetWebImagesAsync(address);
            _operation = operation;
            preview = co_await operation;
        }
        CATCH_LOG();

        co_await winrt::resume_foreground(dispatcher);
        if (const auto self = weakThis.get(); self && !self->_closed && self->_generation == generation)
        {
            self->_operation = nullptr;
            if (preview && preview.WebPage() && preview.CardKind() == self->_link.preview.CardKind())
            {
                self->_link.preview = preview;
                self->_tabViews.clear();
                self->_drawArrived();
            }
        }
    }

    // One picture for the first line and for the body.
    void LinkCard::_wantPicture()
    {
        const auto& preview = _link.preview;
        if (_mode == Mode::Ready && preview && preview.FileKind() == L"image" && !_picture && !_inPane)
        {
            _fetchPicture(preview.FilePath(), preview.WebPage() ? preview.WebPage().Picture() : nullptr);
        }
    }

    // From disk, or what a web address answered with.
    safe_void_coroutine LinkCard::_fetchPicture(winrt::hstring path, Windows::Storage::Streams::IBuffer bytes)
    {
        const auto weakThis{ get_weak() };
        const auto dispatcher{ Dispatcher() };
        const auto generation = _generation;

        Media::Imaging::BitmapImage bitmap{ nullptr };
        try
        {
            co_await winrt::resume_background();
            Windows::Storage::Streams::IRandomAccessStream stream{ nullptr };
            if (bytes)
            {
                stream = Windows::Storage::Streams::InMemoryRandomAccessStream{};
                co_await stream.WriteAsync(bytes);
                stream.Seek(0);
            }
            else
            {
                const auto file = co_await Windows::Storage::StorageFile::GetFileFromPathAsync(path);
                stream = co_await file.OpenReadAsync();
            }
            // The limits of the preview pane.
            if (stream.Size() <= 50 * 1024 * 1024)
            {
                const auto decoder = co_await Windows::Graphics::Imaging::BitmapDecoder::CreateAsync(stream);
                if (static_cast<uint64_t>(decoder.PixelWidth()) * decoder.PixelHeight() <= 16000000)
                {
                    const auto width = decoder.PixelWidth();
                    co_await winrt::resume_foreground(dispatcher);
                    Media::Imaging::BitmapImage image;
                    image.DecodePixelWidth(gsl::narrow_cast<int32_t>(std::min(width, 1280u)));
                    stream.Seek(0);
                    co_await image.SetSourceAsync(stream);
                    bitmap = image;
                }
            }
        }
        catch (...)
        {
            // Damaged, or gone since. The card says so.
        }

        co_await winrt::resume_foreground(dispatcher);
        if (const auto self = weakThis.get(); self && !self->_closed && self->_generation == generation)
        {
            self->_picture = bitmap;
            self->_pictureFailed = !bitmap;
            self->_drawArrived();
        }
    }

    // A few pixels of the icon of a web page, only to see how bright it is.
    safe_void_coroutine LinkCard::_readIcon(Windows::Storage::Streams::IBuffer bytes)
    {
        namespace Imaging = winrt::Windows::Graphics::Imaging;
        const auto weakThis{ get_weak() };
        const auto dispatcher{ Dispatcher() };

        std::vector<uint8_t> pixels;
        try
        {
            co_await winrt::resume_background();
            const Windows::Storage::Streams::InMemoryRandomAccessStream stream;
            co_await stream.WriteAsync(bytes);
            stream.Seek(0);
            const auto decoder = co_await Imaging::BitmapDecoder::CreateAsync(stream);
            Imaging::BitmapTransform shrink;
            shrink.ScaledWidth(16);
            shrink.ScaledHeight(16);
            const auto data = co_await decoder.GetPixelDataAsync(Imaging::BitmapPixelFormat::Bgra8, Imaging::BitmapAlphaMode::Straight, shrink, Imaging::ExifOrientationMode::IgnoreExifOrientation, Imaging::ColorManagementMode::DoNotColorManage);
            const auto part = data.DetachPixelData();
            pixels.assign(part.begin(), part.end());
        }
        catch (...)
        {
            // Then XAML cannot draw it either.
        }

        co_await winrt::resume_foreground(dispatcher);
        if (const auto self = weakThis.get(); self && !self->_closed && self->_iconBytes == bytes)
        {
            self->_iconPixels = std::move(pixels);
            self->_tileIcon();
        }
    }

#pragma endregion

#pragma region Drawing and size

    bool LinkCard::_isDark() const
    {
        return ActualTheme() == ElementTheme::Dark;
    }

    // The same two switches as everything else in the terminal that moves.
    bool LinkCard::_motion()
    {
        return Windows::UI::ViewManagement::UISettings{}.AnimationsEnabled() && Media::Animation::Timeline::AllowDependentAnimations();
    }

    LinkCard::Extent LinkCard::_savedSize(const Shape shape, const bool line) const
    {
        const auto settings = _host.settings();
        const auto size = DefaultSize(shape, line, _link.settings.maxWidth, settings ? settings.HyperlinkTooltipMaxHeight() : 0, _startsWithPage() || _tabKey == L"page");
        if (_host.provider)
        {
            try
            {
                if (const auto saved = _host.provider.GetCardSize(static_cast<Previews::HyperlinkCardKind>(shape), line))
                {
                    return { saved.Value().Width, line ? size.height : saved.Value().Height };
                }
            }
            CATCH_LOG();
        }
        return size;
    }

    // Still waiting for its text, or showing a page that fills whatever it is given.
    bool LinkCard::_keepsHeight() const
    {
        return _open && ((_mode == Mode::Loading && !_isFile()) || (_mode == Mode::Ready && _tabKey == L"page"));
    }

    // How tall the card can get once it is unfolded, which decides the side of the link
    // it opens at.
    double LinkCard::_fullHeight() const
    {
        using State = Previews::HyperlinkWebState;
        if (!_isLink())
        {
            return _savedSize(_shape(), false).height;
        }
        if (_link.preview && (_link.preview.FileKind() == L"image" || _link.preview.FileKind() == L"pdf"))
        {
            // Not known before it is read, and it fills what it gets.
            return _savedSize(_shape(), false).height;
        }
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        const auto mayUnfold = page && (page.State() == State::NotAsked || page.State() == State::Loading || page.State() == State::OnYourNetwork);
        return mayUnfold ? _savedSize(Shape::Page, false).height : 80;
    }

    void LinkCard::_decideSide()
    {
        if (!_sample && !_inPane && !_moved && !_live && (!_anchored || _anchored->pane != _at.pane))
        {
            _side = ChooseSide(_at.link, _at.pane.height, _fullHeight());
        }
    }

    // What came in by itself. An open menu hangs on a button that drawing replaces, and it
    // would close under the pointer, so it is waited for.
    void LinkCard::_drawArrived()
    {
        if (_menus > 0)
        {
            _drawAfterMenu = true;
            return;
        }
        _draw();
    }

    void LinkCard::_menuClosed()
    {
        _menus = std::max(0, _menus - 1);
        if (_menus > 0 || !_drawAfterMenu)
        {
            return;
        }
        // Not at once: the menu still has to give the keyboard back to its button.
        _later([](LinkCard& self) {
            // With something half typed it is drawn when they are done, as ever.
            if (self._drawAfterMenu && self._menus == 0 && !self.HasWork())
            {
                self._draw();
            }
        });
    }

    // Everything on screen again, from what is known now. The keyboard stays on the
    // control it was on.
    void LinkCard::_draw()
    {
        if (_closed || !_opened)
        {
            return;
        }
        _tellTitle();
        if ((_sample || _inPane) && !IsLoaded())
        {
            return;
        }
        _drawAfterMenu = false;
        _endAnimation();
        // The colours in what is kept were looked up once, and nothing tells a card in a tab
        // that is not shown that the theme changed.
        if (const auto band = _brush(Tone::Band).try_as<Media::SolidColorBrush>(); band && _drawnOn != band.Color())
        {
            _drawnOn = band.Color();
            _tabViews.clear();
            _pageShown = false;
        }
        // Not only what the last one had: a spinner may stand in for an icon for a while.
        ++_drawings;
        std::erase_if(_images, [this](const auto& image) { return image.second.drawing + 8 < _drawings; });

        std::wstring focused;
        auto state = FocusState::Unfocused;
        if (const auto control = _focusedPart().try_as<Controls::Control>())
        {
            focused = winrt::unbox_value_or<winrt::hstring>(control.Tag(), L"line");
            state = control.FocusState();
        }

        const auto text = _holdText();
        // How far down somebody has read.
        const auto reading = [this]() {
            const auto found = _parts.find(L"text");
            return found == _parts.end() ? nullptr : found->second.get().try_as<Controls::ScrollViewer>();
        };
        const auto scrolled = _open && _full.area && reading() ? reading().VerticalOffset() : 0.0;
        const auto scrolledTab = _tabKey;

        _decideSide();
        const auto below = _side == Side::Below;
        Controls::Grid::SetRow(LineHost(), below ? 0 : 1);
        Controls::Grid::SetRow(RestHost(), below ? 1 : 0);
        FirstRow().Height({ 1, below ? GridUnitType::Auto : GridUnitType::Star });
        SecondRow().Height({ 1, below ? GridUnitType::Star : GridUnitType::Auto });

        _parts.clear();
        if (_open)
        {
            _emptyArea();
        }
        else if (_full.area)
        {
            _folding = _full;
        }
        _full = {};
        _rows.clear();
        _rowsHost = nullptr;
        _editorView = {};
        // What cannot be clicked is no stop for Tab either.
        const auto skipParts = [&]() {
            for (const auto& [key, weak] : _parts)
            {
                if (const auto control = weak.get())
                {
                    control.IsTabStop(false);
                }
            }
        };
        _buildLine();
        if (_editor)
        {
            skipParts();
        }
        LineHost().IsHitTestVisible(!_editor && !_sample);
        RestHost().IsHitTestVisible(_editor || !_sample);

        if (_inPane && _editor)
        {
            _hidePage();
            const auto editor = _buildEditor();
            editor.Width(Length(_editorWidth()));
            editor.HorizontalAlignment(HorizontalAlignment::Left);
            editor.VerticalAlignment(VerticalAlignment::Top);
            RestHost().Child(editor);
        }
        else if (_open)
        {
            RestHost().Child(_buildFull());
        }
        else
        {
            _hidePage();
            const auto rows = _editor ? _buildEditor() : _buildRows();
            const auto warning = !_warning.empty() && !_isLink() && !_editor ? _buildWarning() : nullptr;
            if (rows && warning)
            {
                // The rows scroll in what the warning leaves.
                Controls::Grid both;
                for (const auto unit : { GridUnitType::Auto, GridUnitType::Star })
                {
                    Controls::RowDefinition row;
                    row.Height({ 1, unit });
                    both.RowDefinitions().Append(row);
                }
                both.Children().Append(warning);
                Controls::Grid::SetRow(rows, 1);
                both.Children().Append(rows);
                RestHost().Child(both);
            }
            else
            {
                RestHost().Child(rows ? rows : warning);
            }
        }
        _layout();
        if (_sample && !_editor)
        {
            skipParts();
        }

        if (!focused.empty() && state != FocusState::Unfocused)
        {
            const auto found = _parts.find(focused);
            const auto control = found == _parts.end() ? nullptr : found->second.get();
            if (control && _inPane)
            {
                // Nothing measured the new one yet, and it takes no keyboard before that.
                UpdateLayout();
            }
            // Until the first key after a start, XAML counts any focus as brought by the mouse if
            // that was used last, and it refuses to give that kind to a button that a click
            // leaves alone. Programmatic is not refused.
            const auto back = control && (control.Focus(state) || (state == FocusState::Pointer && control.Focus(FocusState::Programmatic)));
            if (!back)
            {
                _focusLine(state);
            }
        }
        _returnToText(text);
        if (const auto scroll = scrolled > 0 && _open && _tabKey == scrolledTab ? reading() : nullptr)
        {
            // It cannot go anywhere before it knows how tall its text is.
            UpdateLayout();
            scroll.ChangeView(nullptr, scrolled, nullptr, true);
        }
        _waitForPointer();
    }

    // The text that has the keyboard is about to be taken out for a moment, or for good. XAML
    // would give the keyboard to the next best thing, and that may be a button.
    LinkCard::HeldText LinkCard::_holdText()
    {
        const auto focused = _focusedPart();
        if (!focused || !_isPlainText(focused))
        {
            return {};
        }
        HeldText held{ focused };
        if (const auto rich = focused.try_as<Controls::RichTextBlock>())
        {
            held.start = rich.SelectionStart();
            held.end = rich.SelectionEnd();
        }
        else if (const auto plain = focused.try_as<Controls::TextBlock>())
        {
            held.start = plain.SelectionStart();
            held.end = plain.SelectionEnd();
        }
        _focusLine(_byMouse ? FocusState::Pointer : FocusState::Keyboard);
        return held;
    }

    // Back to it if it is still in the card, with the words that were selected.
    void LinkCard::_returnToText(const HeldText& held)
    {
        if (!held.text || !_isWithin(held.text, *this))
        {
            return;
        }
        const auto state = _byMouse ? FocusState::Pointer : FocusState::Keyboard;
        const auto selected = held.start && held.end;
        if (const auto rich = held.text.try_as<Controls::RichTextBlock>())
        {
            rich.Focus(state);
            if (selected)
            {
                rich.Select(held.start, held.end);
            }
        }
        else if (const auto plain = held.text.try_as<Controls::TextBlock>())
        {
            plain.Focus(state);
            if (selected)
            {
                plain.Select(held.start, held.end);
            }
        }
    }

    void LinkCard::_layout()
    {
        if (_closed || !_line.root)
        {
            return;
        }
        if (_sample)
        {
            _layoutSample();
            return;
        }
        if (_inPane)
        {
            _layoutInPane();
            return;
        }
        const auto shape = _shape();
        const auto link = _isLink();
        const auto line = _isLine();
        const auto& pane = _at.pane;
        const auto most = pane.width - 2 * PanePadding;
        if (most <= 0 || pane.height <= 2 * PanePadding)
        {
            return;
        }

        const auto wanted = _live ? *_live : _savedSize(shape, line);
        auto width = WidthFor(wanted.width, line, pane.width);
        if (_editor)
        {
            width = _editorWidth();
        }
        const auto anew = !_moved && !_live && (!_anchored || _anchored->pane != pane);
        if (!anew && _turned && line && !_moved && !_live)
        {
            // The left edge stays where the full card had it.
            width = std::max(std::min(240.0, most), std::min(width, pane.width - PanePadding - _anchored->anchor.left));
        }

        // One line is as wide as its words, and no wider.
        const auto natural = _layoutLine(width);
        _naturalWidth = std::numeric_limits<double>::infinity();
        if (line)
        {
            _fitRows(width);
            if (!_live && !_editor)
            {
                const auto needed = std::max(natural, _rowsWidth());
                if (needed < width - 1)
                {
                    width = needed;
                    _naturalWidth = width;
                }
            }
        }
        else
        {
            _layoutFull(width);
        }

        _room = _moved ? pane.height - 2 * PanePadding : RoomFor(_side, _at.link, pane.height);
        if (const auto rest = line ? RestHost().Child().try_as<FrameworkElement>() : nullptr)
        {
            rest.MaxHeight(std::max(72.0, _room - LineHeight - 2));
        }

        // How tall it is with all of its text.
        if (_full.picture)
        {
            _full.picture.Height(Length(std::round(width * 0.625)));
        }
        if (_full.body)
        {
            _full.body.Padding(ThicknessHelper::FromLengths(14, 12, 14, 14));
        }
        Width(Length(width));
        Plate().Measure({ gsl::narrow_cast<float>(Length(width)), std::numeric_limits<float>::infinity() });
        auto tall = std::ceil(static_cast<double>(Plate().DesiredSize().Height));
        if (_full.body && tall < LowHeight)
        {
            // It gets less air around the text; see _afterLayout.
            tall -= 12;
        }
        if (_full.picture)
        {
            _full.picture.Height(std::numeric_limits<double>::quiet_NaN());
        }
        Plate().InvalidateMeasure();
        Frame().InvalidateMeasure();

        if (!line && !_moved && _room < std::min(CrampedHeight, tall))
        {
            // A pane of a few rows. Better over the link than without the text and buttons.
            _room = pane.height - 2 * PanePadding;
        }

        _least = { std::min(line ? MinLineWidth : MinCardWidth, most), _keepsHeight() ? MinCardHeight : std::min(MinCardHeight, tall) };
        const auto height = line  ? tall :
                            _live ? Limit(_live->height, std::min(_least.height, _room), _room) :
                                    HeightFor(wanted.height, tall, _room, _keepsHeight());

        double top;
        if (_moved)
        {
            top = Limit(_side == Side::Above ? _moved->edge - height : _moved->edge, PanePadding, pane.height - PanePadding - height);
            _left = _moved->left;
        }
        else
        {
            top = Limit(TopFor(_side, _at.link, height), PanePadding, pane.height - PanePadding - height);
            if (anew)
            {
                const auto widest = line && !link ? std::max(width, std::min(_savedSize(shape, false).width, most)) : width;
                auto anchor = Place(_at.link, _at.pointer, pane, widest, _fullHeight());
                anchor.side = _side;
                _anchored = Anchored{ anchor, pane };
            }
            if (!_live)
            {
                auto& start = _anchored->anchor.left;
                if (line && (anew || !_turned))
                {
                    // Once it was unfolded, its left edge is where the pointer is.
                    start = LineLeft(_at.link, _at.pointer, start, width);
                }
                _left = start;
            }
        }
        _left = Limit(_left, PanePadding, pane.width - PanePadding - width);
        _place(_left, top, width, height);
        _afterLayout();
    }

    void LinkCard::_place(const double left, const double top, const double width, const double height)
    {
        _left = left;
        _top = top;
        _width = Length(width);
        _height = Length(height);
        Width(_width);
        Height(_height);
        Controls::Canvas::SetLeft(*this, left);
        Controls::Canvas::SetTop(*this, top);
    }

    void LinkCard::_afterLayout()
    {
        if (_full.body)
        {
            // Not much of it to be seen: less air around the text.
            const auto low = _height < LowHeight;
            _full.body.Padding(ThicknessHelper::FromLengths(14, low ? 7 : 12, 14, low ? 7 : 14));
        }
        if (_open)
        {
            _arrangeWebPage();
            if (_tabKey == L"page" && !_pageShown && !_pageFailed && _mode == Mode::Ready)
            {
                _showPage();
            }
        }
        if (_inPane)
        {
            return;
        }
        _buildGrips();
        _placeGrips();
    }

    std::array<std::optional<double>, 4> LinkCard::_spots()
    {
        std::array<std::optional<double>, 4> spots;
        const std::array<FrameworkElement, 4> elements{ _line.state, _line.title, _line.time, _line.size };
        for (size_t i = 0; i < elements.size(); ++i)
        {
            if (elements[i] && elements[i].Visibility() == Visibility::Visible)
            {
                try
                {
                    spots[i] = elements[i].TransformToVisual(*this).TransformPoint({ 0, 0 }).X;
                }
                CATCH_LOG();
            }
        }
        return spots;
    }

    // One line to the full card and back. The line itself is in both, at the same place.
    void LinkCard::_toggle(const bool byPointer)
    {
        if (_closed || _inPane || _isLink() || _editor)
        {
            return;
        }
        _endAnimation();
        const auto motion = _motion();
        const Extent from{ _width, _height };
        const auto fromLeft = _left;
        const auto fromTop = _top;
        const auto spots = motion ? _spots() : std::array<std::optional<double>, 4>{};
        const auto leaving = _open ? RestHost().Child() : nullptr;

        _open = !_open;
        _rememberOpen();
        _turned = true;
        _live.reset();
        if (_moved)
        {
            _moved->left = _left;
        }
        else if (_anchored)
        {
            _anchored->anchor.left = _left;
        }
        _draw();
        if (!byPointer && !_pointerOver && _stay == Stay::No)
        {
            // The keyboard did it: the pointer has no say until it comes by.
            _stay = Stay::UntilBack;
        }
        if (motion)
        {
            _animateFrom(from, fromLeft, fromTop, spots, leaving);
        }
    }

    void LinkCard::_animateFrom(const Extent& from, const double fromLeft, const double fromTop, const std::array<std::optional<double>, 4>& spots, const UIElement& leaving)
    {
        using namespace Media::Animation;
        UpdateLayout();

        Storyboard board;
        const auto add = [&](const DependencyObject& target, const wchar_t* property, const double start, const double end, const std::chrono::milliseconds time) {
            DoubleAnimationUsingKeyFrames animation;
            animation.EnableDependentAnimation(true);
            animation.FillBehavior(FillBehavior::Stop);
            DiscreteDoubleKeyFrame first;
            first.KeyTime(KeyTimeHelper::FromTimeSpan(WF::TimeSpan{ 0 }));
            first.Value(start);
            animation.KeyFrames().Append(first);
            KeySpline spline;
            spline.ControlPoint1({ 0.2f, 0 });
            spline.ControlPoint2({ 0, 1 });
            SplineDoubleKeyFrame last;
            last.KeyTime(KeyTimeHelper::FromTimeSpan(time));
            last.KeySpline(spline);
            last.Value(end);
            animation.KeyFrames().Append(last);
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, property);
            board.Children().Append(animation);
        };

        add(*this, L"Width", from.width, _width, TurnTime);
        add(*this, L"Height", from.height, _height, TurnTime);
        if (std::abs(fromLeft - _left) > 1)
        {
            add(*this, L"(Canvas.Left)", fromLeft, _left, TurnTime);
        }
        if (_side == Side::Above)
        {
            add(*this, L"(Canvas.Top)", fromTop, _top, TurnTime);
        }

        // The state goes from one end of the line to the other, and the title follows it.
        const auto now = _spots();
        const std::array<FrameworkElement, 4> elements{ _line.state, _line.title, _line.time, _line.size };
        for (size_t i = 0; i < elements.size(); ++i)
        {
            if (!now[i])
            {
                continue;
            }
            if (!spots[i])
            {
                add(elements[i], L"Opacity", 0, 1, FadeTime);
                continue;
            }
            // What is at the right end travels with the edge as well.
            const auto atRight = _open && (i == 0 || i == 3);
            const auto distance = *spots[i] - *now[i] - (atRight ? from.width - _width : 0.0);
            if (std::abs(distance) > 1)
            {
                Media::TranslateTransform shift;
                elements[i].RenderTransform(shift);
                add(shift, L"X", distance, 0, TurnTime);
            }
        }

        // Folding uncovers the rows from under the text instead of blanking it first.
        if (leaving && !_open)
        {
            const auto rest = RestHost().Child();
            RestHost().Child(nullptr);
            Controls::Grid both;
            if (rest)
            {
                both.Children().Append(rest);
            }
            Controls::Border cover;
            cover.Background(_brush(Tone::Surface));
            cover.IsHitTestVisible(false);
            cover.Child(leaving);
            both.Children().Append(cover);
            RestHost().Child(both);
        }

        board.Completed(Guarded([weakThis = get_weak()](const WF::IInspectable& sender, auto&&) {
            if (const auto self = weakThis.get(); self && self->_storyboard == sender.try_as<Media::Animation::Storyboard>())
            {
                self->_endAnimation();
            }
        }));
        _storyboard = board;
        board.Begin();
    }

    void LinkCard::_endAnimation()
    {
        if (!_storyboard)
        {
            return;
        }
        const auto board = std::exchange(_storyboard, nullptr);
        board.Stop();
        if (const auto both = _open ? nullptr : RestHost().Child().try_as<Controls::Grid>(); both && both.Children().Size() > 0)
        {
            // Take the old body off again, and the grid that held the two.
            const auto rest = both.Children().Size() > 1 ? both.Children().GetAt(0) : nullptr;
            both.Children().Clear();
            RestHost().Child(rest);
        }
    }

#pragma endregion

#pragma region Resizing and moving

    static double _gripSize(const Grip& grip)
    {
        return grip.x != 0 && grip.y != 0 ? (grip.main ? 20 : 18) : 8;
    }

    void LinkCard::_buildGrips()
    {
        const auto line = _isLine();
        const auto growsLeft = !line && _anchored && _anchored->anchor.growsLeft;
        const auto key = fmt::format(FMT_COMPILE(L"{}{}{}{}{}{}"), line, _side == Side::Below, growsLeft, _moved.has_value(), _editor.has_value(), _isDark());
        if (key == _gripKeyBuilt)
        {
            return;
        }
        if (_drag && !_drag->move)
        {
            // The one being held must stay where the pointer has it.
            return;
        }
        _gripKeyBuilt = key;
        _gripViews.clear();
        const auto host = Grips().Children();
        host.Clear();
        _badge = nullptr;
        if (_editor)
        {
            return;
        }

        for (const auto& grip : GripsFor(line, _side, growsLeft, _moved.has_value()))
        {
            const auto corner = grip.x != 0 && grip.y != 0;
            Controls::Grid area;
            area.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });

            FrameworkElement mark{ nullptr };
            if (corner && grip.main)
            {
                // Two strokes across the corner, turned to the corner they are in.
                static constexpr std::wstring_view markup{
                    LR"(<Path xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" Width="10" Height="10" Data="M 9 1 L 1 9 M 9 6 L 6 9" StrokeEndLineCap="Round" StrokeStartLineCap="Round" StrokeThickness="1.4" />)"
                };
                const auto path = Markup::XamlReader::Load(winrt::hstring{ markup }).as<Shapes::Path>();
                path.Stroke(_brush(Tone::Quiet));
                path.HorizontalAlignment(HorizontalAlignment::Center);
                path.VerticalAlignment(VerticalAlignment::Center);
                path.RenderTransformOrigin({ 0.5f, 0.5f });
                Media::ScaleTransform flip;
                flip.ScaleX(grip.x);
                flip.ScaleY(grip.y);
                path.RenderTransform(flip);
                mark = path;
            }
            else if (!corner)
            {
                Controls::Border bar;
                bar.CornerRadius(CornerRadiusHelper::FromUniformRadius(1));
                if (grip.main)
                {
                    bar.Width(3);
                    bar.Height(16);
                    bar.CornerRadius(CornerRadiusHelper::FromUniformRadius(1.5));
                    bar.Background(_brush(Tone::Quiet));
                    bar.Opacity(0.75);
                }
                else
                {
                    bar.Background(_brush(Tone::Accent));
                    bar.Opacity(0);
                    if (grip.x != 0)
                    {
                        bar.Width(2);
                    }
                    else
                    {
                        bar.Height(2);
                    }
                }
                bar.HorizontalAlignment(grip.x != 0 ? HorizontalAlignment::Center : HorizontalAlignment::Stretch);
                bar.VerticalAlignment(grip.x == 0 || grip.main ? VerticalAlignment::Center : VerticalAlignment::Stretch);
                mark = bar;
            }
            if (mark)
            {
                mark.IsHitTestVisible(false);
                area.Children().Append(mark);
            }

            FrameworkElement element = area;
            if (grip.main)
            {
                // The one the keyboard reaches.
                Controls::ContentControl holder;
                holder.Content(area);
                holder.HorizontalContentAlignment(HorizontalAlignment::Stretch);
                holder.VerticalContentAlignment(VerticalAlignment::Stretch);
                holder.IsTabStop(true);
                holder.UseSystemFocusVisuals(true);
                holder.FocusVisualPrimaryBrush(_brush(Tone::Text));
                holder.FocusVisualSecondaryThickness({});
                holder.FocusVisualMargin({});
                _name(holder, RS_(L"LinkCard_Size"));
                Automation::AutomationProperties::SetLocalizedControlType(holder, RS_(L"LinkCard_SizeControl"));
                _remember(holder, L"size");
                element = holder;
            }
            _tip(element, RS_(L"LinkCard_SizeTip"));

            const auto light = [this, corner](const FrameworkElement& target, const bool on) {
                if (const auto path = target.try_as<Shapes::Path>())
                {
                    path.Stroke(_brush(on ? Tone::Accent : Tone::Quiet));
                }
                else if (const auto bar = target.try_as<Controls::Border>(); bar && !corner)
                {
                    const auto main = bar.Width() == 3;
                    bar.Background(_brush(on || !main ? Tone::Accent : Tone::Quiet));
                    bar.Opacity(on ? 1 : main ? 0.75 :
                                                0);
                }
            };
            const auto cursor = !corner              ? (grip.x != 0 ? Windows::UI::Core::CoreCursorType::SizeWestEast : Windows::UI::Core::CoreCursorType::SizeNorthSouth) :
                                grip.x * grip.y > 0 ? Windows::UI::Core::CoreCursorType::SizeNorthwestSoutheast :
                                                      Windows::UI::Core::CoreCursorType::SizeNortheastSouthwest;
            const auto weakThis = get_weak();
            element.PointerEntered(Guarded([weakThis, light, mark, cursor](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    _setCursor(cursor);
                    if (mark)
                    {
                        light(mark, true);
                    }
                }
            }));
            element.PointerExited(Guarded([weakThis, light, mark](auto&&, auto&&) {
                if (const auto self = weakThis.get(); self && !self->_closed && !self->_drag)
                {
                    _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
                    if (mark)
                    {
                        light(mark, false);
                    }
                }
            }));
            element.PointerPressed(Guarded([weakThis, grip](const WF::IInspectable& sender, const PointerArgs& e) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    self->_gripPressed(grip, sender.as<FrameworkElement>(), e);
                }
            }));
            element.PointerMoved(Guarded([weakThis](auto&&, const PointerArgs& e) {
                if (const auto self = weakThis.get(); self && !self->_closed && self->_drag && !self->_drag->move)
                {
                    if (e.Pointer().IsInContact())
                    {
                        self->_dragMoved(e);
                    }
                    else
                    {
                        // Let go where nobody was told.
                        self->_dragEnded(e, true);
                    }
                }
            }));
            const auto release = [weakThis, light, mark](const PointerArgs& e, const bool lost) {
                if (const auto self = weakThis.get(); self && !self->_closed)
                {
                    self->_dragEnded(e, lost);
                    if (mark)
                    {
                        light(mark, false);
                    }
                }
            };
            element.PointerReleased(Guarded([release](auto&&, const PointerArgs& e) { release(e, false); }));
            element.PointerCaptureLost(Guarded([release](auto&&, const PointerArgs& e) { release(e, true); }));

            host.Append(element);
            _gripViews.push_back({ grip, element });
        }
    }

    void LinkCard::_placeGrips()
    {
        for (const auto& [grip, element] : _gripViews)
        {
            const auto size = _gripSize(grip);
            double left;
            double top;
            double width = size;
            double height = size;
            if (grip.x != 0 && grip.y != 0)
            {
                const auto out = grip.main ? 0.0 : 4.0;
                left = grip.x < 0 ? -out : _width - size + out;
                top = grip.y < 0 ? -out : _height - size + out;
            }
            else if (grip.x != 0)
            {
                // The bar at the end of a one-line card sits inside it, by its buttons.
                width = grip.main ? 10 : 8;
                left = grip.x < 0 ? -4 : grip.main ? _width - 9 :
                                                     _width - 4;
                top = grip.main ? 4 : 10;
                height = grip.main ? 32 : Length(_height - 20);
            }
            else
            {
                left = 10;
                width = Length(_width - 20);
                top = grip.y < 0 ? -4 : _height - 4;
            }
            if (grip.main && grip.y == 0 && _side == Side::Above)
            {
                top = _height - 36;
            }
            Controls::Canvas::SetLeft(element, left);
            Controls::Canvas::SetTop(element, top);
            element.Width(width);
            element.Height(height);
            if (grip.main)
            {
                Automation::AutomationProperties::SetHelpText(element, winrt::hstring{ SizeText({ _width, _height }, _isLine()) });
            }
        }
    }

    // The size in numbers, next to the corner that is being dragged.
    void LinkCard::_showBadge(const bool show, const std::chrono::milliseconds hideAfter)
    {
        _badgeTimer.Stop();
        const auto host = Grips().Children();
        if (!show)
        {
            uint32_t index = 0;
            if (_badge && host.IndexOf(_badge, index))
            {
                host.RemoveAt(index);
            }
            _badge = nullptr;
            return;
        }
        if (!_badge)
        {
            _badge = Controls::Border{};
            _badge.Background(_brush(Tone::BadgeBack));
            _badge.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            _badge.Padding(ThicknessHelper::FromLengths(10, 4, 10, 4));
            _badge.IsHitTestVisible(false);
            _badge.Child(_text({}, Tone::BadgeText, 12, true));
            host.Append(_badge);
        }
        const auto line = _isLine();
        _badge.Child().as<Controls::TextBlock>().Text(winrt::hstring{ SizeText({ _width, _height }, line) });
        _badge.Measure({ std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity() });
        const auto growsLeft = !line && _anchored && _anchored->anchor.growsLeft;
        const auto x = growsLeft ? 12.0 : _width - _badge.DesiredSize().Width - 12;
        const auto bottom = _top + _height;
        const auto y = _side == Side::Above ? (_top < 34 ? 44.0 : -32.0) :
                       bottom + 34 > _at.pane.height ? (line ? -32.0 : _height - 76) :
                                                       _height + 8;
        Controls::Canvas::SetLeft(_badge, std::max(4 - _left, x));
        Controls::Canvas::SetTop(_badge, y);

        if (hideAfter.count() > 0)
        {
            _badgeTimer.Interval(hideAfter);
            _badgeTimer.Start();
        }
    }

    void LinkCard::_gripPressed(const Grip& grip, const FrameworkElement& element, const PointerArgs& e)
    {
        e.Handled(true);
        if (!e.GetCurrentPoint(element).Properties().IsLeftButtonPressed())
        {
            return;
        }
        _endAnimation();

        // The second press of a double-click. Its own clock, because a press that is
        // handled is no longer a gesture to XAML.
        const auto now = GetTickCount64();
        if (now - std::exchange(_lastGripPress, now) <= GetDoubleClickTime())
        {
            _lastGripPress = 0;
            _resetSize();
            return;
        }

        Drag drag;
        drag.grip = grip;
        drag.element = element;
        drag.from = _positionInWindow(e);
        drag.start = { _left, _top, _left + _width, _top + _height };
        drag.naturalWidth = _naturalWidth;
        drag.wasMoved = _moved;
        drag.wasLive = _live;
        _drag = drag;
        element.CapturePointer(e.Pointer());
    }

    void LinkCard::_dragMoved(const PointerArgs& e)
    {
        const auto at = _positionInWindow(e);
        const auto dx = static_cast<double>(at.X) - _drag->from.X;
        const auto dy = static_cast<double>(at.Y) - _drag->from.Y;
        if (!_drag->moved && std::abs(dx) + std::abs(dy) < (_drag->move ? MoveThreshold : ResizeThreshold))
        {
            return;
        }
        e.Handled(true);
        if (_drag->move)
        {
            if (!_drag->moved)
            {
                // Taken from the title too: that is most of the line. The press it took
                // is then no longer a click.
                LineHost().CapturePointer(e.Pointer());
                _setCursor(Windows::UI::Core::CoreCursorType::SizeAll);
            }
            _drag->moved = true;
            _moveTo(_drag->start.left + dx, _drag->start.top + dy);
            return;
        }
        _drag->moved = true;
        _resizeTo(Resize(_drag->grip, _drag->start, dx, dy, _least, _at.pane, _room, _moved.has_value()));
    }

    void LinkCard::_dragEnded(const PointerArgs& e, const bool lost)
    {
        if (!_drag)
        {
            if (!lost)
            {
                _swallowRelease = false;
            }
            return;
        }
        const auto drag = *std::exchange(_drag, std::nullopt);
        if (drag.element)
        {
            drag.element.ReleasePointerCapture(e.Pointer());
        }
        _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
        _showBadge(false);
        if (!drag.moved)
        {
            return;
        }
        _trackPointer(e);
        if (drag.move)
        {
            _say(RS_(L"LinkCard_Moved"));
        }
        else
        {
            _naturalWidth = drag.naturalWidth;
            _saveSize();
        }
        _buildGrips();
        _placeGrips();
        _waitForPointer();
    }

    // Esc in the middle of a drag. False when nothing has moved yet: a press is no drag, and
    // the key belongs to whoever has the keyboard.
    bool LinkCard::CancelDrag()
    {
        if (_fieldDrag && _fieldDrag->on)
        {
            _fieldDropped(true);
            return true;
        }
        if (!_drag)
        {
            return false;
        }
        if (!_drag->moved)
        {
            const auto element = _drag->element;
            _drag.reset();
            if (element)
            {
                element.ReleasePointerCaptures();
            }
            return false;
        }
        _putBack();
        return true;
    }

    void LinkCard::_putBack()
    {
        const auto drag = *std::exchange(_drag, std::nullopt);
        _swallowRelease = true;
        _linePress.reset();
        LineHost().ReleasePointerCaptures();
        if (drag.element)
        {
            drag.element.ReleasePointerCaptures();
        }
        _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
        _moved = drag.wasMoved;
        _live = drag.wasLive;
        _left = drag.start.left;
        _showBadge(false);
        _layout();
        _say(drag.move ? RS_(L"LinkCard_PutBack") : RS_(L"LinkCard_SizePutBack"));
    }

    void LinkCard::_resizeTo(const Resized& to)
    {
        _live = to.size;
        _left = to.left;
        if (_moved)
        {
            _moved->left = to.left;
            _moved->edge = _side == Side::Above ? to.top + to.size.height : to.top;
        }
        _layout();
        _showBadge(true);
    }

    void LinkCard::_saveSize()
    {
        const auto line = _isLine();
        const auto shape = _shape();
        const auto width = line ? LineWidthToSave(_savedSize(shape, true).width, _width, _naturalWidth) : _width;
        if (_host.provider)
        {
            try
            {
                _host.provider.SaveCardSize(static_cast<Previews::HyperlinkCardKind>(shape), line, { gsl::narrow_cast<float>(std::round(width)), gsl::narrow_cast<float>(line ? 0 : std::round(_height)) });
            }
            CATCH_LOG();
        }
        _stay = Stay::UntilLeftAndBack;
    }

    void LinkCard::_resetSize()
    {
        if (_host.provider)
        {
            try
            {
                _host.provider.ResetCardSize(static_cast<Previews::HyperlinkCardKind>(_shape()), _isLine());
            }
            CATCH_LOG();
        }
        _live.reset();
        _stay = Stay::UntilLeftAndBack;
        _layout();
        _showBadge(false);
        _waitForPointer();
        _say(RS_(L"LinkCard_DefaultSize"));
    }

    // A card that was moved belongs to the pane and not to its link any more.
    void LinkCard::_moveTo(const double left, const double top)
    {
        const auto first = !_moved;
        if (first)
        {
            _moved = Moved{};
            _live = Extent{ _width, _height };
        }
        const auto x = Limit(left, PanePadding, _at.pane.width - PanePadding - _width);
        const auto y = Limit(top, PanePadding, _at.pane.height - PanePadding - _height);
        _moved->left = x;
        _moved->edge = _side == Side::Above ? y + _height : y;
        if (first)
        {
            _layout();
        }
        else
        {
            _place(x, y, _width, _height);
        }
    }

    bool LinkCard::_gripKey(const VirtualKey key, const bool shift)
    {
        const auto line = _isLine();
        const auto kind = static_cast<Previews::HyperlinkCardKind>(_shape());
        if (key == VirtualKey::Escape && _sizeBefore)
        {
            const auto before = *std::exchange(_sizeBefore, std::nullopt);
            if (_host.provider)
            {
                before ? _host.provider.SaveCardSize(kind, line, before.Value()) : _host.provider.ResetCardSize(kind, line);
            }
            _live.reset();
            _layout();
            _showBadge(false);
            _say(RS_(L"LinkCard_SizePutBack"));
            return true;
        }
        if (key == VirtualKey::Enter)
        {
            _sizeBefore.reset();
            _showBadge(false);
            _host.focusTerminal();
            return true;
        }

        const auto step = shift ? KeyStepLarge : KeyStep;
        auto dx = 0.0;
        auto dy = 0.0;
        switch (key)
        {
        case VirtualKey::Right:
            dx = step;
            break;
        case VirtualKey::Left:
            dx = -step;
            break;
        case VirtualKey::Down:
            dy = step;
            break;
        case VirtualKey::Up:
            dy = -step;
            break;
        case VirtualKey::Home:
        case VirtualKey::End:
            break;
        default:
            return false;
        }
        const auto main = std::find_if(_gripViews.begin(), _gripViews.end(), [](const auto& view) { return view.grip.main; });
        if (main == _gripViews.end())
        {
            return false;
        }
        if (dx == 0 && dy == 0)
        {
            const auto distance = key == VirtualKey::End ? 10000.0 : -10000.0;
            dx = distance * main->grip.x;
            dy = distance * main->grip.y;
        }
        if (!_sizeBefore && _host.provider)
        {
            _sizeBefore = _host.provider.GetCardSize(kind, line);
        }
        const auto natural = _naturalWidth;
        _resizeTo(Resize(main->grip, { _left, _top, _left + _width, _top + _height }, dx, dy, _least, _at.pane, _room, _moved.has_value()));
        _naturalWidth = natural;
        _saveSize();
        _showBadge(true, std::chrono::milliseconds{ 1200 });
        _say(winrt::hstring{ SizeText({ _width, _height }, line) });
        return true;
    }

    bool LinkCard::_moveKey(const VirtualKey key, const bool shift)
    {
        const auto step = shift ? KeyStepLarge : KeyStep;
        switch (key)
        {
        case VirtualKey::Right:
            _moveTo(_left + step, _top);
            return true;
        case VirtualKey::Left:
            _moveTo(_left - step, _top);
            return true;
        case VirtualKey::Down:
            _moveTo(_left, _top + step);
            return true;
        case VirtualKey::Up:
            _moveTo(_left, _top - step);
            return true;
        case VirtualKey::Escape:
            _endMoving(true);
            return true;
        case VirtualKey::Enter:
        case VirtualKey::Space:
            _endMoving(false);
            return true;
        case VirtualKey::Tab:
            _moving.reset();
            return false;
        default:
            return false;
        }
    }

    void LinkCard::_endMoving(const bool back)
    {
        const auto moving = *std::exchange(_moving, std::nullopt);
        if (back)
        {
            _moved = moving.wasMoved;
            _live = moving.wasLive;
            _layout();
        }
        _say(back ? RS_(L"LinkCard_PutBack") : RS_(L"LinkCard_Moved"));
        FocusFirst();
    }

#pragma endregion

#pragma region Pointer and keyboard

    void LinkCard::_hookEvents()
    {
        const auto weakThis = get_weak();
        _streamerModeChanged = Control::StreamerMode::Changed(winrt::auto_revoke, [weakThis, dispatcher = Dispatcher()](auto&&, auto&&) {
            // Any window may have changed it.
            dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::High, [weakThis]() {
                if (const auto self = weakThis.get())
                {
                    try
                    {
                        self->FollowStreamerMode();
                    }
                    CATCH_LOG();
                }
            });
        });
        _badgeTimer.Tick(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_showBadge(false);
            }
        }));
        _copiedTimer.Tick(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_copiedTimer.Stop();
                self->_showCopied(false, true);
            }
        }));
        PointerEntered(Guarded([weakThis](auto&&, const PointerArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_pointerCame(e);
            }
        }));
        PointerExited(Guarded([weakThis](auto&&, const PointerArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                self->_trackPointer(e);
                self->_pointerOver = false;
                if (self->_stay == Stay::UntilLeftAndBack)
                {
                    self->_stay = Stay::UntilBack;
                }
                self->_host.hover(false);
            }
        }));
        PointerMoved(Guarded([weakThis](auto&&, const PointerArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_closed && !self->_sample && !self->_inPane)
            {
                if (self->_pointerOver)
                {
                    self->_trackPointer(e);
                }
                else
                {
                    // It was here when the pane went away, and never left as far as XAML knows.
                    self->_pointerCame(e);
                }
                // The cells under the card are not being pointed at.
                e.Handled(true);
            }
        }));
        // Nothing done here is a selection, a paste or a scroll in the text behind it.
        // A settings page does scroll, with the pointer over a card or not.
        const auto keep = [weakThis](auto&&, const PointerArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_sample && !self->_inPane)
            {
                e.Handled(true);
            }
        };
        PointerPressed(Guarded(keep));
        // A click in this card is a click outside those that were opened from it.
        AddHandler(UIElement::PointerPressedEvent(), winrt::box_value(WUXI::PointerEventHandler{ Guarded([weakThis](auto&&, auto&&) {
                       if (const auto self = weakThis.get(); self && !self->_closed)
                       {
                           HyperlinkPreviewHelpers::ClosePreviewsFrom(*self, false);
                       }
                   }) }),
                   true);
        PointerReleased(Guarded(keep));
        PointerWheelChanged(Guarded(keep));

        PreviewKeyDown(Guarded([weakThis](auto&&, const KeyArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                if (self->_isForShell(e))
                {
                    // Not even the AltGr that was pressed before it is the card's.
                    self->_host.keyTaken(VirtualKey::None);
                    self->_host.focusTerminal();
                    return;
                }
                self->_host.keyTaken(e.OriginalKey());
                self->_keyDown(e);
            }
        }));
        GettingFocus(Guarded([weakThis](auto&&, const WUXI::GettingFocusEventArgs& e) {
            // Programmatic is a window that comes back to the front: as it was.
            if (const auto self = weakThis.get(); self && e.FocusState() != FocusState::Programmatic)
            {
                self->_byMouse = e.FocusState() == FocusState::Pointer && (_isPlainText(e.NewFocusedElement()) || e.NewFocusedElement() == self->LineHost());
            }
        }));
        LostFocus(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed && !self->_pointerOver && !self->ContainsFocus())
            {
                self->_host.hover(false);
            }
        }));
        ContextRequested(Guarded([weakThis](auto&&, const WUXI::ContextRequestedEventArgs& e) {
            const auto self = weakThis.get();
            if (!self || self->_closed || self->_editor || self->_sample)
            {
                return;
            }
            e.Handled(true);
            WF::Point point;
            if (e.TryGetPosition(*self, point))
            {
                self->_showMore(*self, point);
            }
            else
            {
                self->_showMore(self->LineHost());
            }
        }));
        ActualThemeChanged(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                // Every colour here was looked up once, and file icons come in two sets.
                self->_tabViews.clear();
                // The page has its theme in its address.
                self->_pageShown = false;
                self->_draw();
            }
        }));

        const auto line = LineHost();
        const auto on = [&](const RoutedEvent& event, void (LinkCard::*handler)(const PointerArgs&)) {
            // Handled ones too: the title is a button, and it is most of the line.
            line.AddHandler(event, winrt::box_value(WUXI::PointerEventHandler{ Guarded([weakThis, handler](auto&&, const PointerArgs& e) {
                                if (const auto self = weakThis.get(); self && !self->_closed)
                                {
                                    ((*self).*handler)(e);
                                }
                            }) }),
                            true);
        };
        on(UIElement::PointerPressedEvent(), &LinkCard::_linePressed);
        on(UIElement::PointerMovedEvent(), &LinkCard::_lineMoved);
        on(UIElement::PointerReleasedEvent(), &LinkCard::_lineReleased);
        // A field of the editor on its way to another row.
        const auto rest = RestHost();
        const auto onRest = [&](const RoutedEvent& event, void (*handler)(LinkCard&, const PointerArgs&)) {
            rest.AddHandler(event, winrt::box_value(WUXI::PointerEventHandler{ Guarded([weakThis, handler](auto&&, const PointerArgs& e) {
                                if (const auto self = weakThis.get(); self && !self->_closed && self->_fieldDrag)
                                {
                                    handler(*self, e);
                                }
                            }) }),
                            true);
        };
        onRest(UIElement::PointerMovedEvent(), [](LinkCard& self, const PointerArgs& e) { self._fieldMoved(e); });
        onRest(UIElement::PointerReleasedEvent(), [](LinkCard& self, const PointerArgs&) { self._fieldDropped(false); });
        rest.PointerCaptureLost(Guarded([weakThis](const WF::IInspectable& sender, const PointerArgs& e) {
            // Also raised by the button the field was taken from, on its way up here.
            if (const auto self = weakThis.get(); self && !self->_closed && self->_fieldDrag && e.OriginalSource() == sender)
            {
                self->_fieldDropped(true);
            }
        }));
        line.PointerCaptureLost(Guarded([weakThis](auto&&, const PointerArgs& e) {
            if (const auto self = weakThis.get(); self && !self->_closed && self->_drag && self->_drag->move && self->_drag->moved)
            {
                self->_dragEnded(e, true);
            }
        }));
        line.LostFocus(Guarded([](const WF::IInspectable& sender, const RoutedEventArgs& e) {
            if (e.OriginalSource() == sender)
            {
                sender.as<Controls::Control>().IsTabStop(false);
            }
        }));
        line.PointerExited(Guarded([weakThis](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                if (self->_line.fold)
                {
                    self->_line.fold.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
                }
                if (self->_line.handle)
                {
                    self->_line.handle.Opacity(0.55);
                }
                if (!self->_drag)
                {
                    _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
                }
            }
        }));
    }

    enum class LinePart
    {
        Nothing,
        Link,
        Button,
    };

    static LinePart _partAt(const WUXI::PointerRoutedEventArgs& e, const DependencyObject& root)
    {
        auto element = e.OriginalSource().try_as<DependencyObject>();
        while (element && element != root)
        {
            if (element.try_as<Controls::HyperlinkButton>())
            {
                return LinePart::Link;
            }
            if (element.try_as<Controls::Primitives::ButtonBase>())
            {
                return LinePart::Button;
            }
            element = Media::VisualTreeHelper::GetParent(element);
        }
        return LinePart::Nothing;
    }

    void LinkCard::_linePressed(const PointerArgs& e)
    {
        _linePress.reset();
        _moving.reset();
        const auto part = _partAt(e, LineHost());
        if (part == LinePart::Button || !e.GetCurrentPoint(LineHost()).Properties().IsLeftButtonPressed())
        {
            return;
        }
        _linePress = _positionInWindow(e);
        _pressedNothing = part == LinePart::Nothing;
        if (_pinned)
        {
            _endAnimation();
            Drag drag;
            drag.move = true;
            drag.from = *_linePress;
            drag.start = { _left, _top, _left + _width, _top + _height };
            drag.wasMoved = _moved;
            drag.wasLive = _live;
            _drag = drag;
        }
    }

    void LinkCard::_lineMoved(const PointerArgs& e)
    {
        if (!e.Pointer().IsInContact())
        {
            // Let go somewhere this line was not told of.
            _linePress.reset();
            if (_drag && _drag->move)
            {
                _dragEnded(e, true);
            }
        }
        if (_drag && _drag->move)
        {
            _dragMoved(e);
            return;
        }
        // Pressing where nothing is unfolds the card, so that lights up what else does.
        const auto nothing = _partAt(e, LineHost()) == LinePart::Nothing;
        if (_line.fold)
        {
            _line.fold.Background(nothing ? _brush(Tone::Hover) : Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        }
        if (_line.handle)
        {
            _line.handle.Opacity(1);
        }
        if (_pinned && nothing)
        {
            _setCursor(Windows::UI::Core::CoreCursorType::SizeAll);
        }
        else if (nothing)
        {
            _setCursor(Windows::UI::Core::CoreCursorType::Arrow);
        }
    }

    void LinkCard::_lineReleased(const PointerArgs& e)
    {
        const auto press = std::exchange(_linePress, std::nullopt);
        if (std::exchange(_swallowRelease, false))
        {
            return;
        }
        if (_drag && _drag->move)
        {
            const auto moved = _drag->moved;
            if (moved)
            {
                LineHost().ReleasePointerCapture(e.Pointer());
            }
            if (_drag)
            {
                _dragEnded(e, false);
            }
            if (moved)
            {
                return;
            }
        }
        if (press && _pressedNothing && !_isLink() && _partAt(e, LineHost()) == LinePart::Nothing)
        {
            _toggle(true);
        }
    }

    void LinkCard::_trackPointer(const PointerArgs& e)
    {
        const auto at = e.GetCurrentPoint(*this).Position();
        _pointer = WF::Point{ gsl::narrow_cast<float>(at.X + Controls::Canvas::GetLeft(*this)), gsl::narrow_cast<float>(at.Y + Controls::Canvas::GetTop(*this)) };
    }

    // The card got smaller, or went elsewhere, under the pointer. That is not the pointer
    // leaving it.
    void LinkCard::_waitForPointer()
    {
        if (!_pointerOver || !_pointer)
        {
            return;
        }
        const auto inside = _pointer->X >= _left && _pointer->X <= _left + _width && _pointer->Y >= _top && _pointer->Y <= _top + _height;
        if (!inside)
        {
            _stay = Stay::UntilBack;
        }
    }

    // What has the keyboard, when that is something in this card.
    DependencyObject LinkCard::_focusedPart() const
    {
        const auto root = XamlRoot();
        const auto focused = root ? WUXI::FocusManager::GetFocusedElement(root).try_as<DependencyObject>() : nullptr;
        // A link in a text is no element of its own. The text it is in is one.
        const auto link = focused.try_as<Documents::TextElement>();
        const DependencyObject element = link ? link.ElementStart().VisualParent() : focused;
        return element && _isWithin(element, *this) ? focused : nullptr;
    }

    bool LinkCard::ContainsFocus() const
    {
        return _focusedPart() != nullptr;
    }

    // Selecting text with the mouse puts the focus here too, and does not count.
    bool LinkCard::HasKeyboard() const
    {
        const auto focused = _focusedPart();
        if (const auto control = focused.try_as<Controls::Control>())
        {
            return control.FocusState() != FocusState::Pointer;
        }
        return focused && !_byMouse;
    }

    // Somebody who selected a few words here and goes on typing means the shell: there is
    // nothing to type in. Shortcuts are left alone, or Ctrl+C would not copy the words.
    bool LinkCard::TypingIsForShell()
    {
        if (_sample || _inPane || !_byMouse || IsShortcut(_isDown(VK_CONTROL), _isDown(VK_MENU)))
        {
            return false;
        }
        const auto focused = _focusedPart();
        return focused && (_isPlainText(focused) || focused == LineHost());
    }

    bool LinkCard::_isForShell(const KeyArgs& e)
    {
        if (!TypingIsForShell())
        {
            return false;
        }
        switch (e.Key())
        {
        case VirtualKey::Escape:
        case VirtualKey::Shift:
        case VirtualKey::LeftShift:
        case VirtualKey::RightShift:
        case VirtualKey::Control:
        case VirtualKey::LeftControl:
        case VirtualKey::RightControl:
        case VirtualKey::Menu:
        case VirtualKey::LeftMenu:
        case VirtualKey::RightMenu:
        case VirtualKey::LeftWindows:
        case VirtualKey::RightWindows:
        case VirtualKey::CapitalLock:
            return false;
        case VirtualKey::Left:
        case VirtualKey::Right:
        case VirtualKey::Up:
        case VirtualKey::Down:
        case VirtualKey::Home:
        case VirtualKey::End:
            // With Shift they change what is selected.
            return !_isDown(VK_SHIFT);
        default:
            return true;
        }
    }

    bool LinkCard::ShowsPage() const
    {
        return _open && _tabKey == L"page" && _pageHost;
    }

    void LinkCard::PutPageAway()
    {
        if (ShowsPage())
        {
            _showTab(L"details", false);
        }
    }

    // No menu, no page and no pointer is left where nobody sees the card. What is in it stays,
    // and the card is there until the pointer has been on it, so that an answer that came in
    // the meantime is seen.
    void LinkCard::PaneLeft()
    {
        if (_closed)
        {
            return;
        }
        if (const auto flyout = _flyout.get())
        {
            flyout.Hide();
        }
        _menus = 0;
        _pointerOver = false;
        if (!_pinned)
        {
            _stay = Stay::UntilBack;
        }
        PutPageAway();
    }

    void LinkCard::_pointerCame(const PointerArgs& e)
    {
        _trackPointer(e);
        _pointerOver = true;
        if (_stay == Stay::UntilBack && !_storyboard)
        {
            _stay = Stay::No;
        }
        _host.hover(true);
    }

    bool LinkCard::CanDismiss() const
    {
        return !_pinned && !_editor && !_drag;
    }

    // What was typed in it, or the answer it waits for, would go.
    bool LinkCard::IsInUse() const
    {
        return !CanDismiss() || _menus > 0 || _acting || _form || _moving || ShowsPage();
    }

    bool LinkCard::CanReplace() const
    {
        return !IsInUse() && !HyperlinkPreviewHelpers::HasPreviewFrom(*this);
    }

    // The pointer is on the link, and its card is already there, somewhere in the pane and
    // maybe under others. It comes to the front, gets an edge in the accent colour for as long
    // as the pointer is there, and moves a little so that the eye finds it.
    void LinkCard::PointedAt(const bool on)
    {
        if (_closed || _pointedAt == on)
        {
            return;
        }
        _pointedAt = on;
        Highlight().Visibility(on ? Visibility::Visible : Visibility::Collapsed);
        Controls::Canvas::SetZIndex(*this, on ? 1 : 0);
        if (_nudge)
        {
            _nudge.Stop();
            _nudge = nullptr;
        }
        if (!on || !_motion())
        {
            return;
        }

        using namespace Media::Animation;
        Media::TranslateTransform shift;
        Root().RenderTransform(shift);
        DoubleAnimationUsingKeyFrames animation;
        animation.FillBehavior(FillBehavior::Stop);
        auto at = 0;
        for (const auto x : { 0.0, -6.0, 5.0, -3.0, 0.0 })
        {
            EasingDoubleKeyFrame frame;
            frame.KeyTime(KeyTimeHelper::FromTimeSpan(std::chrono::milliseconds{ at }));
            frame.Value(x);
            animation.KeyFrames().Append(frame);
            at += 80;
        }
        Storyboard::SetTarget(animation, shift);
        Storyboard::SetTargetProperty(animation, L"X");
        Storyboard board;
        board.Children().Append(animation);
        _nudge = board;
        board.Begin();
    }

    // These are only about the pointer leaving. Pointing at another link is another matter.
    bool LinkCard::CanHide() const
    {
        return CanReplace() && !HasKeyboard() && _stay == Stay::No;
    }

    void LinkCard::_focusLine(const Windows::UI::Xaml::FocusState state)
    {
        // Not a stop for Tab: only somewhere for the keyboard to be when what it was on
        // has gone.
        const auto line = LineHost();
        line.IsTabStop(true);
        line.Focus(state);
    }

    void LinkCard::_later(ClickHandler what)
    {
        Dispatcher().RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low, Guarded([weakThis = get_weak(), what = std::move(what)]() {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                what(*self);
            }
        }));
    }

    bool LinkCard::FocusFirst()
    {
        // A pane is asked for this whenever it becomes the active one, which a click on
        // something in it does as well.
        if (_inPane && ContainsFocus())
        {
            return true;
        }
        const auto how = _inPane ? FocusState::Programmatic : FocusState::Keyboard;
        if (_editor)
        {
            _focusField();
            return true;
        }
        for (const auto& key : { std::wstring{ L"fold" }, L"tab:" + std::wstring{ _tabKey }, std::wstring{ L"title" } })
        {
            const auto found = _parts.find(key);
            if (const auto control = found == _parts.end() ? nullptr : found->second.get(); control && control.Focus(how))
            {
                return true;
            }
        }
        const auto first = WUXI::FocusManager::FindFirstFocusableElement(*this).try_as<Controls::Control>();
        return first && first.Focus(how);
    }

    void LinkCard::_keyDown(const KeyArgs& e)
    {
        const auto key = e.Key();
        const auto shift = _isDown(VK_SHIFT);
        const auto chord = _isDown(VK_CONTROL) || _isDown(VK_MENU);
        const auto focused = e.OriginalSource().try_as<Controls::Control>();
        const std::wstring name{ focused ? winrt::unbox_value_or<winrt::hstring>(focused.Tag(), L"") : winrt::hstring{} };

        auto handled = false;
        if (key == VirtualKey::Escape && CancelDrag())
        {
            handled = true;
        }
        else if (chord)
        {
            return;
        }
        else if (_sample)
        {
            handled = _editor && _editorKey(key, shift, e);
        }
        else if (_moving)
        {
            handled = _moveKey(key, shift);
        }
        else if (_editor && _editorKey(key, shift, e))
        {
            handled = true;
        }
        else if (name == L"size" && _gripKey(key, shift))
        {
            handled = true;
        }
        else if (key == VirtualKey::Escape)
        {
            handled = _escape();
        }
        else if (key == VirtualKey::F5 && _inPane && !shift)
        {
            _refresh();
            handled = true;
        }
        else if (key == VirtualKey::Space && !_editor && !_inPane && (focused == LineHost() || name == L"title" || name == L"number" || name == L"time" || name == L"text"))
        {
            // Enter follows the link, Space unfolds the card.
            _toggle(false);
            handled = true;
        }
        else if (name.starts_with(L"tab:"))
        {
            const auto tabs = _tabs();
            const auto at = std::find_if(tabs.begin(), tabs.end(), [&](const auto& tab) { return L"tab:" + std::wstring{ tab.key } == name; });
            if (at != tabs.end())
            {
                const auto count = static_cast<ptrdiff_t>(tabs.size());
                auto next = std::distance(tabs.begin(), at);
                handled = true;
                switch (key)
                {
                case VirtualKey::Right:
                    next = (next + 1) % count;
                    break;
                case VirtualKey::Left:
                    next = (next + count - 1) % count;
                    break;
                case VirtualKey::Home:
                    next = 0;
                    break;
                case VirtualKey::End:
                    next = count - 1;
                    break;
                default:
                    handled = false;
                    break;
                }
                if (handled)
                {
                    _showTab(tabs[static_cast<size_t>(next)].key, true);
                }
            }
        }
        if (handled)
        {
            e.Handled(true);
        }
    }

    bool LinkCard::_escape()
    {
        if (_form)
        {
            _form.reset();
            _draw();
            return true;
        }
        if (_inPane)
        {
            // Nothing to close: a pane is closed like any other.
            const auto page = ShowsPage();
            _leavePage();
            return page;
        }
        _requestClose(true);
        return true;
    }

    void LinkCard::_requestClose(const bool focusTerminal)
    {
        if (_closed)
        {
            return;
        }
        if (focusTerminal)
        {
            _host.focusTerminal();
        }
        // This takes the last reference to _host with it.
        const auto close = _host.close;
        close();
    }

    void LinkCard::_togglePin()
    {
        if (_pinned)
        {
            _requestClose(HasKeyboard());
            return;
        }
        _pinned = true;
        _draw();
        _say(RS_(L"LinkCard_KeptOpen"));
    }

    // For a screen reader. Nothing here is said that cannot be seen as well.
    void LinkCard::_say(const winrt::hstring& text)
    {
        const auto announcer = Announcer();
        announcer.Text(UI::HiddenText::Of(text));
        if (const auto peer = Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(announcer))
        {
            peer.RaiseAutomationEvent(Automation::Peers::AutomationEvents::LiveRegionChanged);
        }
    }

#pragma endregion
}
