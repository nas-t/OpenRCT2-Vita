/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "VitaInput.h"

    #include "../UiContext.h"
    #include "ShortcutIds.h"
    #include "ShortcutManager.h"

    #include <SDL.h>
    #include <algorithm>
    #include <cmath>
    #include <cstring>
    #include <openrct2/config/Config.h>
    #include <psp2/ctrl.h>

namespace OpenRCT2::Ui::VitaInput
{
    constexpr float kScreenWidth = 960;
    constexpr float kScreenHeight = 544;
    // Pixels per millisecond at full deflection. The one of the cursor is multiplied by the sensitivity (0.5 to 3).
    constexpr float kCursorSpeed = 0.3f;
    constexpr float kScrollSpeed = 0.9f;
    // A shoulder button zooms when it is tapped and is a modifier key when it is held.
    constexpr uint32_t kTapTime = 250;
    constexpr uint32_t kRepeatDelay = 350;
    constexpr uint32_t kRepeatInterval = 90;

    static float _x = kScreenWidth / 2;
    static float _y = kScreenHeight / 2;
    static float _scrollX;
    static float _scrollY;
    static bool _enabled = true;
    static bool _hiddenByTouch;
    static uint32_t _buttons;
    static uint32_t _lastTime;
    static uint32_t _shoulderTime[2];
    static bool _shoulderUsed[2];
    static uint32_t _wheelTime;

    struct Stick
    {
        float x;
        float y;
    };

    static Stick ReadStick(uint8_t rawX, uint8_t rawY)
    {
        const float x = (rawX - 127.5f) / 127.5f;
        const float y = (rawY - 127.5f) / 127.5f;
        const float length = std::sqrt(x * x + y * y);
        const float deadzone = std::min(Config::Get().general.gamepadDeadzone / 32767.0f, 0.95f);
        if (length <= deadzone)
            return {};
        // Square the deflection so small movements stay precise.
        const float amount = std::min((length - deadzone) / (1 - deadzone), 1.0f);
        const float factor = amount * amount / length;
        return { x * factor, y * factor };
    }

    static void PushMotion()
    {
        SDL_Event e{};
        e.type = SDL_MOUSEMOTION;
        e.motion.x = static_cast<int32_t>(_x);
        e.motion.y = static_cast<int32_t>(_y);
        SDL_PushEvent(&e);
    }

    static void PushButton(uint8_t button, bool down)
    {
        SDL_Event e{};
        e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = button;
        e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.button.x = static_cast<int32_t>(_x);
        e.button.y = static_cast<int32_t>(_y);
        SDL_PushEvent(&e);
    }

    static void PushWheel(int32_t direction)
    {
        SDL_Event e{};
        e.type = SDL_MOUSEWHEEL;
        e.wheel.y = direction;
        SDL_PushEvent(&e);
    }

    static void RunShortcut(std::string_view id)
    {
        auto* shortcut = GetShortcutManager().getShortcut(id);
        if (shortcut != nullptr && shortcut->action)
            shortcut->action();
    }

    static void UpdateShoulder(int32_t index, bool down, bool wasDown, bool otherInput, uint32_t now, std::string_view tap)
    {
        if (down && !wasDown)
        {
            _shoulderTime[index] = now;
            _shoulderUsed[index] = false;
        }
        if (down && otherInput)
            _shoulderUsed[index] = true;
        if (!down && wasDown && !_shoulderUsed[index] && now - _shoulderTime[index] <= kTapTime)
            RunShortcut(tap);
    }

