/*++
Copyright (c) Microsoft Corporation
Licensed under the MIT license.

Module Name:
- MTSMSettings.h

Abstract:
- Contains most of the settings within Terminal Settings Model (global, profile, font, appearance)
- To add a new setting to any one of those classes, simply add it to the respective list below, following the macro format

Author(s):
- Pankaj Bhojwani - October 2021

--*/
#pragma once

// Macro format (defaultArgs are optional):
// (type, name, jsonKey, defaultArgs)

// A comma inside a template argument list splits an X-macro argument, so the
// Integrations entry below names IntegrationSettingsMap / MakeIntegrationSettingsMap(),
// which GlobalAppSettings.h defines (the only place the global table expands).
// They cannot live here: Theme.h includes this header before any projection.
// MakeDefaultTooltipButtons() is declared there too, for the same reason: the
// hyperlink card shows Copy link and Show in pane unless told otherwise, and
// Open stays off because following a link is what clicking it already does.

// Settings that are truly app-global (not per-window)
#define MTSM_GLOBAL_ONLY_SETTINGS(X)                                                                                               \
    X(hstring, Language, "language")                                                                                               \
    X(Model::FirstWindowPreference, FirstWindowPreference, "firstWindowPreference", FirstWindowPreference::DefaultProfile)         \
    X(bool, DebugFeaturesEnabled, "debugFeatures", debugFeaturesDefault)                                                           \
    X(Model::WindowingMode, WindowingBehavior, "windowingBehavior", Model::WindowingMode::UseNew)                                  \
    X(bool, AlwaysShowNotificationIcon, "alwaysShowNotificationIcon", false)                                                       \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, DisabledProfileSources, "disabledProfileSources", nullptr) \
    X(bool, AllowHeadless, "compatibility.allowHeadless", false)                                                                   \
    X(bool, ControlPipeEnabled, "controlPipe", true)                                                                               \
    X(bool, ControlPipeAsks, "experimental.controlPipeAsks", true)                                                                 \
    X(bool, MullionLinks, "mullionLinks", false)                                                                                   \
    X(bool, EnableColorSelection, "experimental.enableColorSelection", false)                                                      \
    X(int32_t, CiPollIntervalMinutes, "ciPollIntervalMinutes", 15)                                                                 \
    X(Model::AgentIconStyle, AgentIcons, "agentIcons", Model::AgentIconStyle::Color)                                               \
    X(Model::WorkingIndicatorStyle, WorkingIndicator, "workingIndicator", Model::WorkingIndicatorStyle::Animated)                  \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, MoreAgents, "moreAgents", nullptr)                         \
    X(Model::WorkingAnimation, WorkingAnimation, "workingAnimation", Model::WorkingAnimation::Ring)                                \
    X(bool, ResumeAgents, "resumeAgents", true)                                                                                    \
    X(bool, ResumeMultiplexers, "resumeMultiplexers", true)                                                                        \
    X(bool, KeepUnsentText, "keepUnsentText", false)                                                                               \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, ResumeExtraPrograms, "resumeExtraPrograms", nullptr)       \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, ResumeExcludedPrograms, "resumeExcludedPrograms", nullptr) \
    X(bool, PersistBufferPeriodically, "persistBufferPeriodically", true)                                                          \
    X(int32_t, BufferPersistIntervalSeconds, "bufferPersistIntervalSeconds", 300)                                                  \
    X(bool, ShowRestoredLine, "showRestoredLine", true)                                                                            \
    X(Model::ResumeSessionNotification, ResumeSessionNotification, "resumeSessionNotification", Model::ResumeSessionNotification::Toast) \
    X(IntegrationSettingsMap, Integrations, "integrations", MakeIntegrationSettingsMap())                                          \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, HyperlinkWebDetailsSites, "hyperlink.webDetailsSites", nullptr) \
    X(LinkFieldRowsMap, HyperlinkFieldRows, "hyperlink.fieldRows", nullptr)                                                        \
    X(bool, AylithImprint, "aylith.imprint", false)                                                                                \
    X(bool, AylithImprintJsonOnly, "aylith.imprintJsonOnly", false)                                                                \
    X(bool, ActivityLog, "activityLog", true)                                                                                      \
    X(int32_t, ActivityLogMaxKilobytes, "activityLogMaxKilobytes", 4096)                                                           \
    X(Model::MotionPreference, Motion, "motion", Model::MotionPreference::System)                                                         \
    X(bool, EnableTabDragDrop, "enableTabDragDrop", true)

