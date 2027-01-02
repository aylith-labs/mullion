// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Asking before a program outside does something, as far as it concerns a
// window (doc/control-pipe.md, "Asking first"): the badge in the tab row, what
// hangs from it, the marks on the tabs, and the notification. WindowEmperor says
// when something changed and which window shows the questions; what they look
// like and how they are answered is OutsidePanel.

#include "pch.h"
#include "TerminalPage.h"

#include "AppLogic.h"
#include "CrashRecovery.h"
#include "DesktopNotification.h"
#include "OutsidePanel.h"
#include "TabRowControl.h"

using namespace winrt;
using namespace winrt::Microsoft::Terminal::Settings::Model;
using namespace winrt::Windows::UI::Xaml;

namespace winrt::TerminalApp::implementation
{
    // One notification about questions, which the next one replaces.
    static constexpr std::wstring_view NoticeTag{ L"outside-control" };

    void TerminalPage::OutsideControlChanged(const bool asks, const bool leads)
    {
        if (!_tabRow)
        {
            return;
        }
        const auto tabRow = winrt::get_self<TabRowControl>(_tabRow);
        if (!asks)
        {
            if (_outside)
            {
                _outside->Close();
                uint32_t at = 0;
                if (Root().Children().IndexOf(_outside->Root(), at))
                {
                    Root().Children().RemoveAt(at);
                }
                _outside.reset();
                _outsideLayout.revoke();
                _outsideTabAsked(0);
                tabRow->OutsideButton().Visibility(Visibility::Collapsed);
            }
            return;
        }

        const auto control = OutsideControl::SharedInstance();
        if (!_outside)
        {
            _makeOutside(control);
        }
        _outside->Lead(leads && !_poppedOut);
        _outside->Refresh();
        _markTypedTabs(control);
        _drawOutsideBadge();
    }

