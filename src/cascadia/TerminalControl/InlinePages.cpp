// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "InlinePages.h"

#include <winrt/Windows.UI.Xaml.Hosting.h>

using namespace ::Microsoft::Terminal::WebViews;
using namespace winrt::Windows::UI::Xaml;
namespace Orzma = ::Microsoft::Terminal::Orzma;
namespace RichPlacement = ::Microsoft::Terminal::RichPlacement;
namespace WF = winrt::Windows::Foundation;
namespace WUXC = winrt::Windows::UI::Xaml::Controls;
namespace WUXI = winrt::Windows::UI::Xaml::Input;
namespace WUXM = winrt::Windows::UI::Xaml::Media;
using winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview;

namespace
{
    constexpr auto TickTime = std::chrono::milliseconds{ 250 };
    // A page that scrolled out of view rests after this, in milliseconds.
    constexpr ULONGLONG RestAfter = 2000;
    // A program that clears the screen and draws it again gets its page back as it was.
    constexpr ULONGLONG KeepFor = 10'000;
    // One yes is for as many placements as a program likes, and each is a browser. So no more
    // than this many start in the time above, which is all of them twice.
    constexpr size_t MostStarts = 2 * RichPlacement::MaxPlacements;
    // How long a program's page may take to be mounted after it was given the keyboard.
    constexpr ULONGLONG MissingFor = 1000;

    // One that the mouse and the keyboard can go to.
    bool usable(const auto& page)
    {
        return page.view && page.view->Current() == InlinePage::State::Live && (!page.content->program || page.content->program->registration->interactive);
    }

    bool anyButton(const WUXI::PointerRoutedEventArgs& args)
    {
        const auto properties = args.GetCurrentPoint(nullptr).Properties();
        return properties.IsLeftButtonPressed() || properties.IsRightButtonPressed() || properties.IsMiddleButtonPressed() || properties.IsXButton1Pressed() || properties.IsXButton2Pressed();
    }
}

InlinePages::InlinePages(const WUXC::Canvas& layer, const HWND window, std::wstring self, std::shared_ptr<PageAnswers> answers, Owner owner) :
    _layer{ layer },
    _dispatcher{ layer.Dispatcher() },
    _window{ window },
    _self{ std::move(self) },
    _answers{ std::move(answers) },
    _owner{ std::move(owner) }
{
}

InlinePages::~InlinePages()
{
    Close();
}

void InlinePages::Close() noexcept
try
{
    if (std::exchange(_closed, true))
    {
        return;
    }
    {
        const std::scoped_lock lock{ _mutex };
        _places.clear();
    }
    _timer.Destroy();
    for (const auto& list : { &_pages, &_kept })
    {
        for (const auto& page : std::exchange(*list, {}))
        {
            _drop(page);
        }
    }
    _asking = nullptr;
    _environments = nullptr;
}
CATCH_LOG()

#pragma region The render thread

void InlinePages::Present(const PageFrame& frame) noexcept
try
{
    const std::scoped_lock lock{ _mutex };

    // Only what is new, gone or out of view is worth a trip to the UI thread, and that the
    // text has begun to move. That thread finds out by itself when it stops.
    const auto same = frame.cell == _frame.cell && frame.scale == _frame.scale &&
                      std::ranges::equal(frame.pages, _frame.pages, [](const auto& a, const auto& b) {
                          return a.serial == b.serial && a.order == b.order && a.content == b.content && a.rows == b.rows && a.columns == b.columns &&
                                 a.hidden == b.hidden && a.blank == b.blank && a.covered == b.covered && a.part.has_value() == b.part.has_value();
                      });
    _frame = frame;

    // Nobody waits for the compositor here. That was tried, and then a page is as often a line
    // ahead of its text as it is a line behind now.
    for (const auto& place : _places)
    {
        const auto shown = std::ranges::find(frame.pages, place.serial, &Shown::serial);
        _move(place, shown == frame.pages.end() ? nullptr : &*shown, frame);
    }
    if (!same || !_ticking)
    {
        _post();
    }
}
CATCH_LOG()

// Needs the mutex.
void InlinePages::_post()
{
    if (!std::exchange(_updating, true))
    {
        _dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = weak_from_this()]() {
            if (const auto self = weak.lock())
            {
                self->_update();
            }
        });
    }
}

