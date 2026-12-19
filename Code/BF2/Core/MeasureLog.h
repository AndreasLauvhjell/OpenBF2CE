// [TEMP] [CHOSEN, not recovered] 004D measurement: time and counts inside the terrain pass, the static mesh draw
// and object culling. Log only; no behaviour changes. BF2_MEASURE_LOG names the log file (one row every 10 s);
// without it every call is a single test of a flag.
//
// BF2.exe and RendDX9.dll are separate images. The first image that calls table() allocates the shared table and
// publishes its address in the process environment, as Core/PerfCache.h does.
// [RETIRE-WHEN: perf-cache-measured]

#ifndef CORE_MEASURELOG_H
#define CORE_MEASURELOG_H

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Mt/MtSwitches.h"   // 005 render 4: onOverlappedDrawThread

#if !DEDICATED && defined(_WIN32)
#  define BF2_MEASURE_SHARED 1
// Declared as <windows.h> declares them (no <windows.h> here: its macros).
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#  define BF2_MEASURE_SHARED 0
#endif

namespace dice {
namespace hfe {
namespace measure {

enum Timer
{
    TerrCuller = 0, TerrWaterConst, TerrFrameConst, TerrGather, TerrShadowDraw, TerrPatches, TerrDetail,
    TerrMainTotal, TerrWater, TerrEnd,
    SmDistance, SmLod, SmSetup, SmLights, SmSun, SmCull, SmEntry,
    OdQuery, OdSort, OdVisual,
    // 004I HUD timing (client).
    HudMapTextures, HudMapCollect, HudMapIcons, HudMapLabels, HudList,
    // 004J: parts of hud.mapCollect by icon family; ic.add/project/classify are inside those.
    IcFlags, IcPlayers, IcObjects, IcStrategic, IcMarkers, IcRadar, IcOrders, IcOther, IcAdd, IcProject, IcClassify,
    // 004K: finer parts. ic.look and ic.marker are helpers inside the families (ic.marker includes some ic.look).
    IcFlagHead, IcFlagGrid, IcObjTest, IcObjSelect, IcPlSelect, IcLook, IcMarker,
    // 004M: list boxes painted for real (not replayed); calls per frame = lists painted, ms = their cost.
    HudListPaint,
    TimerCount
};

enum Count
{
    TerrVisiblePatches = 0, TerrShadowPatches,
    SmMeshes, SmLodChanged, SmLit, SmMaterials, SmMaterialsOutside,
    OdQueried, OdStill, OdMoved, OdEntered, OdLeft, OdFar, OdHalfRate,
    CamViews, CamStill, CamSlow, CamMoving, CamTurning,
    CountCount
};

struct Table
{
    int                on;
    unsigned           frame;                   // main loop frames, set by frameEnd
    unsigned long long nanos[TimerCount];
    unsigned long long calls[TimerCount];
    unsigned long long counts[CountCount];
};

inline void initialise(Table& t)
{
    std::memset(&t, 0, sizeof(t));
    const char* const path = std::getenv("BF2_MEASURE_LOG");
    t.on = path && *path;
}

inline Table& table()
{
#if BF2_MEASURE_SHARED
    static Table* shared = 0;
    if (!shared)
    {
        char value[48] = { 0 };
        const unsigned long n = GetEnvironmentVariableA("BF2_MEASURE_TABLE", value, sizeof(value));
        void* p = 0;
        unsigned long owner = 0;
        // The process id guards against a restarted game that inherited its parent's variable.
        if (n > 0 && n < sizeof(value) && std::sscanf(value, "%lu %p", &owner, &p) == 2
            && owner == GetCurrentProcessId() && p)
            shared = static_cast<Table*>(p);
        else
        {
            static Table own;
            initialise(own);
            std::snprintf(value, sizeof(value), "%lu %p", GetCurrentProcessId(), static_cast<void*>(&own));
            SetEnvironmentVariableA("BF2_MEASURE_TABLE", value);
            shared = &own;
        }
    }
    return *shared;
#else
    static Table own;
    static bool ready = (initialise(own), true);
    (void)ready;
    return own;
#endif
}

inline bool on() { return table().on != 0 && !::dice::hfe::mt::onOverlappedDrawThread() && !::dice::hfe::mt::onHudJob() && !::dice::hfe::mt::inParallelRegion(); }   // 005 render 4: not from the overlapped draw thread
inline void count(Count item, unsigned long long n = 1) { if (on()) table().counts[item] += n; }

/// Measures consecutive parts of one function: start() once, then add(part) after each part.
class Lap
{
public:
    Lap() : m_on(on()) { start(); }
    void start() { if (m_on) m_last = std::chrono::steady_clock::now(); }
    void add(Timer timer)
    {
        if (!m_on)
            return;
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        Table& t = table();
        t.nanos[timer] += static_cast<unsigned long long>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(now - m_last).count());
        ++t.calls[timer];
        m_last = now;
    }

private:
    bool m_on;
    std::chrono::steady_clock::time_point m_last;
};

/// Called once per main loop frame by the executable.
inline void frameEnd(double nowSeconds)
{
    static std::FILE* const file = on() ? std::fopen(std::getenv("BF2_MEASURE_LOG"), "a") : 0;
    if (!file)
        return;
    static const char* const timers[TimerCount] = {
        "terr.culler", "terr.waterConst", "terr.frameConst", "terr.shadowGather", "terr.shadowDraw",
        "terr.patches", "terr.detail", "terr.mainTotal", "terr.water", "terr.endPass",
        "sm.distance", "sm.lod", "sm.setup", "sm.lights", "sm.sun", "sm.boxCull", "sm.entry",
        "od.query", "od.sort", "od.visualUpdate",
        "hud.mapTextures", "hud.mapCollect", "hud.mapIcons", "hud.mapLabels", "hud.listBox",
        "ic.flags", "ic.players", "ic.objects", "ic.strategic", "ic.markers", "ic.radar", "ic.orders", "ic.other",
        "ic.add", "ic.project", "ic.classify",
        "ic.flagHead", "ic.flagGrid", "ic.objTest", "ic.objSelect", "ic.plSelect", "ic.look", "ic.marker",
        "hud.listPaint" };
    static const char* const counts[CountCount] = {
        "terr.patches", "terr.shadowPatches",
        "sm.meshes", "sm.lodChanged", "sm.lit", "sm.materials", "sm.materialsOutside",
        "od.queried", "od.still", "od.moved", "od.entered", "od.left", "od.over100m", "od.halfRate",
        "cam.views", "cam.still", "cam.slow", "cam.moving", "cam.turning" };
    static double windowStart = nowSeconds;
    static unsigned frames = 0;
    static Table last = table();
    ++frames;
    ++table().frame;
    if (nowSeconds - windowStart < 10.0)
        return;
    const Table& t = table();
    std::fprintf(file, "[TEMP measure] frames %u seconds %.1f", frames, nowSeconds - windowStart);
    for (int i = 0; i < TimerCount; ++i)
        std::fprintf(file, " | %s msPerFrame %.4f callsPerFrame %.1f", timers[i],
                     static_cast<double>(t.nanos[i] - last.nanos[i]) / 1.0e6 / frames,
                     static_cast<double>(t.calls[i] - last.calls[i]) / frames);
    for (int i = 0; i < CountCount; ++i)
        std::fprintf(file, " | %s perFrame %.2f", counts[i],
                     static_cast<double>(t.counts[i] - last.counts[i]) / frames);
    std::fprintf(file, "\n");
    std::fflush(file);
    last = t;
    frames = 0;
    windowStart = nowSeconds;
}

} // namespace measure
} // namespace hfe
} // namespace dice

#endif // CORE_MEASURELOG_H