    void TerminalPage::_makeOutside(const OutsideControl& control)
    {
        const auto weakThis = get_weak();
        const auto onPage = [weakThis](auto action) {
            return [weakThis, action](auto&&... args) {
                if (const auto page = weakThis.get())
                {
                    action(*page, std::forward<decltype(args)>(args)...);
                }
            };
        };

        OutsidePanel::Host host;
        host.goToTab = [](uint64_t tab) {
            // The question may be about a tab in another window.
            for (const auto& weak : _outsidePages)
            {
                if (const auto page = weak.get(); page && page->OutsideControlGoToTab(tab))
                {
                    break;
                }
            }
        };
        host.leads = [](const OutsideOrigin& origin) { return _outsideWayTo(origin).has_value(); };
        host.follow = [](const OutsideOrigin& origin) { _outsideFollow(origin); };
        host.openSettings = onPage([](TerminalPage& page) { page._OpenSettingsAt(L"outsideControl", {}); });
        host.openActivity = onPage([](TerminalPage& page, const winrt::hstring& program) { page._OpenSettingsAt(L"outsideActivity", program); });
        host.focusTerminal = onPage([](TerminalPage& page) { page._FocusCurrentTab(true); });
        host.shortcut = [weakThis]() -> winrt::hstring {
            const auto page = weakThis.get();
            const auto chord = page ? page->_settings.ActionMap().GetKeyBindingForAction(L"Terminal.OpenOutsideControl") : nullptr;
            return chord ? KeyChordSerialization::ToString(chord) : winrt::hstring{};
        };
        host.changed = onPage([](TerminalPage& page) { page._outsideDrawn(); });
        host.inFront = [weakThis]() -> std::optional<bool> {
            const auto page = weakThis.get();
            const auto front = GetForegroundWindow();
            if (!page || !page->_hostingHwnd || !front)
            {
                return std::nullopt;
            }
            return GetAncestor(front, GA_ROOT) == *page->_hostingHwnd;
        };

        _outside = OutsidePanel::Panel::Make(control, std::move(host));
        _outside->Active(_activated);
        std::erase_if(_outsidePages, [](const auto& weak) { return !weak.get(); });
        _outsidePages.push_back(weakThis);

        // What was typed before this window was there doesn't mark its tabs.
        const auto entries = control.Activity();
        _outsideMarked = entries.Size() != 0 ? entries.GetAt(0).Id() : 0;

        // On top of everything else in the page, whatever rows and columns the
        // position of the tabs gives it.
        const auto panel = _outside->Root();
        Controls::Grid::SetRow(panel, 0);
        Controls::Grid::SetColumn(panel, 0);
        Controls::Grid::SetRowSpan(panel, 3);
        Controls::Grid::SetColumnSpan(panel, 3);
        Controls::Canvas::SetZIndex(panel, 1);
        Root().Children().Append(panel);

        const auto tabRow = winrt::get_self<TabRowControl>(_tabRow);
        // The list this one replaces.
        tabRow->ShowPipeActivity(false);

        if (!std::exchange(_outsideWired, true))
        {
            const auto badge = tabRow->OutsideButton();
            badge.Click(onPage([](TerminalPage& page, auto&&, auto&&) {
                if (page._outside)
                {
                    page._outside->ToggleList();
                    page._drawOutsideBadge();
                }
            }));
            badge.ActualThemeChanged(onPage([](TerminalPage& page, auto&&, auto&&) {
                page._outsideBadge.reset();
                page._drawOutsideBadge();
            }));

            // The list closes like a flyout would. A question stays, unless its time
            // is over. The click itself goes where it was going.
            const auto elsewhere = [onPage](bool inTabRow) {
                return winrt::box_value(Input::PointerEventHandler{ onPage([inTabRow](TerminalPage& page, auto&&, const Input::PointerRoutedEventArgs& e) {
                    if (!page._outside)
                    {
                        return;
                    }
                    const auto root = page._outside->Root().try_as<DependencyObject>();
                    const auto button = winrt::get_self<TabRowControl>(page._tabRow)->OutsideButton().try_as<DependencyObject>();
                    for (auto at = e.OriginalSource().try_as<DependencyObject>(); at; at = Media::VisualTreeHelper::GetParent(at))
                    {
                        if (at == root || at == button || (!inTabRow && at == page._tabRow.try_as<DependencyObject>()))
                        {
                            return;
                        }
                    }
                    if (page._outside->IsListOpen())
                    {
                        page._outside->CloseList();
                    }
                    else
                    {
                        page._outside->PressedElsewhere();
                    }
                }) });
            };
            Root().AddHandler(UIElement::PointerPressedEvent(), elsewhere(false), true);
            // In the title bar it is no child of the page.
            _tabRow.AddHandler(UIElement::PointerPressedEvent(), elsewhere(true), true);
            // On its way to the terminal, which gets it all the same.
            Root().AddHandler(UIElement::PreviewKeyDownEvent(), winrt::box_value(Input::KeyEventHandler{ onPage([](TerminalPage& page, auto&&, const Input::KeyRoutedEventArgs& e) {
                                  using winrt::Windows::System::VirtualKey;
                                  switch (e.OriginalKey())
                                  {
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
                                      // The start of a shortcut, maybe the one that leads into the card.
                                      return;
                                  default:
                                      break;
                                  }
                                  if (page._outside)
                                  {
                                      page._outside->PressedElsewhere();
                                  }
                              }) }),
                              true);
        }
    }

