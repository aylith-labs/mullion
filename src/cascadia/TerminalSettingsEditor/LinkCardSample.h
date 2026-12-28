// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// Invented links for the cards the settings pages show. A field's value is the "sample"
// of the catalogue; what a service says besides its fields (the state's color, the
// number) is in the table below. An integration the user added is not in the table and
// shows its first-line fields as they come.

#pragma once

#include <cwctype>

namespace winrt::Microsoft::Terminal::Settings::Editor::implementation::LinkCardSample
{
    struct Look
    {
        std::wstring_view service;
        std::wstring_view kind;
        std::wstring_view title;
        std::wstring_view state;
        Control::HyperlinkStateColor color;
        Control::HyperlinkStateIcon icon;
        std::wstring_view number;
        std::wstring_view project;
        Control::HyperlinkTimeKind when;
        std::chrono::minutes age;
    };

    inline constexpr Look Looks[]{
        { L"github", L"pullRequest", L"title", L"state", Control::HyperlinkStateColor::Green, Control::HyperlinkStateIcon::PullRequest, L"#138", L"aylith-labs/mullion", Control::HyperlinkTimeKind::Updated, std::chrono::hours{ 2 } },
        { L"github", L"issue", L"title", L"state", Control::HyperlinkStateColor::Green, Control::HyperlinkStateIcon::Issue, L"#97", L"aylith-labs/mullion", Control::HyperlinkTimeKind::Updated, std::chrono::hours{ 72 } },
        { L"github", L"commit", L"message", L"", Control::HyperlinkStateColor::Gray, Control::HyperlinkStateIcon::None, L"9f2c41ab", L"aylith-labs/mullion", Control::HyperlinkTimeKind::Committed, std::chrono::hours{ 48 } },
        { L"jira", L"ticket", L"summary", L"status", Control::HyperlinkStateColor::Yellow, Control::HyperlinkStateIcon::Ticket, L"ACME-142", L"", Control::HyperlinkTimeKind::Updated, std::chrono::minutes{ 40 } },
        { L"slack", L"message", L"text", L"", Control::HyperlinkStateColor::Gray, Control::HyperlinkStateIcon::None, L"", L"#team-chat", Control::HyperlinkTimeKind::Sent, std::chrono::minutes{ 25 } },
        { L"stith", L"session", L"name", L"status", Control::HyperlinkStateColor::Yellow, Control::HyperlinkStateIcon::Session, L"", L"mullion", Control::HyperlinkTimeKind::LastActivity, std::chrono::minutes{ 4 } },
        { L"shefrd", L"pane", L"title", L"agentStatus", Control::HyperlinkStateColor::Green, Control::HyperlinkStateIcon::Session, L"", L"", Control::HyperlinkTimeKind::None, std::chrono::minutes{ 0 } },
    };

    inline Windows::Foundation::IReference<Windows::Foundation::DateTime> Ago(const std::chrono::minutes age)
    {
        const Windows::Foundation::DateTime when{ winrt::clock::now() - age };
        return Windows::Foundation::IReference<Windows::Foundation::DateTime>{ when };
    }

    inline hstring SampleOf(const Model::LinkFieldKind& kind, const std::wstring_view key)
    {
        for (const auto& group : kind.Groups())
        {
            for (const auto& field : group.Fields())
            {
                if (field.Key() == key)
                {
                    return field.Sample();
                }
            }
        }
        return {};
    }

    inline void FillFile(const Control::HyperlinkPreview& preview, const Model::LinkFieldKind& kind)
    {
        const auto media = kind.Key() == L"media";
        Control::HyperlinkPreviewFile file;
        file.Name(SampleOf(kind, L"name"));
        file.Folder(SampleOf(kind, L"folder"));
        file.TypeName(SampleOf(kind, L"type"));
        file.TypeId(media ? L"image" : L"markdown");
        file.Size(Windows::Foundation::IReference<uint64_t>{ media ? uint64_t{ 421'888 } : uint64_t{ 3'174 } });
        file.ChangedAt(Ago(media ? std::chrono::minutes{ 5 } : std::chrono::minutes{ 120 }));
        file.CreatedAt(Ago(std::chrono::hours{ 48 }));
        if (media)
        {
            file.PixelWidth(1280);
            file.PixelHeight(800);
        }
        preview.File(file);
        preview.CardKind(media ? Control::HyperlinkCardKind::Image : Control::HyperlinkCardKind::File);
        preview.Title(file.Name());
        preview.ChangedAt(file.ChangedAt());
        preview.ChangedKind(Control::HyperlinkTimeKind::Changed);
    }

