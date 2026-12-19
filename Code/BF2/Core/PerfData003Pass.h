// [TEMP] [CHOSEN, not recovered] Client: CPU time, GPU time and draw calls per render pass, for the 003 performance data
// log. RendDX9 fills the shared table (Renderer::renderFrame calls begin, mark and end); BF2.exe reads it and writes the
// rows (Core/PerfData003.h). The table is found through the process environment, as in Core/FrameTiming.h.
// GPU times come from D3D9 timestamp queries in every fourth frame and are read frames later, without waiting. A driver
// without them leaves gpuFrames at 0. Draw calls are those of FrameTiming (the few lens quads drawn past it are missing).
// [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef CORE_PERFDATA003PASS_H
#define CORE_PERFDATA003PASS_H

#if !DEDICATED && defined(_WIN32)

#include "FrameTiming.h"

namespace dice {
namespace hfe {
namespace perfdata003 {

enum Pass
{
    PassShadow = 0, PassSetup, PassZOnly, PassTerrain, PassOvergrowth, PassWorld, PassUndergrowth, PassRoadsSky,
    PassTransparent, PassPost, PassLens, PassFirstPerson, PassNametags, PassHud, PassRest, PassCount
};

inline const char* passName(int pass)
{
    static const char* const names[PassCount] = {
        "shadow", "setup", "zonly", "terrain", "overgrowth", "world", "undergrowth", "roadsky",
        "transp", "post", "lens", "1stperson", "nametags", "hud", "rest" };
    return names[pass];
}

struct PassTable
{
    int                on;                  // set by BF2.exe from the switch
    unsigned int       frames;
    unsigned int       gpuFrames;
    long long          cpu[PassCount];      // QueryPerformanceCounter ticks
    unsigned long long draws[PassCount];
    double             gpuMs[PassCount];
};

inline PassTable* passTable()
{
    static PassTable* s_table = 0;
    if (s_table)
        return s_table;
    char value[64];
    const DWORD n = GetEnvironmentVariableA("BF2_PERFDATA003_TABLE", value, sizeof(value));
    void* published = 0;
    if (n > 0 && n < sizeof(value) && std::sscanf(value, "%p", &published) == 1 && published)
    {
        s_table = static_cast<PassTable*>(published);
        return s_table;
    }
    s_table = static_cast<PassTable*>(std::calloc(1, sizeof(PassTable)));
    if (s_table)
    {
        std::sprintf(value, "%p", static_cast<void*>(s_table));
        SetEnvironmentVariableA("BF2_PERFDATA003_TABLE", value);
    }
    return s_table;
}

} } }

#endif
#endif
