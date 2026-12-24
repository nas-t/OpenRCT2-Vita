/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "Ui.h"

#include "SDLException.h"
#include "UiContext.h"
#include "audio/AudioContext.h"
#include "drawing/BitmapReader.h"

#include <memory>
#include <openrct2/Context.h>
#include <openrct2/Diagnostic.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/audio/AudioContext.h>
#include <openrct2/command_line/ExitCode.h>
#include <openrct2/ui/UiContext.h>

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
#endif

#ifdef __vita__
    #include <fstream>
    #include <openrct2/platform/VitaStats.h>
    #include <psp2/io/stat.h>
    #include <psp2/power.h>
    #include <string>
    #include <vector>

// Read by the C library at the start of the program. The application gets 365 MB (ATTRIBUTE2 in
// param.sfo), which have to hold this heap, the code, the stacks and the buffers of the system.
extern "C" {
extern unsigned int sceUserMainThreadStackSize;
extern unsigned int _newlib_heap_size_user;
extern unsigned int _pthread_stack_default_user;
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;
unsigned int _newlib_heap_size_user = 280 * 1024 * 1024;
unsigned int _pthread_stack_default_user = 512 * 1024;
}
#endif

using namespace OpenRCT2;
using namespace OpenRCT2::Audio;
using namespace OpenRCT2::Ui;

/**
 * Main entry point for non-Windows systems. Windows instead uses its own DLL proxy.
 */
#if defined(_MSC_VER) && !defined(__DISABLE_DLL_PROXY__)
int NormalisedMain(int argc, const char** argv)
#else
int main(int argc, const char** argv)
#endif
{
#ifdef __EMSCRIPTEN__
    MAIN_THREAD_EM_ASM({
        specialHTMLTargets["!canvas"] = Module.canvas;
        Module.canvas.addEventListener("contextmenu", function(e) { e.preventDefault(); });
    });
#endif
#ifdef __vita__
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);

    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir("ux0:data/OpenRCT2", 0777);
    if (freopen("ux0:data/OpenRCT2/log.txt", "w", stdout) != nullptr)
        setvbuf(stdout, nullptr, _IOLBF, 1024);
    if (freopen("ux0:data/OpenRCT2/log-errors.txt", "w", stderr) != nullptr)
        setvbuf(stderr, nullptr, _IOLBF, 1024);

    VitaStats::StartIfWanted();

    // The system passes no arguments, so they can be put into a file, one in each line.
    static std::vector<std::string> lines{ "openrct2" };
    static std::vector<const char*> arguments;
    if (std::ifstream file("ux0:data/OpenRCT2/args.txt"); file)
    {
        for (std::string line; std::getline(file, line);)
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty())
                lines.push_back(line);
        }
    }
    for (const auto& line : lines)
        arguments.push_back(line.c_str());
    argc = static_cast<int>(arguments.size());
    arguments.push_back(nullptr);
    argv = arguments.data();
#endif
    int32_t rc = EXIT_SUCCESS;
    auto runGame = CommandLineRun(argv, argc);
    RegisterBitmapReader();
    if (runGame == OpenRCT2::CommandLine::ExitCode::launch)
    {
        std::unique_ptr<IContext> context;
        if (gOpenRCT2Headless)
        {
            // Run OpenRCT2 with a plain context
            context = CreateContext();
        }
        else
        {
            // Run OpenRCT2 with a UI context
            auto env = CreatePlatformEnvironment();
            std::unique_ptr<IAudioContext> audioContext;
            try
            {
                audioContext = CreateAudioContext();
            }
            catch (const SDLException& e)
            {
                LOG_WARNING("Failed to create audio context. Using dummy audio context. Error message was: %s", e.what());
                audioContext = CreateDummyAudioContext();
            }
            auto uiContext = CreateUiContext(*env);
            context = CreateContext(std::move(env), std::move(audioContext), std::move(uiContext));
        }
        rc = context->RunOpenRCT2();
    }
    else if (runGame == OpenRCT2::CommandLine::ExitCode::fail)
    {
        rc = EXIT_FAILURE;
    }
    return rc;
}

#ifdef __ANDROID__
extern "C" {
int SDL_main(int argc, const char* argv[])
{
    return main(argc, argv);
}
}
#endif