// Shows the part of a page that is on screen, and cuts off the rest. Everything in XAML's
// units, of which the element that is moved has nothing but its size.
void InlinePages::_move(const Place& place, const Shown* shown, const PageFrame& frame)
{
    if (!shown || !shown->part || shown->covered)
    {
        place.clip.BottomInset(1'000'000);
        return;
    }
    const auto& part = *shown->part;
    const auto x = [&](const int columns) { return static_cast<float>(columns * frame.cell.width) / frame.scale; };
    const auto y = [&](const int rows) { return static_cast<float>(rows * frame.cell.height) / frame.scale; };
    place.visual.Properties().InsertVector3(L"Translation", { x(shown->left - part.left), y(std::max(shown->top, 0) - part.top), 0 });
    place.clip.LeftInset(x(part.left));
    place.clip.TopInset(y(part.top));
    place.clip.RightInset(x(shown->columns - part.left - part.columns));
    place.clip.BottomInset(y(shown->rows - part.top - part.rows));
}

#pragma endregion

#pragma region Pages come and go

PageFrame InlinePages::_now()
{
    const std::scoped_lock lock{ _mutex };
    return _frame;
}

void InlinePages::_update()
{
    PageFrame frame;
    {
        const std::scoped_lock lock{ _mutex };
        _updating = false;
        frame = _frame;
    }
    const auto layer = _layer.get();
    if (_closed || !layer)
    {
        return;
    }

    // What is no longer there may be back in a moment. Only a program that says what it wants
    // takes one away for good.
    const auto now = GetTickCount64();
    std::vector<std::shared_ptr<Page>> gone;
    std::erase_if(_pages, [&](const auto& page) {
        if (std::ranges::find(frame.pages, page->serial, &Shown::serial) != frame.pages.end())
        {
            return false;
        }
        gone.push_back(page);
        return true;
    });
    // Not in there: where the keyboard goes now depends on the pages that are left.
    for (const auto& page : gone)
    {
        if (page->content->program)
        {
            _drop(page);
            continue;
        }
        page->gone = now;
        if (page->view)
        {
            page->view->Visible(false);
        }
        _kept.push_back(page);
    }

    for (const auto& shown : frame.pages)
    {
        auto it = std::ranges::find_if(_pages, [&](const auto& page) { return page->serial == shown.serial; });
        if (it == _pages.end())
        {
            const auto kept = std::ranges::find_if(_kept, [&](const auto& page) { return page->content->id == shown.content->id && page->number == shown.number; });
            if (kept == _kept.end())
            {
                _pages.push_back(_make(shown));
            }
            else
            {
                (*kept)->serial = (*kept)->place.serial = shown.serial;
                // The terminal has a new placement, and doesn't know what it shows.
                (*kept)->showing = Showing::Wait;
                if ((*kept)->view && (*kept)->view->Current() == InlinePage::State::Stopped)
                {
                    _stopView(**kept);
                }
                _pages.push_back(*kept);
                _kept.erase(kept);
            }
            it = _pages.end() - 1;
        }
        _reconcile(*it, shown, frame);
    }
    while (!_kept.empty() && _pages.size() + _kept.size() > RichPlacement::MaxPlacements)
    {
        _drop(_kept.front());
        _kept.erase(_kept.begin());
    }
    _drawPictures();

    {
        const std::scoped_lock lock{ _mutex };
        _places.clear();
        for (const auto& page : _pages)
        {
            _places.push_back(page->place);
        }
        for (const auto& page : _kept)
        {
            _move(page->place, nullptr, _frame);
        }
        // It may have moved on since.
        for (const auto& place : _places)
        {
            const auto shown = std::ranges::find(_frame.pages, place.serial, &Shown::serial);
            _move(place, shown == _frame.pages.end() ? nullptr : &*shown, _frame);
        }
    }
    _ask(frame);
    _hover(nullptr);
    _wait();
    _focusNow();
}