// Settings that are per-window (may vary by window name in the future)
#define MTSM_WINDOW_SETTINGS(X)                                                                                                                                                                       \
    X(int32_t, InitialRows, "initialRows", 30)                                                                                                                                                        \
    X(int32_t, InitialCols, "initialCols", 80)                                                                                                                                                        \
    X(hstring, WordDelimiters, "wordDelimiters", DEFAULT_WORD_DELIMITERS)                                                                                                                             \
    X(bool, CopyOnSelect, "copyOnSelect", false)                                                                                                                                                      \
    X(bool, FocusFollowMouse, "focusFollowMouse", false)                                                                                                                                              \
    X(bool, ViMode, "viMode", false)                                                                                                                                                                  \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, ViModeKeys, "viModeKeys", nullptr)                                                                                            \
    X(bool, ScrollToZoom, "experimental.scrollToZoom", false)                                                                                                                                         \
    X(bool, ImageClickToEnlarge, "image.clickToEnlarge", true)                                                                                                                                        \
    X(bool, ImageContextMenu, "image.contextMenu", true)                                                                                                                                              \
    X(bool, ImageDragOut, "image.dragOut", true)                                                                                                                                                      \
    X(bool, HyperlinkClickable, "hyperlink.clickable", true)                                                                                                                                          \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, HyperlinkClickableKinds, "hyperlink.clickableKinds", MakeDefaultClickableKinds())                                             \
    X(Model::HyperlinkClickModifier, HyperlinkPrimaryClickModifier, "hyperlink.primaryClickModifier", Model::HyperlinkClickModifier::None)                                                            \
    X(Model::HyperlinkClickGesture, HyperlinkPrimaryClickGesture, "hyperlink.primaryClickGesture", Model::HyperlinkClickGesture::LeftClick)                                                           \
    X(hstring, HyperlinkPrimaryAction, "hyperlink.primaryAction", L"open")                                                                                                                            \
    X(Model::HyperlinkClickModifier, HyperlinkAlternativeClickModifier, "hyperlink.alternativeClickModifier", Model::HyperlinkClickModifier::Ctrl)                                                    \
    X(Model::HyperlinkClickGesture, HyperlinkAlternativeClickGesture, "hyperlink.alternativeClickGesture", Model::HyperlinkClickGesture::LeftClick)                                                   \
    X(hstring, HyperlinkAlternativeAction, "hyperlink.alternativeAction", L"open")                                                                                                                    \
    X(int32_t, HyperlinkTooltipMaxWidth, "hyperlink.tooltipMaxWidth", 640)                                                                                                                            \
    X(int32_t, HyperlinkTooltipMaxHeight, "hyperlink.tooltipMaxHeight", 720)                                                                                                                            \
    X(bool, HyperlinkTooltipNested, "hyperlink.tooltipNested", false)                                                                                                                            \
    X(int32_t, HyperlinkTooltipShowDelay, "hyperlink.tooltipShowDelay", 250)                                                                                                                          \
    X(int32_t, HyperlinkTooltipHideDelay, "hyperlink.tooltipHideDelay", 400)                                                                                                                          \
    X(bool, HyperlinkTooltipActions, "hyperlink.tooltipActions", true)                                                                                                                                \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, HyperlinkTooltipButtons, "hyperlink.tooltipButtons", MakeDefaultTooltipButtons())                                            \
    X(bool, HyperlinkTooltipHint, "hyperlink.tooltipHint", true)                                                                                                                                      \
    X(bool, HyperlinkTooltipShowRule, "hyperlink.tooltipShowRule", false)                                                                                                                             \
    X(hstring, HyperlinkLabelLetters, "hyperlink.labelLetters", L"fjdkslaghrueiwoqptyvbncmxz")                                                                 \
    X(bool, HyperlinkPreviewInPane, "hyperlink.previewInPane", false)                                                                                                                                 \
    X(bool, HyperlinkRemoteFilePreviews, "hyperlink.remoteFilePreviews", false)                                                                                                                       \
    X(Model::PaneTitlebarVisibility, PaneTitlebarVisibility, "paneTitlebarVisibility", Model::PaneTitlebarVisibility::MultiplePanes)                                                                   \
    X(Model::HyperlinkIntegrationDisplayMode, HyperlinkIntegrationDisplayMode, "hyperlink.integrationDisplayMode", Model::HyperlinkIntegrationDisplayMode::Above)                                    \
    X(Model::HyperlinkActionPlacement, HyperlinkActionPlacement, "hyperlink.actionPlacement", Model::HyperlinkActionPlacement::FarFromLink)                                                               \
    X(Model::HyperlinkOpenAs, HyperlinkOpenAs, "hyperlink.openAs", Model::HyperlinkOpenAs::OneLine)                                                                                                   \
    X(Model::HyperlinkWebDetails, HyperlinkWebDetails, "hyperlink.webDetails", Model::HyperlinkWebDetails::Always)                                                                                    \
    X(winrt::Windows::Foundation::Collections::IVector<Model::HyperlinkTooltipRule>, HyperlinkTooltipRules, "hyperlink.tooltipRules", winrt::single_threaded_vector<Model::HyperlinkTooltipRule>())   \
    X(bool, HyperlinkManualRuleOrder, "hyperlink.manualRuleOrder", false)                                                                                                                             \
    X(bool, ScrollToChangeOpacity, "experimental.scrollToChangeOpacity", false)                                                                                                                       \
    X(winrt::Microsoft::Terminal::Control::GraphicsAPI, GraphicsAPI, "rendering.graphicsAPI")                                                                                                         \
    X(bool, DisablePartialInvalidation, "rendering.disablePartialInvalidation", false)                                                                                                                \
    X(bool, SoftwareRendering, "rendering.software", false)                                                                                                                                           \
    X(winrt::Microsoft::Terminal::Control::TextMeasurement, TextMeasurement, "compatibility.textMeasurement")                                                                                         \
    X(winrt::Microsoft::Terminal::Control::AmbiguousWidth, AmbiguousWidth, "compatibility.ambiguousWidth", winrt::Microsoft::Terminal::Control::AmbiguousWidth::Narrow)                               \
    X(winrt::Microsoft::Terminal::Control::DefaultInputScope, DefaultInputScope, "defaultInputScope")                                                                                                 \
    X(bool, UseBackgroundImageForWindow, "experimental.useBackgroundImageForWindow", false)                                                                                                           \
    X(bool, TrimBlockSelection, "trimBlockSelection", true)                                                                                                                                           \
    X(bool, DetectURLs, "experimental.detectURLs", true)                                                                                                                                              \
    X(bool, AlwaysShowTabs, "alwaysShowTabs", true)                                                                                                                                                   \
    X(Model::NewTabPosition, NewTabPosition, "newTabPosition", Model::NewTabPosition::AfterLastTab)                                                                                                   \
    X(Model::NewTabGroup, NewTabGroup, "newTabGroup", Model::NewTabGroup::None)                                                                                                                       \
    X(bool, ShowTitleInTitlebar, "showTerminalTitleInTitlebar", true)                                                                                                                                 \
    X(Model::ConfirmOnClose, ConfirmOnClose, "warning.confirmOnClose", Model::ConfirmOnClose::Automatic)                                                                                              \
    X(int32_t, ConfirmOnCloseTabThreshold, "warning.confirmOnCloseTabThreshold", 3)                                                                                                                   \
    X(Model::ThemePair, Theme, "theme")                                                                                                                                                               \
    X(winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode, TabWidthMode, "tabWidthMode", winrt::Microsoft::UI::Xaml::Controls::TabViewWidthMode::Equal)                                            \
    X(Model::TabPosition, TabPosition, "tabPosition", Model::TabPosition::Top)                                                                                                                        \
    X(Model::NewTabButtonPosition, NewTabButtonPosition, "newTabButtonPosition", Model::NewTabButtonPosition::Bottom)                                                                                 \
    X(Model::SettingsUIHost, SettingsUIHost, "settingsUIHost", Model::SettingsUIHost::Tab)                                                                                                            \
    X(uint32_t, PaneResizeStep, "paneResizeStep", 5)                                                                                                                                                  \
    X(int32_t, KeySequenceTimeout, "keySequenceTimeout", 3000)                                                                                                                                        \
    X(bool, CloseWindowOnLastTab, "closeWindowOnLastTab", true)                                                                                                                                       \
    X(bool, ShowTabIndex, "showTabIndex", false)                                                                                                                                                      \
    X(bool, PinnedTabsShowIconOnly, "pinnedTabsShowIconOnly", true)                                                                                                                                   \
    X(uint32_t, InactivePaneDim, "inactivePaneDim", 0)                                                                                                                                                \
    X(hstring, InactivePaneDimColor, "inactivePaneDimColor", L"")                                                                                                                                     \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, StreamerModeHide, "streamerModeHide", nullptr)                                                                                \
    X(bool, StreamerModeShowKeys, "streamerModeShowKeys", false)                                                                                                                                      \
    X(hstring, ReadAloudVoice, "readAloudVoice", L"")                                                                                                                                                 \
    X(double, ReadAloudSpeed, "readAloudSpeed", 1.0)                                                                                                                                                  \
    X(bool, ShowPaneStarting, "showPaneStarting", false)                                                                                                                                              \
    X(bool, TabPicture, "tabPicture", true)                                                                                                                                                           \
    X(int32_t, TabPictureDelay, "tabPictureDelay", 400)                                                                                                                                               \
    X(int32_t, TabPictureWidth, "tabPictureWidth", 500)                                                                                                                                               \
    X(Model::IconStyle, TabIconStyle, "tabIconStyle", Model::IconStyle::Default)                                                                                                                      \
    X(Model::TabCloseButtonVisibility, TabCloseButton, "tabCloseButton", Model::TabCloseButtonVisibility::Always)                                                                                     \
    X(Model::WindowDock, DockWindow, "dockWindow", Model::WindowDock::Off)                                                                                                                            \
    X(uint32_t, DockSize, "dockSize", 50)                                                                                                                                                             \
    X(bool, UseAcrylicInTabRow, "useAcrylicInTabRow", false)                                                                                                                                          \
    X(bool, ShowTabsInTitlebar, "showTabsInTitlebar", true)                                                                                                                                           \
    X(winrt::Microsoft::Terminal::Control::CopyFormat, CopyFormatting, "copyFormatting", 0)                                                                                                           \
    X(bool, WarnAboutLargePaste, "warning.largePaste", true)                                                                                                                                          \
    X(winrt::Microsoft::Terminal::Control::WarnAboutMultiLinePaste, WarnAboutMultiLinePaste, "warning.multiLinePaste", winrt::Microsoft::Terminal::Control::WarnAboutMultiLinePaste::Automatic)       \
    X(Model::LaunchPosition, InitialPosition, "initialPosition", nullptr, nullptr)                                                                                                                    \
    X(bool, CenterOnLaunch, "centerOnLaunch", false)                                                                                                                                                  \
    X(bool, RememberWindowGeometry, "rememberWindowGeometry", true)                                                                                                                                   \
    X(Model::LaunchMode, LaunchMode, "launchMode", LaunchMode::DefaultMode)                                                                                                                           \
    X(bool, SnapToGridOnResize, "snapToGridOnResize", true)                                                                                                                                           \
    X(bool, ShowResizeOverlay, "showResizeOverlay", true)                                                                                                                                             \
    X(bool, AlwaysOnTop, "alwaysOnTop", false)                                                                                                                                                        \
    X(bool, AutoHideWindow, "autoHideWindow", false)                                                                                                                                                  \
    X(Model::TabSwitcherMode, TabSwitcherMode, "tabSwitcherMode", Model::TabSwitcherMode::InOrder)                                                                                                    \
    X(bool, DisableAnimations, "disableAnimations", false)                                                                                                                                            \
    X(hstring, StartupActions, "startupActions", L"")                                                                                                                                                 \
    X(bool, MinimizeToNotificationArea, "minimizeToNotificationArea", false)                                                                                                                          \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, SafeUriSchemes, "safeUriSchemes", winrt::single_threaded_vector<winrt::hstring>({ L"stith" }))                                \
    X(bool, ShowAdminShield, "showAdminShield", true)                                                                                                                                                 \
    X(bool, ShowTabIconOnTaskbar, "showTabIconOnTaskbar", false)                                                                                                                                      \
    X(bool, TrimPaste, "trimPaste", true)                                                                                                                                                             \
    X(bool, PasteImagesAsFiles, "pasteImagesAsFiles", true)                                                                                                                                           \
    X(bool, EnableShellCompletionMenu, "experimental.enableShellCompletionMenu", false)                                                                                                               \
    X(bool, EnableUnfocusedAcrylic, "compatibility.enableUnfocusedAcrylic", true)                                                                                                                     \
    X(winrt::Windows::Foundation::Collections::IVector<Model::NewTabMenuEntry>, NewTabMenu, "newTabMenu", winrt::single_threaded_vector<Model::NewTabMenuEntry>({ Model::RemainingProfilesEntry{} })) \
    X(hstring, SearchWebDefaultQueryUrl, "searchWebDefaultQueryUrl", L"https://www.google.com/search?q=%s")                                                                                           \
    X(bool, ShowTabsFullscreen, "showTabsFullscreen", false)

