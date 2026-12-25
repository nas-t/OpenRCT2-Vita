/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include "VitaStats.h"

    #include <cstdio>
    #include <malloc.h>
    #include <psp2/io/devctl.h>
    #include <psp2/io/fcntl.h>
    #include <psp2/io/stat.h>
    #include <psp2/kernel/processmgr.h>
    #include <psp2/kernel/sysmem.h>
    #include <psp2/kernel/threadmgr.h>

namespace OpenRCT2::VitaStats
{
    std::atomic<uint32_t> microseconds[static_cast<int>(Part::count)];
    std::atomic<uint32_t> runs[static_cast<int>(Part::count)];

    std::atomic<uint32_t> loudest;

    uint32_t Now()
    {
        return sceKernelGetProcessTimeLow();
    }

    static constexpr const char* kFile = "ux0:data/OpenRCT2/stats.txt";

    static bool Exists(const char* path)
    {
        SceIoStat info;
        return sceIoGetstat(path, &info) >= 0;
    }

    // Uses only system calls: the C library may be locked by the thread that hangs.
    static int Run(SceSize, void*)
    {
        static const char* const kNames[] = { "tick", "windows", "paint", "present", "open", "read", "object", "image", "zip", "convert", "audio", "tiles", "peeps", "vehicles", "rides", "anims", "entities", "invalidate", "fillwall", "fill", "arrange", "drawwall", "draw", "windraw", "viewupd", "dirty1", "palette", "choose", "findnew", "findold", "finddiff", "layout" };
        SceUID file = sceIoOpen(kFile, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
        SceIoDevInfo card{};
        if (sceIoDevctl("ux0:", 0x3001, nullptr, 0, &card, sizeof(card)) >= 0)
        {
            char text[80];
            const int length = snprintf(
                text, sizeof(text), "card: %u MB free of %u MB\n", static_cast<unsigned>(card.free_size >> 20),
                static_cast<unsigned>(card.max_size >> 20));
            sceIoWrite(file, text, length);
        }
        for (int second = 0;; second++)
        {
            sceKernelDelayThread(1000 * 1000);
            sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); // keeps it awake for automatic tests
            if (Exists("ux0:data/OpenRCT2/dump.txt"))
            {
                sceIoRemove("ux0:data/OpenRCT2/dump.txt");
                __builtin_trap();
            }
            if (second % 5 != 4)
                continue;

            char line[2048];
            int length = snprintf(line, sizeof(line), "%4d s", second + 1);
            for (int i = 0; i < static_cast<int>(Part::count); i++)
            {
                const unsigned time = microseconds[i].exchange(0), count = runs[i].exchange(0);
                if (count == 0)
                    continue;
                length += snprintf(
                    line + length, sizeof(line) - length, "  %s %u x %u us", kNames[i], count, time / count);
            }
            line[length++] = '\n';
            if (sceIoWrite(file, line, length) < 0)
            {
                // Files are closed when the system suspends the application.
                file = sceIoOpen(kFile, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
                sceIoWrite(file, line, length);
            }

            const auto memory = mallinfo();
            SceKernelFreeMemorySizeInfo system{ sizeof(system) };
            sceKernelGetFreeMemorySize(&system);
            length = snprintf(
                line, sizeof(line), "        heap used %u KB, taken %u KB, end free %u KB, system free %u KB, loudest sample %u\n",
                static_cast<unsigned>(memory.uordblks) / 1024, static_cast<unsigned>(memory.arena) / 1024,
                static_cast<unsigned>(memory.keepcost) / 1024, static_cast<unsigned>(system.size_user) / 1024, static_cast<unsigned>(loudest.exchange(0)));
            sceIoWrite(file, line, length);
        }
    }

    void StartIfWanted()
    {
        if (!Exists("ux0:data/OpenRCT2/debug.txt"))
            return;
        const SceUID thread = sceKernelCreateThread("stats", Run, 0x40, 0x8000, 0, 0, nullptr);
        if (thread >= 0)
            sceKernelStartThread(thread, 0, nullptr);
    }
} // namespace OpenRCT2::VitaStats

#endif // __vita__
