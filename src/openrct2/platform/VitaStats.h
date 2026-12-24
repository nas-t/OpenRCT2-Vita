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

    #include <atomic>
    #include <cstdint>

/**
 * Measurements for development. If ux0:data/OpenRCT2/debug.txt exists at the start, they are written
 * to the log every 5 seconds, and creating dump.txt next to it ends the program with a core dump.
 */
namespace OpenRCT2::VitaStats
{
    enum class Part
    {
        tick,
        windows,
        paint,
        present,
        open,
        read,
        object,
        image,
        zip,
        convert,
        audio,
        tiles,
        peeps,
        vehicles,
        rides,
        anims,
        entities,
        invalidate,
        fillwall,
        fill,
        arrange,
        drawwall,
        draw,
        windraw,
        viewupd,
        dirty1,
        palette,
        choose,
        findnew,
        findold,
        finddiff,
        layout,
        count,
    };

    extern std::atomic<uint32_t> microseconds[static_cast<int>(Part::count)];
    extern std::atomic<uint32_t> runs[static_cast<int>(Part::count)];

    extern std::atomic<uint32_t> loudest; // sample since the last line

    uint32_t Now();
    void StartIfWanted();

    class Measure
    {
    public:
        explicit Measure(Part part)
            : _part(static_cast<int>(part))
            , _start(Now())
        {
        }
        ~Measure()
        {
            microseconds[_part] += Now() - _start;
            runs[_part]++;
        }

    private:
        int _part;
        uint32_t _start;
    };
} // namespace OpenRCT2::VitaStats

    #define VITA_MEASURE(part)                                                                                                 \
        OpenRCT2::VitaStats::Measure vitaMeasure_##part(OpenRCT2::VitaStats::Part::part)
#else
    #define VITA_MEASURE(part)
#endif
