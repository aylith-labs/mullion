// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once
#include "Pane.h"
#include "ColorPickupFlyout.h"
#include "Tab.h"
#include "Tab.g.h"

// fwdecl unittest classes
namespace TerminalAppLocalTests
{
    class TabTests;
};

namespace winrt::TerminalApp::implementation
{
    // A named, colored set of tabs that sit next to each other. The tabs in it
    // own it, so a group is gone when its last tab leaves.
    struct TabGroup
    {
        winrt::hstring Name;
        winrt::Windows::UI::Color Color{};
        bool Collapsed{ false };
        // A tab in the group has something new to tell the user.
        std::function<void()> StatusChanged;
    };

    struct Tab : TabT<Tab>
    {
    public:
        Tab(std::shared_ptr<Pane> rootPane);

        // Called after construction to perform the necessary setup, which relies on weak_ptr
        void Initialize(const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);

        winrt::Microsoft::Terminal::Control::TermControl GetActiveTerminalControl() const;
        winrt::Microsoft::Terminal::Settings::Model::Profile GetFocusedProfile() const noexcept;
        winrt::TerminalApp::IPaneContent GetActiveContent() const;

        void Focus(winrt::Windows::UI::Xaml::FocusState focusState);

        void Scroll(const int delta);

        std::shared_ptr<Pane> DetachRoot();
        std::shared_ptr<Pane> DetachPane();
        std::shared_ptr<Pane> DetachPane(const std::shared_ptr<Pane>& pane);
        void ReplacePaneContent(const std::shared_ptr<Pane>& pane, const winrt::TerminalApp::IPaneContent& content);
        void AttachPane(std::shared_ptr<Pane> pane);

        void AttachColorPicker(winrt::TerminalApp::ColorPickupFlyout& colorPicker);

        std::pair<std::shared_ptr<Pane>, std::shared_ptr<Pane>> SplitPane(winrt::Microsoft::Terminal::Settings::Model::SplitDirection splitType,
                                                                          const float splitSize,
                                                                          std::shared_ptr<Pane> newPane);

        void ToggleSplitOrientation();
        void UpdateIcon(const winrt::hstring& iconPath, const winrt::Microsoft::Terminal::Settings::Model::IconStyle iconStyle);
        // The icon the active pane asked for, whether or not the tab is drawing
        // it right now (a progress ring or iconStyle "hidden" blanks Icon()).
        const winrt::hstring& IconPath() const noexcept { return _lastIconPath; }
        void HideIcon(const bool hide);
        void WorkingLook(const winrt::Microsoft::Terminal::UI::WorkingLook look);

        void ShowBellIndicator(const bool show);
        void ActivateBellIndicatorTimer();

        void AddTextMatches(uint32_t count);
        // A program outside asks about this tab, which isn't the open one.
        void OutsideAsks(bool asks);
        // A program outside typed into it. Says so in the place of the icon,
        // until the tab is opened.
        void OutsideTyped(const winrt::hstring& toolTip);
        void UpdateWatching();

        float CalcSnappedDimension(const bool widthOrHeight, const float dimension) const;
        std::optional<winrt::Microsoft::Terminal::Settings::Model::SplitDirection> PreCalculateCanSplit(winrt::Microsoft::Terminal::Settings::Model::SplitDirection splitType,
                                                                                                        const float splitSize,
                                                                                                        winrt::Windows::Foundation::Size availableSpace) const;

        bool ResizePane(const winrt::Microsoft::Terminal::Settings::Model::ResizeDirection& direction, const uint32_t percent);
        void EqualizePanes();
        bool NavigateFocus(const winrt::Microsoft::Terminal::Settings::Model::FocusDirection& direction);
        bool SwapPane(const winrt::Microsoft::Terminal::Settings::Model::FocusDirection& direction);
        bool FocusPane(const uint32_t id);

        void UpdateSettings(const winrt::Microsoft::Terminal::Settings::Model::CascadiaSettings& settings,
                            const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);
        void UpdateTitle();

