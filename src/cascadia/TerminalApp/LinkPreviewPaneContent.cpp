// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "../inc/PreviewPresentation.h"
#include <winrt/Windows.UI.Xaml.Shapes.h>
#include "LinkPreviewPaneContent.h"
#include "../TerminalSettingsAppAdapterLib/TerminalSettings.h"
#include "../../types/inc/utils.hpp"
#include "LinkPreviewPaneContent.g.cpp"

using namespace winrt::Microsoft::Terminal;
using namespace winrt::Microsoft::Terminal::Settings;
using namespace winrt::Microsoft::Terminal::Settings::Model;

// Deliberately NOT "using namespace winrt::Windows::UI::Xaml::Controls": that
// would bring the class Controls::Control into scope alongside the namespace
// Microsoft::Terminal::Control, and every Control::HyperlinkPreview below would
// stop compiling as ambiguous.
using namespace winrt::Windows::UI::Xaml;

namespace winrt
{
    namespace MUX = Microsoft::UI::Xaml;
    namespace WUX = Windows::UI::Xaml;
    using IInspectable = Windows::Foundation::IInspectable;
}

namespace winrt::TerminalApp::implementation
{
    LinkPreviewPaneContent::LinkPreviewPaneContent()
    {
        InitializeComponent();
        SourceLink().Click([weak = get_weak()](auto&&, auto&&) {
            if (const auto self = weak.get(); self && self->_provider && self->_linkSettings)
                self->_provider.InvokeLinkAction(self->_sourceText, self->_linkSettings, L"open");
        });
        _followStreamerMode();
    }