std::shared_ptr<InlinePages::Page> InlinePages::_make(const Shown& shown)
{
    const auto page = std::make_shared<Page>();
    page->serial = shown.serial;
    page->number = shown.number;
    page->content = shown.content;

    page->text = WUXC::TextBlock{};
    page->text.Margin({ 8, 6, 8, 6 });
    page->text.TextWrapping(TextWrapping::Wrap);
    page->text.TextTrimming(TextTrimming::CharacterEllipsis);
    page->picture = WUXC::Image{};
    page->picture.Stretch(WUXM::Stretch::Uniform);
    page->inside = WUXC::Grid{};
    page->inside.Children().Append(page->picture);
    page->inside.Children().Append(page->text);
    page->frame = WUXC::Border{};
    if (!page->content->program)
    {
        // A program draws its own.
        page->frame.BorderThickness({ 1, 1, 1, 1 });
    }
    page->frame.Child(page->inside);
    _layer.get().Children().Append(page->frame);

    // From here on the compositor is told where it is, and not XAML.
    ElementCompositionPreview::SetIsTranslationEnabled(page->frame, true);
    const auto visual = ElementCompositionPreview::GetElementVisual(page->frame);
    page->place = { page->serial, visual, visual.Compositor().CreateInsetClip() };
    visual.Clip(page->place.clip);
    return page;
}

void InlinePages::_reconcile(const std::shared_ptr<Page>& page, const Shown& shown, const PageFrame& frame)
{
    if (page->content != shown.content)
    {
        // The same registration with something else in it.
        const auto network = NetworkFor(*page->content, _self);
        const auto sameBrowser = page->content->meta.type == shown.content->meta.type && page->content->meta.host == shown.content->meta.host && network == NetworkFor(*shown.content, _self);
        page->content = shown.content;
        page->picture.Source(nullptr);
        if (page->view)
        {
            // One that broke gets another try with what is new.
            if (sameBrowser && page->view->Current() != InlinePage::State::Stopped && _answers->For(*page->content) == PageAnswer::Yes)
            {
                page->view->Show(page->content);
            }
            else
            {
                _stopView(*page);
            }
        }
    }

    page->frame.Width(shown.columns * frame.cell.width / frame.scale);
    page->frame.Height(shown.rows * frame.cell.height / frame.scale);
    WUXC::Canvas::SetZIndex(page->frame, gsl::narrow_cast<int32_t>(std::ranges::count_if(frame.pages, [&](const auto& other) { return other.order < shown.order; })));

    const auto inView = _visible && shown.part;
    if (inView)
    {
        page->seen = GetTickCount64();
    }
    else if (page->view)
    {
        // What is typed has to go where somebody can see it.
        page->view->ReturnFocus();
    }
    switch (_answers->For(*page->content))
    {
    case PageAnswer::Yes:
        // Not before somebody can see it.
        if (!page->view && inView && _mayStart())
        {
            _startView(page);
        }
        else if (page->view && inView)
        {
            page->view->Visible(true);
        }
        break;
    case PageAnswer::No:
        _stopView(*page);
        break;
    default:
        break;
    }
    _show(*page, shown);
}

bool InlinePages::_mayStart()
{
    const auto now = GetTickCount64();
    std::erase_if(_starts, [&](const auto at) { return now - at > KeepFor; });
    if (_starts.size() >= MostStarts)
    {
        _delayed = true;
        return false;
    }
    _starts.push_back(now);
    return true;
}

