// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Popping a pane out into a small window that stays on top, and putting it back.
//
// The program moves the same way a pane moves to any other window, by the id of
// its content. What is new is that a PoppedOutPaneContent keeps its place. So
// there are always two pages in this: the one the pane belongs to, and the one
// in the small window (_poppedOut).

#include "pch.h"
#include "TerminalPage.h"
#include "PoppedOutPaneContent.h"
#include "Tab.h"
#include "ActivityCause.h"
#include "ActivityRecord.h"
#include "../../types/inc/utils.hpp"

#include <LibraryResources.h>

using namespace winrt::Microsoft::Terminal::Control;
using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt
{
    namespace WUX = Windows::UI::Xaml;
}

// How close to the top edge the pointer has to be for the bar to show.
static constexpr double BarReach{ 40 };
static constexpr std::chrono::seconds BarShownAtFirst{ 4 };

namespace winrt::TerminalApp::implementation
{
    static void _recordPaneMove(const std::shared_ptr<Pane>& pane, const uint64_t windowId) noexcept
    try
    {
        namespace AL = ::Microsoft::Terminal::ActivityLog;
        if (AL::Enabled())
        {
            AL::Entry entry;
            entry.kind = AL::Kind::PaneMove;
            entry.windowId = windowId;
            entry.paneId = pane->Id();
            ::TerminalApp::ActivityRecord::DescribeContent(entry, pane->GetContent());
            ::TerminalApp::ActivityRecord::ApplyCause(entry, ::TerminalApp::ActivityCause::Current());
            AL::Record(entry);
        }
    }
    CATCH_LOG()

    std::pair<winrt::com_ptr<Tab>, std::shared_ptr<Pane>> TerminalPage::_FindPaneWith(const IPaneContent& content) const
    {
        for (const auto& tab : _tabs)
        {
            const auto tabImpl{ _GetTabImpl(tab) };
            if (const auto root{ tabImpl ? tabImpl->GetRootPane() : nullptr })
            {
                std::shared_ptr<Pane> found;
                root->WalkTree([&](const auto& pane) {
                    if (pane->GetContent() == content)
                    {
                        found = pane;
                    }
                });
                if (found)
                {
                    return { tabImpl, found };
                }
            }
        }
        return {};
    }

    // Method Description:
    // - The place this window's program was popped out of. Nothing for any other
    //   window, and nothing once that place is gone.
    winrt::com_ptr<PoppedOutPaneContent> TerminalPage::_OwnPlace() const
    {
        return _poppedOut ? PoppedOutPaneContent::Find(_poppedOutContentId) : nullptr;
    }

    // Method Description:
    // - The page a popped out pane belongs to. A small window has room for that
    //   pane only, so a new tab opens there instead.
    winrt::com_ptr<TerminalPage> TerminalPage::_HomeOfPoppedOut() const
    {
        winrt::com_ptr<TerminalPage> page;
        const auto place{ _OwnPlace() };
        if (const auto home{ place ? place->Home() : nullptr })
        {
            page.copy_from(winrt::get_self<TerminalPage>(home));
        }
        return page;
    }

    // Method Description:
    // - Moves the active pane to a small window that stays on top, and leaves
    //   something in its place.
    // Return Value:
    // - false if the active pane isn't one that can.
    bool TerminalPage::_PopOutPane()
    {
        const auto tab{ _GetFocusedTabImpl() };
        const auto pane{ tab ? tab->GetActivePane() : nullptr };
        const auto control{ pane ? pane->GetTerminalControl() : nullptr };
        const auto program{ pane ? pane->GetContent().try_as<winrt::TerminalApp::TerminalPaneContent>() : nullptr };
        const auto handle{ control ? _manager.TryLookupCore(control.ContentId()) : nullptr };
        if (_poppedOut || !program || !handle || _HeldByTmux(tab))
        {
            return false;
        }

        ::TerminalApp::ActivityCause::Scope scope{ { .detail = L"to a small window on top", .moving = true } };
        _recordPaneMove(pane, _WindowProperties.WindowId());

        auto startupActions{ pane->BuildStartupActions(0, 1, BuildStartupKind::MovePane) };
        _DetachPaneFromWindow(pane);

        const auto place{ winrt::make_self<PoppedOutPaneContent>(program, handle, winrt::make_weak(winrt::TerminalApp::TerminalPage{ *this })) };
        tab->ReplacePaneContent(pane, place.as<IPaneContent>());
        try
        {
            _MoveContent(std::move(startupActions.args), L"new", 0, std::nullopt, true);
        }
        catch (...)
        {
            LOG_CAUGHT_EXCEPTION();
            PutPaneBack(*place, false);
        }
        return true;
    }