// MTSM_GLOBAL_SETTINGS is the union of global-only and window settings.
// GlobalAppSettings uses this to keep all settings on one object (for now).
#define MTSM_GLOBAL_SETTINGS(X)  \
    MTSM_GLOBAL_ONLY_SETTINGS(X) \
    MTSM_WINDOW_SETTINGS(X)

// Also add these settings to:
// * Profile.idl
// * TerminalSettings.h
// * TerminalSettings.cpp: TerminalSettings::_ApplyProfileSettings
// * IControlSettings.idl or ICoreSettings.idl
// * ControlProperties.h
#define MTSM_PROFILE_SETTINGS(X)                                                                                                                               \
    X(bool, CursorBlinking, "cursorBlinking", true)                                                                                                            \
    X(int32_t, HistorySize, "historySize", DEFAULT_HISTORY_SIZE)                                                                                               \
    X(bool, SnapOnInput, "snapOnInput", true)                                                                                                                  \
    X(bool, AltGrAliasing, "altGrAliasing", true)                                                                                                              \
    X(hstring, AnswerbackMessage, "answerbackMessage")                                                                                                         \
    X(hstring, Commandline, "commandline", L"%SystemRoot%\\System32\\cmd.exe")                                                                                 \
    X(Microsoft::Terminal::Control::ScrollbarState, ScrollState, "scrollbarState", Microsoft::Terminal::Control::ScrollbarState::Visible)                      \
    X(Microsoft::Terminal::Control::TextAntialiasingMode, AntialiasingMode, "antialiasingMode", Microsoft::Terminal::Control::TextAntialiasingMode::Grayscale) \
    X(hstring, StartingDirectory, "startingDirectory")                                                                                                         \
    X(IMediaResource, Icon, "icon", implementation::MediaResource::FromString(L"\uE756"))                                                                      \
    X(bool, SuppressApplicationTitle, "suppressApplicationTitle", false)                                                                                       \
    X(guid, ConnectionType, "connectionType")                                                                                                                  \
    X(CloseOnExitMode, CloseOnExit, "closeOnExit", CloseOnExitMode::Automatic)                                                                                 \
    X(hstring, TabTitle, "tabTitle")                                                                                                                           \
    X(Model::BellStyle, BellStyle, "bellStyle", BellStyle::Audible)                                                                                            \
    X(IEnvironmentVariableMap, EnvironmentVariables, "environment", nullptr)                                                                                   \
    X(bool, RightClickContextMenu, "rightClickContextMenu", false)                                                                                             \
    X(Windows::Foundation::Collections::IVector<IMediaResource>, BellSound, "bellSound", nullptr)                                                              \
    X(bool, Elevate, "elevate", false)                                                                                                                         \
    X(bool, ShellIntegration, "shellIntegration", true)                                                                                                        \
    X(bool, KeepRunning, "keepRunning", false)                                                                                                                 \
    X(bool, AutoMarkPrompts, "autoMarkPrompts", true)                                                                                                          \
    X(bool, ShowMarks, "showMarksOnScrollbar", false)                                                                                                          \
    X(bool, RepositionCursorWithMouse, "experimental.repositionCursorWithMouse", false)                                                                        \
    X(bool, ReloadEnvironmentVariables, "compatibility.reloadEnvironmentVariables", true)                                                                      \
    X(bool, RainbowSuggestions, "experimental.rainbowSuggestions", false)                                                                                      \
    X(bool, ForceVTInput, "compatibility.input.forceVT", false)                                                                                                \
    X(bool, AllowKittyKeyboardMode, "compatibility.kittyKeyboardMode", true)                                                                                   \
    X(bool, AllowVtChecksumReport, "compatibility.allowDECRQCRA", false)                                                                                       \
    X(bool, AllowVtCursorBlinking, "compatibility.allowCursorBlinking", true)                                                                                  \
    X(bool, AllowVtClipboardWrite, "compatibility.allowOSC52", true)                                                                                           \
    X(bool, AllowOscNotifications, "compatibility.allowOSC777", false)                                                                                         \
    X(bool, NotifyWhenFocused, "compatibility.notifyWhenFocused", false)                                                                                       \
    X(bool, ShowProgramStatus, "showProgramStatus", true)                                                                                                      \
    X(bool, ShowPagesInOutput, "showPagesInOutput", true)                                                                                                      \
    X(CommandFinishNotification, NotifyOnCommandFinish, "notifyOnCommandFinish", CommandFinishNotification::Never)                                             \
    X(int32_t, NotifyOnCommandFinishAfter, "notifyOnCommandFinishAfter", 10)                                                                                   \
    X(CommandFinishAction, NotifyOnCommandFinishAction, "notifyOnCommandFinishAction", CommandFinishAction::All)                                               \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, WatchFor, "watchFor", nullptr)                                                         \
    X(CommandFinishAction, WatchForAction, "watchForAction", CommandFinishAction::All)                                                                         \
    X(bool, AllowKeypadMode, "compatibility.allowDECNKM", false)                                                                                               \
    X(hstring, DragDropDelimiter, "dragDropDelimiter", L" ")                                                                                                   \
    X(bool, AllowTmuxControl, "tmuxControl", false)                                                                                                            \
    X(Microsoft::Terminal::Control::PathTranslationStyle, PathTranslationStyle, "pathTranslationStyle", Microsoft::Terminal::Control::PathTranslationStyle::None)

