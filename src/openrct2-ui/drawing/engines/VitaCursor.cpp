/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "VitaCursor.h"

    #include <algorithm>

namespace OpenRCT2::Ui::VitaCursor
{
    // clang-format off
    // These two are system cursors on other platforms. '#' is black and '.' is white.
    static constexpr const char* kArrowCursor[] = {
        "#               ", "##              ", "#.#             ", "#..#            ", "#...#           ", "#....#          ",
        "#.....#         ", "#......#        ", "#.......#       ", "#........#      ", "#.........#     ", "#..........#    ",
        "#......#####    ", "#...#..#        ", "#..# #..#       ", "#.#  #..#       ", "##    #..#      ", "#     #..#      ",
        "       ##       ",
    };
    static constexpr const char* kHandCursor[] = {
        "     ##         ", "    #..#        ", "    #..#        ", "    #..#        ", "    #..#        ", "    #..###      ",
        "    #..#..###   ", "    #..#..#..## ", "    #..#..#..#.#", " ## #..#..#..#.#", "#..##........#.#", "#...#..........#",
        " #..#..........#", "  #.#..........#", "  #............#", "   #...........#", "   #..........# ", "    #.........# ",
        "    #........#  ", "    ##########  ",
    };
    // clang-format on

    bool GetPixels(CursorID id, uint32_t* pixels)
    {
        std::fill_n(pixels, kSize * kSize, 0);
        const auto drawText = [pixels](const auto& lines) {
            int32_t y = 0;
            for (const char* line : lines)
            {
                for (int32_t x = 0; line[x] != '\0'; x++)
                    pixels[y * kSize + x] = line[x] == '#' ? 0xFF000000 : (line[x] == '.' ? 0xFFFFFFFF : 0);
                y++;
            }
        };
        if (id == CursorID::arrow)
        {
            drawText(kArrowCursor);
            return true;
        }
        if (id == CursorID::handPoint)
        {
            drawText(kHandCursor);
            return true;
        }
        const auto* cursor = id < CursorID::count ? getCursorData(id) : nullptr;
        if (cursor == nullptr)
            return false;
        for (int32_t i = 0; i < kSize * kSize; i++)
        {
            const auto bit = 0x80 >> (i % 8);
            const bool black = cursor->Data[i / 8] & bit;
            const bool opaque = cursor->Mask[i / 8] & bit;
            pixels[i] = black ? 0xFF000000 : (opaque ? 0xFFFFFFFF : 0);
        }
        return true;
    }

    ScreenCoordsXY GetHotSpot(CursorID id)
    {
        if (id == CursorID::arrow)
            return { 0, 0 };
        if (id == CursorID::handPoint)
            return { 5, 0 };
        const auto* cursor = id < CursorID::count ? getCursorData(id) : nullptr;
        return cursor == nullptr ? ScreenCoordsXY{} : ScreenCoordsXY{ cursor->HotSpot.X, cursor->HotSpot.Y };
    }
} // namespace OpenRCT2::Ui::VitaCursor

#endif
