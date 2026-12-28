// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.

#pragma once

#include "LinkCardFields.g.h"

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation
{
    struct LinkCardFields : LinkCardFieldsT<LinkCardFields>
    {
    public:
        LinkCardFields();

        void Load(const Model::GlobalAppSettings& settings, const hstring& service);

        void KindBox_SelectionChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::Controls::SelectionChangedEventArgs& e);
        void CardHost_SizeChanged(const Windows::Foundation::IInspectable& sender, const Windows::UI::Xaml::SizeChangedEventArgs& e);

    private:
        void _showKind();
        void _rowsChanged();

        Model::GlobalAppSettings _settings{ nullptr };
        hstring _service;
        std::vector<Model::LinkFieldKind> _kinds;
        // The kind whose rows the card is showing.
        Model::LinkFieldKind _kind{ nullptr };
        Control::LinkCard _card{ nullptr };
        Control::LinkCard::SampleRowsChanged_revoker _rowsChangedRevoker;
        bool _loading{ false };
    };
}

namespace winrt::Microsoft::Terminal::Settings::Editor::factory_implementation
{
    BASIC_FACTORY(LinkCardFields);
}
