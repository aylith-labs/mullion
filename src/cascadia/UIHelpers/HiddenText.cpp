// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "HiddenText.h"
#include "HiddenText.g.cpp"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Documents.h>
#include <winrt/Windows.UI.Xaml.Interop.h>

// Last, and deliberately: this brings <icu.h>, a large C header full of macros.
#include "../inc/HiddenText.h"

#pragma comment(lib, "icu.lib")

using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::UI::implementation
{
    static std::atomic<bool> s_on{ false };
    // Whoever never turns it on pays nothing for it.
    static std::atomic<bool> s_wasOn{ false };

    struct Hider
    {
        std::mutex lock;
        std::vector<std::wstring> patterns;
        std::optional<Secrets::Finder> finder;
    };

    // Never destroyed: windows may still draw while the process ends.
    static Hider& _hider()
    {
        static auto& hider = *new Hider();
        return hider;
    }

    static winrt::hstring _shown(const winrt::hstring& text, const winrt::hstring& label)
    {
        if (!s_on.load(std::memory_order_relaxed) || text.empty())
        {
            return text;
        }
        auto& hider = _hider();
        const std::lock_guard guard{ hider.lock };
        if (!hider.finder)
        {
            hider.finder.emplace(hider.patterns);
        }
        return winrt::hstring{ hider.finder->Hide(text, label) };
    }

    // The real text stays with whatever shows something else for it.
    struct Properties
    {
        DependencyProperty text{ _make(L"HiddenTextReal") };
        DependencyProperty name{ _make(L"HiddenTextRealName") };
        DependencyProperty tip{ _make(L"HiddenTextRealToolTip") };
        DependencyProperty content{ _make(L"HiddenTextRealContent") };
        DependencyProperty label{ _make(L"HiddenTextLabel") };
        DependencyProperty copies{ _make(L"HiddenTextCopiesReal") };

    private:
        static DependencyProperty _make(const std::wstring_view name)
        {
            return DependencyProperty::RegisterAttached(name, winrt::xaml_typename<winrt::hstring>(), winrt::xaml_typename<FrameworkElement>(), PropertyMetadata{ winrt::box_value(winrt::hstring{}) });
        }
    };

    static const Properties& _properties()
    {
        static const auto& properties = *new Properties();
        return properties;
    }

    static winrt::hstring _string(const DependencyObject& element, const DependencyProperty& property)
    {
        return winrt::unbox_value_or<winrt::hstring>(element.GetValue(property), L"");
    }

    // The real text, unless somebody has written another one over what was shown for it.
    static winrt::hstring _realOf(const winrt::hstring& now, const winrt::hstring& kept)
    {
        return !kept.empty() && Secrets::IsHiddenFormOf(now, kept) ? kept : now;
    }

    static void _keep(const DependencyObject& element, const DependencyProperty& property, const winrt::hstring& kept, const winrt::hstring& real, const bool hidden)
    {
        if (hidden)
        {
            if (kept != real)
            {
                element.SetValue(property, winrt::box_value(real));
            }
        }
        else if (!kept.empty())
        {
            element.ClearValue(property);
        }
    }

    static void _applyTo(const DependencyObject& element, const DependencyProperty& property, const DependencyProperty& keeper)
    {
        const auto now = _string(element, property);
        if (now.empty())
        {
            return;
        }
        const auto kept = _string(element, keeper);
        const auto real = _realOf(now, kept);
        const auto shown = _shown(real, _string(element, _properties().label));
        if (shown != now)
        {
            element.SetValue(property, winrt::box_value(shown));
        }
        _keep(element, keeper, kept, real, shown != real);
    }

    struct Piece
    {
        Documents::Run run{ nullptr };
        size_t start = 0;
        winrt::hstring now;
        winrt::hstring kept;
        winrt::hstring real;
    };

    struct Pieces
    {
        std::wstring real;
        std::vector<Piece> pieces;
    };

    static void _collect(const Documents::InlineCollection& inlines, Pieces& out, const std::function<void(const DependencyObject&)>& other)
    {
        for (const auto& item : inlines)
        {
            if (const auto run = item.try_as<Documents::Run>())
            {
                Piece piece{ run, out.real.size(), run.Text(), _string(run, _properties().text), {} };
                piece.real = _realOf(piece.now, piece.kept);
                out.real.append(piece.real);
                out.pieces.push_back(std::move(piece));
            }
            else if (const auto span = item.try_as<Documents::Span>())
            {
                if (other)
                {
                    other(span);
                }
                _collect(span.Inlines(), out, other);
            }
            else if (item.try_as<Documents::LineBreak>())
            {
                out.real.push_back(L'\n');
            }
            else if (const auto container = item.try_as<Documents::InlineUIContainer>())
            {
                out.real.push_back(L'\xfffc');
                if (const auto child = container.Child(); child && other)
                {
                    other(child);
                }
            }
        }
    }

    static Pieces _collect(const Controls::TextBlock& block, const std::function<void(const DependencyObject&)>& other)
    {
        Pieces out;
        _collect(block.Inlines(), out, other);
        return out;
    }

    static Pieces _collect(const Controls::RichTextBlock& block, const std::function<void(const DependencyObject&)>& other)
    {
        Pieces out;
        for (const auto& item : block.Blocks())
        {
            if (const auto paragraph = item.try_as<Documents::Paragraph>())
            {
                _collect(paragraph.Inlines(), out, other);
                out.real.push_back(L'\n');
            }
        }
        return out;
    }

    // Empty if nothing in the selection is hidden: then XAML copies it as well as we do.
    template<typename T>
    static std::wstring _selected(const T& block)
    {
        const auto start = block.SelectionStart();
        const auto end = block.SelectionEnd();
        if (!start || !end)
        {
            return {};
        }
        const auto first = start.Offset();
        const auto last = end.Offset();
        std::wstring shown;
        std::wstring real;
        for (const auto& piece : _collect(block, nullptr).pieces)
        {
            const auto at = piece.run.ContentStart().Offset();
            const auto size = gsl::narrow_cast<int32_t>(piece.now.size());
            const auto from = std::clamp(first - at, 0, size);
            const auto to = std::clamp(last - at, from, size);
            shown.append(piece.now, from, to - from);
            real.append(piece.real, from, to - from);
        }
        return shown == real ? std::wstring{} : Secrets::Reveal(block.SelectedText(), shown, real);
    }

    // As in a pane: what is copied is what is there, not the dots. XAML has no event for it on
    // text that is only read, so the keys and the menu are taken from it.
    template<typename T>
    static void _copyReal(const T& block)
    {
        const auto& property = _properties().copies;
        if (!_string(block, property).empty())
        {
            return;
        }
        block.SetValue(property, winrt::box_value(L"yes"));
        block.PreviewKeyDown([](const winrt::Windows::Foundation::IInspectable& sender, const Input::KeyRoutedEventArgs& e) {
            try
            {
                const auto key = e.Key();
                const auto copy = key == Windows::System::VirtualKey::C || key == Windows::System::VirtualKey::Insert;
                if (copy && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && HiddenText::Copy(sender.try_as<DependencyObject>()))
                {
                    e.Handled(true);
                }
            }
            CATCH_LOG();
        });
        if (!block.ContextFlyout().template try_as<UI::TextMenuFlyout>())
        {
            block.ContextFlyout(UI::TextMenuFlyout{});
        }
    }

    template<typename T>
    static void _applyToText(const T& block, const std::function<void(const DependencyObject&)>& other)
    {
        // All of it at once, because a name and its value can have different colors.
        const auto text = _collect(block, other);
        const std::wstring shown{ _shown(winrt::hstring{ text.real }, _string(block, _properties().label)) };
        auto hidden = false;
        for (const auto& piece : text.pieces)
        {
            const winrt::hstring part{ std::wstring_view{ shown }.substr(piece.start, piece.real.size()) };
            if (part != piece.now)
            {
                piece.run.Text(part);
            }
            _keep(piece.run, _properties().text, piece.kept, piece.real, part != piece.real);
            hidden = hidden || part != piece.real;
        }
        if (hidden)
        {
            _copyReal(block);
        }
    }

    static void _applyToNames(const DependencyObject& element)
    {
        _applyTo(element, Automation::AutomationProperties::NameProperty(), _properties().name);
        _applyTo(element, Controls::ToolTipService::ToolTipProperty(), _properties().tip);
    }

    // By way of what elements hold, not the visual tree: they are not on screen yet.
    static void _apply(const DependencyObject& element)
    {
        _applyToNames(element);
        if (const auto text = element.try_as<Controls::TextBlock>())
        {
            _applyToText(text, &_apply);
        }
        else if (const auto rich = element.try_as<Controls::RichTextBlock>())
        {
            _applyToText(rich, &_apply);
        }
        else if (const auto panel = element.try_as<Controls::Panel>())
        {
            for (const auto& child : panel.Children())
            {
                _apply(child);
            }
        }
        else if (const auto border = element.try_as<Controls::Border>())
        {
            if (const auto child = border.Child())
            {
                _apply(child);
            }
        }
        else if (const auto control = element.try_as<Controls::UserControl>())
        {
            if (const auto child = control.Content())
            {
                _apply(child);
            }
        }
        else if (const auto holder = element.try_as<Controls::ContentControl>())
        {
            if (const auto child = holder.Content().try_as<DependencyObject>())
            {
                _apply(child);
            }
            else
            {
                _applyTo(holder, Controls::ContentControl::ContentProperty(), _properties().content);
            }
        }
        else if (const auto presenter = element.try_as<Controls::ContentPresenter>())
        {
            if (const auto child = presenter.Content().try_as<DependencyObject>())
            {
                _apply(child);
            }
        }
        else if (const auto list = element.try_as<Controls::ItemsControl>())
        {
            for (const auto& item : list.Items())
            {
                if (const auto child = item.try_as<DependencyObject>())
                {
                    _apply(child);
                }
            }
        }
    }

    bool HiddenText::On() noexcept
    {
        return s_on.load(std::memory_order_relaxed);
    }

    void HiddenText::On(const bool on) noexcept
    {
        s_on.store(on, std::memory_order_relaxed);
        if (on)
        {
            s_wasOn.store(true, std::memory_order_relaxed);
        }
    }

    bool HiddenText::SetPatterns(const winrt::Windows::Foundation::Collections::IVector<winrt::hstring>& patterns)
    {
        std::vector<std::wstring> next;
        if (patterns)
        {
            for (const auto& pattern : patterns)
            {
                if (!pattern.empty())
                {
                    next.emplace_back(pattern);
                }
            }
        }
        auto& hider = _hider();
        const std::lock_guard guard{ hider.lock };
        if (hider.patterns == next)
        {
            return false;
        }
        hider.patterns = std::move(next);
        hider.finder.reset();
        return true;
    }

    winrt::hstring HiddenText::Of(const winrt::hstring& text)
    {
        return _shown(text, {});
    }

    void HiddenText::Apply(const DependencyObject& root)
    {
        if (root && s_wasOn.load(std::memory_order_relaxed))
        {
            _apply(root);
        }
    }

    void HiddenText::ApplyToNames(const DependencyObject& element)
    {
        if (element && s_wasOn.load(std::memory_order_relaxed))
        {
            _applyToNames(element);
        }
    }

    void HiddenText::Label(const DependencyObject& element, const winrt::hstring& label)
    {
        element.SetValue(_properties().label, winrt::box_value(label));
    }

    std::wstring HiddenText::Selection(const DependencyObject& element)
    {
        if (!element || !s_wasOn.load(std::memory_order_relaxed))
        {
            return {};
        }
        if (const auto text = element.try_as<Controls::TextBlock>())
        {
            return _selected(text);
        }
        if (const auto rich = element.try_as<Controls::RichTextBlock>())
        {
            return _selected(rich);
        }
        return {};
    }

    bool HiddenText::Copy(const DependencyObject& element)
    {
        const auto text = Selection(element);
        if (text.empty())
        {
            return false;
        }
        using namespace winrt::Windows::ApplicationModel::DataTransfer;
        DataPackage content;
        content.SetText(text);
        Clipboard::SetContent(content);
        return true;
    }

    winrt::hstring HiddenText::Real(const DependencyObject& text)
    {
        if (const auto run = text.try_as<Documents::Run>())
        {
            return s_wasOn.load(std::memory_order_relaxed) ? _realOf(run.Text(), _string(run, _properties().text)) : run.Text();
        }
        if (const auto block = text.try_as<Controls::TextBlock>())
        {
            return s_wasOn.load(std::memory_order_relaxed) ? winrt::hstring{ _collect(block, nullptr).real } : block.Text();
        }
        return {};
    }
}