void InlinePages::_startView(const std::shared_ptr<Page>& page)
{
    const auto weak = weak_from_this();
    const std::weak_ptr<Page> weakPage = page;
    InlinePage::Owner owner;
    owner.Changed = [weak, weakPage]() {
        const auto self = weak.lock();
        const auto page = weakPage.lock();
        if (self && page && !self->_closed)
        {
            const auto frame = self->_now();
            if (const auto shown = std::ranges::find(frame.pages, page->serial, &Shown::serial); shown != frame.pages.end())
            {
                self->_show(*page, *shown);
                self->_drawPictures();
                self->_focusNow();
            }
            if (self->_under.lock() == page)
            {
                // It may be somewhere else now, and the bar says where.
                self->_under.reset();
                self->_hover(page);
            }
        }
    };
    owner.Pressed = [weak]() {
        if (const auto self = weak.lock())
        {
            self->_owner.Pressed();
        }
    };
    owner.OpenLink = [weak](const std::wstring& address) {
        if (const auto self = weak.lock())
        {
            self->_owner.OpenLink(address);
        }
    };
    owner.KeyPressed = [weak](const PageKey& key) {
        const auto self = weak.lock();
        return self && self->_owner.KeyPressed(key);
    };
    owner.ProgramKey = [weak](const auto& key) {
        if (const auto self = weak.lock())
        {
            self->_owner.ProgramKey(key);
        }
    };
    owner.FocusChanged = [weak]() {
        if (const auto self = weak.lock())
        {
            self->_owner.ProgramFocused(std::ranges::any_of(self->_pages, [](const auto& page) { return page->view && page->content->program && page->view->HasFocus(); }));
        }
    };
    owner.FocusTaken = [weak]() {
        const auto self = weak.lock();
        if (!self)
        {
            return false;
        }
        const auto page = std::ranges::find_if(self->_pages, [](const auto& page) { return page->view && page->view->HasFocus(); });
        if (page == self->_pages.end())
        {
            return false;
        }
        (*page)->view->TakeFocus();
        return true;
    };
    page->view = std::make_shared<InlinePage>(_environments, page->content, NetworkFor(*page->content, _self), page->inside, _window, _layer.get(), std::move(owner));
    page->view->Start(_dark);
}

void InlinePages::_stopView(Page& page)
{
    if (const auto view = std::exchange(page.view, nullptr))
    {
        view->Close();
    }
}

// What is in the rectangle: the page, its picture, its text when nothing was printed there,
// or what was.
void InlinePages::_show(Page& page, const Shown& shown)
{
    const auto live = page.view && page.view->Current() == InlinePage::State::Live;
    const auto stopped = page.view && page.view->Current() == InlinePage::State::Stopped;
    const auto picture = !live && RichPlacement::PngFits(page.content->png);
    const auto text = !live && !picture && shown.blank;
    const auto refused = _answers->For(*page.content) == PageAnswer::No;

    if (text)
    {
        page.text.Text(page.content->meta.text);
    }
    page.picture.Visibility(picture ? Visibility::Visible : Visibility::Collapsed);
    page.text.Visibility(text ? Visibility::Visible : Visibility::Collapsed);
    if (live)
    {
        _tellShowing(page, true);
    }
    // So that nobody takes a page for text, or text for a page.
    if (live || picture || text)
    {
        page.frame.BorderBrush(WUXM::SolidColorBrush{ _edge });
    }
    else
    {
        page.frame.BorderBrush(nullptr);
    }
    page.frame.RequestedTheme(_dark ? ElementTheme::Dark : ElementTheme::Light);

    const auto showing = live                   ? Showing::Live :
                         !refused && !stopped ? Showing::Wait :
                         picture                ? Showing::Png :
                                                  Showing::Text;
    if (std::exchange(page.showing, showing) != showing)
    {
        _owner.ShowingChanged(page.serial, showing);
    }
}

// One after the other. A program can send them faster than they are drawn, and then those in
// between are left out.
safe_void_coroutine InlinePages::_drawPictures()
{
    namespace WSS = winrt::Windows::Storage::Streams;
    const auto self = shared_from_this();
    if (std::exchange(_drawing, true))
    {
        co_return;
    }
    const auto done = wil::scope_exit([&]() { _drawing = false; });
    while (!_closed)
    {
        const auto next = std::ranges::find_if(_pages, [](const auto& page) {
            return page->pictured != page->content && RichPlacement::PngFits(page->content->png) && !(page->view && page->view->Current() == InlinePage::State::Live);
        });
        if (next == _pages.end())
        {
            co_return;
        }
        const auto page = *next;
        const auto content = page->content;
        page->pictured = content;
        try
        {
            const WSS::InMemoryRandomAccessStream stream;
            const WSS::DataWriter writer{ stream };
            writer.WriteBytes({ reinterpret_cast<const uint8_t*>(content->png.data()), gsl::narrow_cast<uint32_t>(content->png.size()) });
            co_await writer.StoreAsync();
            writer.DetachStream();
            stream.Seek(0);
            const WUXM::Imaging::BitmapImage bitmap;
            co_await bitmap.SetSourceAsync(stream);
            if (page->content == content)
            {
                page->picture.Source(bitmap);
            }
        }
        CATCH_LOG()
    }
}

