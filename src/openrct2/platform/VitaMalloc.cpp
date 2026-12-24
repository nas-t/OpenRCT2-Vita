/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#ifdef __vita__

    #include <atomic>
    #include <cstdint>
    #include <psp2/kernel/threadmgr.h>

/**
 * The lock of malloc and free. The one of the C library goes to sleep as soon as two threads want it at
 * the same time, which makes them more than 100 times slower: loading objects took minutes. It is only
 * held for a very short time, so waiting for it without the kernel is much better.
 *
 * The linker redirects the calls of the C library to these functions (--wrap).
 */
static std::atomic<uint32_t> _owner;
static uint32_t _depth;

static inline uint32_t ThisThread()
{
    uint32_t id;
    asm("mrc p15, 0, %0, c13, c0, 3" : "=r"(id)); // address of the thread's local storage
    return id;
}

extern "C" void __wrap___malloc_lock(struct _reent*)
{
    const auto self = ThisThread();
    if (_owner.load(std::memory_order_relaxed) == self)
    {
        _depth++;
        return;
    }
    for (uint32_t tries = 1;; tries++)
    {
        uint32_t expected = 0;
        if (_owner.load(std::memory_order_relaxed) == 0
            && _owner.compare_exchange_weak(expected, self, std::memory_order_acquire, std::memory_order_relaxed))
            break;
        asm volatile("yield");
        // The owner is probably not running at the moment
        if (tries % 4096 == 0)
            sceKernelDelayThread(50);
    }
    _depth = 1;
}

extern "C" void __wrap___malloc_unlock(struct _reent*)
{
    if (--_depth == 0)
        _owner.store(0, std::memory_order_release);
}

#endif // __vita__
