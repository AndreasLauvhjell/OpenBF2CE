// [CHOSEN, not recovered] OpenBF2 multithreading layer, thread basics (step 1 of the plan).
//
// - Every engine thread copies the floating point control word of the main thread (the x86 client runs its x87 at
//   24-bit precision, Platform/X87Compat.h; a new thread starts at 53-bit and would round differently).
// - Every engine thread gets a name (shown by debuggers and by Core/ThreadCpuLog.h).
// - Main-thread assertions: assertMainThread("what") counts calls made from another thread and logs the first ones
//   to the [mt] log. It never aborts.
// - Cache line helper: Padded<T> puts one value on its own 64-byte line (false sharing rule of the plan, section 5).
// Plan: META\notes\performance\multithreading-plan-2026-12-16.md
#ifndef CORE_MT_MTTHREAD_H
#define CORE_MT_MTTHREAD_H

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <thread>
#include <utility>

#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#  include <intrin.h>
#endif

#if defined(_WIN32)
#  include <windows.h>
#  include <float.h>
#endif

namespace dice {
namespace hfe {
namespace mt {

/// Hint for spin loops: tells an SMT sibling thread that this one only waits (x86 PAUSE). No-op elsewhere.
inline void cpuRelax()
{
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
    _mm_pause();
#elif defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
    __builtin_ia32_pause();
#endif
}

/// One value on its own cache line. Use it for per-thread counters, queue cursors and ring indices.
template <typename T>
struct alignas(64) Padded
{
    T value;        // alignas(64) also rounds sizeof(Padded<T>) up to a multiple of 64
};

/// State shared by all engine threads. Set once by captureMainThread().
struct ThreadState
{
    std::atomic<unsigned long> mainThreadId;
    std::atomic<unsigned int>  fpuControl;       // control word of the main thread, 0 if not captured
    std::atomic<unsigned int>  fpuMask;
    std::atomic<int>           violations;
    std::atomic<int>           started;
};

inline ThreadState& state()
{
    static ThreadState s;
    return s;
}

inline unsigned long currentThreadId()
{
#if defined(_WIN32)
    return static_cast<unsigned long>(GetCurrentThreadId());
#else
    return static_cast<unsigned long>(std::hash<std::thread::id>()(std::this_thread::get_id()));
#endif
}

/// The control word that matters for the maths: precision control on MSVC x86. Other targets have none to copy.
inline unsigned int currentFpuControl()
{
#if defined(_WIN32) && defined(_M_IX86)
    unsigned int word = 0;
    _controlfp_s(&word, 0, 0);
    return word;
#else
    return 0;
#endif
}

inline void applyFpuControl(unsigned int word, unsigned int mask)
{
#if defined(_WIN32) && defined(_M_IX86)
    if (mask)
    {
        unsigned int result = 0;
        _controlfp_s(&result, word, mask);
    }
#else
    (void)word; (void)mask;
#endif
}

/// Call once on the main thread, after the D3D device exists (Direct3D changes the precision when it creates the
/// device), or again after every device reset.
inline void captureMainThread()
{
    ThreadState& s = state();
    s.mainThreadId = currentThreadId();
#if defined(_WIN32) && defined(_M_IX86)
    s.fpuMask = _MCW_PC | _MCW_RC | _MCW_IC | _MCW_DN | _MCW_EM;
    s.fpuControl = currentFpuControl() & s.fpuMask.load();
#else
    s.fpuMask = 0;
    s.fpuControl = 0;
#endif
}

inline bool isMainThread()
{
    return state().mainThreadId.load() == currentThreadId();
}

inline void setThreadName(const char* name)
{
#if defined(_WIN32)
    typedef HRESULT (WINAPI *SetThreadDescriptionFn)(HANDLE, PCWSTR);
    static SetThreadDescriptionFn fn = reinterpret_cast<SetThreadDescriptionFn>(
        GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadDescription"));
    if (!fn)
        return;
    wchar_t wide[32];
    int i = 0;
    for (; name[i] && i < 31; ++i)
        wide[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i]));
    wide[i] = 0;
    fn(GetCurrentThread(), wide);
#else
    (void)name;
#endif
}

/// First lines of every new engine thread: copy the main thread's control word and set the name.
inline void enterEngineThread(const char* name)
{
    setThreadName(name);
    traceNameThread(name);                                  // [TEMP]
    ThreadState& s = state();
    applyFpuControl(s.fpuControl.load(), s.fpuMask.load());
    ++s.started;
}

/// Counts a call that must run on the main thread. [TEMP] log of the first 20 from other threads.
inline void assertMainThread(const char* what)
{
    ThreadState& s = state();
    if (s.mainThreadId.load() == 0 || isMainThread())
        return;
    const int n = ++s.violations;
    if (n <= 20)
        std::fprintf(stderr, "[TEMP mt] %s called from thread %lu, main thread is %lu\n", what, currentThreadId(),
                     s.mainThreadId.load());
}

/// Starts a thread that runs enterEngineThread(name) first. The caller joins it.
template <typename Fn>
inline std::thread startEngineThread(const char* name, Fn fn)
{
    return std::thread([name, fn]() mutable {
        enterEngineThread(name);
        fn();
    });
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_MTTHREAD_H
