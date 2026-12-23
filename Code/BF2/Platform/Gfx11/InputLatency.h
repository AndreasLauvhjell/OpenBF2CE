#pragma once
// [TEMP] BF2_DX_INPUTLAT=1: time from the top of an engine frame (where the main loop starts to read input) to the Present call, to the return of Present
// and (DX11/DX12 deferred) to the return of the present on the submit thread. The engine publishes one time stamp per frame in a named shared slot,
// the renderer reads it; same code for d3d9, DX11 and DX12. Mean and worst per 600 frames, printed to stderr. Windows only.
// RETIRE-WHEN the DX frame work is done.
#if defined(_WIN32)
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace bf2inputlat {

inline bool enabled() { static const bool on = std::getenv("BF2_DX_INPUTLAT") != nullptr; return on; }

inline volatile LONG64* slot()
{
    static volatile LONG64* p = []() -> volatile LONG64* {
        HANDLE h = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 64, "Local\\bf2dx_input_stamp");   // created by whoever comes first, opened by the other
        if (!h) return nullptr;
        void* v = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, 64);
        return static_cast<volatile LONG64*>(v);
    }();
    return p;
}
inline long long qpcNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
inline long long tickNs() { static long long v = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return 1000000000LL / x.QuadPart; }(); return v ? v : 1; }   // nanoseconds per tick, at least 1
inline double toMs(long long ticks) { static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }(); return 1000.0 * double(ticks) / double(f.QuadPart); }

// engine: called at the top of every frame
inline void publish() { if (volatile LONG64* p = slot()) InterlockedExchange64(p, qpcNow()); }
// renderer: the stamp of the frame being presented (0: none yet)
inline long long stamp() { volatile LONG64* p = slot(); return p ? InterlockedCompareExchange64(p, 0, 0) : 0; }

// The overlapped draw (render mode 6) runs a frame behind the game thread: the game thread posts the stamp of the frame it posts with the draw (OverlapCall),
// the draw thread sets it here before it draws, and present and enqueue read this copy first. Without an overlapped draw (0) the shared stamp is the frame's.
inline long long& drawStamp() { static thread_local long long v = 0; return v; }
inline long long frameStamp() { const long long s = drawStamp(); return s ? s : stamp(); }

struct Acc {
    double sum = 0, worst = 0; unsigned n = 0;
    void add(const char* what, double ms)
    {
        sum += ms; worst = std::max(worst, ms);
        if (++n >= 600) {
            std::fprintf(stderr, "[TEMP inputlat] %s: mean %.2f ms, worst %.2f ms over %u frames\n", what, sum / n, worst, n);
            sum = worst = 0; n = 0;
        }
    }
};

}   // namespace bf2inputlat
#else   // other platforms: nothing is measured
namespace bf2inputlat {
inline bool enabled() { return false; }
inline long long stamp() { return 0; }
inline long long& drawStamp() { static long long v = 0; return v; }
}
#endif