        void Close();
        void Shutdown();
        void ClosePane();

        // For a tab whose panes are those of tmux, see TmuxControl.
        void ActivatePane(const std::shared_ptr<Pane>& pane);
        void SplitPaneAt(const std::shared_ptr<Pane>& target, winrt::Microsoft::Terminal::Settings::Model::SplitDirection splitType, float splitSize, const std::shared_ptr<Pane>& pane);
        void HidePaneTitlebars();
        std::function<bool(const std::shared_ptr<Pane>&)> ClosePaneInstead;
        til::event<winrt::delegate<winrt::hstring>> TabTextChanged;

        void SetTabText(winrt::hstring title);
        winrt::hstring GetTabText() const;
        void ResetTabText();
        void ActivateTabRenamer();
        bool IsPinned() const noexcept;
        void SetPinned(bool pinned);

        // How a tab shows that it is in a group. The page knows, because it
        // depends on the tabs around it.
        struct GroupLook
        {
            // The first tab of the group carries its name.
            bool First{ false };
            // The first tab of a collapsed group is nothing but that name.
            bool NameOnly{ false };
            bool Attention{ false };
            uint32_t Count{ 0 };
        };
        const std::shared_ptr<TabGroup>& Group() const noexcept { return _group; }
        void Group(std::shared_ptr<TabGroup> group);
        void UpdateGroupLook(const GroupLook& look);
        bool WantsAttention() const;
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutSubItem GroupMenu() const { return _groupMenuItem; }
        til::event<winrt::delegate<>> GroupNameClicked;

        // The width of a tab that needs little of it. Nothing for all others.
        std::optional<double> OwnWidth() const noexcept { return _ownWidth; }
        double GroupNameWidth() { return _headerControl.GroupChipWidth(); }
        // The width the page gives this tab, instead of the one the strip does.
        void SharedWidth(std::optional<double> width);

        std::optional<winrt::Windows::UI::Color> GetTabColor();
        void SetRuntimeTabColor(const winrt::Windows::UI::Color& color);
        void ResetRuntimeTabColor();

        void UpdateZoom(std::shared_ptr<Pane> newFocus);
        void ToggleZoom();
        bool IsZoomed();
        void EnterZoom();
        void ExitZoom();

        std::vector<Microsoft::Terminal::Settings::Model::ActionAndArgs> BuildStartupActions(BuildStartupKind kind) const;

        int GetLeafPaneCount() const noexcept;

        void TogglePaneReadOnly();
        void SetPaneReadOnly(const bool readOnlyState);
        void ToggleBroadcastInput();

        std::shared_ptr<Pane> GetActivePane() const;
        winrt::TerminalApp::TaskbarState GetCombinedTaskbarState() const;
        std::vector<std::shared_ptr<Pane>> PanesWaitingForUser() const;

        std::shared_ptr<Pane> GetRootPane() const { return _rootPane; }
        // A number no other tab ever gets, in any window of this process. What
        // "always, but only in this tab" is tied to (see OutsideControl.idl); a
        // tab torn out into another window is a new tab to it.
        uint64_t OutsideId() const noexcept { return _outsideId; }
        // What the program in the tab says it is doing, as the tooltip words it.
        winrt::hstring ProgramStatusText() const { return _programStatusText; }
        // Takes the tooltip down while the tab's card is shown in its place.
        void SuppressToolTip(bool suppress);
        // The tooltip's own words, for the card that replaces it.
        winrt::hstring ToolTipTitle() { return _CreateToolTipTitle(); }
        winrt::hstring KeyChordText() const { return _keyChord; }
        // Whether there is a terminal among the panes the tab shows.
        bool ShowsTerminal() const;
        // A live view of the panes the tab shows, for the caller to size.
        winrt::Windows::UI::Xaml::FrameworkElement CreatePicture() const;
        std::vector<uint32_t> GetMruPanes() const { return _mruPanes; }

