/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "VitaKeyboard.h"

    #include <algorithm>
    #include <openrct2/Diagnostic.h>
    #include <openrct2/core/String.hpp>
    #include <openrct2/core/UTF8.h>
    #include <psp2/ime_dialog.h>

namespace OpenRCT2::Ui::VitaKeyboard
{
    static constexpr size_t kMaxLength = 512;

    static bool _open;
    static SceWChar16 _initial[kMaxLength + 1];
    static SceWChar16 _result[kMaxLength + 1];

    static void ToUtf16(std::string_view text, SceWChar16* target)
    {
        const std::string copy(text);
        size_t length = 0;
        for (const char* ch = copy.c_str(); *ch != '\0';)
        {
            const auto codepoint = UTF8GetNext(ch, &ch);
            if (length + 2 > kMaxLength)
                break;
            if (codepoint >= 0x10000)
            {
                target[length++] = 0xD800 + ((codepoint - 0x10000) >> 10);
                target[length++] = 0xDC00 + ((codepoint - 0x10000) & 0x3FF);
            }
            else
                target[length++] = codepoint;
        }
        target[length] = 0;
    }

    static std::string ToUtf8(const SceWChar16* text)
    {
        std::string result;
        for (; *text != 0; text++)
        {
            char32_t codepoint = *text;
            if (codepoint >= 0xD800 && codepoint < 0xDC00 && text[1] >= 0xDC00 && text[1] < 0xE000)
                codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (*++text - 0xDC00);
            String::appendCodepoint(result, codepoint);
        }
        return result;
    }

    void Open(std::string_view text, size_t maxLength)
    {
        if (_open)
            return;
        ToUtf16(text, _initial);
        _result[0] = 0;

        SceImeDialogParam param;
        sceImeDialogParamInit(&param);
        param.type = SCE_IME_TYPE_DEFAULT;
        param.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
        param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
        param.maxTextLength = std::min(maxLength, kMaxLength);
        param.title = reinterpret_cast<const SceWChar16*>(u""); // the system requires one
        param.initialText = _initial;
        param.inputTextBuffer = _result;
        const int32_t error = sceImeDialogInit(&param);
        if (error < 0)
            LOG_ERROR("Unable to open the keyboard: 0x%08X", static_cast<unsigned>(error));
        _open = error >= 0;
    }

    void Close()
    {
        if (!_open)
            return;
        sceImeDialogAbort();
        sceImeDialogTerm();
        _open = false;
    }

    bool IsOpen()
    {
        return _open;
    }

    std::optional<std::string> Poll()
    {
        if (!_open || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
            return std::nullopt;
        SceImeDialogResult result{};
        sceImeDialogGetResult(&result);
        sceImeDialogTerm();
        _open = false;
        if (result.button != SCE_IME_DIALOG_BUTTON_ENTER)
            return std::nullopt;
        return ToUtf8(_result);
    }
} // namespace OpenRCT2::Ui::VitaKeyboard

#endif // __vita__
