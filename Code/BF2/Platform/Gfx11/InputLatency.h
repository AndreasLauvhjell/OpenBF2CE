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
#include <atomic>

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

// [TEMP] BF2_DX_FRAMETIMES=<file>: every measured time of every frame goes into memory (16 bytes each, no file access while the game runs) and is written when the
// process ends, or when the buffer is full, to <file>.<module>.csv (one file per image: BF2.exe and RendDX9.dll each keep their own buffer). Columns: frame stamp
// (QueryPerformanceCounter ticks of the frame top: the same number in every file, so the files join on it), kind, milliseconds. Kinds: 0 = frame top to the next frame top
// (engine), 1 = frame top to the Present call, 2 = frame top to Present returned, 3 = frame top to present returned on the submit thread. Needs BF2_DX_INPUTLAT=1.
struct Rec { long long stamp; float ms; int kind; };
inline const char* recPath() { static const char* p = std::getenv("BF2_DX_FRAMETIMES"); return p && p[0] ? p : nullptr; }
inline void recFlush();
inline Rec* recBuffer() { static Rec* b = recPath() ? new Rec[1u << 20] : nullptr; return b; }
inline std::atomic<unsigned>& recCount() { static std::atomic<unsigned> n{ 0 }; return n; }
inline void recFlush()
{
    Rec* b = recBuffer();
    if (!b) return;
    static std::atomic<int> flushing{ 0 };
    if (flushing.exchange(1)) return;
    unsigned n = recCount().exchange(0);
    if (n > (1u << 20)) n = 1u << 20;
    char name[512];
    HMODULE module = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&recFlush), &module);
    char moduleFile[MAX_PATH] = "";
    GetModuleFileNameA(module, moduleFile, MAX_PATH);
    const char* base = moduleFile; for (const char* c = moduleFile; *c; ++c) if (*c == 0x5C || *c == 0x2F) base = c + 1;   // the file name of the image
    std::snprintf(name, sizeof name, "%s.%s.csv", recPath(), base);
    if (FILE* f = std::fopen(name, "ab")) {
        for (unsigned i = 0; i < n; ++i) std::fprintf(f, "%lld,%d,%.4f\n", b[i].stamp, b[i].kind, double(b[i].ms));
        std::fclose(f);
    }
    flushing.store(0);
}
inline void record(long long stamp, int kind, double ms)
{
    Rec* b = recBuffer();
    if (!b || !stamp) return;
    static const bool registered = [] { std::atexit([] { recFlush(); }); return true; }();
    (void)registered;
    const unsigned i = recCount().fetch_add(1);
    if (i < (1u << 20)) { b[i].stamp = stamp; b[i].kind = kind; b[i].ms = float(ms); }
    if (i + 1 == (1u << 20)) recFlush();   // the buffer is full: the next record starts again at 0
}

// engine: called at the top of every frame
inline void publish()
{
    volatile LONG64* p = slot();
    if (!p) return;
    const long long now = qpcNow();
    const long long before = InterlockedExchange64(p, now);
    if (before) record(before, 0, toMs(now - before));   // the frame that has just ended: its length
}
// renderer: the stamp of the frame being presented (0: none yet)
inline long long stamp() { volatile LONG64* p = slot(); return p ? InterlockedCompareExchange64(p, 0, 0) : 0; }

// The overlapped draw (render mode 6) runs a frame behind the game thread: the game thread posts the stamp of the frame it posts with the draw (OverlapCall),
// the draw thread sets it here before it draws, and present and enqueue read this copy first. Without an overlapped draw (0) the shared stamp is the frame's.
inline long long& drawStamp() { static thread_local long long v = 0; return v; }
inline long long frameStamp() { const long long s = drawStamp(); return s ? s : stamp(); }

struct Acc {
    double sum = 0, worst = 0; unsigned n = 0;
    void add(const char* what, double ms, long long stamp = 0, int kind = -1)
    {
        sum += ms; worst = (std::max)(worst, ms);
        if (kind >= 0) record(stamp, kind, ms);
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
