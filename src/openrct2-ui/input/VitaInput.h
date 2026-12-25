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

    #include <openrct2/interface/ScreenCoords.hpp>

enum class CursorID : uint8_t;

/**
 * Buttons and sticks of the PS Vita. The left stick moves a mouse cursor, the
 * buttons become mouse buttons or shortcuts. See vita/README.md for the layout.
 */
namespace OpenRCT2::Ui::VitaInput
{
    /** Reads the controls and queues the SDL events that belong to them. */
    /** Without enabled, the buttons belong to a dialog of the system. */
    void Poll(bool enabled);

    /** Distance to scroll the view since the last call, from the right stick, in pixels of the game. */
    ScreenCoordsXY TakeScroll(float scale);

    /** Modifier keys that the shoulder buttons stand for, as SDL KMOD_ flags. */
    int32_t GetModifiers();

    /** True for the touch pad on the back, which is not used. */
    bool IsRearTouch(int64_t touchId);

    /** A finger on the screen moves the cursor there and hides it. */
    void OnTouch(const ScreenCoordsXY& position);

    // Cursor, in window coordinates
    ScreenCoordsXY GetCursorPosition();
    void SetCursorPosition(const ScreenCoordsXY& position);
    void SetCursorEnabled(bool enabled);
    bool ShouldDrawCursor();
} // namespace OpenRCT2::Ui::VitaInput

#endif
