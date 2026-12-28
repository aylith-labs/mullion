// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#include "pch.h"
#include "LinkCardFields.h"
#include "LinkCardFields.g.cpp"
#include "LinkCardSample.h"
#include "ViewModelHelpers.h"

using namespace winrt::Windows::UI::Xaml;

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    // Wide enough for a row of three fields; a card at a link is resizable, this one is not.
    static constexpr double WidestCard = 760;

    LinkCardFields::LinkCardFields()
    {
        InitializeComponent();
    }

    void LinkCardFields::Load(const Model::GlobalAppSettings& settings, const hstring& service)
    {
        _settings = settings;
        _service = service;
        _kinds.clear();
        for (const auto& kind : Model::LinkFieldCatalog::Kinds(service))
        {
            // A web page has rows too, but it is not a file: its card edits them itself.
            if (!service.empty() || kind.Key() != L"webPage")
            {
                _kinds.push_back(kind);
            }
        }

        // Filling the box raises SelectionChanged; the card is drawn once, after it.
        _loading = true;
        const auto items = KindBox().Items();
        items.Clear();
        for (const auto& kind : _kinds)
        {
            items.Append(winrt::box_value(kind.Label()));
        }
        KindBox().SelectedIndex(_kinds.empty() ? -1 : 0);
        _loading = false;

        // Nothing to choose with one kind, and nothing to edit with none: a manifest the
        // user wrote need not have "linkKinds".
        KindBox().Visibility(_kinds.size() > 1 ? Visibility::Visible : Visibility::Collapsed);
        Visibility(_kinds.empty() ? Visibility::Collapsed : Visibility::Visible);
        _showKind();
    }

    void LinkCardFields::KindBox_SelectionChanged(const Windows::Foundation::IInspectable& /*sender*/, const Controls::SelectionChangedEventArgs& /*e*/)
    {
        if (!_loading)
        {
            _showKind();
        }
    }

    void LinkCardFields::CardHost_SizeChanged(const Windows::Foundation::IInspectable& /*sender*/, const SizeChangedEventArgs& e)
    {
        if (_card)
        {
            _card.Width(std::min<double>(WidestCard, e.NewSize().Width));
        }
    }

    void LinkCardFields::_showKind()
    {
        const auto index = KindBox().SelectedIndex();
        if (!_settings || index < 0 || static_cast<size_t>(index) >= _kinds.size())
        {
            _kind = nullptr;
            _card = nullptr;
            CardHost().Child(nullptr);
            return;
        }

        if (!_card)
        {
            _card = Control::LinkCard{};
            _card.HorizontalAlignment(HorizontalAlignment::Left);
            if (const auto width = CardHost().ActualWidth(); width > 0)
            {
                _card.Width(std::min(WidestCard, width));
            }
            _rowsChangedRevoker = _card.SampleRowsChanged(winrt::auto_revoke, [weakThis = get_weak()](auto&&, auto&&) {
                if (const auto self = weakThis.get())
                {
                    self->_rowsChanged();
                }
            });
            CardHost().Child(_card);
        }

        // Not until the card has the new rows: an event on the way there would write the
        // old kind's rows into the new one.
        _kind = nullptr;
        const auto kind = _kinds[static_cast<size_t>(index)];
        _card.EditSample(LinkCardSample::Make(kind, _service), kind.Label(), Model::LinkFieldCatalog::Rows(_settings, _service, kind.Key()));
        _kind = kind;
    }

    // Into the settings this page edits, like any other control on it. Save and Discard
    // at the bottom of the window, or auto-save, take it from there.
    void LinkCardFields::_rowsChanged()
    {
        if (_kind && _card)
        {
            Model::LinkFieldCatalog::SetRows(_settings, _service, _kind.Key(), _card.SampleRows());
            ViewModelChangeHook::Notify();
        }
    }
}
