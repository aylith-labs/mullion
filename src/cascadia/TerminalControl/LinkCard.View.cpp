// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The parts the link card is made of, its first line, and the rows of fields under it.

#include "pch.h"
#include "LinkCard.h"
#include "RestoredLine.h"
#include <LibraryResources.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Documents.h>

#include "../inc/WebAddress.h"

using namespace winrt::Windows::UI::Xaml;
using namespace ::Microsoft::Terminal::LinkCard;
namespace WF = winrt::Windows::Foundation;
namespace Previews = winrt::Microsoft::Terminal::Control;

namespace winrt::Microsoft::Terminal::Control::implementation
{
    static constexpr auto Unlimited = std::numeric_limits<double>::infinity();
    static constexpr WF::Size NoLimit{ std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity() };

    // Every text in this element, for what is done to all of them: an underline, a colour.
    static void _eachText(const DependencyObject& root, const std::function<void(const Controls::TextBlock&)>& each)
    {
        if (const auto text = root.try_as<Controls::TextBlock>())
        {
            each(text);
        }
        else if (const auto panel = root.try_as<Controls::Panel>())
        {
            for (const auto& child : panel.Children())
            {
                _eachText(child, each);
            }
        }
        else if (const auto content = root.try_as<Controls::ContentControl>())
        {
            if (const auto child = content.Content().try_as<DependencyObject>())
            {
                _eachText(child, each);
            }
        }
    }

    static Controls::TextBlock _firstText(const DependencyObject& root)
    {
        Controls::TextBlock found{ nullptr };
        _eachText(root, [&](const auto& text) {
            if (!found)
            {
                found = text;
            }
        });
        return found;
    }

    static void _show(const UIElement& element, const bool visible)
    {
        if (element)
        {
            element.Visibility(visible ? Visibility::Visible : Visibility::Collapsed);
        }
    }

    static bool _isShown(const UIElement& element)
    {
        return element && element.Visibility() == Visibility::Visible;
    }

    static Controls::StackPanel _inRow()
    {
        Controls::StackPanel panel;
        panel.Orientation(Controls::Orientation::Horizontal);
        return panel;
    }

    // The gap before an element is its own margin: StackPanel.Spacing would keep it for
    // one that is collapsed.
    template<typename T>
    static T _after(T element, const double gap)
    {
        element.Margin(ThicknessHelper::FromLengths(gap, 0, 0, 0));
        return element;
    }

#pragma region Parts

    // The only addresses that open from text somebody else wrote.
    bool LinkCard::_isWeb(const std::wstring_view text)
    {
        return til::starts_with_insensitive_ascii(text, L"https://") || til::starts_with_insensitive_ascii(text, L"http://");
    }

    Media::Brush LinkCard::_brush(const Tone tone)
    {
        return Tones().Children().GetAt(static_cast<uint32_t>(tone)).as<Controls::Border>().Background();
    }

    Style LinkCard::_style(const std::wstring_view key)
    {
        return Resources().Lookup(winrt::box_value(winrt::hstring{ key })).as<Windows::UI::Xaml::Style>();
    }