    // One link of this kind, with a value for every field it can have.
    inline Control::HyperlinkPreview Make(const Model::LinkFieldKind& kind, const hstring& service)
    {
        Control::HyperlinkPreview preview;
        preview.LinkService(service);
        preview.LinkKind(kind.Key());
        if (const auto manifest = service.empty() ? nullptr : Model::IntegrationRegistry::Find(service))
        {
            preview.IntegrationId(service);
            preview.IntegrationName(manifest.Name());
            preview.IntegrationIcon(manifest.Icon());
        }

        std::vector<Control::HyperlinkPreviewField> fields;
        std::vector<hstring> firstLine;
        for (const auto& group : kind.Groups())
        {
            for (const auto& info : group.Fields())
            {
                Control::HyperlinkPreviewField field;
                field.Key(info.Key());
                field.Label(info.Label());
                field.Value(info.Sample());
                field.Group(group.Key());
                field.GroupLabel(group.Label());
                field.OnFirstLine(info.OnFirstLine());
                if (info.OnFirstLine())
                {
                    firstLine.push_back(info.Sample());
                }
                fields.push_back(field);
            }
        }
        preview.AllFields(single_threaded_vector<Control::HyperlinkPreviewField>(std::vector{ fields }));
        preview.Fields(single_threaded_vector<Control::HyperlinkPreviewField>(std::move(fields)));

        if (service.empty())
        {
            FillFile(preview, kind);
            return preview;
        }

        preview.CardKind(kind.CardKind() == L"message" ? Control::HyperlinkCardKind::Message : Control::HyperlinkCardKind::Item);
        const auto look = std::find_if(std::begin(Looks), std::end(Looks), [&](const Look& candidate) {
            return candidate.service == service && candidate.kind == kind.Key();
        });
        if (look == std::end(Looks))
        {
            if (!firstLine.empty())
            {
                preview.Title(firstLine.front());
            }
            if (firstLine.size() > 1)
            {
                preview.State(firstLine[1]);
            }
            return preview;
        }

        preview.Title(SampleOf(kind, look->title));
        // The word on the card starts with a capital, whatever the service sends.
        std::wstring state{ SampleOf(kind, look->state) };
        if (!state.empty())
        {
            state[0] = static_cast<wchar_t>(std::towupper(state[0]));
        }
        preview.State(hstring{ state });
        preview.StateColor(look->color);
        preview.StateIcon(look->icon);
        preview.Number(hstring{ look->number });
        preview.Project(hstring{ look->project });
        preview.Author(SampleOf(kind, L"author"));
        if (look->when != Control::HyperlinkTimeKind::None)
        {
            preview.ChangedAt(Ago(look->age));
            preview.ChangedKind(look->when);
        }
        return preview;
    }

    // The card in the "Preview appearance" box of the Link Tooltip page. The words are the
    // text of an invented issue, not of the settings page, so they are not translated.
    inline Control::HyperlinkPreview Issue()
    {
        const auto kind = Model::LinkFieldCatalog::Find(L"github", L"issue");
        if (!kind)
        {
            return nullptr;
        }
        const auto preview = Make(kind, L"github");
        const hstring address{ L"https://github.com/aylith-labs/mullion/issues/97" };
        preview.Title(L"Reorder profiles from the Settings page");
        preview.TitleUri(address);
        preview.NumberUri(address);
        preview.ResolvedUri(address);
        preview.Author(L"ines-example");
        preview.Ask(L"Assigned to you");
        preview.AskShort(L"For you");
        preview.CopyLabel(L"Copy number");
        preview.CopyText(L"#97");

        Control::HyperlinkPreviewTab description;
        description.Key(L"description");
        description.Label(L"Description");
        description.Kind(Control::HyperlinkPreviewTabKind::Body);
        description.Format(L"markdown");
        description.Body(L"Profiles show in the order they have in `settings.json`. To move one I edit the file by hand.\n\n"
                         L"### What I would like\n\n"
                         L"- Drag a profile up or down in the list.\n"
                         L"- Move up and Move down for the keyboard.\n"
                         L"- The new order in the menu at once, with no restart.\n");

        const auto comment = [](const std::wstring_view author, const std::chrono::hours age, const std::wstring_view text) {
            Control::HyperlinkPreviewComment result;
            result.Author(hstring{ author });
            result.When(Ago(age));
            result.Body(hstring{ text });
            return result;
        };
        Control::HyperlinkPreviewTab comments;
        comments.Key(L"comments");
        comments.Label(L"Comments");
        comments.Kind(Control::HyperlinkPreviewTabKind::Comments);
        comments.Format(L"markdown");
        comments.Comments(single_threaded_vector<Control::HyperlinkPreviewComment>({
            comment(L"theo-example", std::chrono::hours{ 120 }, L"The list already supports dragging for link rules. The same control could work here."),
            comment(L"ines-example", std::chrono::hours{ 72 }, L"That would do it. The keyboard matters more to me than the drag."),
        }));
        preview.Tabs(single_threaded_vector<Control::HyperlinkPreviewTab>({ description, comments }));
        return preview;
    }
}
