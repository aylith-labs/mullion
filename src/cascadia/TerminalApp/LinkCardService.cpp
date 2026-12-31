// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The part of the preview provider the link card asks for things that are not an
// integration's: the rows of fields the user chose, the sizes the user dragged
// cards to, and files. Web pages are in LinkCardWeb.cpp.

#include "pch.h"
#include "HyperlinkPreviewService.h"
#include "LinkCardData.h"
#include "../inc/FileIcons.h"
#include "../inc/LinkFieldTables.h"
#include "../inc/PictureSize.h"
#include "../inc/RunnableFiles.h"
#include "../../types/inc/utils.hpp"

#include <fstream>
#include <shlwapi.h>

using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;

namespace winrt::TerminalApp::implementation
{
    namespace Control = winrt::Microsoft::Terminal::Control;
    namespace Model = winrt::Microsoft::Terminal::Settings::Model;

#pragma region Rows and sizes

    IVector<Control::HyperlinkPreviewField> HyperlinkPreviewService::GetFieldCatalog(const hstring& service, const hstring& kind)
    {
        auto fields = winrt::single_threaded_vector<Control::HyperlinkPreviewField>();
        if (const auto known = Model::LinkFieldCatalog::Find(service, kind))
        {
            for (const auto& group : known.Groups())
            {
                for (const auto& field : group.Fields())
                {
                    Control::HyperlinkPreviewField info;
                    info.Key(field.Key());
                    info.Label(field.Label());
                    info.Group(group.Key());
                    info.GroupLabel(group.Label());
                    info.OnFirstLine(field.OnFirstLine());
                    fields.Append(info);
                }
            }
        }
        return fields;
    }

    hstring HyperlinkPreviewService::GetFieldKindLabel(const hstring& service, const hstring& kind)
    {
        const auto known = Model::LinkFieldCatalog::Find(service, kind);
        return known ? known.Label() : hstring{};
    }

    IVector<IVector<hstring>> HyperlinkPreviewService::GetFieldRows(const hstring& service, const hstring& kind)
    {
        return Model::LinkFieldCatalog::Rows(_globals, service, kind);
    }

    bool HyperlinkPreviewService::SaveFieldRows(const hstring& service, const hstring& kind, const IVector<IVector<hstring>>& rows)
    {
        // The page's settings are the ones _globals came from, so the next
        // GetFieldRows already sees this.
        return PersistFieldRows && PersistFieldRows(service, kind, rows);
    }

    static hstring CardSizeKey(const Control::HyperlinkCardKind kind, const bool line)
    {
        if (line)
        {
            return L"line";
        }
        switch (kind)
        {
        case Control::HyperlinkCardKind::Message:
            return L"message";
        case Control::HyperlinkCardKind::File:
            return L"file";
        case Control::HyperlinkCardKind::Image:
            return L"image";
        case Control::HyperlinkCardKind::Page:
            return L"page";
        case Control::HyperlinkCardKind::Link:
            return L"line";
        case Control::HyperlinkCardKind::Item:
        default:
            return L"item";
        }
    }

    IReference<Size> HyperlinkPreviewService::GetCardSize(const Control::HyperlinkCardKind kind, const bool line)
    {
        return Model::ApplicationState::SharedInstance().LinkCardSize(CardSizeKey(kind, line));
    }

    void HyperlinkPreviewService::SaveCardSize(const Control::HyperlinkCardKind kind, const bool line, const Size& size)
    {
        const auto key = CardSizeKey(kind, line);
        Model::ApplicationState::SharedInstance().SaveLinkCardSize(key, key == L"line" ? Size{ size.Width, 0 } : size);
    }

    void HyperlinkPreviewService::ResetCardSize(const Control::HyperlinkCardKind kind, const bool line)
    {
        Model::ApplicationState::SharedInstance().ResetLinkCardSize(CardSizeKey(kind, line));
    }

    IReference<bool> HyperlinkPreviewService::GetCardOpen(const Control::HyperlinkCardKind kind, const bool fullCard)
    {
        return Model::ApplicationState::SharedInstance().LinkCardOpen(CardSizeKey(kind, false), fullCard);
    }

    void HyperlinkPreviewService::SaveCardOpen(const Control::HyperlinkCardKind kind, const bool open, const bool fullCard)
    {
        Model::ApplicationState::SharedInstance().SaveLinkCardOpen(CardSizeKey(kind, false), open, fullCard);
    }

#pragma endregion

#pragma region Files

    bool HyperlinkPreviewService::PathRuns(const std::wstring_view path)
    {
        static const auto pathExt = wil::TryGetEnvironmentVariableW<std::wstring>(L"PATHEXT");
        return ::Microsoft::Terminal::RunnableFiles::Runs(path, pathExt);
    }