    FrameworkElement LinkCard::_icon(const Glyph glyph, const Tone tone, const double size)
    {
        static constexpr std::wstring_view markup{
            LR"(<Viewbox xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" IsHitTestVisible="False"><Canvas Width="20" Height="20"><Path Data="{}" StrokeEndLineCap="Round" StrokeLineJoin="Round" StrokeStartLineCap="Round" /><Path Data="{}" /></Canvas></Viewbox>)"
        };
        const auto& paths = GlyphData.at(static_cast<size_t>(glyph));
        const auto box = Markup::XamlReader::Load(winrt::hstring{ fmt::format(markup, paths.stroke, paths.fill) }).as<Controls::Viewbox>();
        const auto parts = box.Child().as<Controls::Canvas>().Children();
        const auto brush = _brush(tone);
        const auto stroke = parts.GetAt(0).as<Shapes::Path>();
        stroke.Stroke(brush);
        stroke.StrokeThickness(size < 16 ? 1.6 : 1.35);
        parts.GetAt(1).as<Shapes::Path>().Fill(brush);
        box.Width(size);
        box.Height(size);
        box.VerticalAlignment(VerticalAlignment::Center);
        Automation::AutomationProperties::SetAccessibilityView(box, Automation::Peers::AccessibilityView::Raw);
        return box;
    }

    Controls::TextBlock LinkCard::_text(const winrt::hstring& text, const Tone tone, const double size, const bool strong, const double lineHeight)
    {
        Controls::TextBlock block;
        block.Text(text);
        block.FontSize(size);
        block.LineHeight(lineHeight > 0 ? lineHeight : size > 13 ? 20 : size > 12 ? 18 : 16);
        block.LineStackingStrategy(LineStackingStrategy::BlockLineHeight);
        block.TextTrimming(TextTrimming::CharacterEllipsis);
        block.Foreground(_brush(tone));
        if (strong)
        {
            block.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
        }
        UI::HiddenText::Apply(block);
        return block;
    }

    // With the name of what it is the value of: "Password" is what gives a password away.
    Controls::TextBlock LinkCard::_valueText(const winrt::hstring& label, const winrt::hstring& value, const Tone tone)
    {
        const auto block = _text({}, tone, 13);
        UI::HiddenText::Label(block, label);
        block.Text(value);
        UI::HiddenText::Apply(block);
        return block;
    }

    Media::ImageSource LinkCard::_keptImage(const std::wstring& key, const std::function<ImageSource()>& load, const Windows::Storage::Streams::IBuffer& bytes)
    {
        auto& kept = _images[key];
        kept.drawing = _drawings;
        if (kept.source)
        {
            return kept.source;
        }
        kept.source = load();
        kept.bytes = bytes;
        // One that failed is asked for again the next time.
        const auto forget = [weakThis = get_weak(), key](auto&&, auto&&) {
            if (const auto self = weakThis.get())
            {
                self->_images.erase(key);
            }
        };
        if (const auto bitmap = kept.source.try_as<Media::Imaging::BitmapImage>())
        {
            bitmap.ImageFailed(forget);
        }
        else if (const auto svg = kept.source.try_as<Media::Imaging::SvgImageSource>())
        {
            svg.OpenFailed(forget);
        }
        return kept.source;
    }

    Media::ImageSource LinkCard::_imageFromUri(const winrt::hstring& uri)
    {
        return uri.empty() ? nullptr : _keptImage(std::wstring{ uri }, [&]() { return Previews::HyperlinkPreviewHelpers::ImageFromUri(uri); });
    }

    // The bytes are kept with it, so their place in memory stays their name.
    Media::ImageSource LinkCard::_imageFromBytes(const Windows::Storage::Streams::IBuffer& bytes, const int32_t decodeHeight)
    {
        const auto key = fmt::format(FMT_COMPILE(L"bytes {} {}"), reinterpret_cast<uintptr_t>(winrt::get_abi(bytes)), decodeHeight);
        return _keptImage(key, [&]() { return Previews::HyperlinkPreviewHelpers::ImageFromBytes(bytes, decodeHeight); }, bytes);
    }

    // The icon of an integration or of a button somebody made: a picture, or a glyph.
    FrameworkElement LinkCard::_serviceIcon(const winrt::hstring& path)
    {
        try
        {
            const auto icon = winrt::Microsoft::Terminal::UI::IconPathConverter::IconWUX(path);
            if (!icon)
            {
                return nullptr;
            }
            FrameworkElement element = icon;
            // An icon loads its picture for itself, each time.
            const auto wrapped = icon.try_as<Controls::IconSourceElement>();
            const auto source = wrapped ? wrapped.IconSource().try_as<Controls::BitmapIconSource>() : nullptr;
            if (const auto uri = source ? source.UriSource() : nullptr)
            {
                const auto kept = _keptImage(L"icon " + std::wstring{ uri.RawUri() }, [&]() {
                    Media::Imaging::BitmapImage image;
                    image.UriSource(uri);
                    return image;
                });
                element = _bitmap(kept, 16, 16);
                element.as<Controls::Image>().Stretch(Media::Stretch::Uniform);
            }
            element.Width(16);
            element.Height(16);
            Automation::AutomationProperties::SetAccessibilityView(element, Automation::Peers::AccessibilityView::Raw);
            return element;
        }
        CATCH_LOG();
        return nullptr;
    }

    FrameworkElement LinkCard::_bitmap(const Media::ImageSource& source, const double width, const double height)
    {
        Controls::Image image;
        image.Width(width);
        image.Height(height);
        image.Stretch(Media::Stretch::UniformToFill);
        image.Source(source);
        image.VerticalAlignment(VerticalAlignment::Center);
        Automation::AutomationProperties::SetAccessibilityView(image, Automation::Peers::AccessibilityView::Raw);
        return image;
    }

    // A round picture, on the first letter of the name for as long as there is none.
    FrameworkElement LinkCard::_avatar(const winrt::hstring& name, const winrt::hstring& uri, const double size)
    {
        // Colours dark enough for white letters, so the theme has no say in them.
        static constexpr std::array<uint32_t, 5> hues{ 0x0f6cbd, 0x8a3a9c, 0x2f7a3a, 0x9a5b00, 0x5b5fc7 };
        const auto hue = hues.at(std::hash<std::wstring_view>{}(name) % hues.size());

        Controls::Grid round;
        round.Width(size);
        round.Height(size);
        round.VerticalAlignment(VerticalAlignment::Center);
        round.CornerRadius(CornerRadiusHelper::FromUniformRadius(size / 2));
        round.Background(Media::SolidColorBrush{ Windows::UI::ColorHelper::FromArgb(255, static_cast<uint8_t>(hue >> 16), static_cast<uint8_t>(hue >> 8), static_cast<uint8_t>(hue)) });
        Automation::AutomationProperties::SetAccessibilityView(round, Automation::Peers::AccessibilityView::Raw);

        const std::wstring_view letters{ name };
        const auto first = letters.find_first_not_of(L"@ ");
        if (first != std::wstring_view::npos)
        {
            auto letter = _text(winrt::hstring{ letters.substr(first, 1) }, Tone::OnAccent, size < 20 ? 9 : 11, true, size < 20 ? 12 : 16);
            letter.Text(winrt::hstring{ til::toupper_ascii(letter.Text().front()) });
            letter.Foreground(Media::SolidColorBrush{ Windows::UI::Colors::White() });
            letter.HorizontalAlignment(HorizontalAlignment::Center);
            letter.VerticalAlignment(VerticalAlignment::Center);
            round.Children().Append(letter);
        }
        if (const auto source = _imageFromUri(uri))
        {
            Shapes::Ellipse picture;
            Media::ImageBrush brush;
            brush.ImageSource(source);
            brush.Stretch(Media::Stretch::UniformToFill);
            picture.Fill(brush);
            round.Children().Append(picture);
        }
        return round;
    }

    FrameworkElement LinkCard::_ring(const winrt::hstring& name)
    {
        Controls::ProgressRing ring;
        ring.Width(16);
        ring.Height(16);
        ring.MinWidth(16);
        ring.MinHeight(16);
        ring.IsActive(true);
        ring.Foreground(_brush(Tone::Accent));
        ring.VerticalAlignment(VerticalAlignment::Center);
        _name(ring, name);
        return ring;
    }

    // A line of text that is still on its way.
    FrameworkElement LinkCard::_bar(const double percent)
    {
        Controls::Grid row;
        Controls::ColumnDefinition filled;
        filled.Width({ std::clamp(percent, 0.0, 100.0), GridUnitType::Star });
        Controls::ColumnDefinition empty;
        empty.Width({ 100 - std::clamp(percent, 0.0, 100.0), GridUnitType::Star });
        row.ColumnDefinitions().Append(filled);
        row.ColumnDefinitions().Append(empty);
        Controls::Border bar;
        bar.Height(12);
        bar.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        bar.Background(_brush(Tone::Placeholder));
        row.Children().Append(bar);
        return row;
    }

    void LinkCard::_name(const DependencyObject& element, const winrt::hstring& name)
    {
        Automation::AutomationProperties::SetName(element, name);
        UI::HiddenText::ApplyToNames(element);
    }

    void LinkCard::_tip(const DependencyObject& element, const winrt::hstring& text)
    {
        Controls::ToolTipService::SetToolTip(element, text.empty() ? nullptr : winrt::box_value(text));
        UI::HiddenText::ApplyToNames(element);
    }

    // The whole text in a tooltip, but only while some of it does not fit. `always` is
    // said either way.
    void LinkCard::_tipWhenCut(const Controls::TextBlock& text, const winrt::hstring& full, const winrt::hstring& always)
    {
        const auto update = [full, always](const Controls::TextBlock& block) {
            _tip(block,
                 !block.IsTextTrimmed() ? always :
                 always.empty()         ? full :
                                          full + L"\n" + always);
        };
        update(text);
        text.IsTextTrimmedChanged(Guarded([update](const Controls::TextBlock& sender, auto&&) { update(sender); }));
    }

    // The control can be found again by its key, which is how the keyboard stays where it
    // was when the card is drawn anew.
    void LinkCard::_remember(const Controls::Control& control, const std::wstring_view key)
    {
        control.Tag(winrt::box_value(winrt::hstring{ key }));
        _parts.insert_or_assign(std::wstring{ key }, winrt::make_weak(control));
    }

    void LinkCard::_onClick(const Controls::Primitives::ButtonBase& button, const std::wstring_view key, ClickHandler click)
    {
        _remember(button, key);
        button.Click(Guarded([weakThis = get_weak(), click = std::move(click)](auto&&, auto&&) {
            if (const auto self = weakThis.get(); self && !self->_closed)
            {
                click(*self);
            }
        }));
    }

    LinkCard::Labelled LinkCard::_button(const std::wstring_view style, const std::wstring_view key, const std::optional<Glyph> glyph, const winrt::hstring& label, const winrt::hstring& tip, ClickHandler click)
    {
        Labelled result;
        const auto content = _inRow();
        const auto tone = style == L"LinkCardAccentButton" ? Tone::OnAccent : Tone::Text;
        if (glyph)
        {
            content.Children().Append(_icon(*glyph, tone));
        }
        if (!label.empty())
        {
            result.label = _after(_text(label, tone), glyph ? 7 : 0);
            content.Children().Append(result.label);
        }
        result.button = Controls::Button{};
        result.button.Style(_style(style));
        result.button.Content(content);
        _name(result.button, label.empty() ? tip : label);
        _tip(result.button, tip);
        _onClick(result.button, key, std::move(click));
        return result;
    }

    Controls::Button LinkCard::_iconButton(const std::wstring_view key, const Glyph glyph, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click)
    {
        const auto button = _button(L"LinkCardSubtle", key, glyph, {}, tip, std::move(click)).button;
        button.Padding(ThicknessHelper::FromUniformLength(0));
        _name(button, name);
        return button;
    }

    // Both of its faces are there from the start, so saying "Copied" moves nothing.
    LinkCard::Labelled LinkCard::_copyButton(const std::wstring_view key, const winrt::hstring& label, const bool iconOnly)
    {
        Labelled result;
        Controls::Grid faces;
        for (const auto copied : { false, true })
        {
            const auto face = _inRow();
            face.Children().Append(_icon(copied ? Glyph::Check : Glyph::Copy, Tone::Text));
            if (!iconOnly)
            {
                const auto text = _after(_text(copied ? RS_(L"LinkCard_Copied") : label, Tone::Text), 7);
                face.Children().Append(text);
                if (!copied)
                {
                    result.label = text;
                }
            }
            face.Opacity(copied ? 0 : 1);
            faces.Children().Append(face);
        }
        result.button = Controls::Button{};
        result.button.Style(_style(L"LinkCardSubtle"));
        if (iconOnly)
        {
            result.button.Padding(ThicknessHelper::FromUniformLength(0));
        }
        result.button.Content(faces);
        _name(result.button, label);
        _tip(result.button, label);
        _onClick(result.button, key, [key = winrt::hstring{ key }](LinkCard& self) {
            const auto path = self._isPath();
            auto text = path ? self._host.copyPath(self._link) : self._host.copyLink(self._link);
            self._copyText(text.empty() ? self._address() : text, key);
        });
        return result;
    }

    void LinkCard::_flashCopied(const winrt::hstring& key, const bool ok)
    {
        _copiedTimer.Stop();
        _showCopied(false, true);
        _copiedKey = key;
        _showCopied(true, ok);
        _copiedTimer.Interval(std::chrono::milliseconds{ 1600 });
        _copiedTimer.Start();
    }

    void LinkCard::_showCopied(const bool copied, const bool ok)
    {
        const auto found = _parts.find(_copiedKey);
        const auto button = found == _parts.end() ? nullptr : found->second.get();
        const auto content = button ? button.try_as<Controls::ContentControl>() : nullptr;
        const auto faces = content ? content.Content().try_as<Controls::Grid>() : nullptr;
        if (!faces || faces.Children().Size() < 2)
        {
            return;
        }
        // An icon alone cannot say that it did not work.
        const auto show = copied && (ok || faces.Children().GetAt(1).as<Controls::StackPanel>().Children().Size() > 1);
        faces.Children().GetAt(0).Opacity(show ? 0 : 1);
        faces.Children().GetAt(1).Opacity(show ? 1 : 0);
        if (const auto text = _firstText(faces.Children().GetAt(1)))
        {
            text.Text(ok ? RS_(L"LinkCard_Copied") : RS_(L"LinkCard_NotCopied"));
        }
    }

    // Looks like the text in it, and says that it is a link when pointed at.
    Controls::HyperlinkButton LinkCard::_linkButton(const std::wstring_view key, const FrameworkElement& content, const winrt::hstring& name, const winrt::hstring& tip, ClickHandler click)
    {
        Controls::HyperlinkButton link;
        link.Style(_style(L"LinkCardLink"));
        link.Content(content);
        _name(link, name);
        _tip(link, tip);

        const auto underline = [](const WF::IInspectable& sender, const bool on) {
            _eachText(sender.as<DependencyObject>(), [&](const auto& text) {
                text.TextDecorations(on ? Windows::UI::Text::TextDecorations::Underline : Windows::UI::Text::TextDecorations::None);
            });
        };
        link.PointerEntered(Guarded([underline](const WF::IInspectable& sender, auto&&) { underline(sender, true); }));
        link.PointerExited(Guarded([underline](const WF::IInspectable& sender, auto&&) { underline(sender, false); }));
        link.PointerCaptureLost(Guarded([underline](const WF::IInspectable& sender, auto&&) { underline(sender, false); }));
        _onClick(link, key, std::move(click));
        return link;
    }

    // Text that leads somewhere of its own: a number, a repository, a comment. Whatever a
    // service answers, only a web address becomes a link.
    FrameworkElement LinkCard::_addressLink(const std::wstring_view key, const Controls::TextBlock& text, const winrt::hstring& address, const winrt::hstring& tip, const winrt::hstring& label)
    {
        if (!_isWeb(address))
        {
            _tip(text, tip);
            return text;
        }
        const auto name = UI::HiddenText::Real(text);
        const auto link = _linkButton(key, text, label.empty() ? name : winrt::hstring{}, tip, [address](LinkCard& self) { self._host.open(address); });
        if (!label.empty())
        {
            UI::HiddenText::Label(link, label);
            _name(link, name);
        }
        return link;
    }