void InlinePages::_drop(const std::shared_ptr<Page>& page)
{
    _stopView(*page);
    if (page->content->program && page->content->id == _focusNext)
    {
        _focusMissing = GetTickCount64();
    }
    _tellShowing(*page, false);
    if (const auto layer = _layer.get())
    {
        uint32_t index = 0;
        if (layer.Children().IndexOf(page->frame, index))
        {
            layer.Children().RemoveAt(index);
        }
    }
}

// Once when it is there, and once when it isn't any more.
void InlinePages::_tellShowing(Page& page, const bool showing)
{
    if (const auto& program = page.content->program; program && program->registration->bridge && std::exchange(page.told, showing) != showing)
    {
        program->Tell([&](auto& to) { to.Showing(program->registration->handle, program->instance, showing); });
    }
}

#pragma region What a program wants

// From its thread to ours. It may be faster than its page, which has to start first.
void InlinePages::FocusPage(std::optional<std::wstring> instance)
{
    _dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = weak_from_this(), instance = std::move(instance)]() {
        const auto self = weak.lock();
        if (!self || self->_closed)
        {
            return;
        }
        self->_focusNext = instance.value_or(std::wstring{});
        self->_focusMissing = GetTickCount64();
        if (!instance)
        {
            self->ReturnFocus();
        }
        self->_focusNow();
    });
}

void InlinePages::_focusNow()
{
    if (_focusNext.empty())
    {
        return;
    }
    if (_focusMissing && GetTickCount64() - _focusMissing > MissingFor)
    {
        _focusNext.clear();
        return;
    }
    const auto it = std::ranges::find_if(_pages, [&](const auto& page) { return page->content->program && page->content->id == _focusNext; });
    if (it == _pages.end())
    {
        return;
    }
    // From here on it may take its time.
    _focusMissing = 0;
    if (!(*it)->view || (*it)->view->Current() != InlinePage::State::Live)
    {
        return;
    }
    _focusNext.clear();
    // It may not take the keyboard away from another pane, or from another window.
    if ((*it)->content->program->registration->interactive && _visible && !(*it)->view->HasFocus() && _owner.HasKeyboard())
    {
        ReturnFocus();
        (*it)->view->TakeFocus();
    }
}

void InlinePages::NavigatePage(std::wstring instance, Orzma::Navigation navigation)
{
    _dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = weak_from_this(), instance = std::move(instance), navigation = std::move(navigation)]() {
        if (const auto self = weak.lock())
        {
            for (const auto& page : self->_pages)
            {
                if (page->view && page->content->program && page->content->id == instance)
                {
                    page->view->Navigate(navigation);
                }
            }
        }
    });
}

void InlinePages::TellPages(std::vector<std::wstring> instances, std::string message)
{
    _dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak = weak_from_this(), instances = std::move(instances), message = til::u8u16(message)]() {
        if (const auto self = weak.lock())
        {
            for (const auto& page : self->_pages)
            {
                if (page->view && page->content->program && std::ranges::find(instances, page->content->id) != instances.end())
                {
                    page->view->Tell(message);
                }
            }
        }
    });
}

#pragma endregion

// One question at a time, about the first page in view that nobody was asked about.
void InlinePages::_ask(const PageFrame& frame)
{
    std::shared_ptr<const Content> next;
    for (const auto& shown : frame.pages)
    {
        if (shown.part && _answers->For(*shown.content) == PageAnswer::None)
        {
            // The one that is being read stays.
            if (!next || shown.content == _asking)
            {
                next = shown.content;
            }
        }
    }
    if (std::exchange(_asking, next) != next)
    {
        _owner.Ask(next);
    }
}

void InlinePages::Answered()
{
    _asking = nullptr;
    _update();
}

void InlinePages::Theme(const bool dark, const winrt::Windows::UI::Color edge)
{
    if (std::exchange(_dark, dark) != dark || _edge != edge)
    {
        _edge = edge;
        for (const auto& page : _pages)
        {
            if (page->view)
            {
                page->view->Dark(dark);
            }
        }
        if (!_pages.empty())
        {
            _update();
        }
    }
}

