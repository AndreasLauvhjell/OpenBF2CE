// [CHOSEN, not recovered] OpenBF2 multithreading layer: a waiting thread that leaves its processor core to the other thread of that core.
//
// The threads of a frame wait awake for each other, because a sleeping thread needs 20 to 60 us to wake up. A thread that looks at a number in a
// loop still uses part of its core (PAUSE only makes it slower), and the second hardware thread of the core, which may be a thread that has work,
// runs slower by it. AMD processors have MONITORX and MWAITX for this: the thread stops until somebody writes to one cache line, or until a timer
// ends, without a call into the operating system. BF2_MT_COREWAIT=1 uses them (off by default); 2 also lets the core go into its first sleep
// state, which gives the other thread more and wakes up later. Without the instructions the waits stay as they were.
#ifndef CORE_MT_COREWAIT_H
#define CORE_MT_COREWAIT_H

#include <atomic>
#include <cstdio>
#include <cstdlib>

#if defined(_MSC_VER) && !defined(__clang__) && (defined(_M_IX86) || defined(_M_X64))
#  include <intrin.h>
#  define BF2_MT_HAS_MWAITX 1
#elif defined(__GNUC__) && defined(__x86_64__)
#  define BF2_MT_HAS_MWAITX 1
#else
#  define BF2_MT_HAS_MWAITX 0
#endif

namespace dice {
namespace hfe {
namespace mt {

// The pause of MtThread.h. Not included here: MtSwitches.h uses this file, and most of its readers do not want windows.h.
inline void corePause()
{
#if defined(_MSC_VER) && !defined(__clang__) && (defined(_M_IX86) || defined(_M_X64))
    _mm_pause();
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
    __builtin_ia32_pause();
#endif
}

/// 0 when waiting threads only pause; 1 or 2 as described above.
inline int coreWait()
{
    static const int mode = [] {
        const char* const e = std::getenv("BF2_MT_COREWAIT");
        const int wanted = e ? std::atoi(e) : 0;
        if (wanted <= 0)
            return 0;
        bool has = false;
#if BF2_MT_HAS_MWAITX
        const unsigned bit = 1u << 29;              // CPUID 80000001h, ECX: MONITORX and MWAITX
#  if defined(_MSC_VER) && !defined(__clang__)
        int r[4] = { 0, 0, 0, 0 };
        __cpuid(r, static_cast<int>(0x80000000u));
        if (static_cast<unsigned>(r[0]) >= 0x80000001u)
        {
            __cpuid(r, static_cast<int>(0x80000001u));
            has = (static_cast<unsigned>(r[2]) & bit) != 0;
        }
#  else
        unsigned a = 0x80000000u, b = 0, c = 0, d = 0;
        __asm__ __volatile__("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
        if (a >= 0x80000001u)
        {
            a = 0x80000001u;
            c = 0;
            __asm__ __volatile__("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
            has = (c & bit) != 0;
        }
#  endif
#endif
        std::fprintf(stderr, has ? "[mt] COREWAIT: waiting threads stop until the number they wait for is written (mode %d)\n"
                                 : "[mt] COREWAIT: this processor has no MONITORX, waiting threads pause as before (mode %d asked)\n", wanted);
        return !has ? 0 : wanted >= 2 ? 2 : 1;
    }();
    return mode;
}

/// One turn of a waiting loop: `word` had the value `seen`. With coreWait() the thread stops until the cache line of `word` is written, at most
/// about 4 us, and the answer is true: look at the clock in every turn then. Else a pause. It may return without a change.
template <class T>
inline bool restOn(const std::atomic<T>& word, T seen)
{
#if BF2_MT_HAS_MWAITX
    const int mode = coreWait();
    if (mode)
    {
        const unsigned timer = 2u;                              // the extension bit that turns the timer on
        const unsigned hint = mode == 2 ? 0x00u : 0xF0u;        // the first sleep state, or none
        const unsigned clocks = 20000u;                         // of the time stamp counter
#  if defined(_MSC_VER) && !defined(__clang__)
        _mm_monitorx(const_cast<std::atomic<T>*>(&word), 0, 0);
        if (word.load(std::memory_order_acquire) == seen)
            _mm_mwaitx(timer, hint, clocks);
#  else
        __asm__ __volatile__(".byte 0x0f, 0x01, 0xfa" : : "a"(&word), "c"(0u), "d"(0u) : "memory");
        if (word.load(std::memory_order_acquire) == seen)
            __asm__ __volatile__(".byte 0x0f, 0x01, 0xfb" : : "a"(hint), "b"(clocks), "c"(timer) : "memory");
#  endif
        return true;
    }
#endif
    (void)word;
    (void)seen;
    corePause();
    return false;
}

/// Waits of the game thread and the draw thread for each other: true when this turn waited awake for a change of `word` (it had the value `seen`),
/// false when the caller must offer the processor. Those waits called SwitchToThread in a loop, a system call per turn that can also give the
/// processor to another ready thread for a whole time slice. With BF2_MT_POOLFAST or BF2_MT_COREWAIT the first 0.1 to 0.4 ms are awake.
template <class T>
inline bool waitTurn(const std::atomic<T>& word, T seen, unsigned& turn)
{
    static const unsigned most = [] {
        const char* const fast = std::getenv("BF2_MT_POOLFAST");
        return coreWait() ? 100u : fast && std::atoi(fast) > 0 ? 8000u : 0u;
    }();
    if (turn >= most)
        return false;
    ++turn;
    restOn(word, seen);
    return true;
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_COREWAIT_H