// Intentionally omitted Profile settings:
// * Name
// * Updates
// * Guid
// * Hidden
// * Source
// * Padding: needs special FromJson parsing
// * TabColor: is an optional setting, so needs to be set with INHERITABLE_NULLABLE_SETTING

#define MTSM_FONT_SETTINGS(X)                                                          \
    X(hstring, FontFace, "face", DEFAULT_FONT_FACE)                                    \
    X(float, FontSize, "size", DEFAULT_FONT_SIZE)                                      \
    X(winrt::Windows::UI::Text::FontWeight, FontWeight, "weight", DEFAULT_FONT_WEIGHT) \
    X(IFontAxesMap, FontAxes, "axes")                                                  \
    X(IFontFeatureMap, FontFeatures, "features")                                       \
    X(bool, EnableBuiltinGlyphs, "builtinGlyphs", true)                                \
    X(bool, EnableColorGlyphs, "colorGlyphs", true)                                    \
    X(hstring, BoldFontFace, "boldFace")                                               \
    X(int32_t, BoldFontWeight, "boldWeight", 0)                                        \
    X(hstring, ItalicFontFace, "italicFace")                                           \
    X(int32_t, ItalicFontWeight, "italicWeight", 0)                                    \
    X(hstring, BoldItalicFontFace, "boldItalicFace")                                   \
    X(int32_t, BoldItalicFontWeight, "boldItalicWeight", 0)                            \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, FontRanges, "ranges", nullptr) \
    X(winrt::hstring, CellWidth, "cellWidth")                                          \
    X(winrt::hstring, CellHeight, "cellHeight")