    void Poll(bool enabled)
    {
        static const bool initialised = [] {
            sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
            PushMotion(); // otherwise the game assumes the top left corner
            return true;
        }();
        (void)initialised;

        const uint32_t now = SDL_GetTicks();
        const float elapsed = std::min<uint32_t>(now - _lastTime, 100);
        _lastTime = now;

        SceCtrlData pad{};
        if (sceCtrlPeekBufferPositive(0, &pad, 1) < 0)
            return;

        // Buttons that are still held when the dialog closes must not have an effect.
        static uint32_t ignored = 0;
        if (!enabled)
            ignored = ~0u;
        ignored &= pad.buttons;
        pad.buttons &= ~ignored;

        const uint32_t old = _buttons;
        _buttons = pad.buttons;
        const auto pressed = [old, &pad](uint32_t button) { return (pad.buttons & button) && !(old & button); };
        const auto released = [old, &pad](uint32_t button) { return !(pad.buttons & button) && (old & button); };

        if (!enabled)
            return;

        const auto left = ReadStick(pad.lx, pad.ly);
        if (left.x != 0 || left.y != 0)
        {
            const float way = kCursorSpeed * Config::Get().general.gamepadSensitivity * elapsed;
            _x = std::clamp(_x + left.x * way, 0.0f, kScreenWidth - 1);
            _y = std::clamp(_y + left.y * way, 0.0f, kScreenHeight - 1);
            _hiddenByTouch = false;
            PushMotion();
        }

        const auto right = ReadStick(pad.rx, pad.ry);
        _scrollX += right.x * kScrollSpeed * elapsed;
        _scrollY += right.y * kScrollSpeed * elapsed;

        if (pressed(SCE_CTRL_CROSS) || pressed(SCE_CTRL_CIRCLE))
            _hiddenByTouch = false;
        if (pressed(SCE_CTRL_CROSS) || released(SCE_CTRL_CROSS))
            PushButton(SDL_BUTTON_LEFT, pressed(SCE_CTRL_CROSS));
        if (pressed(SCE_CTRL_CIRCLE) || released(SCE_CTRL_CIRCLE))
            PushButton(SDL_BUTTON_RIGHT, pressed(SCE_CTRL_CIRCLE));

        if (pressed(SCE_CTRL_SQUARE))
            RunShortcut(ShortcutId::kInterfaceRotateConstruction);
        if (pressed(SCE_CTRL_TRIANGLE))
            RunShortcut(ShortcutId::kInterfaceCloseTop);
        if (pressed(SCE_CTRL_LEFT))
            RunShortcut(ShortcutId::kViewGeneralRotateAnticlockwise);
        if (pressed(SCE_CTRL_RIGHT))
            RunShortcut(ShortcutId::kViewGeneralRotateClockwise);
        if (pressed(SCE_CTRL_START))
            RunShortcut(ShortcutId::kInterfacePause);
        if (pressed(SCE_CTRL_SELECT))
            RunShortcut(ShortcutId::kInterfaceOpenMap);

        const uint32_t vertical = pad.buttons & (SCE_CTRL_UP | SCE_CTRL_DOWN);
        if (vertical != 0)
        {
            const bool first = pressed(SCE_CTRL_UP) || pressed(SCE_CTRL_DOWN);
            if (first || static_cast<int32_t>(now - _wheelTime) >= 0)
            {
                _wheelTime = now + (first ? kRepeatDelay : kRepeatInterval);
                PushWheel((vertical & SCE_CTRL_UP) ? 1 : -1);
            }
        }

        // Android and the PC triggers are not wired on the Vita: L and R are its shoulder buttons.
        const uint32_t shoulders = SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
        const bool otherInput = (pad.buttons & ~shoulders) != 0 || left.x != 0 || left.y != 0;
        UpdateShoulder(
            0, pad.buttons & SCE_CTRL_LTRIGGER, old & SCE_CTRL_LTRIGGER, otherInput, now, ShortcutId::kViewGeneralZoomOut);
        UpdateShoulder(
            1, pad.buttons & SCE_CTRL_RTRIGGER, old & SCE_CTRL_RTRIGGER, otherInput, now, ShortcutId::kViewGeneralZoomIn);
        SDL_SetModState(static_cast<SDL_Keymod>(GetModifiers()));
    }

    int32_t GetModifiers()
    {
        int32_t result = KMOD_NONE;
        const uint32_t now = SDL_GetTicks();
        if ((_buttons & SCE_CTRL_LTRIGGER) && (_shoulderUsed[0] || now - _shoulderTime[0] > kTapTime))
            result |= KMOD_LCTRL;
        if ((_buttons & SCE_CTRL_RTRIGGER) && (_shoulderUsed[1] || now - _shoulderTime[1] > kTapTime))
            result |= KMOD_LSHIFT;
        return result;
    }

    ScreenCoordsXY TakeScroll(float scale)
    {
        float x, y;
        _scrollX = std::modf(_scrollX / scale, &x) * scale;
        _scrollY = std::modf(_scrollY / scale, &y) * scale;
        return { static_cast<int32_t>(x), static_cast<int32_t>(y) };
    }

    bool IsRearTouch(int64_t touchId)
    {
        for (int32_t i = 0; i < SDL_GetNumTouchDevices(); i++)
        {
            if (SDL_GetTouchDevice(i) == touchId)
            {
                const char* name = SDL_GetTouchName(i);
                return name != nullptr && std::strcmp(name, "Back") == 0;
            }
        }
        return false;
    }

    void OnTouch(const ScreenCoordsXY& position)
    {
        SetCursorPosition(position);
        _hiddenByTouch = true;
    }

    ScreenCoordsXY GetCursorPosition()
    {
        return { static_cast<int32_t>(_x), static_cast<int32_t>(_y) };
    }

    void SetCursorPosition(const ScreenCoordsXY& position)
    {
        _x = std::clamp(static_cast<float>(position.x), 0.0f, kScreenWidth - 1);
        _y = std::clamp(static_cast<float>(position.y), 0.0f, kScreenHeight - 1);
    }

    void SetCursorEnabled(bool enabled)
    {
        _enabled = enabled;
    }

    bool ShouldDrawCursor()
    {
        return _enabled && !_hiddenByTouch;
    }
} // namespace OpenRCT2::Ui::VitaInput

#endif
