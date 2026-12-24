/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "UiContext.h"

    #include <SDL_messagebox.h>
    #include <openrct2/Diagnostic.h>
    #include <openrct2/ui/UiContext.h>

namespace OpenRCT2::Ui
{
    class VitaContext final : public IPlatformUiContext
    {
    public:
        void SetWindowIcon(SDL_Window* window) override
        {
        }

        bool IsSteamOverlayAttached() override
        {
            return false;
        }

        bool HasMenuSupport() override
        {
            return false;
        }

        int32_t ShowMenuDialog(
            const std::vector<std::string>& options, const std::string& title, const std::string& text) override
        {
            return static_cast<int32_t>(options.size());
        }

        void ShowMessageBox(SDL_Window* window, const std::string& message) override
        {
            LOG_WARNING("%s", message.c_str());
            // The system dialog holds at most 511 bytes.
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "OpenRCT2", message.substr(0, 480).c_str(), window);
        }

        std::string ShowFileDialog(SDL_Window* window, const FileDialogDesc& desc) override
        {
            return {};
        }

        std::string ShowDirectoryDialog(SDL_Window* window, const std::string& title) override
        {
            return {};
        }

        void OpenFolder(const std::string& path) override
        {
        }

        void OpenURL(const std::string& url) override
        {
        }

        bool HasFilePicker() const override
        {
            return false;
        }
    };

    std::unique_ptr<IPlatformUiContext> CreatePlatformUiContext()
    {
        return std::make_unique<VitaContext>();
    }
} // namespace OpenRCT2::Ui

#endif // __vita__