#pragma endregion

#pragma region Words

    winrt::hstring LinkCard::_ago(const WF::DateTime& when, const Previews::HyperlinkTimeKind kind) const
    {
        const auto ago = Ago(winrt::clock::to_time_t(when), _time64(nullptr));
        switch (kind)
        {
        case Previews::HyperlinkTimeKind::Merged:
            return winrt::hstring{ RS_fmt(L"LinkCard_MergedAgo", ago) };
        case Previews::HyperlinkTimeKind::Closed:
            return winrt::hstring{ RS_fmt(L"LinkCard_ClosedAgo", ago) };
        default:
            return winrt::hstring{ StartUpper(ago) };
        }
    }

    winrt::hstring LinkCard::_exact(const WF::DateTime& when)
    {
        return winrt::hstring{ ::Microsoft::Terminal::RestoredLine::DateAndTime(winrt::clock::to_time_t(when), true) };
    }

    Controls::TextBlock LinkCard::_agoText(const WF::DateTime& when, const Previews::HyperlinkTimeKind kind, const Tone tone)
    {
        const auto text = _text(_ago(when, kind), tone, 13);
        _tip(text, _exact(when));
        return text;
    }

    winrt::hstring LinkCard::_service() const
    {
        return _link.preview ? _link.preview.IntegrationName() : winrt::hstring{};
    }

    winrt::hstring LinkCard::_openName() const
    {
        const auto file = _isPath() ? _link.preview.File() : nullptr;
        return file && file.Runs() ? RS_(L"LinkCard_ShowInExplorer") :
               _isPath()           ? RS_(L"LinkCard_Open") :
                                     RS_(L"LinkCard_OpenInBrowser");
    }

    winrt::hstring LinkCard::_openTip() const
    {
        if (_isPath())
        {
            const auto file = _link.preview.File();
            return file && file.Runs() ? RS_(L"LinkCard_NeverRuns") : RS_(L"LinkCard_OpenInDefaultApp");
        }
        const auto service = _service();
        return service.empty() ? RS_(L"LinkCard_OpenInBrowser") : winrt::hstring{ RS_fmt(L"LinkCard_OpenIn", std::wstring_view{ service }) };
    }

    // Where it is, the branches of a pull request, and what a click does.
    winrt::hstring LinkCard::_numberTip() const
    {
        std::wstring text{ _crumb() };
        if (const auto branch = _fieldValue(L"head"); !branch.empty())
        {
            const auto base = _fieldValue(L"base");
            text += L"\n" + std::wstring{ branch } + (base.empty() ? L"" : L" \u2192 " + std::wstring{ base });
        }
        return winrt::hstring{ text + L"\n" + std::wstring{ _openTip() } };
    }

    winrt::hstring LinkCard::_address() const
    {
        const auto target = _host.target(_link);
        return target.empty() ? _link.uri : target;
    }

    // Where the thing is and what it is called there: "aylith-labs/mullion #138", the
    // folder of a file. The address, when nothing better is known.
    winrt::hstring LinkCard::_crumb() const
    {
        if (const auto& preview = _link.preview)
        {
            if (_isFile() && preview.File() && !preview.File().Folder().empty())
            {
                return preview.File().Folder();
            }
            if (!preview.ParentNumber().empty() && !preview.Number().empty())
            {
                return preview.ParentNumber() + L" / " + preview.Number();
            }
            if (!preview.NumberLong().empty())
            {
                return preview.NumberLong();
            }
            std::wstring text{ preview.Project() };
            if (!preview.Number().empty())
            {
                text += (text.empty() ? L"" : L" ") + std::wstring{ preview.Number() };
            }
            if (text.empty() && preview.WebPage())
            {
                // Not the name the page gives itself: it can say anything.
                text = preview.WebPage().Host();
            }
            if (!text.empty())
            {
                return winrt::hstring{ text };
            }
        }
        return _address();
    }

#pragma endregion