    void HyperlinkPreviewService::RevealPath(const std::wstring_view path)
    {
        if (path.empty() || path.find(L'"') != path.npos)
        {
            return;
        }
        const auto args = L"/select,\"" + std::wstring{ path } + L"\"";
        ShellExecuteW(nullptr, nullptr, L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }

    void HyperlinkPreviewService::OpenFile(const hstring& path)
    {
        // The page opens it: that is the one place that weighs a file against the
        // list of those that run, whether the request came from a card or a click.
        if (!path.empty() && LinkAction)
        {
            LinkAction(hstring{ ::Microsoft::Console::Utils::FilePathToUri(path) }, L"open", {}, path);
        }
    }

    void HyperlinkPreviewService::ShowFileInExplorer(const hstring& path)
    {
        if (::Microsoft::Console::Utils::IsRemoteUncPath(path))
        {
            // The page refuses to open it, and says so.
            OpenFile(path);
            return;
        }
        RevealPath(path);
    }

    void HyperlinkPreviewService::OpenSettingsPage(const hstring& page)
    {
        if (OpenSettings)
        {
            OpenSettings(page);
        }
    }

#pragma endregion

#pragma region Facts about files

    namespace LinkCard
    {
        std::wstring FileTypeName(const std::wstring_view nameOrPath)
        {
            const auto& type = Lintel::FindFileType(nameOrPath);
            auto extension = ::Microsoft::Terminal::RunnableFiles::ExtensionOf(nameOrPath);
            if (!extension.empty() && extension.front() == L'.')
            {
                extension.erase(0, 1);
            }
            std::transform(extension.begin(), extension.end(), extension.begin(), ::towupper);
            const auto word = type.id == L"image" ? L" picture" : type.id == L"video" ? L" video" :
                                                              type.id == L"audio"     ? L" audio" :
                                                              type.id == L"file"      ? L" file" :
                                                                                        nullptr;
            return !word ? std::wstring{ type.name } : extension.empty() ? std::wstring{ type.name } :
                                                                           extension + word;
        }

        std::wstring SizeText(const uint64_t bytes)
        {
            wchar_t text[64]{};
            return StrFormatByteSizeW(static_cast<LONGLONG>(bytes), text, ARRAYSIZE(text)) ? std::wstring{ text } : std::wstring{};
        }

        std::wstring TimeText(const DateTime& time)
        {
            const auto ticks = static_cast<uint64_t>(time.time_since_epoch().count());
            const FILETIME stamp{ static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32) };
            SYSTEMTIME utc{};
            SYSTEMTIME local{};
            wchar_t date[80]{};
            wchar_t hour[80]{};
            if (!FileTimeToSystemTime(&stamp, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local) ||
                !GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, ARRAYSIZE(date), nullptr) ||
                !GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, hour, ARRAYSIZE(hour)))
            {
                return {};
            }
            return std::wstring{ date } + L" " + hour;
        }

        void FillFields(const Control::HyperlinkPreview& preview, const std::wstring_view kind, const Values& values, const Control::HyperlinkPreviewFile& file)
        {
            auto fields = winrt::single_threaded_vector<Control::HyperlinkPreviewField>();
            preview.LinkService({});
            if (const auto known = ::Microsoft::Terminal::LinkFields::FindKind(kind))
            {
                preview.LinkKind(hstring{ kind });
                for (const auto& field : known->fields)
                {
                    const auto value = values.find(field.key);
                    if (value == values.end() || value->second.empty())
                    {
                        continue;
                    }
                    Control::HyperlinkPreviewField row;
                    row.Key(hstring{ field.key });
                    row.Label(hstring{ field.label });
                    row.Value(hstring{ value->second });
                    row.Group(hstring{ kind });
                    row.GroupLabel(hstring{ known->groupLabel });
                    row.OnFirstLine(field.firstLine);
                    if (file && field.key == L"changed")
                    {
                        row.When(file.ChangedAt());
                    }
                    else if (file && field.key == L"created")
                    {
                        row.When(file.CreatedAt());
                    }
                    fields.Append(row);
                }
            }
            preview.AllFields(fields);
        }

        // Both count from 1601 in steps of 100 ns.
        static DateTime ToDateTime(const FILETIME& time)
        {
            return DateTime{ TimeSpan{ static_cast<int64_t>(static_cast<uint64_t>(time.dwHighDateTime) << 32 | time.dwLowDateTime) } };
        }

        static void ShowFile(const Control::HyperlinkPreview& preview, const Control::HyperlinkPreviewFile& file)
        {
            const auto media = file.TypeId() == L"image" || file.TypeId() == L"video";
            preview.File(file);
            preview.CardKind(media ? Control::HyperlinkCardKind::Image : Control::HyperlinkCardKind::File);
            preview.Title(file.Name());
            if (const auto changed = file.ChangedAt())
            {
                preview.ChangedAt(changed);
                preview.ChangedKind(Control::HyperlinkTimeKind::Changed);
            }

            Values values{
                { L"name", std::wstring{ file.Name() } },
                { L"type", std::wstring{ file.TypeName() } },
                { L"folder", std::wstring{ file.Folder() } },
            };
            if (file.Size())
            {
                values[L"size"] = SizeText(file.Size().Value());
            }
            if (file.ChangedAt())
            {
                values[L"changed"] = TimeText(file.ChangedAt().Value());
            }
            if (file.CreatedAt())
            {
                values[L"created"] = TimeText(file.CreatedAt().Value());
            }
            if (file.PixelWidth() > 0 && file.PixelHeight() > 0)
            {
                values[L"dimensions"] = std::to_wstring(file.PixelWidth()) + L" \u00d7 " + std::to_wstring(file.PixelHeight());
            }
            FillFields(preview, file.TypeId() == L"folder" ? L"" : media ? L"media" :
                                                                           L"file",
                       values,
                       file);
        }

        void FillFile(const Control::HyperlinkPreview& preview, const std::filesystem::path& path)
        {
            const auto text = path.wstring();
            Control::HyperlinkPreviewFile file;
            auto name = path.filename().wstring();
            file.Name(hstring{ name.empty() ? text : name });
            file.Folder(hstring{ name.empty() ? std::wstring{} : path.parent_path().wstring() });
            file.Path(hstring{ text });

            WIN32_FILE_ATTRIBUTE_DATA entry{};
            const auto known = GetFileAttributesExW(text.c_str(), GetFileExInfoStandard, &entry) != 0;
            if (known)
            {
                file.ChangedAt(ToDateTime(entry.ftLastWriteTime));
                file.CreatedAt(ToDateTime(entry.ftCreationTime));
            }
            if (known && WI_IsFlagSet(entry.dwFileAttributes, FILE_ATTRIBUTE_DIRECTORY))
            {
                file.TypeId(L"folder");
                file.TypeName(L"Folder");
                ShowFile(preview, file);
                return;
            }

            const auto size = static_cast<uint64_t>(entry.nFileSizeHigh) << 32 | entry.nFileSizeLow;
            if (known)
            {
                file.Size(size);
            }
            const auto& type = Lintel::FindFileType(text);
            file.TypeId(hstring{ type.id });
            file.TypeName(hstring{ FileTypeName(text) });
            file.Runs(HyperlinkPreviewService::PathRuns(text));

            // Files that are only in the cloud stay there: reading one byte of them
            // would download them.
            if (known && size > 0 && (type.id == L"image" || type.id == L"video") &&
                WI_AreAllFlagsClear(entry.dwFileAttributes, FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS))
            {
                std::ifstream stream{ path, std::ios::binary };
                if (stream)
                {
                    const auto picture = ::Microsoft::Terminal::PictureSize::Read([&](const uint64_t offset, const std::span<uint8_t> buffer) -> size_t {
                        stream.clear();
                        stream.seekg(static_cast<std::streamoff>(offset));
                        stream.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
                        return static_cast<size_t>(std::max<std::streamsize>(stream.gcount(), 0));
                    },
                                                                                  size);
                    if (picture.width <= INT32_MAX && picture.height <= INT32_MAX)
                    {
                        file.PixelWidth(static_cast<int32_t>(picture.width));
                        file.PixelHeight(static_cast<int32_t>(picture.height));
                    }
                }
            }
            ShowFile(preview, file);
        }

        void FillRemoteFile(const Control::HyperlinkPreview& preview, const std::wstring& host, const std::wstring& path, const std::optional<uint64_t> size)
        {
            Control::HyperlinkPreviewFile file;
            const auto slash = path.find_last_of(L'/');
            file.Name(hstring{ slash == path.npos ? path : path.substr(slash + 1) });
            file.Folder(hstring{ host + L":" + (slash == path.npos ? std::wstring{} : path.substr(0, slash)) });
            file.TypeId(hstring{ Lintel::FindFileType(path).id });
            file.TypeName(hstring{ FileTypeName(path) });
            if (size)
            {
                file.Size(*size);
            }
            ShowFile(preview, file);
        }
    }

#pragma endregion
}
