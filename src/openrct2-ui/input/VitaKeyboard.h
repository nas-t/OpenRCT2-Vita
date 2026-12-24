/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

/** The on-screen keyboard of the system. It covers the game, which has to go on drawing below it. */
namespace OpenRCT2::Ui::VitaKeyboard
{
    void Open(std::string_view text, size_t maxLength);
    void Close();
    bool IsOpen();

    /** Returns the text once after the user has confirmed it. An aborted input only closes the keyboard. */
    std::optional<std::string> Poll();
} // namespace OpenRCT2::Ui::VitaKeyboard