    // The panel was drawn anew: it may have come, gone, or be about another tab.
    void TerminalPage::_outsideDrawn()
    {
        if (!_outside)
        {
            return;
        }
        const auto shown = _outside->Root().Visibility() == Visibility::Visible;
        if (!shown)
        {
            _outsideLayout.revoke();
        }
        else if (!_outsideLayout)
        {
            // The badge moves with every tab that comes and goes.
            _outsideLayout = Root().LayoutUpdated(winrt::auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
                if (const auto page = weakThis.get())
                {
                    page->_placeOutside();
                }
            });
            _placeOutside();
        }
        _outsideTabAsked(shown ? _outside->TabAsked() : 0);
        _drawOutsideBadge();
    }

    void TerminalPage::_placeOutside()
    {
        if (!_outside)
        {
            return;
        }
        const auto root = Root();
        OutsidePanel::Place place;
        // Without a tab row, in full screen or focus mode, it hangs from the top.
        place.badge = 32;
        place.width = root.ActualWidth();
        place.height = root.ActualHeight();
        try
        {
            const auto button = winrt::get_self<TabRowControl>(_tabRow)->OutsideButton();
            if (_tabRow.Visibility() == Visibility::Visible && button.ActualWidth() > 0)
            {
                const auto boundsOf = [&](const FrameworkElement& element) {
                    return element.TransformToVisual(root).TransformBounds({ 0, 0, gsl::narrow_cast<float>(element.ActualWidth()), gsl::narrow_cast<float>(element.ActualHeight()) });
                };
                const auto badge = boundsOf(button);
                // In a strip at the side the row is the whole side.
                const auto row = _TabStripIsVertical() ? badge : boundsOf(_tabRow);
                place.badge = std::round(badge.X);
                place.up = badge.Y + badge.Height / 2 > place.height / 2;
                place.edge = std::max(0.0, std::round(place.up ? place.height - row.Y : row.Y + row.Height));
            }
        }
        CATCH_LOG();
        _outside->MoveTo(place);
    }

    void TerminalPage::_drawOutsideBadge()
    {
        if (!_outside)
        {
            return;
        }
        const auto control = OutsideControl::SharedInstance();
        const auto button = winrt::get_self<TabRowControl>(_tabRow)->OutsideButton();
        const auto badge = OutsidePanel::BadgeOf(control, _outside->IsListOpen());
        if (button.Visibility() != Visibility::Visible)
        {
            // A Mullion that nothing outside drives looks like it always did.
            if (badge.kind == OutsidePanel::BadgeKind::Quiet && _outside->Root().Visibility() != Visibility::Visible && control.Activity().Size() == 0)
            {
                return;
            }
            button.Visibility(Visibility::Visible);
        }
        if (!_outsideBadge || *_outsideBadge != badge)
        {
            _outsideBadge = badge;
            OutsidePanel::PaintBadge(button, OutsideParts::Kit{ button.ActualTheme() }, badge);
        }
    }

    // The line under the tab a question is about, unless that is the open one.
    void TerminalPage::_outsideTabAsked(const uint64_t id)
    {
        const auto open = _GetFocusedTabImpl();
        for (const auto& tab : _tabs)
        {
            if (const auto tabImpl = _GetTabImpl(tab))
            {
                tabImpl->OutsideAsks(id != 0 && tabImpl->OutsideId() == id && tabImpl != open);
            }
        }
    }

    // A tab that was typed into says so until somebody opens it.
    void TerminalPage::_markTypedTabs(const OutsideControl& control)
    {
        const auto entries = control.Activity();
        if (entries.Size() == 0)
        {
            return;
        }
        const auto before = std::exchange(_outsideMarked, entries.GetAt(0).Id());
        std::unordered_map<uint64_t, winrt::hstring> typed;
        for (const auto& entry : entries)
        {
            if (entry.Id() <= before)
            {
                break;
            }
            const auto request = entry.Request();
            if (entry.Ok() && request.Tab() != 0 && (request.Kind() == OutsideKind::Type || request.AlsoTypes()))
            {
                typed.emplace(request.Tab(), OutsideParts::Plain(RS_(L"OutsideControl_TypedHere"), { OutsideParts::NameOf(entry.Name(), entry.Client().Host()) }));
            }
        }
        if (typed.empty())
        {
            return;
        }
        const auto open = _GetFocusedTabImpl();
        for (const auto& tab : _tabs)
        {
            const auto tabImpl = _GetTabImpl(tab);
            // What was typed into the open one is there to see.
            const auto found = tabImpl && tabImpl != open ? typed.find(tabImpl->OutsideId()) : typed.end();
            if (found != typed.end())
            {
                tabImpl->OutsideTyped(found->second);
            }
        }
    }

    bool TerminalPage::HasOutsideTab(const uint64_t id) const
    {
        for (const auto& tab : _tabs)
        {
            if (const auto tabImpl = _GetTabImpl(tab); tabImpl && tabImpl->OutsideId() == id)
            {
                return true;
            }
        }
        return false;
    }

    // Leads to the tab. Says nothing about the question, which stays.
    bool TerminalPage::OutsideControlGoToTab(const uint64_t id)
    {
        for (uint32_t i = 0; i < _tabs.Size(); ++i)
        {
            if (const auto tabImpl = _GetTabImpl(_tabs.GetAt(i)); tabImpl && tabImpl->OutsideId() == id)
            {
                if (!_activated)
                {
                    SummonWindowRequested.raise(nullptr, nullptr);
                }
                _SelectTab(i);
                return true;
            }
        }
        return false;
    }

    // Where who started a request can be found: a pane of this Mullion, else a page.
    // Nothing: nowhere, so its name is no link.
    std::optional<TerminalPage::OutsideWay> TerminalPage::_outsideWayTo(const OutsideOrigin& origin)
    {
        if (!origin.Session.empty())
        {
            for (const auto& weak : _outsidePages)
            {
                const auto page = weak.get();
                if (!page)
                {
                    continue;
                }
                std::optional<OutsideWay> way;
                page->_controlPipeForEachTerminalPane([&](uint32_t tab, uint32_t pane, const winrt::guid& session) {
                    if (!way && session != winrt::guid{} && winrt::to_hstring(session) == origin.Session)
                    {
                        way = OutsideWay{ weak, tab, pane };
                    }
                });
                if (way)
                {
                    return way;
                }
            }
        }
        // Only what the model lets through, and only if something would open it.
        const std::wstring_view url{ origin.Url };
        if (url.starts_with(L"https://") ||
            (url.starts_with(L"stith:") && RegGetValueW(HKEY_CLASSES_ROOT, L"stith", L"URL Protocol", RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS))
        {
            return OutsideWay{};
        }
        return std::nullopt;
    }

    // Only ever by a click. It says nothing about the question, which stays.
    void TerminalPage::_outsideFollow(const OutsideOrigin& origin)
    {
        const auto way = _outsideWayTo(origin);
        if (!way)
        {
            return;
        }
        if (const auto page = way->page.get())
        {
            if (!page->_activated)
            {
                page->SummonWindowRequested.raise(nullptr, nullptr);
            }
            page->ControlPipeFocusPane(way->tab, way->pane);
            return;
        }
        const std::wstring_view url{ origin.Url };
        if (url.starts_with(L"stith:"))
        {
            // It may ask to bring the tab with that session to the front. That is this click.
            OutsideControl::SharedInstance().ExpectFocus();
        }
        ShellExecuteW(nullptr, nullptr, origin.Url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    // No buttons: whatever a notification is pressed for by accident, it never
    // answers. Pressing it brings this window forward, and there the question is.
    void TerminalPage::OutsideControlNotify()
    {
        const auto questions = OutsideControl::SharedInstance().Questions();
        if (questions.Size() == 0)
        {
            DesktopNotification::Withdraw(winrt::hstring{ NoticeTag });
            return;
        }
        const auto notice = OutsidePanel::NoticeOf(questions.GetAt(questions.Size() - 1));
        const DesktopNotificationArgs args{
            .Title = notice.title,
            .Message = notice.text,
            .Tag = winrt::hstring{ NoticeTag },
            .Detail = notice.reason,
            // It can't be said again later: the question is over by then.
            .Always = true,
        };
        DesktopNotification::SendNotification(args, [weakThis = get_weak(), dispatcher = Dispatcher()]() {
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weakThis]() {
                if (const auto page = weakThis.get())
                {
                    page->SummonWindowRequested.raise(nullptr, nullptr);
                }
            });
        });
    }

    // The question that Settings shows on request. It is about a tab of its own:
    // a test that is allowed types for real, and in any other tab that could be
    // a message to an agent at work.
    safe_void_coroutine TerminalPage::OutsideTest()
    {
        if (::TerminalApp::CrashRecovery::IsSettingsOnly())
        {
            // The tabs are in another process.
            if (const auto logic = AppLogic::Current())
            {
                logic->OutsideTestRequested.raise(nullptr, nullptr);
            }
            co_return;
        }

        const auto weakThis = get_weak();
        const auto dispatcher = Dispatcher();
        if (!_outside)
        {
            co_return;
        }

        std::vector<uint64_t> before;
        for (const auto& tab : _tabs)
        {
            if (const auto tabImpl = _GetTabImpl(tab))
            {
                before.push_back(tabImpl->OutsideId());
            }
        }
        if (FAILED(_OpenNewTab(NewTerminalArgs{})))
        {
            co_return;
        }
        winrt::Microsoft::Terminal::Control::TermControl control{ nullptr };
        OutsideTicket ticket{ nullptr };
        static constexpr std::wstring_view text{ L"echo hello\r" };
        for (const auto& tab : _tabs)
        {
            const auto tabImpl = _GetTabImpl(tab);
            if (!tabImpl || std::find(before.begin(), before.end(), tabImpl->OutsideId()) != before.end())
            {
                continue;
            }
            control = tabImpl->GetActiveTerminalControl();
            const auto connection = control ? control.Connection() : nullptr;
            if (connection)
            {
                ticket = OutsideControl::SharedInstance().AskTest(tabImpl->OutsideId(), winrt::to_hstring(connection.SessionId()), tabImpl->Title(), text, RS_(L"OutsideControl_TestReason"), RS_(L"OutsideControl_TestWhere"));
            }
            break;
        }
        if (!ticket)
        {
            // Opened elevated, in a window of its own.
            co_return;
        }

        co_await winrt::resume_on_signal(reinterpret_cast<HANDLE>(ticket.Event()));
        co_await wil::resume_foreground(dispatcher);
        if (!ticket.Allowed())
        {
            co_return;
        }
        const auto page = weakThis.get();
        const auto connection = page ? control.Connection() : nullptr;
        const auto runs = connection && connection.State() == winrt::Microsoft::Terminal::TerminalConnection::ConnectionState::Connected;
        if (runs)
        {
            control.WriteInputStringWithoutBroadcast(text, winrt::Microsoft::Terminal::Control::WriteInputStringType::Raw);
        }
        ticket.Completed(runs, runs ? L"ok" : L"disconnected");
    }

    // Onto the question, never onto one of its buttons. Without one, the list.
    void TerminalPage::_HandleOpenOutsideControl(const IInspectable& /*sender*/,
                                                 const ActionEventArgs& args)
    {
        if (!_outside)
        {
            return;
        }
        if (_outside->Root().Visibility() != Visibility::Visible)
        {
            _outside->ToggleList();
            _drawOutsideBadge();
        }
        // The menu this came from gives the keyboard back to the tab as it closes.
        const auto menu = _newTabButton ? _newTabButton.Flyout() : nullptr;
        _outsideAfterMenuWanted = menu && menu.IsOpen();
        args.Handled(_outside->TakeFocus());
    }

    void TerminalPage::_outsideAfterMenu()
    {
        if (!std::exchange(_outsideAfterMenuWanted, false))
        {
            return;
        }
        Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Low, [weakThis = get_weak()]() {
            if (const auto page = weakThis.get(); page && page->_outside)
            {
                page->_outside->TakeFocus();
            }
        });
    }
}
