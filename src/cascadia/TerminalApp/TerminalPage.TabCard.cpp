// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The card shown when the pointer rests on a tab. It has two parts, and either
// one is reason enough to show it:
//
// - A live picture of the tab's panes, for a tab that is not the selected one.
//   It opens at once. The tabPicture settings turn it off, time it and size it.
// - The agent session in the tab: what a hovered stith:// link shows. Offered
//   while the stith integration is on, and added when the session is known.
//
// A tab with neither keeps its plain tooltip.
//
// The card is a stack of parts in one frame, built by TabCard::BuildFrame. The
// session is drawn by LinkPreviewPaneContent, the same view the link preview pane
// uses, so a field or a tab added to the integration shows up here by itself.

#include "pch.h"
#include "TerminalPage.h"
#include "LinkPreviewPaneContent.h"
#include "PaneSessionCapture.h"
#include "Tab.h"
#include "../../types/inc/utils.hpp"

#include <LibraryResources.h>

using namespace winrt::Microsoft::Terminal::Settings::Model;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
    namespace WUXC = Windows::UI::Xaml::Controls;
    namespace WUXI = Windows::UI::Xaml::Input;
}

namespace
{
    constexpr std::wstring_view StithId{ L"stith" };
    constexpr double SummaryWidth{ 520 };
    constexpr double PageWidth{ 900 };
    constexpr double PageHeight{ 620 };
    // The card's own rows around the page: status, title, buttons, padding.
    constexpr double PageChrome{ 170 };
    constexpr double PictureGap{ 10 };
    // The card's rows, from the top.
    constexpr int32_t PictureRow{ 0 };
    constexpr int32_t TitleRow{ 1 };
    constexpr int32_t StatusRow{ 2 };
    constexpr int32_t ChoicesRow{ 3 };
    constexpr int32_t SessionRow{ 4 };
    constexpr int32_t LocalRow{ 5 };
    constexpr int32_t ButtonsRow{ 6 };
    // Not "Margin": inside the page that names a XAML property.
    constexpr double WindowGap{ 8 };
    // How long the answer for a WSL pane is good for. Asking again starts a wsl.exe.
    constexpr std::chrono::seconds WslAnswerLifetime{ 30 };

    winrt::hstring SessionUri(const std::wstring_view id)
    {
        return winrt::hstring{ fmt::format(FMT_COMPILE(L"stith://session/{}"), id) };
    }

    winrt::WUXC::Button MakeButton(const winrt::hstring& label)
    {
        winrt::WUXC::Button button;
        button.Content(winrt::box_value(label));
        return button;
    }
}

namespace winrt::TerminalApp::implementation
{
    struct TerminalPage::TabCard : std::enable_shared_from_this<TabCard>
    {
        // One agent session in the tab.
        struct Agent
        {
            std::wstring Id;
            winrt::hstring Title;
            // What Mullion knows by itself, for a session stith has not seen yet.
            winrt::hstring Local;
        };
        struct Answer
        {
            std::wstring AgentId;
            winrt::hstring Local;
            std::chrono::steady_clock::time_point At;
        };

        explicit TabCard(winrt::weak_ref<TerminalPage> owner) :
            page{ std::move(owner) } {}

        void Initialize()
        {
            showTimer.Tick([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock())
                {
                    self->showTimer.Stop();
                    if (const auto strongPage = self->page.get())
                    {
                        strongPage->_showTabCard(self, self->generation);
                    }
                }
            });
            hideTimer.Tick([weak = weak_from_this()](auto&&, auto&&) {
                const auto self = weak.lock();
                if (!self)
                {
                    return;
                }
                if (self->overCard || self->overTab || self->PageOpen())
                {
                    self->hideTimer.Stop();
                }
                // A card opened from a link inside this one keeps it alive.
                else if (!winrt::Microsoft::Terminal::Control::HyperlinkPreviewHelpers::HasNestedPreview())
                {
                    self->Close();
                }
            });
        }

        bool PageOpen() const
        {
            return view && view->PageOpen();
        }

        static bool CanShowSessions(const TerminalPage& owner)
        {
            return owner._hyperlinkPreviewService->CanPreview(SessionUri(L"00000000-0000-4000-8000-000000000000"), winrt::hstring{ StithId });
        }