        winrt::TerminalApp::TerminalTabStatus TabStatus()
        {
            return _tabStatus;
        }

        void SetDispatch(const winrt::TerminalApp::ShortcutActionDispatch& dispatch);

        void UpdateTabViewIndex(const uint32_t idx, const uint32_t numTabs, const uint32_t numPinned);
        void SetActionMap(const Microsoft::Terminal::Settings::Model::IActionMapView& actionMap);

        void ThemeColor(const winrt::Microsoft::Terminal::Settings::Model::ThemeColor& focused,
                        const winrt::Microsoft::Terminal::Settings::Model::ThemeColor& unfocused,
                        const til::color& tabRowColor);

        Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility CloseButtonVisibility();
        void CloseButtonVisibility(Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility visible);

        til::event<winrt::delegate<void()>> RequestFocusActiveControl;

        til::event<winrt::Windows::Foundation::EventHandler<winrt::Windows::Foundation::IInspectable>> Closed;
        til::event<winrt::Windows::Foundation::EventHandler<winrt::Windows::Foundation::IInspectable>> CloseRequested;
        til::property_changed_event PropertyChanged;

        til::typed_event<TerminalApp::TerminalPaneContent> RestartTerminalRequested;

        til::typed_event<TerminalApp::Tab, IInspectable> ActivePaneChanged;
        til::event<winrt::delegate<>> ProgramStatusTextChanged;
        til::event<winrt::delegate<>> TabRaiseVisualBell;
        til::event<winrt::delegate<winrt::hstring /*title*/, winrt::hstring /*body*/, winrt::TerminalApp::IPaneContent /*content*/>> TabToastNotificationRequested;
        til::event<winrt::delegate<winrt::TerminalApp::TerminalPaneContent /*content*/, winrt::Microsoft::Terminal::Control::CommandFinishedEventArgs>> TabCommandFinished;
        til::event<winrt::delegate<winrt::TerminalApp::TerminalPaneContent /*content*/, winrt::Microsoft::Terminal::Control::TextMatchedEventArgs>> TabTextMatched;
        til::event<winrt::delegate<winrt::TerminalApp::TerminalPaneContent /*content*/>> TabProgramStatusChanged;
        til::typed_event<IInspectable, IInspectable> TaskbarProgressChanged;

        // The TabViewIndex is the index this Tab object resides in TerminalPage's _tabs vector.
        WINRT_PROPERTY(uint32_t, TabViewIndex, 0);
        // The TabViewNumTabs is the number of Tab objects in TerminalPage's _tabs vector.
        WINRT_PROPERTY(uint32_t, TabViewNumTabs, 0);

        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, Title, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(winrt::hstring, Icon, PropertyChanged.raise);
        WINRT_OBSERVABLE_PROPERTY(bool, ReadOnly, PropertyChanged.raise, false);
        WINRT_PROPERTY(winrt::Microsoft::UI::Xaml::Controls::TabViewItem, TabViewItem, nullptr);

        WINRT_OBSERVABLE_PROPERTY(winrt::Windows::UI::Xaml::FrameworkElement, Content, PropertyChanged.raise, nullptr);

    private:
        static constexpr double HeaderRenameBoxWidthDefault{ 165 };
        static constexpr double HeaderRenameBoxWidthTitleLength{ std::numeric_limits<double>::infinity() };