void InlinePages::Visible(const bool visible)
{
    if (std::exchange(_visible, visible) == visible)
    {
        return;
    }
    if (!visible)
    {
        for (const auto& page : _pages)
        {
            if (page->view)
            {
                page->view->Visible(false);
            }
        }
        _hover(nullptr);
    }
    else if (!_pages.empty())
    {
        _update();
    }
}

void InlinePages::WindowMoved()
{
    for (const auto& page : _pages)
    {
        if (page->view)
        {
            page->view->Surface().WindowMoved();
        }
    }
}

#pragma endregion

#pragma region When it is quiet

// Starts looking again in a moment, as long as there is something to look for.
void InlinePages::_wait()
{
    const auto needed = !_pages.empty() || !_kept.empty();
    {
        const std::scoped_lock lock{ _mutex };
        _ticking = needed;
    }
    if (needed && !_timer.IsEnabled())
    {
        _timer.Interval(TickTime);
        _timer.Tick([weak = weak_from_this()](auto&&, auto&&) {
            if (const auto self = weak.lock())
            {
                self->_tick();
            }
        });
        _timer.Start();
    }
}

void InlinePages::_tick()
{
    if (std::exchange(_delayed, false))
    {
        _update();
    }

    const auto now = GetTickCount64();
    std::erase_if(_kept, [&](const auto& page) {
        const auto over = now - page->gone > KeepFor;
        if (over)
        {
            _drop(page);
        }
        return over;
    });

    const auto frame = _now();
    auto resting = true;
    for (const auto& page : _pages)
    {
        const auto shown = std::ranges::find(frame.pages, page->serial, &Shown::serial);
        if (shown != frame.pages.end() && shown->part && _visible)
        {
            page->seen = now;
        }
        else if (page->view)
        {
            if (now - page->seen > RestAfter)
            {
                page->view->Visible(false);
            }
            else
            {
                resting = false;
            }
        }
    }

    // The text stands still, so its menus and the input method may know where a page is.
    if (frame == _settled)
    {
        _setBounds(frame);
        if (resting && _kept.empty() && !_delayed)
        {
            _timer.Stop();
            const std::scoped_lock lock{ _mutex };
            _ticking = false;
        }
    }
    else
    {
        _settled = frame;
        _hover(nullptr);
    }
}

void InlinePages::_setBounds(const PageFrame& frame)
{
    for (const auto& page : _pages)
    {
        const auto shown = std::ranges::find(frame.pages, page->serial, &Shown::serial);
        if (page->view && shown != frame.pages.end() && shown->part)
        {
            const auto edge = page->content->program ? 0.0f : 1.0f;
            page->view->Surface().MoveTo({ (shown->left - shown->part->left) * frame.cell.width / frame.scale + edge,
                                           (std::max(shown->top, 0) - shown->part->top) * frame.cell.height / frame.scale + edge });
        }
    }
}

#pragma endregion

#pragma region Pointer and keyboard

std::optional<WF::Rect> InlinePages::_rectOf(const Page& page)
{
    const auto frame = _now();
    const auto shown = std::ranges::find(frame.pages, page.serial, &Shown::serial);
    if (shown == frame.pages.end() || !shown->part || shown->covered)
    {
        return std::nullopt;
    }
    return WF::Rect{ shown->left * frame.cell.width / frame.scale,
                     std::max(shown->top, 0) * frame.cell.height / frame.scale,
                     shown->part->columns * frame.cell.width / frame.scale,
                     shown->part->rows * frame.cell.height / frame.scale };
}

// The page on top there, if it is one that can be used.
std::shared_ptr<InlinePages::Page> InlinePages::_at(const WF::Point point)
{
    std::shared_ptr<Page> found;
    for (const auto& page : _pages)
    {
        if (usable(*page) && (!found || WUXC::Canvas::GetZIndex(page->frame) > WUXC::Canvas::GetZIndex(found->frame)))
        {
            if (const auto rect = _rectOf(*page); rect && RectHelper::Contains(*rect, point))
            {
                found = page;
            }
        }
    }
    return found;
}