        // The selected tab is on screen already.
        static bool CanShowPicture(const TerminalPage& owner, const winrt::com_ptr<Tab>& shown)
        {
            return owner._currentWindowSettings().TabPicture() && owner._GetFocusedTabImpl() != shown && shown->ShowsTerminal();
        }

        void Enter(const winrt::com_ptr<Tab>& entered)
        {
            const auto strongPage = page.get();
            // Reading the session's page is not interrupted by the pointer
            // crossing another tab.
            if (!strongPage || PageOpen())
            {
                return;
            }
            const auto current = tab.get();
            overTab = true;
            if (current == entered && (popup.IsOpen() || showTimer.IsEnabled()))
            {
                hideTimer.Stop();
                return;
            }
            const auto wasOpen = popup.IsOpen();
            Close();
            overTab = true;
            const auto withPicture = CanShowPicture(*strongPage, entered);
            if (!withPicture && !CanShowSessions(*strongPage))
            {
                return;
            }
            tab = entered->get_weak();
            const auto windowSettings = strongPage->_currentWindowSettings();
            const auto delay = withPicture ? std::clamp(windowSettings.TabPictureDelay(), 0, 5000) : std::max(400, windowSettings.HyperlinkTooltipShowDelay());
            if (withPicture)
            {
                // The card is sure to come, so the tooltip need not flash first.
                entered->SuppressToolTip(true);
            }
            showTimer.Interval(std::chrono::milliseconds{ wasOpen ? std::min(100, delay) : delay });
            showTimer.Start();
        }

        void Leave()
        {
            overTab = false;
            if (!popup.IsOpen())
            {
                // Also drops an answer that is still on its way.
                Close();
                return;
            }
            StartHiding();
        }

        void StartHiding()
        {
            const auto strongPage = page.get();
            const auto delay = strongPage ? strongPage->_currentWindowSettings().HyperlinkTooltipHideDelay() : 0;
            hideTimer.Interval(std::chrono::milliseconds{ std::max(250, delay) });
            hideTimer.Start();
        }

        void Close()
        {
            ++generation;
            showTimer.Stop();
            hideTimer.Stop();
            overCard = false;
            overTab = false;
            popup.IsOpen(false);
            popup.Child(nullptr);
            frame = nullptr;
            layout = nullptr;
            picture = nullptr;
            titleText = nullptr;
            pageButton = nullptr;
            closeButton = nullptr;
            localText = nullptr;
            statusText = nullptr;
            if (const auto old = std::exchange(view, nullptr))
            {
                old->Updated = nullptr;
                old->Close();
            }
            if (const auto old = tab.get())
            {
                old->SuppressToolTip(false);
            }
            tab = nullptr;
        }

        void PlaceInRow(const winrt::WUX::FrameworkElement& element, int32_t row)
        {
            winrt::WUXC::Grid::SetRow(element, row);
            layout.Children().Append(element);
        }