    // Method Description:
    // - Brings a popped out program back to the place kept for it here.
    // Arguments:
    // - show: go to the pane and bring its window to the front.
    bool TerminalPage::PutPaneBack(PoppedOutPaneContent& place, const bool show)
    {
        winrt::com_ptr<PoppedOutPaneContent> strong;
        strong.copy_from(&place);
        const auto program{ place.Program() };
        const auto window{ place.Window() };
        const auto [tab, pane]{ _FindPaneWith(strong.as<IPaneContent>()) };
        if (!program || !pane)
        {
            return false;
        }

        ::TerminalApp::ActivityCause::Scope scope{ { .detail = L"back from its small window", .moving = true } };

        const auto control{ program.GetTermControl() };
        const auto contentId{ control.ContentId() };
        auto profile{ _settings.FindProfile(program.GetProfile().Guid()) };
        if (!profile)
        {
            profile = program.GetProfile();
        }

        place.Leave();
        if (window)
        {
            _manager.Detach(control);
        }
        const auto back{ _AttachControlToContent(contentId) };
        if (!back)
        {
            return false;
        }
        tab->ReplacePaneContent(pane, winrt::make<TerminalPaneContent>(profile, _terminalSettingsCache, back));
        _recordPaneMove(pane, _WindowProperties.WindowId());

        if (window)
        {
            winrt::get_self<TerminalPage>(window)->_LosePoppedOutPane(program);
        }

        if (show)
        {
            if (const auto id{ pane->Id() })
            {
                tab->FocusPane(*id);
            }
            _SetFocusedTab(*tab);
            SummonWindowRequested.raise(*this, nullptr);
        }
        return true;
    }

    // Method Description:
    // - Brings back every program that was popped out of this tab. For when the
    //   tab goes to another window, where nothing could find its way back.
    void TerminalPage::_BringPanesHome(const winrt::com_ptr<Tab>& tab)
    {
        std::vector<winrt::com_ptr<PoppedOutPaneContent>> places;
        if (const auto root{ tab ? tab->GetRootPane() : nullptr })
        {
            root->WalkTree([&](const auto& pane) {
                if (auto place{ PoppedOutPaneContent::Find(pane->GetContent()) })
                {
                    places.emplace_back(std::move(place));
                }
            });
        }
        for (const auto& place : places)
        {
            PutPaneBack(*place, false);
        }
    }

    void TerminalPage::_BringAllPanesHome()
    {
        for (const auto& tab : wil::to_vector(_tabs))
        {
            _BringPanesHome(_GetTabImpl(tab));
        }
    }

    // Method Description:
    // - The program of this small window is back where it belongs. Its pane goes,
    //   and the window with it.
    void TerminalPage::_LosePoppedOutPane(const winrt::TerminalApp::TerminalPaneContent& program)
    {
        if (const auto [tab, pane]{ _FindPaneWith(program) }; pane)
        {
            tab->DetachPane(pane);
        }
        if (_tabs.Size() != 0)
        {
            // Something else is open here, so from now on it is like any window.
            _poppedOut = false;
            PoppedOutBar().Visibility(WUX::Visibility::Collapsed);
            SetFocusMode(false);
        }
    }

    // Method Description:
    // - The place of this window's program was closed, and the program goes with it.
    void TerminalPage::ClosePoppedOutPane(const winrt::TerminalApp::TerminalPaneContent& program)
    {
        if (const auto [tab, pane]{ _FindPaneWith(program) }; pane)
        {
            pane->Close();
        }
    }

    // Method Description:
    // - A program that has a place kept somewhere was put into a pane here.
    void TerminalPage::_PoppedOutPaneArrived(const uint64_t contentId, const winrt::TerminalApp::TerminalPaneContent& program)
    {
        const auto place{ PoppedOutPaneContent::Find(contentId) };
        if (!place)
        {
            return;
        }
        if (!_poppedOut)
        {
            // It was sent on to some other window, and stays there.
            place->LeaveAndClose();
            return;
        }
        _poppedOutContentId = contentId;
        place->Arrived(program, winrt::make_weak(winrt::TerminalApp::TerminalPage{ *this }));
        _SetUpPoppedOutBar();
    }