#pragma region The first line

    void LinkCard::_addText(const FrameworkElement& element, const int yields)
    {
        _line.parts.push_back({ element, yields });
        _line.texts.Children().Append(element);
    }

    // Beside the title of a web page, which says what it likes. So the title gives way.
    void LinkCard::_addHost(const winrt::hstring& host, std::wstring what)
    {
        const auto block = _text(host, Tone::Quiet, 13);
        _tip(block, _address());
        _line.host = block;
        _line.hostName = host;
        _line.hostWhat = std::move(what);
        _addText(block, 0);
    }

    void LinkCard::_addLead(const FrameworkElement& element, const double top)
    {
        element.VerticalAlignment(VerticalAlignment::Top);
        element.Margin(ThicknessHelper::FromLengths(0, top, 8, top));
        _line.leads.Children().Append(element);
    }

    void LinkCard::_addTail(const FrameworkElement& element, const double top)
    {
        element.VerticalAlignment(VerticalAlignment::Top);
        element.Margin(ThicknessHelper::FromLengths(8, top, 0, top));
        _line.tails.Children().Append(element);
    }

    FrameworkElement LinkCard::_foldButton()
    {
        const auto name = _open ? RS_(L"LinkCard_BackToOneLine") : RS_(L"LinkCard_OpenTheFullCard");
        const auto up = _open == (_side == Side::Below);
        const auto button = _iconButton(L"fold", up ? Glyph::Up : Glyph::Down, name, winrt::hstring{ RS_fmt(L"LinkCard_KeySpace", std::wstring_view{ name }) }, [](LinkCard& self) {
            self._toggle(self._pointerOver);
        });
        _line.fold = button;
        return button;
    }

    FrameworkElement LinkCard::_pinButton()
    {
        Controls::Primitives::ToggleButton button;
        button.Style(_style(L"LinkCardToggle"));
        button.IsChecked(_pinned);
        button.Content(_icon(Glyph::Pin, _pinned ? Tone::OnAccent : Tone::Text));
        _name(button, RS_(L"LinkCard_KeepOpen"));
        _tip(button, _pinned ? RS_(L"LinkCard_CloseTheCard") : RS_(L"LinkCard_KeepOpenAndMove"));
        _onClick(button, L"pin", [](LinkCard& self) { self._togglePin(); });
        return button;
    }

    // The service's icon, the page's, or the kind of file. A picture shows itself.
    FrameworkElement LinkCard::_logo()
    {
        const auto& preview = _link.preview;
        FrameworkElement logo{ nullptr };
        if (preview)
        {
            if (_shape() == Shape::Image && _picture)
            {
                Controls::Grid thumb;
                thumb.Width(20);
                thumb.Height(16);
                thumb.CornerRadius(CornerRadiusHelper::FromUniformRadius(2));
                thumb.Children().Append(_bitmap(_picture, 20, 16));
                Controls::Border outline;
                outline.BorderThickness(ThicknessHelper::FromUniformLength(1));
                outline.BorderBrush(_brush(Tone::Divider));
                outline.CornerRadius(CornerRadiusHelper::FromUniformRadius(2));
                thumb.Children().Append(outline);
                logo = thumb;
            }
            else if (const auto file = preview.File(); file && file.TypeId() == L"folder")
            {
                logo = _icon(Glyph::Folder, Tone::Text);
            }
            else if (file)
            {
                const auto name = file.Name().empty() ? file.Path() : file.Name();
                logo = _bitmap(_imageFromUri(Previews::HyperlinkPreviewHelpers::FileIconUri(name, _isDark())), 16, 16);
            }
            else if (const auto page = preview.WebPage(); page && page.Icon() && page.Icon().Length() > 0)
            {
                logo = _pageIcon(page.Icon());
            }
            else if (!preview.IntegrationIcon().empty() && !preview.WebPage())
            {
                logo = _serviceIcon(preview.IntegrationIcon());
            }
        }
        return logo ? logo : _icon(Glyph::Globe, Tone::Text);
    }

    // A site draws its icon for a browser, and a dark one is gone on a dark card.
    FrameworkElement LinkCard::_pageIcon(const Windows::Storage::Streams::IBuffer& bytes)
    {
        Controls::Grid slot;
        slot.Width(16);
        slot.Height(16);
        Controls::Border tile;
        // Around the icon, which stays as large as any other.
        tile.Margin(ThicknessHelper::FromUniformLength(-2));
        tile.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
        slot.Children().Append(tile);
        slot.Children().Append(_bitmap(_imageFromBytes(bytes, 32), 16, 16));
        _iconTile = tile;
        if (_iconBytes == bytes)
        {
            _tileIcon();
        }
        else
        {
            _iconBytes = bytes;
            _iconPixels.clear();
            _readIcon(bytes);
        }
        return slot;
    }

    void LinkCard::_tileIcon()
    {
        const auto surface = _brush(Tone::Surface).try_as<Media::SolidColorBrush>();
        if (_iconTile && surface)
        {
            const auto color = surface.Color();
            _iconTile.Background(IsLostOn(_iconPixels, color.R, color.G, color.B) ? _brush(Tone::BadgeBack) : nullptr);
        }
    }

    // One word in one colour. A button where the service lets it be changed.
    FrameworkElement LinkCard::_state()
    {
        const auto& preview = _link.preview;
        if (_mode != Mode::Ready || !preview || preview.State().empty())
        {
            return nullptr;
        }

        static constexpr std::array<std::pair<Tone, Tone>, 6> colors{ {
            { Tone::GrayBack, Tone::GrayText },
            { Tone::GreenBack, Tone::GreenText },
            { Tone::PurpleBack, Tone::PurpleText },
            { Tone::YellowBack, Tone::YellowText },
            { Tone::BlueBack, Tone::BlueText },
            { Tone::RedBack, Tone::RedText },
        } };
        static constexpr std::array<std::optional<Glyph>, 7> glyphs{ std::nullopt, Glyph::PullRequest, Glyph::Merged, Glyph::Issue, Glyph::Ticket, Glyph::Check, Glyph::Terminal };
        const auto [back, fore] = colors.at(std::min(colors.size() - 1, static_cast<size_t>(preview.StateColor())));
        const auto glyph = glyphs.at(std::min(glyphs.size() - 1, static_cast<size_t>(preview.StateIcon())));

        const auto content = _inRow();
        if (glyph)
        {
            content.Children().Append(_icon(*glyph, fore, 14));
        }
        const auto word = _after(_text(preview.State(), fore, 12, true), glyph ? 5 : 0);
        content.Children().Append(word);
        if (glyph)
        {
            _line.stateWord = word;
        }

        const auto choices = _action(preview.StateActionKey());
        if (!choices || !choices.Options() || choices.Options().Size() == 0)
        {
            if (preview.IsPartial() && preview.LinkService() == L"jira")
            {
                // Which states come next is still on its way. The room for the arrow is kept,
                // or the title would move.
                const auto room = _after(_icon(Glyph::Down, fore, 14), 5);
                room.Opacity(0);
                content.Children().Append(room);
            }
            Controls::Border chip;
            chip.Height(24);
            chip.Padding(ThicknessHelper::FromLengths(6, 0, 8, 0));
            chip.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            chip.Background(_brush(back));
            content.VerticalAlignment(VerticalAlignment::Center);
            chip.Child(content);
            _name(chip, preview.State());
            _line.state = chip;
            return chip;
        }

        content.Children().Append(_after(_icon(Glyph::Down, fore, 14), 5));
        Controls::Button chip;
        chip.Style(_style(L"LinkCardStateButton"));
        chip.Background(_brush(back));
        chip.Foreground(_brush(fore));
        chip.Content(content);
        chip.IsEnabled(!_acting);
        _name(chip, winrt::hstring{ RS_fmt(L"LinkCard_StatusChange", std::wstring_view{ preview.State() }) });
        _tip(chip, RS_(L"LinkCard_ChangeStatus"));
        _onClick(chip, L"state", [](LinkCard& self) {
            if (const auto at = self._parts[L"state"].get())
            {
                self._showChoices(self._link.preview.StateActionKey(), at);
            }
        });
        _line.state = chip;
        return chip;
    }

    // What somebody is waiting for the user to do.
    FrameworkElement LinkCard::_need()
    {
        const auto content = _inRow();
        content.Children().Append(_icon(Glyph::Person, Tone::Need));
        const auto words = _after(_text(RS_(L"LinkCard_ForYou"), Tone::Need, 13, true), 5);
        words.VerticalAlignment(VerticalAlignment::Center);
        content.Children().Append(words);
        content.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        _tip(content, _link.preview.Ask());
        _name(words, _link.preview.Ask());
        _line.narrow.push_back(words);
        return content;
    }

    // The way back from a change, for as long as the card is up.
    FrameworkElement LinkCard::_undoButton(const bool onLine)
    {
        const auto& was = _undo->was;
        if (_undo->choice.empty())
        {
            const auto text = _text(was.empty() ? RS_(L"LinkCard_Changed") : winrt::hstring{ RS_fmt(L"LinkCard_Was", std::wstring_view{ was }) }, Tone::Quiet, 13);
            text.VerticalAlignment(VerticalAlignment::Center);
            _tip(text, RS_(L"HyperlinkActionNoUndo"));
            return text;
        }
        const auto tip = was.empty() ? _undo->label : winrt::hstring{ RS_fmt(L"LinkCard_BackTo", std::wstring_view{ was }) };
        const auto button = _button(L"LinkCardButton", L"undo", std::nullopt, RS_(L"LinkCard_Undo"), tip, [](LinkCard& self) {
            if (const auto undo = self._undo)
            {
                self._runAction(undo->action, undo->choice, winrt::single_threaded_map<winrt::hstring, winrt::hstring>(), std::nullopt);
            }
        });
        button.button.IsEnabled(!_acting);
        button.button.Height(onLine ? 28 : 24);
        button.button.Padding(ThicknessHelper::FromLengths(8, 0, 8, 0));
        button.label.FontSize(onLine ? 13 : 12);
        return button.button;
    }

    // Scheme quiet, host strong, the rest plain: what decides where a click goes is the
    // host, and an address is easily written to look like another one.
    Controls::TextBlock LinkCard::_addressText(const winrt::hstring& address)
    {
        const auto block = _text({}, Tone::Text);
        block.TextWrapping(TextWrapping::Wrap);
        block.MaxLines(3);
        const auto parts = SplitAddress(address);
        const auto run = [&](const std::wstring& text, const Tone tone, const bool strong) {
            if (text.empty())
            {
                return;
            }
            Documents::Run part;
            part.Text(winrt::hstring{ text });
            part.Foreground(_brush(tone));
            if (strong)
            {
                part.FontWeight(Windows::UI::Text::FontWeights::SemiBold());
            }
            block.Inlines().Append(part);
        };
        run(parts.scheme, Tone::Quiet, false);
        run(parts.host, Tone::Text, true);
        run(parts.rest, Tone::Text, false);
        UI::HiddenText::Apply(block);
        return block;
    }

    // The same line at the same place in both forms, so nothing in it moves when the card
    // unfolds except the state, which goes to the other end.
    void LinkCard::_buildLine()
    {
        _line = {};
        _line.root = Controls::Grid{};
        _line.root.MinHeight(LineHeight);
        _line.root.Background(_brush(_pinned ? Tone::Band : Tone::Surface));
        for (const auto unit : { GridUnitType::Auto, GridUnitType::Star, GridUnitType::Auto })
        {
            Controls::ColumnDefinition column;
            column.Width({ 1, unit });
            _line.root.ColumnDefinitions().Append(column);
        }
        _line.leads = _inRow();
        _line.tails = _inRow();
        _line.acts = _inRow();
        _line.texts = _inRow();
        Controls::Grid::SetColumn(_line.texts, 1);
        Controls::Grid::SetColumn(_line.tails, 2);

        const auto onlyLine = _isLink();
        _line.root.Padding(ThicknessHelper::FromLengths(_inPane ? 14 : onlyLine ? 12 : 4, 4, _open ? 4 : 12, 4));

        if (_pinned)
        {
            Controls::Border handle;
            handle.Width(32);
            handle.Height(3);
            handle.CornerRadius(CornerRadiusHelper::FromUniformRadius(1.5));
            handle.Background(_brush(Tone::Quiet));
            handle.Opacity(0.55);
            handle.HorizontalAlignment(HorizontalAlignment::Center);
            handle.VerticalAlignment(VerticalAlignment::Top);
            handle.Margin(ThicknessHelper::FromLengths(0, -1, 0, 0));
            handle.IsHitTestVisible(false);
            Controls::Grid::SetColumnSpan(handle, 3);
            _line.handle = handle;
            _line.root.Children().Append(handle);
        }
        _line.root.Children().Append(_line.leads);
        _line.root.Children().Append(_line.texts);
        _line.root.Children().Append(_line.tails);

        if (onlyLine)
        {
            _buildWebLine();
            LineHost().Content(_line.root);
            return;
        }

        const auto& preview = _link.preview;
        const auto shape = _shape();
        const auto isFile = _isFile();
        const auto isMessage = shape == Shape::Message;
        const auto ready = _mode == Mode::Ready;
        const auto working = ready || _mode == Mode::Loading;
        // A file is known by its name from the start.
        const auto named = ready || isFile;
        // The words of a message come before the name of who wrote it.
        const auto nameless = isMessage && ready && preview.IsPartial() && preview.Author().empty();

        // The left end.
        if (!_inPane)
        {
            const auto fold = _foldButton();
            fold.Margin(ThicknessHelper::FromLengths(0, 0, 8, 0));
            _line.leads.Children().Append(fold);
        }
        const auto refreshing = _inPane && _inPane->refreshing;
        auto logo = refreshing ? _ring(RS_(L"LinkCard_GettingDetails")) : _logo();
        const auto refused = !_canOpen();
        if (isFile && !refreshing && !refused)
        {
            const auto link = _linkButton(L"icon", logo, _openTip(), _openTip(), [](LinkCard& self) { self._openLink(); });
            link.IsTabStop(false);
            logo = link;
        }
        _addLead(logo, 8);
        _line.logo = logo;
        if (_mode == Mode::Failed && !isFile)
        {
            _addLead(_icon(Glyph::Warn, Tone::Need), 8);
        }
        else if (_mode == Mode::SignedOut)
        {
            _addLead(_icon(Glyph::Lock, Tone::Quiet), 8);
        }
        else if (nameless)
        {
            Controls::Border round;
            round.Width(16);
            round.Height(16);
            round.CornerRadius(CornerRadiusHelper::FromUniformRadius(8));
            round.Background(_brush(Tone::Placeholder));
            _addLead(round, 8);
        }
        else if (isMessage && ready)
        {
            _addLead(_avatar(preview.Author(), preview.AuthorAvatarUri(), 16), 8);
        }
        else if (!_open)
        {
            if (const auto state = _state())
            {
                _addLead(state, 4);
            }
        }

        // The words.
        const auto name = named && isMessage                    ? preview.Author() :
                          named && !preview.Title().empty()     ? preview.Title() :
                          !working                              ? _problem() :
                                                                  _crumb();
        const auto title = _text(name, named || !working ? Tone::Text : Tone::Quiet, 15, named || !working);
        const auto tip = _openTip();
        FrameworkElement titleElement = title;
        if (isFile && preview.File())
        {
            const auto path = preview.File().Path();
            if (refused)
            {
                _tip(title, path);
            }
            else
            {
                titleElement = _linkButton(L"title", title, name, (!path.empty() ? path : _isPath() ? name : _address()) + L"\n" + tip, [](LinkCard& self) { self._openLink(); });
            }
        }
        else if (nameless)
        {
            Controls::Grid place;
            place.Width(84);
            place.Height(20);
            Controls::Border bar;
            bar.Height(12);
            bar.CornerRadius(CornerRadiusHelper::FromUniformRadius(4));
            bar.Background(_brush(Tone::Placeholder));
            place.Children().Append(bar);
            titleElement = place;
        }
        else if (working && !isMessage)
        {
            _tipWhenCut(title, name, tip);
            titleElement = _linkButton(L"title", title, name, {}, [](LinkCard& self) { self._openLink(); });
        }
        else if (!working && !preview.Error().empty() && preview.Error() != name)
        {
            // With the number, for whoever wants to look it up.
            _tip(title, preview.Error());
        }
        else
        {
            _tipWhenCut(title, name);
        }
        _line.title = titleElement;

        const auto wraps = _open && _side == Side::Below && !isMessage;
        if (wraps)
        {
            title.TextWrapping(TextWrapping::Wrap);
            title.MaxLines(3);
            titleElement.Margin(ThicknessHelper::FromLengths(0, 6, 0, 6));
            Controls::Grid::SetColumn(titleElement, 1);
            _line.root.Children().Append(titleElement);
            _line.wraps = title;
        }
        else
        {
            _addText(titleElement, isMessage && ready ? 0 : 1);
        }

        if (isMessage && ready)
        {
            if (const auto when = preview.ChangedAt())
            {
                const auto ago = _text(_ago(when.Value(), preview.ChangedKind()), Tone::Quiet, 13);
                const auto link = _linkButton(L"time", ago, ago.Text(), _exact(when.Value()) + L"\n" + tip, [](LinkCard& self) { self._openLink(); });
                link.IsTabStop(_open);
                _line.time = link;
                _addText(link, 0);
            }
            if (!_open)
            {
                // One line of it, however many it has.
                std::wstring text{ preview.Title() };
                std::replace_if(text.begin(), text.end(), [](const auto ch) { return ch == L'\n' || ch == L'\r' || ch == L'\t'; }, L' ');
                const auto words = _text(winrt::hstring{ text }, Tone::Text);
                _tipWhenCut(words, preview.Title(), tip);
                _addText(_linkButton(L"text", words, winrt::hstring{ text }, {}, [](LinkCard& self) { self._openLink(); }), 1);
            }
        }
        else if (!_open && isFile && named)
        {
            if (const auto file = preview.File())
            {
                const auto pixels = winrt::hstring{ Dimensions(file.PixelWidth(), file.PixelHeight()) };
                const auto size = file.Size();
                const auto bytes = size ? winrt::hstring{ FileSize(size.Value()) } : file.Contents();
                if (const auto fact = pixels.empty() ? bytes : pixels; !fact.empty())
                {
                    const auto text = _text(fact, Tone::Quiet, 13);
                    _tip(text, pixels.empty() ? bytes : winrt::hstring{ RS_fmt(L"LinkCard_Pixels", std::wstring_view{ pixels }) } + (bytes.empty() ? L"" : L", ") + bytes);
                    _addText(text, 0);
                }
                if (const auto when = file.ChangedAt())
                {
                    const auto ago = _agoText(when.Value(), Previews::HyperlinkTimeKind::Changed, Tone::Quiet);
                    _line.time = ago;
                    _addText(ago, 0);
                }
                const auto rows = _editor ? RowEditor::Rows{} : _savedRows();
                const auto shown = std::any_of(rows.begin(), rows.end(), [](const auto& row) { return std::find(row.begin(), row.end(), L"folder") != row.end(); });
                if (!file.Folder().empty() && !shown)
                {
                    const auto folder = _text(file.Folder(), Tone::Quiet, 13);
                    _tipWhenCut(folder, !file.Path().empty() ? file.Path() : _isPath() ? file.Folder() : _address());
                    _line.folder = folder;
                    _addText(folder, 2);
                }
            }
        }
        else if (!_open && ready)
        {
            if (preview.WebPage())
            {
                _addHost(preview.WebPage().Host());
            }
            else if (preview.Number().empty())
            {
                const auto crumb = _text(_crumb(), Tone::Quiet, 13);
                _tipWhenCut(crumb, _crumb());
                _line.greys.push_back(crumb);
                _addText(crumb, 2);
            }
            else
            {
                const auto address = preview.NumberUri().empty() ? _address() : preview.NumberUri();
                const auto number = _addressLink(L"number", _text(preview.Number(), Tone::Quiet, 13), address, _numberTip());
                if (const auto link = number.try_as<Controls::Control>())
                {
                    // The title leads to the same place and is already a stop.
                    link.IsTabStop(false);
                }
                _line.greys.push_back(number);
                _addText(number, 0);
            }
            if (const auto when = preview.ChangedAt())
            {
                const auto ago = _agoText(when.Value(), preview.ChangedKind(), Tone::Quiet);
                _line.time = ago;
                _line.times.push_back(ago);
                _addText(ago, 0);
            }
        }
        else if (!_open && !working)
        {
            const auto crumb = _text(_crumb(), Tone::Quiet, 13);
            _tipWhenCut(crumb, _crumb());
            _line.greys.push_back(crumb);
            _addText(crumb, 2);
        }

        // The right end.
        if (_open)
        {
            if (named)
            {
                if (_inPane)
                {
                    // On the row under it, see _buildHead.
                }
                else if (isFile && preview.File())
                {
                    if (const auto facts = _fileFacts())
                    {
                        _addTail(facts, 7);
                    }
                }
                else if (const auto state = _state())
                {
                    _addTail(state, 4);
                }
            }
            if (_inPane)
            {
                _addPaneButtons();
                LineHost().Content(_line.root);
                return;
            }
            if (_link.settings.actionsEnabled && _hasViewer())
            {
                // The whole file, where the other pane has its card. That one is in the menu.
                _line.acts.Children().Append(_iconButton(L"viewer", Glyph::View, RS_(L"LinkCard_OpenInViewer"), RS_(L"LinkCard_OpenInViewer"), [](LinkCard& self) {
                    self._host.act(self._link, L"browserPane");
                    self._requestClose(false);
                }));
            }
            else if (_link.settings.actionsEnabled && _link.settings.showInPane && !refused)
            {
                _line.acts.Children().Append(_iconButton(L"pane", Glyph::Pane, RS_(L"LinkCard_ShowInPane"), RS_(L"LinkCard_ShowInPane"), [](LinkCard& self) {
                    self._host.act(self._link, L"showInPane");
                    self._requestClose(false);
                }));
            }
            if (!_host.nested)
            {
                _line.acts.Children().Append(_pinButton());
            }
            _addTail(_line.acts, 0);
            LineHost().Content(_line.root);
            return;
        }

        if (_mode == Mode::Loading)
        {
            _addTail(_ring(RS_(L"LinkCard_GettingDetails")), 8);
        }
        else if (_mode == Mode::Failed && preview.ErrorKind() != Previews::HyperlinkErrorKind::NotFound && !refused)
        {
            const auto retry = _button(L"LinkCardSubtle", L"retry", Glyph::Retry, RS_(L"LinkCard_TryAgain"), winrt::hstring{ RS_fmt(L"LinkCard_AskAgain", std::wstring_view{ _service() }) }, [](LinkCard& self) { self._fetchPreview(true); });
            _line.narrow.push_back(retry.label);
            _addTail(retry.button, 0);
        }
        else if (_mode == Mode::SignedOut)
        {
            const auto settings = _button(L"LinkCardSubtle", L"settings", Glyph::Settings, RS_(L"LinkCard_Settings"), winrt::hstring{ RS_fmt(L"LinkCard_OpenServiceSettings", std::wstring_view{ _service() }) }, [](LinkCard& self) {
                self._host.provider.OpenSettingsPage(self._link.preview.IntegrationId());
                self._requestClose(false);
            });
            _line.narrow.push_back(settings.label);
            _addTail(settings.button, 0);
        }
        else if (!_notice.empty())
        {
            const auto notice = _inRow();
            notice.Height(32);
            notice.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
            notice.Children().Append(_icon(Glyph::Warn, Tone::Need));
            const auto words = _after(_text(RS_(L"LinkCard_NotChanged"), Tone::Need, 13, true), 5);
            words.VerticalAlignment(VerticalAlignment::Center);
            notice.Children().Append(words);
            _name(words, _notice);
            _tip(notice, _notice);
            _line.narrow.push_back(words);
            _addTail(notice, 0);
        }
        else if (_undo)
        {
            _addTail(_undoButton(true), _undo->choice.empty() ? 7 : 2);
        }
        else if (ready && !preview.Ask().empty())
        {
            const auto need = _need();
            need.Height(32);
            _addTail(need, 0);
        }

        if (_link.settings.actionsEnabled)
        {
            if (_link.settings.showCopyLink || _link.settings.showCopyPath)
            {
                _line.acts.Children().Append(_copyButton(L"copy", _isPath() ? RS_(L"LinkCard_CopyPath") : RS_(L"LinkCard_CopyLink"), true).button);
            }
            if (!refused)
            {
                const auto runs = isFile && preview.File() && preview.File().Runs();
                const auto open = _iconButton(L"open", runs ? Glyph::Folder : Glyph::Open, _openName(), isFile ? tip : _openName(), [](LinkCard& self) { self._openLink(); });
                _line.narrow.push_back(open);
                _line.acts.Children().Append(open);
            }
        }
        if (_pinned)
        {
            _line.acts.Children().Append(_pinButton());
        }
        _addTail(_line.acts, 0);
        LineHost().Content(_line.root);
    }

    // How large the file is, or what is in the folder, and when it was changed.
    FrameworkElement LinkCard::_fileFacts()
    {
        const auto file = _link.preview.File();
        const auto facts = _inRow();
        facts.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
        // Under the name in a pane, where there is room for all of it.
        const auto narrow = [&](const FrameworkElement& element) {
            if (!_inPane)
            {
                _line.roomy.push_back(element);
            }
        };
        std::wstring full;
        const auto pixels = Dimensions(file.PixelWidth(), file.PixelHeight());
        if (!pixels.empty())
        {
            const auto text = _text(winrt::hstring{ pixels }, Tone::Quiet, 13);
            facts.Children().Append(text);
            narrow(text);
            full = RS_fmt(L"LinkCard_Pixels", pixels);
        }
        const auto size = file.Size();
        if (const auto bytes = size ? FileSize(size.Value()) : std::wstring{ file.Contents() }; !bytes.empty())
        {
            facts.Children().Append(_after(_text(winrt::hstring{ bytes }, Tone::Quiet, 13), pixels.empty() ? 0 : 12));
            full += (full.empty() ? L"" : L", ") + bytes;
        }
        if (const auto when = file.ChangedAt())
        {
            const auto text = _after(_text(_ago(when.Value()), Tone::Quiet, 13), 12);
            facts.Children().Append(text);
            narrow(text);
            full += (full.empty() ? L"" : L". ") + RS_fmt(L"LinkCard_ChangedAt", std::wstring_view{ _exact(when.Value()) });
        }
        if (facts.Children().Size() == 0)
        {
            return nullptr;
        }
        _tip(facts, winrt::hstring{ full });
        _line.size = facts;
        return facts;
    }

    // The site this address sends its visitors to, when that is another one and nobody said
    // yes to it yet. Empty otherwise.
    winrt::hstring LinkCard::_ledTo() const
    {
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        if (!page || page.State() != Previews::HyperlinkWebState::NotAsked)
        {
            return {};
        }
        const auto typed = ::Microsoft::Terminal::WebLinks::Parse(_address());
        return typed && typed->host != std::wstring_view{ page.Host() } ? page.Host() : winrt::hstring{};
    }

    // Nothing more than its title is known of this page, or that it is a file.
    bool LinkCard::_isKnownPage() const
    {
        using State = Previews::HyperlinkWebState;
        const auto page = _link.preview ? _link.preview.WebPage() : nullptr;
        const auto state = page ? page.State() : State::TurnedOff;
        return page && (((state == State::TitleOnly || state == State::Details) && !page.Title().empty()) || (state == State::File && _link.preview.File()));
    }

    // Asks the page for its details, now or always.
    FrameworkElement LinkCard::_askButtons()
    {
        const auto page = _link.preview.WebPage();
        const auto split = _inRow();
        auto tip = std::wstring{ RS_fmt(L"LinkCard_ShowPageDetailsTip", std::wstring_view{ page.Host() }) };
        if (page.IsLocal())
        {
            tip += L". " + std::wstring{ RS_(L"LinkCard_OnYourNetworkTip") };
        }
        const auto show = _button(L"LinkCardButton", L"details", Glyph::Globe, RS_(L"LinkCard_ShowPageDetails"), winrt::hstring{ tip }, [](LinkCard& self) {
            self._fetchWebPage(Previews::HyperlinkWebAllow::Once);
        });
        _name(show.button, RS_(L"LinkCard_ShowPageDetails"));
        show.button.Height(28);
        show.button.Padding(ThicknessHelper::FromLengths(9, 0, 9, 0));
        show.button.CornerRadius({ 4, 0, 0, 4 });
        _line.narrow.push_back(show.label);
        split.Children().Append(show.button);
        const auto when = _button(L"LinkCardButton", L"when", Glyph::Down, {}, RS_(L"LinkCard_WhenToShow"), [](LinkCard& self) {
            if (const auto at = self._parts[L"when"].get())
            {
                self._showWhen(at);
            }
        });
        when.button.Height(28);
        when.button.MinWidth(0);
        when.button.Padding(ThicknessHelper::FromLengths(5, 0, 5, 0));
        when.button.CornerRadius({ 0, 4, 4, 0 });
        when.button.Margin(ThicknessHelper::FromLengths(-1, 0, 0, 0));
        split.Children().Append(when.button);
        return split;
    }

    // A web address nothing more is known about, or only its title: this line is the
    // whole card, so it has no arrow, and the More button the full card keeps at its foot.
    void LinkCard::_buildWebLine()
    {
        using State = Previews::HyperlinkWebState;
        const auto& preview = _link.preview;
        const auto page = preview ? preview.WebPage() : nullptr;
        const auto state = page ? page.State() : State::TurnedOff;
        const auto file = preview ? preview.File() : nullptr;
        const auto refused = _refused();
        const auto known = _isKnownPage();
        if (_inPane && _link.uri.empty())
        {
            _buildEmptyLine();
            return;
        }

        const auto note = [&](const winrt::hstring& text, const winrt::hstring& tip, const bool canGo) {
            const auto block = _text(text, Tone::Quiet, 13);
            _tip(block, tip);
            if (canGo)
            {
                _line.narrow.push_back(block);
            }
            _addTail(block, 7);
        };
        const auto sign = [&](const Glyph glyph, const Tone tone, const winrt::hstring& tip) {
            Controls::Grid box;
            box.Background(Media::SolidColorBrush{ Windows::UI::Colors::Transparent() });
            box.Children().Append(_icon(glyph, tone));
            _tip(box, tip);
            _name(box, tip);
            _addLead(box, 8);
        };

        if (known)
        {
            _addLead(_logo(), 8);
            const auto name = state == State::File ? file.Name() : page.Title();
            const auto title = _text(name, Tone::Text, 15, true);
            _tipWhenCut(title, name, _openTip());
            const auto link = _linkButton(L"title", title, name, {}, [](LinkCard& self) { self._openLink(); });
            _line.title = link;
            if (_inPane)
            {
                title.TextWrapping(TextWrapping::Wrap);
                title.MaxLines(3);
                link.Margin(ThicknessHelper::FromLengths(0, 6, 0, 6));
                Controls::Grid::SetColumn(link, 1);
                _line.root.Children().Append(link);
                _line.wraps = title;
                _addPaneButtons();
                return;
            }
            _addText(link, 1);

            std::wstring what;
            if (state == State::File)
            {
                what = file.TypeName();
                if (const auto size = file.Size())
                {
                    what += (what.empty() ? L"" : L", ") + FileSize(size.Value());
                }
            }
            _addHost(page.Host(), std::move(what));
        }
        else
        {
            if (!_warning.empty())
            {
                sign(Glyph::Warn, Tone::Need, RS_(L"LinkCard_LookAlike"));
            }
            else if (state == State::NoAnswer)
            {
                sign(Glyph::Warn, Tone::Need, _webProblem().second);
            }
            else if (state == State::HoldsKey)
            {
                sign(Glyph::Lock, Tone::Quiet, RS_(L"LinkCard_HoldsKey"));
            }
            const auto address = _address();
            const auto text = _addressText(_warning.empty() ? address : _warning);
            _tipWhenCut(text, address, refused ? winrt::hstring{} : _openTip());
            FrameworkElement link = text;
            if (_inPane ? _canOpen() : !refused)
            {
                link = _linkButton(L"title", text, address, {}, [](LinkCard& self) { self._openLink(); });
            }
            link.Margin(ThicknessHelper::FromLengths(0, 6, 0, 6));
            _line.title = link;
            _line.wraps = text;
            FrameworkElement words = link;
            const auto other = _ledTo();
            if (refused)
            {
                _line.below = _text(RS_(L"LinkCard_OnAnotherMachine"), Tone::Quiet, 13);
            }
            else if (!other.empty())
            {
                // Said yes to one site, and the answer was to go to this one. Without a word
                // it looks as if the button did nothing. Under the address, which needs the
                // width it has.
                _line.below = _text(winrt::hstring{ RS_fmt(L"LinkCard_LeadsTo", HostEnd(other, 32)) }, Tone::Quiet, 13);
                _tip(_line.below, winrt::hstring{ RS_fmt(L"LinkCard_LeadsToTip", std::wstring_view{ other }) });
            }
            if (_line.below)
            {
                // Never cut at the end: that is the part that says whose site it is.
                _line.below.TextWrapping(TextWrapping::Wrap);
                _line.below.MaxLines(0);
                _line.below.Margin(ThicknessHelper::FromLengths(0, -4, 0, 8));
                Controls::StackPanel both;
                both.Children().Append(link);
                both.Children().Append(_line.below);
                words = both;
            }
            Controls::Grid::SetColumn(words, 1);
            _line.root.Children().Append(words);
        }

        if (_inPane)
        {
            // What to do about it is under it, see _linkBody.
            _addPaneButtons();
            return;
        }
        const auto ask = [&]() { _addTail(_askButtons(), 2); };

        switch (state)
        {
        case State::NotAsked:
            ask();
            break;
        case State::OnYourNetwork:
            note(RS_(L"LinkCard_OnYourNetwork"), {}, true);
            ask();
            break;
        case State::Loading:
            _addTail(_ring(RS_(L"LinkCard_GettingPageDetails")), 8);
            break;
        case State::NoAnswer:
        {
            const auto [words, all] = _webProblem();
            note(words, all, true);
            const auto retry = _button(L"LinkCardSubtle", L"details", Glyph::Retry, RS_(L"LinkCard_TryAgain"), RS_(L"LinkCard_AskPageAgain"), [](LinkCard& self) {
                self._fetchWebPage(Previews::HyperlinkWebAllow::Once);
            });
            _line.narrow.push_back(retry.label);
            _addTail(retry.button, 0);
            break;
        }
        case State::HoldsKey:
            note(RS_(L"LinkCard_PrivateAddress"), RS_(L"LinkCard_HoldsKey"), true);
            break;
        case State::NoDetails:
            note(RS_(L"LinkCard_NoDetails"), RS_(L"LinkCard_NoDetailsLong"), false);
            break;
        default:
            break;
        }

        if (_link.settings.actionsEnabled)
        {
            if (_link.settings.showCopyLink || _link.settings.showCopyPath)
            {
                _line.acts.Children().Append(_copyButton(L"copy", RS_(L"LinkCard_CopyLink"), true).button);
            }
            if (!refused && !_host.target(_link).empty())
            {
                const auto open = _iconButton(L"open", Glyph::Open, RS_(L"LinkCard_OpenInBrowser"), RS_(L"LinkCard_OpenInBrowser"), [](LinkCard& self) { self._openLink(); });
                _line.acts.Children().Append(open);
            }
        }
        _line.acts.Children().Append(_iconButton(L"more", Glyph::More, RS_(L"LinkCard_More"), RS_(L"LinkCard_More"), [](LinkCard& self) {
            if (const auto at = self._parts[L"more"].get())
            {
                self._showMore(at);
            }
        }));
        if (_pinned)
        {
            _line.acts.Children().Append(_pinButton());
        }
        _addTail(_line.acts, 0);
    }

    // Shares `width` between the parts of the line. Returns how wide the card has to be
    // to show the same, which is less when the words are short.
    double LinkCard::_layoutLine(const double width)
    {
        const auto look = LineLookFor(width);
        const auto full = FullLookFor(width);
        const auto onlyLine = _isLink();
        for (const auto& element : _line.times)
        {
            _show(element, _open || look.time);
        }
        for (const auto& element : _line.greys)
        {
            _show(element, _open || onlyLine || look.number);
        }
        for (const auto& element : _line.narrow)
        {
            _show(element, _open || (onlyLine ? look.stateWord : look.number));
        }
        for (const auto& element : _line.roomy)
        {
            _show(element, full.roomy);
        }
        if (!onlyLine)
        {
            _show(_line.logo, _inPane || !_open || full.roomy);
        }
        if (_line.stateWord)
        {
            const auto word = _open || look.stateWord;
            _show(_line.stateWord, word);
            const auto padding = word ? ThicknessHelper::FromLengths(6, 0, 8, 0) : ThicknessHelper::FromLengths(5, 0, 5, 0);
            if (const auto chip = _line.state.try_as<Controls::Border>())
            {
                chip.Padding(padding);
                _tip(chip, word ? winrt::hstring{} : _link.preview.State());
            }
            else if (const auto button = _line.state.try_as<Controls::Control>())
            {
                button.Padding(padding);
            }
        }

        if (_line.host)
        {
            const auto host = HostEnd(_line.hostName, HostRoom(width));
            _line.host.Text(winrt::hstring{ _line.hostWhat.empty() || !look.number ? host : RS_fmt(L"LinkCard_From", _line.hostWhat, host) });
        }

        const auto padding = _line.root.Padding();
        _line.leads.Measure(NoLimit);
        _line.tails.Measure(NoLimit);
        const auto fixed = padding.Left + padding.Right + _line.leads.DesiredSize().Width + _line.tails.DesiredSize().Width;
        const auto available = std::max(0.0, width - fixed);
        auto used = 0.0;

        if (_line.wraps)
        {
            // At 150% XAML rounds what is around the text to thirds of a unit, and so may leave
            // it a little less than it asked for. It would wrap, in a card that is one line high.
            const auto& block = _line.wraps;
            const auto room = std::max(0.0, available - 1);
            block.Measure(NoLimit);
            if (block.DesiredSize().Width > room)
            {
                block.Measure({ gsl::narrow_cast<float>(room), NoLimit.Height });
            }
            used = std::min(available, std::ceil(static_cast<double>(block.DesiredSize().Width)) + 1);
            block.InvalidateMeasure();
            if (const auto& below = _line.below)
            {
                below.Measure(NoLimit);
                used = std::max(used, std::min(available, std::ceil(static_cast<double>(below.DesiredSize().Width))));
                below.InvalidateMeasure();
            }
        }

        const auto fit = [&]() {
            std::vector<Part> parts;
            std::vector<FrameworkElement> shown;
            auto baseline = 0.0;
            for (const auto& [element, yields] : _line.parts)
            {
                if (!_isShown(element))
                {
                    continue;
                }
                element.Margin({});
                element.MaxWidth(Unlimited);
                element.Measure(NoLimit);
                parts.push_back({ std::ceil(element.DesiredSize().Width), yields });
                shown.push_back(element);
                if (const auto text = _firstText(element))
                {
                    baseline = std::max(baseline, text.BaselineOffset());
                }
            }
            const auto widths = FitLine(parts, 8, available);
            for (size_t i = 0; i < shown.size(); ++i)
            {
                const auto text = _firstText(shown[i]);
                const auto down = text ? std::round(baseline - text.BaselineOffset()) : 0.0;
                shown[i].VerticalAlignment(VerticalAlignment::Top);
                shown[i].Margin(ThicknessHelper::FromLengths(i == 0 ? 0 : 8, 6 + down, 0, 0));
                shown[i].MaxWidth(Length(widths[i]));
                used += widths[i] + (i == 0 ? 0 : 8);
            }
            // A few letters of a folder say nothing.
            for (size_t i = 0; i < shown.size(); ++i)
            {
                if (shown[i] == _line.folder && widths[i] < 64 && widths[i] < parts[i].natural)
                {
                    return false;
                }
            }
            return true;
        };
        if (!_line.parts.empty())
        {
            if (_line.folder)
            {
                _show(_line.folder, true);
            }
            const auto before = used;
            if (!fit())
            {
                _show(_line.folder, false);
                used = before;
                fit();
            }
        }
        _line.root.InvalidateMeasure();
        return std::ceil(fixed + used);
    }