void InlinePages::_hover(const std::shared_ptr<Page>& page)
{
    if (!page && _under.expired())
    {
        return;
    }
    const auto rect = page ? _rectOf(*page) : std::nullopt;
    if (_under.lock() != page || !rect)
    {
        _under = rect ? page : nullptr;
        // A program has its own way to close what it shows.
        _owner.Hover(rect && !page->content->program ? std::optional{ Hovered{ page->content, page->view ? page->view->Address() : std::wstring{}, *rect } } : std::nullopt);
    }
}

void InlinePages::_pointerGone(const WUXI::PointerRoutedEventArgs& args)
{
    if (const auto under = _under.lock(); under && under->view)
    {
        under->view->Surface().PointerLeft(args);
    }
    _hover(nullptr);
}

bool InlinePages::PointerMoved(const WUXI::PointerRoutedEventArgs& args)
{
    if ((_terminalPressed || !_pressed.expired()) && !anyButton(args))
    {
        // It was let go where nobody told us, as at the end of a drag to another program.
        _terminalPressed = false;
        _pressed.reset();
    }
    if (const auto pressed = _pressed.lock(); pressed && pressed->view)
    {
        pressed->view->Surface().PointerMoved(args);
        return true;
    }
    const auto layer = _layer.get();
    if (_pages.empty() || _terminalPressed || !layer)
    {
        return false;
    }
    const auto page = _at(args.GetCurrentPoint(layer).Position());
    if (page != _under.lock())
    {
        _pointerGone(args);
    }
    if (!page)
    {
        return false;
    }
    _setBounds(_now());
    page->view->Surface().PointerMoved(args);
    _hover(page);
    return true;
}

bool InlinePages::PointerPressed(const WUXI::PointerRoutedEventArgs& args)
{
    const auto layer = _layer.get();
    const auto page = _pages.empty() || !layer ? nullptr : _at(args.GetCurrentPoint(layer).Position());
    if (!page)
    {
        _terminalPressed = true;
        _pressed.reset();
        _focusNext.clear();
        ReturnFocus();
        return false;
    }
    _pressed = page;
    _setBounds(_now());
    page->view->Surface().PointerPressed(args);
    return true;
}

bool InlinePages::PointerReleased(const WUXI::PointerRoutedEventArgs& args)
{
    _terminalPressed = false;
    const auto pressed = _pressed.lock();
    _pressed.reset();
    if (!pressed || !pressed->view)
    {
        return false;
    }
    pressed->view->Surface().PointerReleased(args);
    return true;
}

// Scrolling goes on through a page that comes under the pointer. Once somebody clicked in
// it, the wheel is the page's. A program that shows one doesn't print on, so there it always is.
bool InlinePages::PointerWheel(const WUXI::PointerRoutedEventArgs& args)
{
    const auto layer = _layer.get();
    const auto page = _pages.empty() || !layer ? nullptr : _at(args.GetCurrentPoint(layer).Position());
    if (!page || (!page->view->HasFocus() && !page->content->program))
    {
        return false;
    }
    page->view->Surface().PointerWheel(args);
    return true;
}

void InlinePages::PointerLeft(const WUXI::PointerRoutedEventArgs& args)
{
    if (!_pages.empty() && _pressed.expired())
    {
        _pointerGone(args);
    }
}

bool InlinePages::TakeFocus()
{
    std::shared_ptr<Page> first;
    auto top = 0.0f;
    for (const auto& page : _pages)
    {
        if (const auto rect = usable(*page) ? _rectOf(*page) : std::nullopt; rect && (!first || rect->Y < top))
        {
            first = page;
            top = rect->Y;
        }
    }
    if (first)
    {
        first->view->TakeFocus();
    }
    return first != nullptr;
}

bool InlinePages::ResumeFocus()
{
    return std::ranges::any_of(_pages, [](const auto& page) { return page->view && page->view->ResumeFocus(); });
}

bool InlinePages::HasFocus() const
{
    return std::ranges::any_of(_pages, [](const auto& page) { return page->view && page->view->HasFocus(); });
}

bool InlinePages::ReturnFocus()
{
    for (const auto& page : _pages)
    {
        if (page->view && page->view->HasFocus())
        {
            page->view->ReturnFocus();
            return true;
        }
    }
    return false;
}

#pragma endregion