        // The empty card, with what every card has. Does nothing when there is
        // one already.
        void BuildFrame(const winrt::MUX::Controls::TabViewItem& item)
        {
            if (frame)
            {
                return;
            }

            layout = winrt::WUXC::Grid{};
            for (auto row = PictureRow; row <= ButtonsRow; ++row)
            {
                winrt::WUXC::RowDefinition definition;
                definition.Height(row == SessionRow ? winrt::WUX::GridLength{ 1, winrt::WUX::GridUnitType::Star } : winrt::WUX::GridLengthHelper::Auto());
                layout.RowDefinitions().Append(definition);
            }

            // What the program in the tab says about itself, which is newer than
            // anything stith has heard.
            statusText = winrt::WUXC::TextBlock{};
            statusText.TextWrapping(winrt::WUX::TextWrapping::Wrap);
            statusText.Margin({ 12, 10, 12, 0 });
            PlaceInRow(statusText, StatusRow);
            UpdateStatus();

            const auto dark = item.ActualTheme() == winrt::WUX::ElementTheme::Dark;
            frame = winrt::WUXC::Border{};
            frame.RequestedTheme(item.ActualTheme());
            frame.CornerRadius({ 8, 8, 8, 8 });
            frame.BorderThickness({ 1, 1, 1, 1 });
            // The same surface LinkPreviewPaneContent paints itself with.
            frame.Background(winrt::WUX::Media::SolidColorBrush{ dark ? winrt::Windows::UI::Color{ 255, 40, 40, 40 } : winrt::Windows::UI::Color{ 255, 249, 249, 249 } });
            frame.BorderBrush(winrt::WUX::Media::SolidColorBrush{ winrt::Windows::UI::Color{ 100, 128, 128, 128 } });
            frame.Child(layout);
            frame.PointerEntered([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock())
                {
                    self->overCard = true;
                    self->hideTimer.Stop();
                }
            });
            frame.PointerExited([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock())
                {
                    self->overCard = false;
                    self->StartHiding();
                }
            });
            frame.KeyDown([weak = weak_from_this()](auto&&, const winrt::WUXI::KeyRoutedEventArgs& args) {
                if (const auto self = weak.lock(); self && args.Key() == winrt::Windows::System::VirtualKey::Escape)
                {
                    args.Handled(true);
                    self->Close();
                }
            });
            // The card grows when stith answers and when its page opens.
            frame.SizeChanged([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock())
                {
                    self->Place();
                }
            });
        }

        void Show(const winrt::MUX::Controls::TabViewItem& item)
        {
            if (const auto strongTab = tab.get())
            {
                strongTab->SuppressToolTip(true);
            }
            Update();
            if (!popup.IsOpen())
            {
                popup.XamlRoot(item.XamlRoot());
                popup.Child(frame);
                Place();
                popup.IsOpen(true);
            }
        }

        // Opens the card on the picture alone. A session is added to it later,
        // by Open: finding one can take seconds.
        void OpenPicture()
        {
            const auto strongPage = page.get();
            const auto strongTab = tab.get();
            const auto item = strongTab ? strongTab->TabViewItem() : nullptr;
            if (!strongPage || !item || !item.XamlRoot() || !CanShowPicture(*strongPage, strongTab))
            {
                return;
            }
            // The panes are laid out in this room whichever tab is shown. The
            // tab itself is not on screen, so it has no size to ask for.
            const auto width = strongPage->_tabContent.ActualWidth();
            const auto height = strongPage->_tabContent.ActualHeight();
            const auto panes = width > 0 && height > 0 ? strongTab->CreatePicture() : nullptr;
            if (!panes)
            {
                strongTab->SuppressToolTip(false);
                return;
            }
            panes.Width(width);
            panes.Height(height);
            pictureSize = { static_cast<float>(width), static_cast<float>(height) };

            BuildFrame(item);
            // Only until there is a session below, which brings its own.
            layout.Padding({ 0, 0, 0, 10 });

            winrt::WUXC::Viewbox scaled;
            scaled.Child(panes);
            picture = winrt::WUXC::Border{};
            picture.Margin({ PictureGap, PictureGap, PictureGap, 0 });
            picture.BorderThickness({ 1, 1, 1, 1 });
            picture.BorderBrush(winrt::WUX::Media::SolidColorBrush{ winrt::Windows::UI::Color{ 100, 128, 128, 128 } });
            picture.Child(scaled);
            picture.Tapped([weak = weak_from_this()](auto&&, const winrt::WUXI::TappedRoutedEventArgs& args) {
                args.Handled(true);
                const auto self = weak.lock();
                const auto owner = self ? self->page.get() : nullptr;
                if (!owner)
                {
                    return;
                }
                // Not right away: XAML is still using the picture for this very
                // tap, and closing the card takes it down.
                owner->Dispatcher().RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [weak]() {
                    const auto card = weak.lock();
                    const auto strongPage = card ? card->page.get() : nullptr;
                    const auto shown = card ? card->tab.get() : nullptr;
                    if (strongPage && shown)
                    {
                        card->Close();
                        strongPage->_SetFocusedTab(*shown);
                    }
                });
            });
            PlaceInRow(picture, PictureRow);

            const auto keys = strongTab->KeyChordText();
            const auto title = strongTab->ToolTipTitle();
            titleText = winrt::WUXC::TextBlock{};
            titleText.Text(keys.empty() ? title : til::hstring_format(FMT_COMPILE(L"{}\n{}"), title, keys));
            titleText.TextWrapping(winrt::WUX::TextWrapping::Wrap);
            titleText.Margin({ 12, 8, 12, 0 });
            PlaceInRow(titleText, TitleRow);

            Show(item);
        }

        void Open(const std::vector<Agent>& agents)
        {
            const auto strongPage = page.get();
            const auto strongTab = tab.get();
            const auto item = strongTab ? strongTab->TabViewItem() : nullptr;
            if (!strongPage || !item || !item.XamlRoot() || agents.empty())
            {
                return;
            }
            const auto control = strongTab->GetActiveTerminalControl();
            const auto settings = control ? control.Settings() : nullptr;
            if (!settings)
            {
                return;
            }

            BuildFrame(item);
            layout.Padding({ 0, 0, 0, 0 });
            if (titleText)
            {
                // The session has a title of its own.
                titleText.Visibility(winrt::WUX::Visibility::Collapsed);
            }

            view = winrt::make_self<LinkPreviewPaneContent>();
            view->SetPreviewProvider(*strongPage->_hyperlinkPreviewService);
            view->SetLinkSettings(settings, true, 1);
            // Focus: the tab is right there.
            view->HideActions();
            view->HostWindow(strongPage->_hostingHwnd ? reinterpret_cast<uint64_t>(*strongPage->_hostingHwnd) : 0);
            view->Updated = [weak = weak_from_this()]() {
                if (const auto self = weak.lock())
                {
                    self->Update();
                }
            };

            // Several agents side by side in one tab: one button each.
            if (agents.size() > 1)
            {
                winrt::WUXC::StackPanel choices;
                choices.Orientation(winrt::WUXC::Orientation::Horizontal);
                choices.Spacing(6);
                choices.Margin({ 12, 10, 12, 0 });
                for (const auto& agent : agents)
                {
                    winrt::WUXC::TextBlock label;
                    label.Text(agent.Title);
                    label.MaxWidth(130);
                    label.TextTrimming(winrt::WUX::TextTrimming::CharacterEllipsis);
                    winrt::WUXC::Button button;
                    button.Content(label);
                    winrt::WUX::Automation::AutomationProperties::SetName(button, agent.Title);
                    button.Click([weak = weak_from_this(), agent](auto&&, auto&&) {
                        if (const auto self = weak.lock())
                        {
                            self->ShowAgent(agent);
                        }
                    });
                    choices.Children().Append(button);
                }
                winrt::WUXC::ScrollViewer scroll;
                scroll.HorizontalScrollBarVisibility(winrt::WUXC::ScrollBarVisibility::Auto);
                scroll.VerticalScrollBarVisibility(winrt::WUXC::ScrollBarVisibility::Disabled);
                scroll.Content(choices);
                PlaceInRow(scroll, ChoicesRow);
            }

            PlaceInRow(view->GetRoot(), SessionRow);

            localText = winrt::WUXC::TextBlock{};
            localText.TextWrapping(winrt::WUX::TextWrapping::Wrap);
            localText.Margin({ 12, 0, 12, 12 });
            localText.Visibility(winrt::WUX::Visibility::Collapsed);
            PlaceInRow(localText, LocalRow);

            winrt::WUXC::StackPanel buttons;
            buttons.Orientation(winrt::WUXC::Orientation::Horizontal);
            buttons.Spacing(6);
            buttons.Margin({ 12, 0, 12, 12 });
            const auto offer = [&](const winrt::hstring& label, const winrt::hstring& action, bool closes) {
                const auto button = MakeButton(label);
                button.Click([weak = weak_from_this(), settings, action, closes](auto&&, auto&&) {
                    const auto self = weak.lock();
                    const auto owner = self ? self->page.get() : nullptr;
                    if (!owner)
                    {
                        return;
                    }
                    owner->_hyperlinkPreviewService->InvokeLinkAction(self->uri, settings, action);
                    // Last: this takes the button, and the handler with it, down.
                    if (closes)
                    {
                        self->Close();
                    }
                });
                buttons.Children().Append(button);
            };
            pageButton = MakeButton({});
            pageButton.Visibility(winrt::WUX::Visibility::Collapsed);
            pageButton.Click([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock(); self && self->view)
                {
                    self->view->TogglePage();
                }
            });
            buttons.Children().Append(pageButton);
            offer(RS_(L"TabCard_Open"), L"open", true);
            offer(RS_(L"TabCard_CopyLink"), L"copyLink", false);
            offer(RS_(L"TabCard_ShowInPane"), L"showInPane", true);
            // Only while the page is open: that is when the card stays by itself.
            closeButton = MakeButton(RS_(L"TabCard_Close"));
            closeButton.Visibility(winrt::WUX::Visibility::Collapsed);
            closeButton.Click([weak = weak_from_this()](auto&&, auto&&) {
                if (const auto self = weak.lock())
                {
                    self->Close();
                }
            });
            buttons.Children().Append(closeButton);
            PlaceInRow(buttons, ButtonsRow);

            Show(item);
            ShowAgent(agents.front());
        }

        void ShowAgent(const Agent& agent)
        {
            uri = SessionUri(agent.Id);
            localText.Text(agent.Local);
            view->FallbackTitle(agent.Title);
            view->ShowLink(uri, winrt::hstring{ StithId }, {});
        }

        // The program goes on working while its card is open.
        void UpdateStatus()
        {
            const auto strongTab = tab.get();
            if (statusText && strongTab)
            {
                const auto status = strongTab->ProgramStatusText();
                statusText.Text(status);
                statusText.Visibility(status.empty() ? winrt::WUX::Visibility::Collapsed : winrt::WUX::Visibility::Visible);
            }
        }

        // Brings the frame and the buttons in line with what the view shows.
        void Update()
        {
            const auto strongPage = page.get();
            const auto strongTab = tab.get();
            const auto root = strongTab ? strongTab->TabViewItem().XamlRoot() : nullptr;
            if (!strongPage || !frame || !root)
            {
                return;
            }
            const auto windowSettings = strongPage->_currentWindowSettings();
            const auto size = root.Size();
            const auto roomX = std::max(1.0, size.Width - 2 * WindowGap);
            const auto roomY = std::max(1.0, size.Height - 2 * WindowGap);
            const auto open = PageOpen();

            // The picture keeps the shape of the window's content, and leaves
            // half the window to whatever is below it.
            auto pictureWidth = 0.0;
            auto pictureHeight = 0.0;
            if (picture)
            {
                const auto wanted = static_cast<double>(std::clamp(windowSettings.TabPictureWidth(), 200, 1600));
                const auto scale = std::min({ wanted / pictureSize.Width,
                                              std::max(1.0, roomX - 2 * PictureGap) / pictureSize.Width,
                                              roomY / 2 / pictureSize.Height });
                picture.Width(pictureSize.Width * scale);
                picture.Height(pictureSize.Height * scale);
                // The page needs the room.
                picture.Visibility(open ? winrt::WUX::Visibility::Collapsed : winrt::WUX::Visibility::Visible);
                if (!open)
                {
                    pictureWidth = pictureSize.Width * scale + 2 * PictureGap;
                    pictureHeight = pictureSize.Height * scale + PictureGap;
                }
            }
            if (!view)
            {
                frame.Width(std::min(pictureWidth, roomX));
                frame.MaxHeight(roomY);
                return;
            }

            const auto maxWidth = windowSettings.HyperlinkTooltipMaxWidth();
            const auto maxHeight = windowSettings.HyperlinkTooltipMaxHeight();
            const auto summary = maxWidth > 0 ? std::min(SummaryWidth, static_cast<double>(maxWidth)) : SummaryWidth;

            frame.Width(std::min(open ? PageWidth : std::max(summary, pictureWidth), roomX));
            frame.MaxHeight(open || maxHeight <= 0 ? roomY : std::min(maxHeight + pictureHeight, roomY));
            view->PageHeight(std::clamp(roomY - PageChrome, 120.0, PageHeight));
            pageButton.Visibility(view->HasPage() ? winrt::WUX::Visibility::Visible : winrt::WUX::Visibility::Collapsed);
            pageButton.Content(winrt::box_value(view->PageLabel()));
            localText.Visibility(view->Failed() && !open && !localText.Text().empty() ? winrt::WUX::Visibility::Visible : winrt::WUX::Visibility::Collapsed);
            closeButton.Visibility(open ? winrt::WUX::Visibility::Visible : winrt::WUX::Visibility::Collapsed);
            if (popup.IsOpen() && !open && !overCard && !overTab)
            {
                StartHiding();
            }
        }

        // Beside the tab, on the side the terminal is, and inside the window.
        void Place()
        {
            const auto strongPage = page.get();
            const auto strongTab = tab.get();
            const auto item = strongTab ? strongTab->TabViewItem() : nullptr;
            const auto root = item ? item.XamlRoot() : nullptr;
            if (!strongPage || !root || !frame)
            {
                return;
            }
            const auto origin = item.TransformToVisual(nullptr).TransformPoint({ 0, 0 });
            const auto size = root.Size();
            const auto width = frame.ActualWidth() > 0 ? frame.ActualWidth() : frame.Width();
            const auto height = frame.ActualHeight();
            double x = origin.X;
            double y = origin.Y;
            switch (strongPage->_tabPosition)
            {
            case TabPosition::Bottom:
                y -= height + 2;
                break;
            case TabPosition::Left:
                x += item.ActualWidth() + 2;
                break;
            case TabPosition::Right:
                x -= width + 2;
                break;
            default:
                y += item.ActualHeight() + 2;
                break;
            }
            popup.HorizontalOffset(std::clamp(x, WindowGap, std::max(WindowGap, size.Width - width - WindowGap)));
            popup.VerticalOffset(std::clamp(y, WindowGap, std::max(WindowGap, size.Height - height - WindowGap)));
        }

        winrt::weak_ref<TerminalPage> page;
        winrt::weak_ref<Tab> tab;
        winrt::WUXC::Primitives::Popup popup;
        winrt::WUXC::Border frame{ nullptr };
        winrt::WUXC::Grid layout{ nullptr };
        // The live picture, and the size its panes are laid out at.
        winrt::WUXC::Border picture{ nullptr };
        winrt::Windows::Foundation::Size pictureSize{};
        winrt::WUXC::TextBlock titleText{ nullptr };
        winrt::WUXC::Button pageButton{ nullptr };
        winrt::WUXC::Button closeButton{ nullptr };
        winrt::WUXC::TextBlock localText{ nullptr };
        winrt::WUXC::TextBlock statusText{ nullptr };
        winrt::com_ptr<LinkPreviewPaneContent> view;
        winrt::WUX::DispatcherTimer showTimer;
        winrt::WUX::DispatcherTimer hideTimer;
        winrt::hstring uri;
        bool overTab{ false };
        bool overCard{ false };
        // Moves on whenever the hover does, so a late answer opens nothing.
        uint32_t generation{ 0 };
        // The last answer for each pane, by WT_SESSION.
        std::map<std::wstring, Answer> answers;
    };

    void TerminalPage::_hookTabCard(const winrt::com_ptr<Tab>& tab)
    {
        if (!_tabCard)
        {
            _tabCard = std::make_shared<TabCard>(get_weak());
            _tabCard->Initialize();
        }

        const auto item = tab->TabViewItem();
        const std::weak_ptr<TabCard> weakCard{ _tabCard };
        const auto closeIfShown = [weakCard, weakTab = tab->get_weak()]() {
            const auto card = weakCard.lock();
            const auto strongTab = weakTab.get();
            if (card && strongTab && card->tab.get() == strongTab)
            {
                card->Close();
            }
        };

        item.PointerEntered([weakCard, weakTab = tab->get_weak()](auto&&, auto&&) {
            try
            {
                const auto card = weakCard.lock();
                const auto strongTab = weakTab.get();
                if (card && strongTab)
                {
                    card->Enter(strongTab);
                }
            }
            CATCH_LOG();
        });
        item.PointerExited([weakCard, weakTab = tab->get_weak()](auto&&, auto&&) {
            const auto card = weakCard.lock();
            const auto strongTab = weakTab.get();
            if (card && strongTab && card->tab.get() == strongTab)
            {
                card->Leave();
            }
        });
        // A click, a drag or the context menu: the hover is over. The tab marks
        // the press handled, hence handledEventsToo.
        item.AddHandler(winrt::WUX::UIElement::PointerPressedEvent(),
                        winrt::box_value(winrt::WUXI::PointerEventHandler{ [closeIfShown](auto&&, auto&&) { closeIfShown(); } }),
                        true);
        item.Unloaded([closeIfShown](auto&&, auto&&) { closeIfShown(); });
        tab->ProgramStatusTextChanged([weakCard, weakTab = tab->get_weak()]() {
            const auto card = weakCard.lock();
            const auto strongTab = weakTab.get();
            if (card && strongTab && card->tab.get() == strongTab)
            {
                card->UpdateStatus();
            }
        });
    }

    // Opens the card on the tab's picture, then finds the agent sessions in the
    // tab and adds them. With neither the tab is left its plain tooltip.
    safe_void_coroutine TerminalPage::_showTabCard(std::shared_ptr<TabCard> card, uint32_t generation)
    {
        const auto tab = card->tab.get();
        const auto rootPane = tab ? tab->GetRootPane() : nullptr;
        if (!rootPane)
        {
            co_return;
        }

        card->OpenPicture();
        if (!TabCard::CanShowSessions(*this))
        {
            co_return;
        }

        // The tab's panes, the active one first.
        std::vector<std::pair<std::wstring, winrt::hstring>> panes;
        const auto activePane = tab->GetActivePane();
        rootPane->WalkTree([&](const auto& pane) {
            const auto control = pane->GetTerminalControl();
            const auto connection = control ? control.Connection() : nullptr;
            if (connection)
            {
                panes.emplace(pane == activePane ? panes.begin() : panes.end(),
                              ::Microsoft::Console::Utils::GuidToPlainString(connection.SessionId()),
                              control.Title());
            }
        });

        const auto now = std::chrono::steady_clock::now();
        auto probes = _collectResumeProbes();
        std::erase_if(probes, [&](const auto& probe) {
            if (std::none_of(panes.begin(), panes.end(), [&](const auto& pane) { return pane.first == probe.SessionId; }))
            {
                return true;
            }
            const auto known = card->answers.find(probe.SessionId);
            return !probe.Distro.empty() && known != card->answers.end() && now - known->second.At < WslAnswerLifetime;
        });

        const auto weakThis = get_weak();
        const auto dispatcher = Dispatcher();
        std::optional<::TerminalApp::SessionResume::CaptureOutput> found;
        if (!probes.empty())
        {
            co_await winrt::resume_background();
            try
            {
                found = ::TerminalApp::SessionResume::Capture(probes, true);
            }
            CATCH_LOG();
            co_await wil::resume_foreground(dispatcher);
        }
        const auto strongThis = weakThis.get();
        if (!strongThis)
        {
            co_return;
        }

        if (found)
        {
            for (const auto& probe : probes)
            {
                // WSL that did not answer leaves the previous answer standing.
                if (std::find(found->Unknown.begin(), found->Unknown.end(), probe.SessionId) != found->Unknown.end())
                {
                    continue;
                }
                const auto pane = std::find_if(found->Panes.begin(), found->Panes.end(), [&](const auto& captured) { return captured.SessionId == probe.SessionId; });
                TabCard::Answer answer{ .At = now };
                if (pane != found->Panes.end())
                {
                    const auto program = ::TerminalApp::SessionResume::ProgramName(pane->Argv);
                    answer.AgentId = pane->AgentSessionId;
                    answer.Local = pane->Cwd.empty() ? winrt::hstring{ program } : winrt::hstring{ RS_fmt(L"TabCard_Local", program, pane->Cwd) };
                }
                card->answers[probe.SessionId] = std::move(answer);
            }
        }
        if (card->generation != generation)
        {
            co_return;
        }

        std::vector<TabCard::Agent> agents;
        for (const auto& [session, title] : panes)
        {
            const auto known = card->answers.find(session);
            if (known != card->answers.end() && !known->second.AgentId.empty() &&
                _hyperlinkPreviewService->CanPreview(SessionUri(known->second.AgentId), winrt::hstring{ StithId }))
            {
                agents.push_back({ known->second.AgentId, title, known->second.Local });
            }
        }
        // A tab the user named is called that here too.
        if (agents.size() == 1)
        {
            agents.front().Title = tab->Title();
        }
        card->Open(agents);
    }
}