#pragma endregion

#pragma region Rows of fields

    RowEditor::Rows LinkCard::_savedRows() const
    {
        RowEditor::Rows rows;
        const auto& preview = _link.preview;
        if (!preview || !_host.provider || preview.LinkKind().empty())
        {
            return rows;
        }
        for (const auto& row : _host.provider.GetFieldRows(preview.LinkService(), preview.LinkKind()))
        {
            auto& keys = rows.emplace_back();
            for (const auto& key : row)
            {
                keys.emplace_back(key);
            }
        }
        return rows;
    }

    Previews::HyperlinkPreviewField LinkCard::_field(const std::wstring_view key) const
    {
        if (const auto fields = _link.preview ? _link.preview.AllFields() : nullptr)
        {
            for (const auto& field : fields)
            {
                if (field && std::wstring_view{ field.Key() } == key)
                {
                    return field;
                }
            }
        }
        return nullptr;
    }

    // A ticket can have several pull requests, each a field with the same key.
    winrt::hstring LinkCard::_fieldValue(const std::wstring_view key) const
    {
        std::wstring value;
        if (const auto fields = _link.preview ? _link.preview.AllFields() : nullptr)
        {
            for (const auto& field : fields)
            {
                if (field && std::wstring_view{ field.Key() } == key)
                {
                    const auto text = field.When() ? _ago(field.When().Value()) : field.Value();
                    if (!text.empty())
                    {
                        value += (value.empty() ? L"" : L", ") + std::wstring{ text };
                    }
                }
            }
        }
        return winrt::hstring{ value };
    }

    // The rows the user chose, in the one-line card. A field without a value takes no
    // room, and neither does a row without fields.
    FrameworkElement LinkCard::_buildRows()
    {
        _rows.clear();
        _rowsHost = nullptr;
        if (_mode != Mode::Ready || _isLink())
        {
            return nullptr;
        }

        Controls::StackPanel list;
        list.Spacing(2);
        for (const auto& keys : _savedRows())
        {
            RowView view;
            const auto row = _inRow();
            row.Height(22);
            for (const auto& key : keys)
            {
                const auto field = _field(key);
                const auto value = _fieldValue(key);
                if (value.empty() || field.OnFirstLine())
                {
                    continue;
                }

                Controls::Grid cell;
                cell.ColumnSpacing(6);
                cell.VerticalAlignment(VerticalAlignment::Center);
                Controls::ColumnDefinition label;
                label.Width({ 0, GridUnitType::Auto });
                Controls::ColumnDefinition rest;
                rest.Width({ 1, GridUnitType::Star });
                cell.ColumnDefinitions().Append(label);
                cell.ColumnDefinitions().Append(rest);
                cell.Children().Append(_text(field.Label(), Tone::Quiet, 13));

                const auto text = _valueText(field.Label(), value, Tone::Text);
                if (field.When())
                {
                    _tip(text, _exact(field.When().Value()));
                }
                else
                {
                    _tipWhenCut(text, value);
                }
                const auto element = _addressLink(L"row:" + key, text, field.LinkUri(), {}, field.Label());
                Controls::Grid::SetColumn(element, 1);
                cell.Children().Append(element);

                _after(cell, view.fields.empty() ? 0 : 16);
                row.Children().Append(cell);
                view.fields.push_back(cell);
                view.labels.push_back(field.Label());
            }
            if (view.fields.empty())
            {
                continue;
            }
            view.more = _after(_text({}, Tone::Quiet, 13), 16);
            view.more.VerticalAlignment(VerticalAlignment::Center);
            view.more.Visibility(Visibility::Collapsed);
            row.Children().Append(view.more);
            list.Children().Append(row);
            _rows.push_back(std::move(view));
        }
        if (_rows.empty())
        {
            return nullptr;
        }

        Controls::ScrollViewer scroll;
        scroll.HorizontalScrollMode(Controls::ScrollMode::Disabled);
        scroll.HorizontalScrollBarVisibility(Controls::ScrollBarVisibility::Disabled);
        scroll.VerticalScrollBarVisibility(Controls::ScrollBarVisibility::Auto);
        scroll.IsTabStop(false);
        scroll.Content(list);
        _rowsHost = scroll;
        return scroll;
    }

    // How wide the card has to be for every field of the longest row.
    double LinkCard::_rowsWidth() const
    {
        auto widest = 0.0;
        for (const auto& row : _rows)
        {
            auto total = 0.0;
            for (const auto& width : row.widths)
            {
                total += width + (total > 0 ? 16 : 0);
            }
            widest = std::max(widest, total);
        }
        return widest > 0 ? widest + 44 + 14 + 1 : 0;
    }

    void LinkCard::_fitRows(const double width)
    {
        if (!_rowsHost)
        {
            return;
        }
        const auto look = LineLookFor(width);
        // Under the title of a line, but on its own in a pane.
        const auto left = look.stateWord && !_inPane ? 44.0 : 14.0;
        const auto below = _side == Side::Below;
        const auto scroll = _rowsHost.as<Controls::ScrollViewer>();
        scroll.Padding(ThicknessHelper::FromLengths(left, below ? 0 : 8, 14, _inPane ? 4 : below ? 8 : 0));
        scroll.Margin(ThicknessHelper::FromLengths(0, below ? -2 : 0, 0, 0));

        for (auto& row : _rows)
        {
            row.widths.clear();
            for (const auto& field : row.fields)
            {
                field.Visibility(Visibility::Visible);
                field.MaxWidth(look.stateWord ? 300 : 230);
                field.Measure(NoLimit);
                row.widths.push_back(std::ceil(field.DesiredSize().Width - field.Margin().Left));
            }
            const auto count = FitFields(row.widths, 16, 22, width - left - 14);
            std::wstring missing;
            for (auto i = count; i < row.fields.size(); ++i)
            {
                row.fields[i].Visibility(Visibility::Collapsed);
                missing += (missing.empty() ? L"" : L", ") + std::wstring{ row.labels[i] };
            }
            _show(row.more, !missing.empty());
            row.more.Text(missing.empty() ? winrt::hstring{} : L"+" + winrt::to_hstring(gsl::narrow_cast<uint32_t>(row.fields.size() - count)));
            _tip(row.more, missing.empty() ? winrt::hstring{} : winrt::hstring{ RS_fmt(L"LinkCard_NoRoomFor", missing) });
        }
    }

#pragma endregion
}