    // Method Description:
    // - A window without a frame needs something to move it by. The bar is out of
    //   the way unless the pointer is at the top edge.
    void TerminalPage::_SetUpPoppedOutBar()
    {
        if (_poppedOutBarTimer)
        {
            return;
        }

        const auto show = [weak = get_weak()](const bool visible) {
            if (const auto page{ weak.get() })
            {
                if (visible)
                {
                    const auto tab{ page->_GetFocusedTab() };
                    page->PoppedOutTitle().Text(tab ? tab.Title() : page->Title());
                }
                page->PoppedOutBar().Visibility(visible ? WUX::Visibility::Visible : WUX::Visibility::Collapsed);
            }
        };

        // Seen once, it is found again.
        show(true);
        _poppedOutBarTimer = WUX::DispatcherTimer{};
        _poppedOutBarTimer.Interval(BarShownAtFirst);
        _poppedOutBarTimer.Tick([show, weak = get_weak()](auto&&, auto&&) {
            if (const auto page{ weak.get() })
            {
                page->_poppedOutBarTimer.Stop();
                show(page->_poppedOutBarHovered);
            }
        });
        _poppedOutBarTimer.Start();

        const auto root{ Root() };
        root.AddHandler(WUX::UIElement::PointerMovedEvent(),
                        winrt::box_value(WUX::Input::PointerEventHandler{ [show, weak = get_weak()](auto&&, const WUX::Input::PointerRoutedEventArgs& args) {
                            const auto page{ weak.get() };
                            if (!page || page->_poppedOutDrag)
                            {
                                return;
                            }
                            const auto reached = page->_OwnPlace() && args.GetCurrentPoint(page->Root()).Position().Y < BarReach;
                            if (reached != page->_poppedOutBarHovered)
                            {
                                page->_poppedOutBarHovered = reached;
                                page->_poppedOutBarTimer.Stop();
                                show(reached);
                            }
                        } }),
                        true);
        root.AddHandler(WUX::UIElement::PointerExitedEvent(),
                        winrt::box_value(WUX::Input::PointerEventHandler{ [show, weak = get_weak()](auto&&, const WUX::Input::PointerRoutedEventArgs& args) {
                            const auto page{ weak.get() };
                            // Raised for everything inside as well.
                            if (page && !page->_poppedOutDrag && page->_poppedOutBarHovered)
                            {
                                const auto at{ args.GetCurrentPoint(page->Root()).Position() };
                                if (at.X <= 0 || at.Y <= 0 || at.X >= page->Root().ActualWidth() - 1)
                                {
                                    page->_poppedOutBarHovered = false;
                                    show(false);
                                }
                            }
                        } }),
                        true);

        // Moved here rather than by Windows: the pointer is captured by the XAML
        // island, and a window without a caption has nothing to be dragged by.
        const auto bar{ PoppedOutBar() };
        bar.PointerPressed([weak = get_weak()](const auto& sender, const WUX::Input::PointerRoutedEventArgs& args) {
            const auto page{ weak.get() };
            POINT cursor;
            RECT rect;
            if (page && page->_hostingHwnd && args.GetCurrentPoint(nullptr).Properties().IsLeftButtonPressed() &&
                GetCursorPos(&cursor) && GetWindowRect(*page->_hostingHwnd, &rect) &&
                sender.template as<WUX::UIElement>().CapturePointer(args.Pointer()))
            {
                page->_poppedOutDrag = POINT{ cursor.x - rect.left, cursor.y - rect.top };
                args.Handled(true);
            }
        });
        bar.PointerMoved([weak = get_weak()](auto&&, auto&&) {
            const auto page{ weak.get() };
            POINT cursor;
            if (page && page->_poppedOutDrag && GetCursorPos(&cursor))
            {
                SetWindowPos(*page->_hostingHwnd, nullptr, cursor.x - page->_poppedOutDrag->x, cursor.y - page->_poppedOutDrag->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        });
        bar.PointerReleased([](const auto& sender, const WUX::Input::PointerRoutedEventArgs& args) {
            sender.template as<WUX::UIElement>().ReleasePointerCapture(args.Pointer());
        });
        bar.PointerCaptureLost([weak = get_weak()](auto&&, auto&&) {
            if (const auto page{ weak.get() })
            {
                page->_poppedOutDrag.reset();
                page->_FocusCurrentTab(false);
            }
        });

        PoppedOutPutBack().Click([weak = get_weak()](auto&&, auto&&) {
            // Later: it closes this window.
            if (const auto page{ weak.get() })
            {
                page->Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak]() {
                    if (const auto strongPage{ weak.get() })
                    {
                        strongPage->_PutOwnPaneBack();
                    }
                });
            }
        });
    }

    // Method Description:
    // - Puts this small window's program back where it came from.
    // Return Value:
    // - false if this isn't such a window, or there is no such place anymore.
    bool TerminalPage::_PutOwnPaneBack()
    {
        const auto place{ _OwnPlace() };
        const auto home{ place ? place->Home() : nullptr };
        return home && winrt::get_self<TerminalPage>(home)->PutPaneBack(*place, true);
    }

    void TerminalPage::_HandlePopOutPane(const winrt::Windows::Foundation::IInspectable& /*sender*/, const ActionEventArgs& args)
    {
        if (_poppedOut)
        {
            args.Handled(_PutOwnPaneBack());
            return;
        }

        // Asked for once more, with the place itself in focus.
        const auto tab{ _GetFocusedTabImpl() };
        const auto pane{ tab ? tab->GetActivePane() : nullptr };
        if (const auto place{ pane ? PoppedOutPaneContent::Find(pane->GetContent()) : nullptr })
        {
            args.Handled(PutPaneBack(*place, true));
            return;
        }
        args.Handled(_PopOutPane());
    }
}
