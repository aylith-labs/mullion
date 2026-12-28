// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// The coloured icon for a file name. The names of file types come from Lintel's
// table; the pictures are IntegrationIcons/filesColour/<type>-<theme>.svg, two for
// each type because one colour cannot be seen well enough on both backgrounds.
// They are packaged by the IntegrationIcons glob in CascadiaResources.build.items.
// Their <svg> has a viewBox and no width or height: SvgImageSource draws one that has them
// at that size, in a corner of the picture.

#pragma once

#include "LintelFileTypes.g.h"

namespace Microsoft::Terminal::FileIcons
{
    inline std::wstring UriForType(const std::wstring_view typeId, const bool dark)
    {
        std::wstring uri{ L"ms-appx:///IntegrationIcons/filesColour/" };
        uri += typeId;
        uri += dark ? L"-dark.svg" : L"-light.svg";
        return uri;
    }

    inline std::wstring UriForPath(const std::wstring_view nameOrPath, const bool dark)
    {
        return UriForType(Lintel::FindFileType(nameOrPath).id, dark);
    }
}