#define MTSM_APPEARANCE_SETTINGS(X)                                                                                                                                \
    X(Core::CursorStyle, CursorShape, "cursorShape", Core::CursorStyle::Bar)                                                                                       \
    X(uint32_t, CursorHeight, "cursorHeight", DEFAULT_CURSOR_HEIGHT)                                                                                               \
    X(float, BackgroundImageOpacity, "backgroundImageOpacity", 1.0f)                                                                                               \
    X(winrt::Windows::UI::Xaml::Media::Stretch, BackgroundImageStretchMode, "backgroundImageStretchMode", winrt::Windows::UI::Xaml::Media::Stretch::UniformToFill) \
    X(winrt::Windows::Foundation::Collections::IVector<winrt::hstring>, BackgroundGradient, "backgroundGradient", nullptr)                                         \
    X(winrt::Microsoft::Terminal::Control::GradientMotion, BackgroundGradientMotion, "backgroundGradientMotion", winrt::Microsoft::Terminal::Control::GradientMotion::None)\
    X(bool, RetroTerminalEffect, "experimental.retroTerminalEffect", false)                                                                                        \
    X(IMediaResource, PixelShaderPath, "experimental.pixelShaderPath", implementation::MediaResource::Empty())                                                     \
    X(winrt::Windows::Foundation::Collections::IVector<IMediaResource>, Shaders, "shaders", nullptr)                                                               \
    X(winrt::Microsoft::Terminal::Control::ShaderAnimation, ShaderAnimation, "shaderAnimation", winrt::Microsoft::Terminal::Control::ShaderAnimation::Focused)     \
    X(IMediaResource, PixelShaderImagePath, "experimental.pixelShaderImagePath", implementation::MediaResource::Empty())                                           \
    X(ConvergedAlignment, BackgroundImageAlignment, "backgroundImageAlignment", ConvergedAlignment::Horizontal_Center | ConvergedAlignment::Vertical_Center)       \
    X(IMediaResource, BackgroundImagePath, "backgroundImage", implementation::MediaResource::Empty())                                                              \
    X(Model::IntenseStyle, IntenseTextStyle, "intenseTextStyle", Model::IntenseStyle::Bright)                                                                      \
    X(Core::AdjustTextMode, AdjustIndistinguishableColors, "adjustIndistinguishableColors", Core::AdjustTextMode::Automatic)                                       \
    X(bool, UseAcrylic, "useAcrylic", false)