    void LinkPreviewPaneContent::_followStreamerMode()
    {
        _streamerModeChanged = Control::StreamerMode::Changed(winrt::auto_revoke, [weakThis = get_weak(), dispatcher = Dispatcher()](auto&&, auto&&) {
            // Any window may have changed it.
            dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::High, [weakThis]() {
                if (const auto self = weakThis.get())
                {
                    try
                    {
                        winrt::Microsoft::Terminal::UI::HiddenText::Apply(*self);
                    }
                    CATCH_LOG();
                }
            });
        });
    }

    void LinkPreviewPaneContent::SetLinkSettings(const Control::IControlSettings& settings, bool compact, int32_t depth)
    {
        _linkSettings = settings; _compact = compact; _depth = depth;
        PaneChromeHeader().Visibility(compact ? Visibility::Collapsed : Visibility::Visible);
        SourceLink().Visibility(compact ? Visibility::Collapsed : Visibility::Visible);
        CloseButton().Visibility(compact ? Visibility::Collapsed : Visibility::Visible);
        HideTooltipsSwitch().Visibility(compact ? Visibility::Collapsed : Visibility::Visible);
        PinLinkButton().Visibility(compact ? Visibility::Collapsed : Visibility::Visible);
        TitleText().FontSize(compact ? 15 : 18);
        // Most rows are empty in a card, and each still brings its gap.
        RootLayout().RowSpacing(compact ? 4 : 8);
    }

    void LinkPreviewPaneContent::UpdateSettings(const Model::CascadiaSettings& settings, const Model::WindowSettings& windowSettings)
    {
        const auto profile = settings.FindProfile(windowSettings.DefaultProfile());
        if (!profile) return;
        const auto adapted = Settings::TerminalSettings::CreateForPreview(settings, windowSettings, profile);
        if (_linkSettings)
        {
            adapted->Commandline(_linkSettings.Commandline());
            adapted->PathTranslationStyle(_linkSettings.PathTranslationStyle());
        }
        _linkSettings = adapted.as<Control::IControlSettings>();
        if (_preview) _render(_preview);
    }

    void LinkPreviewPaneContent::SetPreviewProvider(const Control::IHyperlinkPreviewProvider& provider)
    {
        _provider = provider;
    }

    // Safe to call on a pane that is already open, because that is the whole point
    // of reusing one: pressing "Show in pane" on a second link retargets the pane
    // that is already there rather than splitting again.
    void LinkPreviewPaneContent::ShowLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath)
    {
        // An explicit selection replaces the pin; hover never changes it.
        _pinnedText = {};
        _pinnedPreview = nullptr;
        PinLinkButton().IsChecked(false);
        _showLink(text, integrationHint, resolvedFilePath);
    }

    void LinkPreviewPaneContent::HoverLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath, bool preferred)
    {
        if (!_pinnedText.empty() && _sourceText == _pinnedText) _pinnedTab = _selectedTab;
        if (_hideTooltips || !_pinnedText.empty() || preferred) _showLink(text, integrationHint, resolvedFilePath);
    }

    void LinkPreviewPaneContent::EndHover()
    {
        if (_pinnedText.empty() || _sourceText == _pinnedText) return;
        const auto cached = _pinnedPreview;
        _showLink(_pinnedText, _pinnedHint, _pinnedFilePath);
        if (cached)
        {
            ++_generation; // A late temporary preview must never replace the pin.
            _setLoading(false);
            _render(cached);
            _showTab(_pinnedTab);
        }
    }

    void LinkPreviewPaneContent::_pinClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (PinLinkButton().IsChecked().Value())
        {
            _pinnedText = _sourceText;
            _pinnedHint = _integrationHint;
            _pinnedFilePath = _resolvedFilePath;
            _pinnedPreview = LoadingRing().IsActive() ? nullptr : _preview;
            _pinnedTab = _selectedTab;
        }
        else
        {
            _pinnedText = {};
            _pinnedPreview = nullptr;
        }
    }

    void LinkPreviewPaneContent::_showLink(const winrt::hstring& text, const winrt::hstring& integrationHint, const winrt::hstring& resolvedFilePath)
    {
        if (text.empty())
        {
            return;
        }

        if (_preview && text == _sourceText && integrationHint == _integrationHint && resolvedFilePath == _resolvedFilePath)
        {
            // Already showing exactly this. Re-fetching would only make the pane
            // flicker through its loading state for no new information.
            return;
        }

        _sourceText = text;
        SourceLinkText().Text(text);
        winrt::Microsoft::Terminal::UI::HiddenText::Apply(SourceLinkText());
        _resolvedFilePath = resolvedFilePath;
        _integrationHint = integrationHint;
        _undoChoiceId = {};

        // Something to call the pane by until the integration says what this is.
        _title = text;
        TitleChanged.raise(*this, nullptr);

        _fetch(++_generation, false);
    }

    safe_void_coroutine LinkPreviewPaneContent::_fetch(uint32_t generation, bool refresh)
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _provider };
        const auto dispatcher{ Dispatcher() };
        const auto text{ _sourceText };
        const auto hint{ _integrationHint };
        const auto filePath{ _resolvedFilePath };
        if (!provider || !dispatcher || text.empty())
        {
            co_return;
        }

        _setLoading(true);

        Control::HyperlinkPreview preview{ nullptr };
        try
        {
            if (hint.empty() && ::Microsoft::Console::Utils::SplitRemoteFileUri(std::wstring_view{ filePath }))
            {
                const auto distro = _linkSettings ? ::Microsoft::Console::Utils::WslDistroForCommandline(_linkSettings.Commandline(), _linkSettings.PathTranslationStyle() == Control::PathTranslationStyle::WSL) : std::wstring{};
                const auto operation = provider.GetRemoteFilePreviewAsync(filePath, winrt::hstring{ distro });
                _filePreviewOperation = operation;
                preview = co_await operation;
            }
            else if (hint.empty() && !filePath.empty())
            {
                const auto operation = provider.GetFilePreviewAsync(filePath);
                _filePreviewOperation = operation;
                preview = co_await operation;
            }
            else
            {
                preview = refresh ? co_await provider.RefreshAsync(text, hint) :
                                    co_await provider.GetPreviewAsync(text, hint);
            }
        }
        CATCH_LOG();

        co_await wil::resume_foreground(dispatcher);

        const auto self = weakThis.get();
        if (!self || self->_generation != generation)
        {
            co_return;
        }

        self->_setLoading(false);
        self->_render(preview);
    }

    void LinkPreviewPaneContent::_setLoading(bool loading)
    {
        if (loading)
        {
            if (_filePreviewOperation) { _filePreviewOperation.Cancel(); _filePreviewOperation = nullptr; }
            FilePreviewHost().Content(nullptr);
            HeaderIcon().Content(nullptr);
            IntegrationName().Text(winrt::hstring{});
            TicketBreadcrumbHost().Children().Clear();
            TicketStatusHost().Children().Clear();
            TicketMetadataHost().Children().Clear();
            TitleText().Text(_untitled());
            winrt::Microsoft::Terminal::UI::HiddenText::Apply(TitleText());
            FieldsHost().Children().Clear();
            BodyHost().Children().Clear();
            CommentsHost().Children().Clear();
            // Shown again for whatever is arriving: _render takes it back down
            // only for an integration that drew a breadcrumb in its place.
            SourceLink().Visibility(_compact ? Visibility::Collapsed : Visibility::Visible);
            _rebuildTabStrip(nullptr);
            _rebuildActions(nullptr);
            _setError(winrt::hstring{});
        }
        LoadingRing().IsActive(loading);
        LoadingRing().Visibility(loading ? Visibility::Visible : Visibility::Collapsed);
        RefreshButton().IsEnabled(!loading);
    }

    void LinkPreviewPaneContent::_setError(const winrt::hstring& message)
    {
        ErrorText().Text(message);
        ErrorText().Visibility(message.empty() ? Visibility::Collapsed : Visibility::Visible);
    }

    void LinkPreviewPaneContent::_render(const Control::HyperlinkPreview& preview)
    {
        _preview = preview;
        _failed = !preview || !preview.Error().empty();
        if (!_pinnedText.empty() && _sourceText == _pinnedText) _pinnedPreview = preview;
        FilePreviewHost().Content(Control::HyperlinkPreviewHelpers::CreateFileView(preview, _compact));

        if (!preview)
        {
            HeaderIcon().Content(nullptr);
            IntegrationName().Text(winrt::hstring{});
            TicketBreadcrumbHost().Children().Clear();
            TicketStatusHost().Children().Clear();
            TicketMetadataHost().Children().Clear();
            TitleText().Text(_untitled());
            FieldsHost().Children().Clear();
            BodyHost().Children().Clear();
            CommentsHost().Children().Clear();
            _rebuildTabStrip(nullptr);
            _rebuildActions(nullptr);
            _setError(RS_(L"LinkPreviewUnavailable"));
            _updateEmbed();
            winrt::Microsoft::Terminal::UI::HiddenText::Apply(*this);
            return;
        }

        IntegrationName().Text(preview.IntegrationName());
        if (const auto icon = preview.IntegrationIcon(); !icon.empty())
        {
            HeaderIcon().Content(winrt::Microsoft::Terminal::UI::IconPathConverter::IconWUX(icon));
        }
        else
        {
            HeaderIcon().Content(nullptr);
        }

        _setError(preview.Error());

        // The title is the pane's title too, so the tab header follows whatever the
        // integration decided this thing is called.
        auto title = _untitled();
        if (const auto fields = preview.Fields())
        {
            for (const auto& field : fields)
            {
                if (field && field.IsTitle() && !field.Value().empty())
                {
                    title = field.Value();
                    break;
                }
            }
        }
        TitleText().Text(title);
        TicketBreadcrumbHost().Children().Clear();
        TicketStatusHost().Children().Clear();
        TicketMetadataHost().Children().Clear();
        if (const auto fields = preview.Fields()) for (const auto& field : fields)
        {
            const auto placement = field ? field.Placement() : winrt::hstring{};
            if (!field || (placement != L"status" && placement != L"header" && placement != L"breadcrumb")) continue;
            if (placement == L"status")
            {
                Controls::TextBlock text;
                text.Text(field.Value());
                Controls::Border badge;
                badge.Child(text);
                badge.Padding(Thickness{ 6, 2, 6, 2 });
                badge.CornerRadius(Windows::UI::Xaml::CornerRadius{ 4 });
                badge.Background(Control::HyperlinkPreviewHelpers::BadgeBrush(field.Color()));
                TicketStatusHost().Children().Append(badge);
            }
            else
            {
                // A breadcrumb reads as one trail, so the slash between two of its
                // entries is drawn by whichever arrives second rather than declared
                // by either of them.
                const auto host = placement == L"breadcrumb" ? TicketBreadcrumbHost() : TicketMetadataHost();
                if (placement == L"breadcrumb" && host.Children().Size() > 0)
                {
                    Controls::TextBlock separator;
                    separator.Text(winrt::hstring{ L"/" });
                    separator.Opacity(0.5);
                    separator.VerticalAlignment(VerticalAlignment::Center);
                    host.Children().Append(separator);
                }

                Controls::HyperlinkButton link;
                Controls::StackPanel content;
                content.Orientation(Controls::Orientation::Horizontal);
                content.Spacing(4);
                if (!field.IconUri().empty())
                {
                    Controls::Image icon;
                    icon.Width(16); icon.Height(16);
                    icon.VerticalAlignment(VerticalAlignment::Center);
                    icon.Source(Control::HyperlinkPreviewHelpers::ImageFromUri(field.IconUri()));
                    content.Children().Append(icon);
                }
                Controls::TextBlock value; value.Text(field.Value());
                content.Children().Append(value);
                if (field.LinkUri().empty()) { host.Children().Append(content); continue; }
                link.Content(content);
                link.Padding(Thickness{ 0 });
                try { link.NavigateUri(Windows::Foundation::Uri{ field.LinkUri() }); } CATCH_LOG();
                Control::HyperlinkPreviewHelpers::AttachLinkTooltips(link, _provider, _linkSettings, _compact, _depth);
                host.Children().Append(link);
            }
        }
        // The breadcrumb says what the source line says and more, and its own
        // entry for this ticket opens the same link, so the two are never shown
        // one above the other.
        const auto hasBreadcrumb = TicketBreadcrumbHost().Children().Size() > 0;
        SourceLink().Visibility(_compact || hasBreadcrumb ? Visibility::Collapsed : Visibility::Visible);
        if (title != _title)
        {
            _title = title;
            TitleChanged.raise(*this, nullptr);
        }

        _renderFields(preview);
        // Empty hosts are collapsed, because a visible one still brings the
        // spacing of the panel it is in.
        const auto showUnlessEmpty = [](const Controls::Panel& host) {
            host.Visibility(host.Children().Size() > 0 ? Visibility::Visible : Visibility::Collapsed);
        };
        showUnlessEmpty(TicketBreadcrumbHost());
        showUnlessEmpty(TicketMetadataHost());
        FilePreviewHost().Visibility(FilePreviewHost().Content() ? Visibility::Visible : Visibility::Collapsed);
        _rebuildTabStrip(preview);
        _rebuildActions(preview);
        _updateEmbed();
        winrt::Microsoft::Terminal::UI::HiddenText::Apply(*this);
    }

    bool LinkPreviewPaneContent::HasPage()
    {
        return _preview && !_preview.EmbedUrl().empty() && Control::WebEmbedHost::IsAvailable();
    }

    winrt::hstring LinkPreviewPaneContent::PageLabel()
    {
        const auto name = _preview ? std::wstring{ _preview.IntegrationName() } : std::wstring{};
        return winrt::hstring{ fmt::format(fmt::runtime(std::wstring_view{ RS_(_embedOpen ? L"LinkPreviewEmbedHide" : L"LinkPreviewEmbedShow") }), name) };
    }

    void LinkPreviewPaneContent::PageHeight(double height)
    {
        EmbedHost().Height(height);
    }

    void LinkPreviewPaneContent::_embedClick(const IInspectable&, const RoutedEventArgs&)
    {
        TogglePage();
    }

    void LinkPreviewPaneContent::TogglePage()
    {
        if (_embedOpen)
        {
            _leaveEmbed();
        }
        else
        {
            _embedOpen = true;
            _updateEmbed();
        }
    }

    // Brings the button and the page in line with the preview on show: offered when the
    // integration has a page for this link, and -- while it is switched on -- showing it.
    void LinkPreviewPaneContent::_updateEmbed()
    {
        const auto notify = wil::scope_exit([&]() {
            if (Updated)
            {
                Updated();
            }
        });
        const auto url = _preview ? _preview.EmbedUrl() : winrt::hstring{};
        const auto canEmbed = HasPage();

        EmbedButton().Visibility(canEmbed && !_compact ? Visibility::Visible : Visibility::Collapsed);
        if (!canEmbed)
        {
            if (_embedOpen)
            {
                // A link with no page of its own: back to its summary, but the switch
                // stays on for the next one that has one.
                if (_embedHost)
                {
                    _embedHost.Hide();
                }
                EmbedHost().Visibility(Visibility::Collapsed);
                ContentScroll().Visibility(Visibility::Visible);
            }
            return;
        }
        EmbedButton().Content(winrt::box_value(PageLabel()));
        if (!_embedOpen)
        {
            return;
        }

        if (!_embedHost)
        {
            // 0 in a pane, which has no window handle of its own to give: the host
            // takes the window that holds focus, which this click is in.
            _embedHost = Control::WebEmbedHost{ EmbedHost(), _hostWindow };
            _embedHost.OpenLinkRequested([weak = get_weak()](auto&&, const winrt::hstring& uri) {
                if (const auto self = weak.get(); self && self->_provider && self->_linkSettings)
                {
                    self->_provider.InvokeLinkAction(uri, self->_linkSettings, L"open");
                }
            });
            _embedHost.EscapePressed([weak = get_weak()](auto&&, auto&&) {
                if (const auto self = weak.get())
                {
                    self->_leaveEmbed();
                }
            });
        }

        ContentScroll().Visibility(Visibility::Collapsed);
        TabStrip().Visibility(Visibility::Collapsed);
        EmbedHost().Visibility(Visibility::Visible);

        const auto dark = ActualTheme() == ElementTheme::Dark;
        std::wstring target{ url };
        target += target.find(L'?') == std::wstring::npos ? L'?' : L'&';
        target += dark ? L"theme=dark" : L"theme=light";
        _embedHost.Show(winrt::hstring{ target }, dark);
    }

    void LinkPreviewPaneContent::_leaveEmbed()
    {
        _embedOpen = false;
        if (_embedHost)
        {
            _embedHost.Hide();
        }
        EmbedHost().Visibility(Visibility::Collapsed);
        ContentScroll().Visibility(Visibility::Visible);
        // The strip decides for itself whether it has anything to show.
        _rebuildTabStrip(_preview);
        _updateEmbed();
    }

    // The pane has room for headings, so grouped fields get them. Groups appear in
    // the order the integration first mentioned them, and every field carrying the
    // same group key lands under one heading however it was interleaved.
    void LinkPreviewPaneContent::_renderFields(const Control::HyperlinkPreview& preview)
    {
        const auto host = FieldsHost();
        host.Children().Clear();

        const auto fields = preview ? preview.Fields() : nullptr;
        if (!fields)
        {
            return;
        }

        std::vector<winrt::hstring> order;
        std::vector<winrt::hstring> labels;
        std::vector<std::vector<Control::HyperlinkPreviewField>> groups;

        for (const auto& field : fields)
        {
            if (!field)
            {
                continue;
            }

            const auto key = field.Group();
            const auto found = std::find(order.begin(), order.end(), key);
            auto index = static_cast<size_t>(found - order.begin());
            if (found == order.end())
            {
                index = order.size();
                order.emplace_back(key);
                labels.emplace_back(field.GroupLabel());
                groups.emplace_back();
            }
            groups[index].emplace_back(field);
        }

        for (size_t i = 0; i < order.size(); ++i)
        {
            if (!order[i].empty())
            {
                Controls::TextBlock heading;
                heading.Text(labels[i].empty() ? order[i] : labels[i]);
                heading.FontWeight(Windows::UI::Text::FontWeight{ 600 });
                heading.Opacity(0.8);
                heading.TextWrapping(TextWrapping::Wrap);
                host.Children().Append(heading);
            }

            host.Children().Append(_makeFieldRows(groups[i]));
        }
    }

    // One Grid for the whole group, so every label in it lines up: the same reason
    // the card builds its list in code rather than from a per-row DataTemplate.
    UIElement LinkPreviewPaneContent::_makeFieldRows(const std::vector<Control::HyperlinkPreviewField>& fields)
    {
        Controls::Grid grid;
        grid.ColumnSpacing(10);
        grid.RowSpacing(3);
        {
            Controls::ColumnDefinition labelColumn;
            labelColumn.Width(GridLength{ 0, GridUnitType::Auto });
            labelColumn.MinWidth(80);
            grid.ColumnDefinitions().Append(labelColumn);

            Controls::ColumnDefinition valueColumn;
            valueColumn.Width(GridLength{ 1, GridUnitType::Star });
            grid.ColumnDefinitions().Append(valueColumn);
        }

        auto row = 0;
        for (const auto& field : fields)
        {
            // The title already has its own place at the top of the pane, so it is
            // skipped here rather than repeated inside the field list.
            if (field.IsTitle() || field.Placement() == L"header" || field.Placement() == L"status" ||
                field.Placement() == L"breadcrumb" ||
                (_compact && ::Microsoft::Terminal::PreviewPresentation::IsZeroCount(field.Value())))
            {
                continue;
            }

            Controls::RowDefinition rowDefinition;
            rowDefinition.Height(GridLength{ 0, GridUnitType::Auto });
            grid.RowDefinitions().Append(rowDefinition);

            Controls::TextBlock label;
            label.Text(field.Label());
            const bool zero = ::Microsoft::Terminal::PreviewPresentation::IsZeroCount(field.Value());
            label.Opacity(zero ? 0.45 : 0.7);
            label.VerticalAlignment(VerticalAlignment::Top);
            label.TextWrapping(TextWrapping::Wrap);
            Controls::Grid::SetRow(label, row);
            Controls::Grid::SetColumn(label, 0);
            grid.Children().Append(label);

            // A Grid and not a horizontal StackPanel: a horizontal StackPanel
            // measures with infinite width, so nothing inside it ever wraps.
            Controls::Grid cell;
            cell.Opacity(zero ? 0.45 : 1.0);
            cell.ColumnSpacing(6);
            {
                Controls::ColumnDefinition iconColumn;
                iconColumn.Width(GridLength{ 16, GridUnitType::Pixel });
                cell.ColumnDefinitions().Append(iconColumn);

                Controls::ColumnDefinition valueColumn;
                valueColumn.Width(GridLength{ 1, GridUnitType::Star });
                cell.ColumnDefinitions().Append(valueColumn);
            }

            if (field.HasIcon())
            {
                Controls::Image icon;
                icon.Width(16);
                icon.Height(16);
                icon.VerticalAlignment(VerticalAlignment::Top);
                icon.Margin(Thickness{ 0, 2, 0, 0 });
                icon.Source(Control::HyperlinkPreviewHelpers::ImageFromUri(field.IconUri()));
                Controls::Grid::SetColumn(icon, 0);
                cell.Children().Append(icon);
            }

            if (field.IsBadge())
            {
                Controls::Border badge;
                badge.Padding(Thickness{ 6, 1, 6, 1 });
                badge.CornerRadius(Windows::UI::Xaml::CornerRadius{ 4, 4, 4, 4 });
                badge.Background(Control::HyperlinkPreviewHelpers::BadgeBrush(field.Color()));
                badge.HorizontalAlignment(HorizontalAlignment::Left);
                badge.VerticalAlignment(VerticalAlignment::Top);

                Controls::TextBlock badgeText;
                badgeText.FontSize(12);
                badgeText.Text(field.Value());
                winrt::Microsoft::Terminal::UI::HiddenText::Label(badgeText, field.Label());
                badge.Child(badgeText);

                Controls::Grid::SetColumn(badge, 1);
                cell.Children().Append(badge);
            }
            else if (!field.LinkUri().empty())
            {
                // A row whose value IS somewhere to go -- a pull request against
                // the ticket -- is worth clicking, and worth hovering: the nested
                // preview resolves it with whichever integration claims it, so a
                // Jira row leads to a GitHub card.
                Controls::TextBlock text;
                text.Text(field.Value());
                text.TextWrapping(TextWrapping::Wrap);
                winrt::Microsoft::Terminal::UI::HiddenText::Label(text, field.Label());

                Controls::HyperlinkButton link;
                link.Content(text);
                link.Padding(Thickness{ 0 });
                link.HorizontalAlignment(HorizontalAlignment::Left);
                try { link.NavigateUri(Windows::Foundation::Uri{ field.LinkUri() }); } CATCH_LOG();
                Control::HyperlinkPreviewHelpers::AttachLinkTooltips(link, _provider, _linkSettings, _compact, _depth);
                Controls::Grid::SetColumn(link, 1);
                cell.Children().Append(link);
            }
            else
            {
                Controls::TextBlock value;
                value.Text(field.Value());
                value.TextWrapping(TextWrapping::Wrap);
                value.IsTextSelectionEnabled(true);
                winrt::Microsoft::Terminal::UI::HiddenText::Label(value, field.Label());
                Controls::Grid::SetColumn(value, 1);
                cell.Children().Append(value);
            }

            Controls::Grid::SetRow(cell, row);
            Controls::Grid::SetColumn(cell, field.Label().empty() ? 0 : 1);
            if (field.Label().empty()) Controls::Grid::SetColumnSpan(cell, 2);
            grid.Children().Append(cell);
            ++row;
        }

        return grid;
    }

    // Jira ADF and Markdown share the rich renderer in both the card and pane.
    UIElement LinkPreviewPaneContent::_makeBodyElement(const winrt::hstring& body, const winrt::hstring& format)
    {
        if (til::equals_insensitive_ascii(std::wstring_view{ format }, L"markdown") && !body.empty())
        {
            try
            {
                const auto baseUrl = _preview ? _preview.ResolvedUri() : winrt::hstring{};
                const auto service = _preview ? _preview.IntegrationId() : winrt::hstring{};
                auto element = winrt::Microsoft::Terminal::UI::Markdown::Builder::ConvertFromService(body, baseUrl, service);
                Control::HyperlinkPreviewHelpers::AttachLinkTooltips(element, _provider, _linkSettings, _compact, _depth);
                return element;
            }
            CATCH_LOG();
        }

        return Control::HyperlinkPreviewHelpers::CreateTextView(body, _provider, _linkSettings, _compact, _depth);
    }

    void LinkPreviewPaneContent::_renderBody(const Control::HyperlinkPreviewTab& tab)
    {
        const auto host = BodyHost();
        host.Children().Clear();

        if (!tab)
        {
            return;
        }

        host.Children().Append(_makeBodyElement(tab.Body(), tab.Format()));
    }

    void LinkPreviewPaneContent::_renderComments(const Control::HyperlinkPreviewTab& tab)
    {
        const auto host = CommentsHost();
        host.Children().Clear();

        const auto comments = tab ? tab.Comments() : nullptr;
        if (!comments)
        {
            return;
        }

        for (const auto& comment : comments)
        {
            if (!comment)
            {
                continue;
            }

            Controls::Grid entry;
            entry.ColumnSpacing(12);
            {
                Controls::ColumnDefinition avatarColumn;
                avatarColumn.Width(GridLength{ 0, GridUnitType::Auto });
                entry.ColumnDefinitions().Append(avatarColumn);

                Controls::ColumnDefinition bodyColumn;
                bodyColumn.Width(GridLength{ 1, GridUnitType::Star });
                entry.ColumnDefinitions().Append(bodyColumn);
            }

            if (const auto avatar = comment.AvatarUri(); !avatar.empty())
            {
                Windows::UI::Xaml::Shapes::Ellipse image;
                image.Width(_compact ? 20 : 40);
                image.Height(_compact ? 20 : 40);
                image.VerticalAlignment(VerticalAlignment::Top);
                Media::ImageBrush brush;
                brush.ImageSource(Control::HyperlinkPreviewHelpers::ImageFromUri(avatar));
                brush.Stretch(Media::Stretch::UniformToFill);
                image.Fill(brush);
                Controls::Grid::SetColumn(image, 0);
                entry.Children().Append(image);
            }

            Controls::StackPanel text;
            text.Spacing(2);

            Controls::TextBlock heading;
            heading.Text(_compact ? winrt::hstring{ std::wstring{ comment.Author() } + L" · " + std::wstring{ comment.Time() } } : comment.Author());
            heading.FontSize(_compact ? 12 : 16);
            heading.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
            heading.TextWrapping(TextWrapping::Wrap);
            text.Children().Append(heading);
            if (!_compact && !comment.Time().empty())
            {
                Controls::TextBlock time;
                time.Text(comment.Time());
                time.FontSize(12);
                time.Opacity(0.7);
                time.Margin(Thickness{ 0, 0, 0, 8 });
                text.Children().Append(time);
            }

            // A comment body is formatted the same way its tab says, exactly like a
            // Body tab: GitHub and Jira's ADF both arrive as Markdown, and
            // nothing on the comment itself tells the two apart.
            text.Children().Append(_makeBodyElement(comment.Body(), tab.Format()));

            Controls::Grid::SetColumn(text, 1);
            entry.Children().Append(text);

            host.Children().Append(entry);
        }
    }

    void LinkPreviewPaneContent::_rebuildTabStrip(const Control::HyperlinkPreview& preview)
    {
        const auto strip = TabStrip();
        strip.Children().Clear();
        _selectedTab = -1;

        const auto tabs = preview ? preview.Tabs() : nullptr;
        if (!tabs || tabs.Size() == 0)
        {
            strip.Visibility(Visibility::Collapsed);
            _showTab(-1);
            return;
        }

        auto addButton = [&](const winrt::hstring& label, int32_t index) {
            Controls::Primitives::ToggleButton button;
            button.Content(winrt::box_value(label));
            button.Tag(winrt::box_value(index));
            button.Padding(Thickness{ 10, 3, 10, 3 });
            button.MinWidth(0);
            button.IsChecked(index == _selectedTab);
            button.Click({ this, &LinkPreviewPaneContent::_tabClick });
            strip.Children().Append(button);
        };

        addButton(RS_(L"LinkPreviewFieldsTabLabel"), -1);
        for (uint32_t i = 0; i < tabs.Size(); ++i)
        {
            const auto tab = tabs.GetAt(i);
            addButton(tab ? tab.Label() : winrt::hstring{}, gsl::narrow_cast<int32_t>(i));
        }

        strip.Visibility(Visibility::Visible);
        _showTab(-1);
    }

    void LinkPreviewPaneContent::_showTab(int32_t index)
    {
        Control::HyperlinkPreviewTab tab{ nullptr };
        if (index >= 0 && _preview)
        {
            if (const auto tabs = _preview.Tabs(); tabs && gsl::narrow_cast<uint32_t>(index) < tabs.Size())
            {
                tab = tabs.GetAt(gsl::narrow_cast<uint32_t>(index));
            }
        }
        if (!tab)
        {
            index = -1;
        }

        _selectedTab = index;

        const auto kind = tab ? tab.Kind() : Control::HyperlinkPreviewTabKind::Fields;
        const auto showFields = !tab || kind == Control::HyperlinkPreviewTabKind::Fields;
        const auto showBody = tab && kind == Control::HyperlinkPreviewTabKind::Body;
        const auto showComments = tab && kind == Control::HyperlinkPreviewTabKind::Comments;
        // A tab the integration handed over as a name only: its content is asked
        // for on the first visit, and kept, so the second is immediate.
        const auto pending = tab && tab.Pending();

        if (pending)
        {
            const auto host = showComments ? CommentsHost() : BodyHost();
            host.Children().Clear();

            Controls::ProgressRing ring;
            ring.Width(16);
            ring.Height(16);
            ring.MinWidth(0);
            ring.MinHeight(0);
            ring.HorizontalAlignment(HorizontalAlignment::Left);
            ring.IsActive(true);
            host.Children().Append(ring);

            _requestTab(_generation, _preview, index, tab.Key());
        }
        else if (showBody)
        {
            _renderBody(tab);
        }
        else if (showComments)
        {
            _renderComments(tab);
        }

        FieldsHost().Visibility(showFields ? Visibility::Visible : Visibility::Collapsed);
        BodyHost().Visibility(showBody ? Visibility::Visible : Visibility::Collapsed);
        CommentsHost().Visibility(showComments ? Visibility::Visible : Visibility::Collapsed);

        // ToggleButton has no radio behaviour of its own, so it is enforced here.
        for (const auto& child : TabStrip().Children())
        {
            if (const auto button = child.try_as<Controls::Primitives::ToggleButton>())
            {
                const auto buttonIndex = button.Tag().try_as<int32_t>();
                button.IsChecked(buttonIndex && *buttonIndex == index);
            }
        }
        winrt::Microsoft::Terminal::UI::HiddenText::Apply(BodyHost());
        winrt::Microsoft::Terminal::UI::HiddenText::Apply(CommentsHost());
    }

    // One tab's content, fetched because the user opened it. Guarded twice, for
    // two different races: the generation says the pane has not been retargeted
    // at another link, and the preview itself says an action's refresh has not
    // replaced the object whose Tabs this is about to write into. The content is
    // stored even if the user has since moved to another tab -- it is the answer
    // to a question they asked, and going back to it should cost nothing.
    safe_void_coroutine LinkPreviewPaneContent::_requestTab(uint32_t generation, Control::HyperlinkPreview preview, int32_t index, winrt::hstring tabKey)
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _provider };
        const auto dispatcher{ Dispatcher() };
        if (!provider || !dispatcher || !preview || tabKey.empty() || index < 0)
        {
            co_return;
        }

        auto text = preview.SourceText();
        if (text.empty())
        {
            text = _sourceText;
        }
        const auto hint = _integrationHint;

        Control::HyperlinkPreviewTab built{ nullptr };
        try
        {
            built = co_await provider.GetTabAsync(text, hint, tabKey);
        }
        CATCH_LOG();

        co_await wil::resume_foreground(dispatcher);

        const auto self = weakThis.get();
        if (!self || self->_generation != generation || self->_preview != preview)
        {
            co_return;
        }
        if (!built)
        {
            // There was no answer, which is not the same as nothing. The tab stays
            // pending, so opening it again asks again.
            if (self->_selectedTab == index)
            {
                const auto host = self->CommentsHost().Visibility() == Visibility::Visible ? self->CommentsHost() : self->BodyHost();
                host.Children().Clear();
                Controls::TextBlock message;
                message.Text(RS_(L"LinkPreviewTabFailed"));
                message.TextWrapping(TextWrapping::Wrap);
                host.Children().Append(message);
            }
            co_return;
        }

        const auto tabs = preview.Tabs();
        if (!tabs || gsl::narrow_cast<uint32_t>(index) >= tabs.Size())
        {
            co_return;
        }
        tabs.SetAt(gsl::narrow_cast<uint32_t>(index), built);

        if (self->_selectedTab == index)
        {
            self->_showTab(index);
        }
    }

    void LinkPreviewPaneContent::_tabClick(const IInspectable& sender, const RoutedEventArgs&)
    {
        if (const auto button = sender.try_as<Controls::Primitives::ToggleButton>())
        {
            if (const auto index = button.Tag().try_as<int32_t>())
            {
                _showTab(*index);
            }
        }
    }

    // Matching the card: every button action gets a button, and the first choice
    // action gets the list and Apply. A button arrives with no options and a choice
    // always with some, which is how the two are told apart.
    void LinkPreviewPaneContent::_rebuildActions(const Control::HyperlinkPreview& preview)
    {
        const auto combo = ActionOptions();
        combo.Items().Clear();
        ActionButtons().Children().Clear();
        ActionFields().Children().Clear();
        ActionFields().Visibility(Visibility::Collapsed);
        ActionError().Visibility(Visibility::Collapsed);
        _action = nullptr;

        const auto actions = preview && !_hideActions ? preview.Actions() : nullptr;
        if (actions)
        {
            for (const auto& action : actions)
            {
                if (!action || action.Key().empty())
                {
                    continue;
                }
                const auto actionOptions = action.Options();
                if (actionOptions && actionOptions.Size() > 0)
                {
                    if (!_action)
                    {
                        _action = action;
                    }
                    continue;
                }

                Controls::Button button;
                button.Content(winrt::box_value(action.Label().empty() ? action.Key() : action.Label()));
                button.VerticalAlignment(VerticalAlignment::Center);
                button.Click([weakThis = get_weak(), key = action.Key()](auto&&, auto&&) {
                    if (const auto self = weakThis.get())
                    {
                        self->_invokeAction(self->_generation, key, {});
                    }
                });
                ActionButtons().Children().Append(button);
            }
        }

        const auto hasButtons = ActionButtons().Children().Size() > 0;
        ActionButtons().Visibility(hasButtons ? Visibility::Visible : Visibility::Collapsed);
        ActionChoice().Visibility(_action ? Visibility::Visible : Visibility::Collapsed);

        if (!_action)
        {
            ActionRow().Visibility(hasButtons ? Visibility::Visible : Visibility::Collapsed);
            return;
        }
        const auto options = _action.Options();

        if (const auto label = _action.Label(); !label.empty())
        {
            combo.PlaceholderText(label);
        }

        // Same as the card: a long list gets a filter box, and clearing it
        // raises TextChanged, which refills the list on its own.
        const auto filter = ActionFilter();
        filter.Visibility(options.Size() > 6 ? Visibility::Visible : Visibility::Collapsed);
        if (!filter.Text().empty())
        {
            filter.Text({});
        }
        _fillActionOptions({});

        ActionRow().Visibility(Visibility::Visible);
        UndoButton().Visibility(_undoChoiceId.empty() ? Visibility::Collapsed : Visibility::Visible);
        _updateApplyState();
    }

    void LinkPreviewPaneContent::_filterChanged(const IInspectable& /*sender*/, const Controls::TextChangedEventArgs& /*e*/)
    {
        _fillActionOptions(ActionFilter().Text());
        _updateActionFields();
    }

    void LinkPreviewPaneContent::_fillActionOptions(std::wstring_view filter)
    {
        const auto combo = ActionOptions();
        combo.Items().Clear();
        const auto options = _action ? _action.Options() : nullptr;
        if (!options)
        {
            return;
        }

        for (const auto& option : options)
        {
            if (!option)
            {
                continue;
            }
            if (!filter.empty() && !til::contains_linguistic_insensitive(option.Label(), filter))
            {
                continue;
            }

            Controls::StackPanel content;
            content.Orientation(Controls::Orientation::Horizontal);
            content.Spacing(6);

            Controls::TextBlock label;
            label.Text(option.Label());
            content.Children().Append(label);

            if (const auto badgeText = option.Badge(); !badgeText.empty())
            {
                Controls::TextBlock arrow;
                arrow.Text(winrt::hstring{ L"→" });
                arrow.Opacity(0.7);
                content.Children().Append(arrow);

                Controls::Border badge;
                badge.Padding(Thickness{ 6, 1, 6, 1 });
                badge.CornerRadius(Windows::UI::Xaml::CornerRadius{ 4, 4, 4, 4 });
                badge.Background(Control::HyperlinkPreviewHelpers::BadgeBrush(option.Color()));
                badge.VerticalAlignment(VerticalAlignment::Center);

                Controls::TextBlock badgeLabel;
                badgeLabel.FontSize(12);
                badgeLabel.Text(badgeText);
                badge.Child(badgeLabel);
                content.Children().Append(badge);
            }

            Controls::ComboBoxItem item;
            item.Content(content);
            item.Tag(option);
            combo.Items().Append(item);
        }
    }

    Control::HyperlinkPreviewActionOption LinkPreviewPaneContent::_selectedOption()
    {
        if (const auto item = ActionOptions().SelectedItem().try_as<Controls::ComboBoxItem>())
        {
            return item.Tag().try_as<Control::HyperlinkPreviewActionOption>();
        }
        return nullptr;
    }

    void LinkPreviewPaneContent::_updateActionFields()
    {
        const auto host = ActionFields();
        host.Children().Clear();

        const auto option = _selectedOption();
        const auto fields = option ? option.Fields() : nullptr;
        if (!option || !option.NeedsFields() || !fields)
        {
            host.Visibility(Visibility::Collapsed);
            _updateApplyState();
            return;
        }

        auto onChanged = [weakThis = get_weak()]() {
            if (const auto self = weakThis.get())
            {
                self->_updateApplyState();
            }
        };

        for (const auto& field : fields)
        {
            if (!field)
            {
                continue;
            }

            Controls::TextBlock label;
            label.Text(field.Label());
            label.Opacity(0.7);
            label.TextWrapping(TextWrapping::Wrap);
            host.Children().Append(label);

            const auto options = field.Options();
            if (options && options.Size() > 0)
            {
                Controls::ComboBox picker;
                picker.Tag(winrt::box_value(field.Key()));
                picker.MinWidth(180);
                for (const auto& choice : options)
                {
                    picker.Items().Append(winrt::box_value(choice));
                }
                picker.SelectionChanged([onChanged](auto&&, auto&&) { onChanged(); });
                host.Children().Append(picker);
            }
            else
            {
                Controls::TextBox box;
                box.Tag(winrt::box_value(field.Key()));
                box.TextChanged([onChanged](auto&&, auto&&) { onChanged(); });
                host.Children().Append(box);
            }
        }

        host.Visibility(host.Children().Size() > 0 ? Visibility::Visible : Visibility::Collapsed);
        _updateApplyState();
    }

    void LinkPreviewPaneContent::_updateApplyState()
    {
        const auto option = _selectedOption();
        auto ready = static_cast<bool>(option);

        if (ready && option.NeedsFields())
        {
            const auto values = _collectFieldValues();
            if (const auto fields = option.Fields())
            {
                for (const auto& field : fields)
                {
                    if (!field || !field.Required())
                    {
                        continue;
                    }
                    if (!values.HasKey(field.Key()) || values.Lookup(field.Key()).empty())
                    {
                        ready = false;
                        break;
                    }
                }
            }
        }

        ApplyButton().IsEnabled(ready);
    }

    winrt::Windows::Foundation::Collections::IMap<winrt::hstring, winrt::hstring> LinkPreviewPaneContent::_collectFieldValues()
    {
        auto values = winrt::single_threaded_map<winrt::hstring, winrt::hstring>();

        for (const auto& child : ActionFields().Children())
        {
            if (const auto box = child.try_as<Controls::TextBox>())
            {
                if (const auto key = box.Tag().try_as<winrt::hstring>(); key && !key->empty())
                {
                    values.Insert(*key, box.Text());
                }
            }
            else if (const auto picker = child.try_as<Controls::ComboBox>())
            {
                if (const auto key = picker.Tag().try_as<winrt::hstring>(); key && !key->empty())
                {
                    const auto selected = picker.SelectedItem().try_as<winrt::hstring>();
                    values.Insert(*key, selected ? *selected : winrt::hstring{});
                }
            }
        }

        return values;
    }

    void LinkPreviewPaneContent::_setActionBusy(bool busy)
    {
        ActionProgress().IsActive(busy);
        ActionProgress().Visibility(busy ? Visibility::Visible : Visibility::Collapsed);
        ActionOptions().IsEnabled(!busy);
        UndoButton().IsEnabled(!busy);
        for (const auto& child : ActionButtons().Children())
        {
            if (const auto button = child.try_as<Controls::Button>())
            {
                button.IsEnabled(!busy);
            }
        }
        // A StackPanel is not a Control, so it has no IsEnabled: block the input
        // and dim it instead, which is what IsEnabled would have looked like.
        ActionFields().IsHitTestVisible(!busy);
        ActionFields().Opacity(busy ? 0.5 : 1.0);
        if (busy)
        {
            ApplyButton().IsEnabled(false);
        }
        else
        {
            _updateApplyState();
        }
    }

    void LinkPreviewPaneContent::_optionChanged(const IInspectable&, const Controls::SelectionChangedEventArgs&)
    {
        ActionError().Visibility(Visibility::Collapsed);
        _updateActionFields();
    }

    void LinkPreviewPaneContent::_applyClick(const IInspectable&, const RoutedEventArgs&)
    {
        if (const auto option = _selectedOption())
        {
            if (_action)
            {
                _invokeAction(_generation, _action.Key(), option.Id());
            }
        }
    }

    void LinkPreviewPaneContent::_undoClick(const IInspectable&, const RoutedEventArgs&)
    {
        const auto choiceId = _undoChoiceId;
        if (choiceId.empty())
        {
            return;
        }

        // Undo is the far end's own way back, not the form the user filled in for
        // the change being undone, so nothing stale rides along with the request.
        _undoChoiceId = {};
        UndoButton().Visibility(Visibility::Collapsed);
        ActionFields().Children().Clear();
        ActionFields().Visibility(Visibility::Collapsed);

        if (_action)
        {
            _invokeAction(_generation, _action.Key(), choiceId);
        }
    }

    void LinkPreviewPaneContent::_refreshClick(const IInspectable&, const RoutedEventArgs&)
    {
        _fetch(++_generation, true);
    }

    // Two round trips (the change, then a refresh that shows it) under the same
    // generation guard the fetch uses: the pane may have been retargeted meanwhile.
    //
    // A choice carries the picked option's id; a button carries none, and has no
    // form and no undo to report on.
    safe_void_coroutine LinkPreviewPaneContent::_invokeAction(uint32_t generation, winrt::hstring actionKey, winrt::hstring choiceId)
    {
        const auto weakThis{ get_weak() };
        const auto provider{ _provider };
        const auto dispatcher{ Dispatcher() };
        const auto preview{ _preview };
        const auto isChoice = !choiceId.empty();
        if (!provider || !dispatcher || actionKey.empty() || !preview)
        {
            co_return;
        }

        auto sourceText = preview.SourceText();
        if (sourceText.empty())
        {
            sourceText = _sourceText;
        }
        const auto hint = _integrationHint;
        const auto fieldValues = isChoice ? _collectFieldValues() : winrt::single_threaded_map<winrt::hstring, winrt::hstring>();

        _setActionBusy(true);
        ActionError().Visibility(Visibility::Collapsed);

        Control::HyperlinkActionResult result{ nullptr };
        try
        {
            result = co_await provider.InvokeActionAsync(sourceText, hint, actionKey, choiceId, fieldValues);
        }
        CATCH_LOG();

        Control::HyperlinkPreview refreshed{ nullptr };
        if (result && result.Ok())
        {
            try
            {
                refreshed = co_await provider.RefreshAsync(sourceText, hint);
            }
            CATCH_LOG();
        }

        co_await wil::resume_foreground(dispatcher);

        const auto self = weakThis.get();
        if (!self || self->_generation != generation)
        {
            co_return;
        }

        self->_setActionBusy(false);

        if (!result || !result.Ok())
        {
            auto message = result ? result.Error() : winrt::hstring{};
            if (message.empty())
            {
                message = RS_(L"LinkPreviewActionFailed");
            }
            self->ActionError().Text(message);
            winrt::Microsoft::Terminal::UI::HiddenText::Apply(self->ActionError());
            self->ActionError().Visibility(Visibility::Visible);
            co_return;
        }

        // Repaint before the undo state is written: rebuilding the action row is
        // what puts the Undo button back on screen.
        if (refreshed)
        {
            self->_render(refreshed);
        }

        if (!isChoice)
        {
            co_return;
        }

        self->_undoChoiceId = result.UndoChoiceId();
        const auto hasUndo = !self->_undoChoiceId.empty();
        if (hasUndo)
        {
            if (const auto undoLabel = result.UndoLabel(); !undoLabel.empty())
            {
                if (!self->_undoDefaultContent)
                {
                    self->_undoDefaultContent = self->UndoButton().Content();
                }
                self->UndoButton().Content(winrt::box_value(undoLabel));
            }
        }
        else if (self->_undoDefaultContent)
        {
            self->UndoButton().Content(self->_undoDefaultContent);
        }
        self->UndoButton().Visibility(hasUndo ? Visibility::Visible : Visibility::Collapsed);

        // An empty UndoChoiceId is a real answer: the integration went looking for a
        // way back and there isn't one. Left unsaid it would look exactly like a
        // button that has not appeared yet, so the pane says which of the two it is.
        if (!hasUndo)
        {
            self->ActionError().Text(RS_(L"LinkPreviewNoUndo"));
            self->ActionError().Visibility(Visibility::Visible);
        }
    }

    // The page does the actual silencing, being the only thing that can reach every
    // control, so this just says which way the switch went.
    void LinkPreviewPaneContent::_hideTooltipsToggled(const IInspectable&, const RoutedEventArgs&)
    {
        const auto on = HideTooltipsSwitch().IsOn();
        if (on == _hideTooltips)
        {
            return;
        }
        _hideTooltips = on;
        HideTooltipsChanged.raise(*this, nullptr);
    }

    void LinkPreviewPaneContent::_closeClick(const IInspectable&, const RoutedEventArgs&)
    {
        Close();
    }

