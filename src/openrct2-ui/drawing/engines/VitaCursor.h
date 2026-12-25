/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#ifdef __vita__

    #include "../../CursorData.h"

    #include <cstdint>
    #include <openrct2/interface/Cursors.h>
    #include <openrct2/interface/ScreenCoords.hpp>

namespace OpenRCT2::Ui::VitaCursor
{
    constexpr int32_t kSize = kCursorBitWidth;

    /** The picture of a cursor as ABGR pixels, kSize * kSize. Returns false if there is none. */
    bool GetPixels(CursorID id, uint32_t* pixels);
    ScreenCoordsXY GetHotSpot(CursorID id);
} // namespace OpenRCT2::Ui::VitaCursor

#endif