        winrt::Windows::UI::Xaml::FocusState _focusState{ winrt::Windows::UI::Xaml::FocusState::Unfocused };
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _duplicateTabMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _splitTabMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _moveToNewWindowMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _moveRightMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutSeparator _shefrdSeparator{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _moveToShefrdMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _moveAllToShefrdMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _moveLeftMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _exportTabMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _findMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _restartConnectionMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _closeOtherTabsMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _closeTabsAfterMenuItem{};
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _closePaneMenuItem{};
        winrt::TerminalApp::ShortcutActionDispatch _dispatch;
        Microsoft::Terminal::Settings::Model::IActionMapView _actionMap{ nullptr };
        winrt::hstring _keyChord{};

        winrt::Microsoft::Terminal::Settings::Model::ThemeColor _themeColor{ nullptr };
        winrt::Microsoft::Terminal::Settings::Model::ThemeColor _unfocusedThemeColor{ nullptr };
        til::color _tabRowColor;

        Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility _closeButtonVisibility{ Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility::Always };

        // paneTitlebarVisibility is a per-window setting, and UpdateSettings is the
        // only place we're handed the window settings. Remember it so the split,
        // close and focus paths can re-apply it without them.
        winrt::Microsoft::Terminal::Settings::Model::PaneTitlebarVisibility _paneTitlebarVisibility{
            winrt::Microsoft::Terminal::Settings::Model::PaneTitlebarVisibility::MultiplePanes
        };

        bool _paneTitlebarsHidden{ false };

        // Cached for the same reason: UpdateTabViewIndex has to redraw the
        // number every time the row is reshuffled, and it is not handed the
        // window settings.
        bool _showTabIndex{ false };

        static inline std::atomic<uint64_t> _lastOutsideId{ 0 };
        const uint64_t _outsideId{ ++_lastOutsideId };

        std::shared_ptr<Pane> _rootPane{ nullptr };
        std::shared_ptr<Pane> _activePane{ nullptr };
        std::shared_ptr<Pane> _zoomedPane{ nullptr };

        winrt::Microsoft::Terminal::Settings::Model::IconStyle _lastIconStyle{};
        winrt::hstring _lastIconPath{};
        std::optional<winrt::Windows::UI::Color> _runtimeTabColor{};
        winrt::TerminalApp::TabHeaderControl _headerControl{};
        winrt::TerminalApp::TerminalTabStatus _tabStatus{};

        winrt::TerminalApp::ColorPickupFlyout _tabColorPickup{ nullptr };
        winrt::event_token _colorSelectedToken;
        winrt::event_token _colorClearedToken;
        winrt::event_token _pickerClosedToken;

        struct ContentEventTokens
        {
            winrt::TerminalApp::IPaneContent::BellRequested_revoker BellRequested;
            winrt::TerminalApp::IPaneContent::TitleChanged_revoker TitleChanged;
            winrt::TerminalApp::IPaneContent::TabColorChanged_revoker TabColorChanged;
            winrt::TerminalApp::IPaneContent::TaskbarProgressChanged_revoker TaskbarProgressChanged;
            winrt::TerminalApp::IPaneContent::ConnectionStateChanged_revoker ConnectionStateChanged;
            winrt::TerminalApp::IPaneContent::ReadOnlyChanged_revoker ReadOnlyChanged;
            winrt::TerminalApp::IPaneContent::FocusRequested_revoker FocusRequested;
            winrt::TerminalApp::IPaneContent::NotificationRequested_revoker NotificationRequested;

            // These events literally only apply if the content is a TermControl.
            winrt::Microsoft::Terminal::Control::TermControl::KeySent_revoker KeySent;
            winrt::Microsoft::Terminal::Control::TermControl::CharSent_revoker CharSent;
            winrt::Microsoft::Terminal::Control::TermControl::StringSent_revoker StringSent;
            winrt::Microsoft::Terminal::Control::TermControl::CommandFinished_revoker CommandFinished;
            winrt::Microsoft::Terminal::Control::TermControl::TextMatched_revoker TextMatched;
            winrt::Microsoft::Terminal::Control::TermControl::ProgramStatusChanged_revoker ProgramStatusChanged;

            winrt::TerminalApp::TerminalPaneContent::RestartTerminalRequested_revoker RestartTerminalRequested;
        };
        std::unordered_map<uint32_t, ContentEventTokens> _contentEvents;

        winrt::event_token _rootClosedToken{};

        std::vector<uint32_t> _mruPanes;
        uint32_t _nextPaneId{ 0 };

        bool _receivedKeyDown{ false };
        bool _iconHidden{ false };
        bool _showsProgress{ false };
        bool _ProgressReplacesIcon() const;
        bool _pinned{ false };
        bool _pinnedToIcon{ false };
        uint32_t _numPinned{ 0 };
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutItem _pinTabMenuItem{};
        std::shared_ptr<TabGroup> _group;
        GroupLook _groupLook;
        bool _iconInHeader{ false };
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutSubItem _groupMenuItem{};
        bool _stripIsVertical{ false };
        std::optional<double> _ownWidth;
        std::optional<double> _sharedWidth;
        bool _changingActivePane{ false };
        uint32_t _textMatches{ 0 };
        void _TextMatchesSeen();
        bool _outsideAsks{ false };
        bool _outsideTyped{ false };

        winrt::hstring _runtimeTabText{};
        bool _inRename{ false };
        winrt::Windows::UI::Xaml::Controls::TextBox::LayoutUpdated_revoker _tabRenameBoxLayoutUpdatedRevoker;

        void _Setup();

        SafeDispatcherTimer _bellIndicatorTimer;
        void _BellIndicatorTimerTick(const Windows::Foundation::IInspectable& sender, const Windows::Foundation::IInspectable& e);

        void _UpdateHeaderControlMaxWidth(const winrt::Microsoft::Terminal::Settings::Model::WindowSettings& windowSettings);

        void _CreateContextMenu();
        void _UpdateCompactLook();
        void _ApplyWidth();
        void _UpdateItemIcon();
        void _UpdateItemStatus();
        winrt::hstring _CreateToolTipTitle();

        void _DetachEventHandlersFromContent(const uint32_t paneId);
        void _AttachEventHandlersToContent(const uint32_t paneId, const winrt::TerminalApp::IPaneContent& content);
        void _AttachEventHandlersToPane(std::shared_ptr<Pane> pane);

        void _UpdateActivePane(std::shared_ptr<Pane> pane);
        void _UpdatePaneTitlebarVisibility();
        void _UpdateIndexLabel();
        void _UpdateMenuItemStates();

        winrt::hstring _GetActiveTitle() const;

        void _RecalculateAndApplyReadOnly();

        void _UpdateProgressState();
        winrt::Microsoft::Terminal::Control::ProgramStatusInfo _GetProgramStatus() const;
        // What the tooltip says about the program. Empty when there is nothing to say.
        winrt::hstring _programStatusText;
        bool _toolTipSuppressed{ false };

        void _UpdateConnectionClosedState();
        void _RestartActivePaneConnection();

        winrt::Windows::UI::Xaml::Media::Brush _BackgroundBrush();

        void _MakeTabViewItem();

        void _AppendMoveMenuItems(winrt::Windows::UI::Xaml::Controls::MenuFlyout flyout);
        winrt::Windows::UI::Xaml::Controls::MenuFlyoutSubItem _AppendCloseMenuItems(winrt::Windows::UI::Xaml::Controls::MenuFlyout flyout);
        void _EnableMenuItems();
        void _UpdateSwitchToTabKeyChord();
        void _UpdateToolTip();
        void _UpdateCloseButtonToolTip();

        void _RecalculateAndApplyTabColor();
        void _ApplyTabColorOnUIThread(const winrt::Windows::UI::Color& color);
        void _ClearTabBackgroundColor();
        void _RefreshVisualState();

        bool _focused() const noexcept;
        void _updateIsClosable();

        void _addBroadcastHandlers(const winrt::Microsoft::Terminal::Control::TermControl& control, ContentEventTokens& events);

        void _chooseColorClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _renameTabClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _duplicateTabClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _splitTabClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _closePaneClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _exportTextClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);
        void _findClicked(const winrt::Windows::Foundation::IInspectable& sender, const winrt::Windows::UI::Xaml::RoutedEventArgs& e);

        void _bubbleRestartTerminalRequested(TerminalApp::TerminalPaneContent sender, const winrt::Windows::Foundation::IInspectable& args);

        friend class ::TerminalAppLocalTests::TabTests;
    };
}