#pragma region IPaneContent

    FrameworkElement LinkPreviewPaneContent::GetRoot()
    {
        return *this;
    }

    // The parameter type is spelled out: unqualified, `FocusState` binds to the
    // inherited Control::FocusState() property rather than the enum, because
    // class scope is searched before the namespace.
    void LinkPreviewPaneContent::Focus(winrt::Windows::UI::Xaml::FocusState reason)
    {
        CloseButton().Focus(reason);
    }

    void LinkPreviewPaneContent::Close()
    {
        if (_filePreviewOperation) { _filePreviewOperation.Cancel(); _filePreviewOperation = nullptr; }
        ++_generation;
        _preview = nullptr;
        FilePreviewHost().Content(nullptr);
        if (_embedHost)
        {
            _embedHost.Close();
            _embedHost = nullptr;
        }
        // Whoever closed the pane also meant to stop silencing the terminals, so the
        // switch reports itself off on the way out rather than leaving every control
        // mute with nothing on screen to explain why.
        if (_hideTooltips)
        {
            _hideTooltips = false;
            HideTooltipsChanged.raise(*this, nullptr);
        }
        CloseRequested.raise(*this, nullptr);
    }

    INewContentArgs LinkPreviewPaneContent::GetNewTerminalArgs(BuildStartupKind /*kind*/) const
    {
        return BaseContentArgs(L"x-link-preview");
    }

    winrt::hstring LinkPreviewPaneContent::Icon() const
    {
        static constexpr std::wstring_view glyph{ L"\xE71B" }; // Link
        return winrt::hstring{ glyph };
    }

#pragma endregion
}