// Intentionally omitted Appearance settings:
// * ForegroundKey, BackgroundKey, SelectionBackgroundKey, CursorColorKey: all optional colors
// * Opacity: needs special parsing

#define MTSM_THEME_SETTINGS(X)                                                                   \
    X(winrt::Microsoft::Terminal::Settings::Model::WindowTheme, Window, "window", nullptr)       \
    X(winrt::Microsoft::Terminal::Settings::Model::SettingsTheme, Settings, "settings", nullptr) \
    X(winrt::Microsoft::Terminal::Settings::Model::TabRowTheme, TabRow, "tabRow", nullptr)       \
    X(winrt::Microsoft::Terminal::Settings::Model::TabTheme, Tab, "tab", nullptr)

#define MTSM_THEME_WINDOW_SETTINGS(X)                                                                                              \
    X(winrt::Windows::UI::Xaml::ElementTheme, RequestedTheme, "applicationTheme", winrt::Windows::UI::Xaml::ElementTheme::Default) \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, Frame, "frame", nullptr)                                            \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, UnfocusedFrame, "unfocusedFrame", nullptr)                          \
    X(bool, RainbowFrame, "experimental.rainbowFrame", false)                                                                      \
    X(bool, UseMica, "useMica", false)                                                                                             \
    X(bool, ShowWorkspacesButton, "showWorkspacesButton", true)

#define MTSM_THEME_SETTINGS_SETTINGS(X) \
    X(winrt::Windows::UI::Xaml::ElementTheme, RequestedTheme, "theme", winrt::Windows::UI::Xaml::ElementTheme::Default)

#define MTSM_THEME_TABROW_SETTINGS(X)                                                             \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, Background, "background", nullptr) \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, UnfocusedBackground, "unfocusedBackground", nullptr)

#define MTSM_THEME_TAB_SETTINGS(X)                                                                                                                     \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, Background, "background", nullptr)                                                      \
    X(winrt::Microsoft::Terminal::Settings::Model::ThemeColor, UnfocusedBackground, "unfocusedBackground", nullptr)                                    \
    X(winrt::Microsoft::Terminal::Settings::Model::IconStyle, IconStyle, "iconStyle", winrt::Microsoft::Terminal::Settings::Model::IconStyle::Default) \
    X(winrt::Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility, ShowCloseButton, "showCloseButton", winrt::Microsoft::Terminal::Settings::Model::TabCloseButtonVisibility::Always)
