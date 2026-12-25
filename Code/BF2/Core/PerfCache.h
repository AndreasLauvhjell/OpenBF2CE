// [CHOSEN, not recovered] Switches of the per-frame caches of the client. Each cache skips work that retail repeats every
// frame. Console: openbf2.perf.cache.<name> 0|1. Default 1 (on), except constants, markerrays and terrainlayers.
// BF2_PERF_OFF: names to switch off at startup, comma separated.
//
// BF2.exe and RendDX9.dll are separate images. The first image that calls table() allocates the shared table
// and publishes its address in the process environment, as Core/Mt/MtSwitches.h does.

#ifndef CORE_PERFCACHE_H
#define CORE_PERFCACHE_H

#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !DEDICATED && defined(_WIN32)
#  define BF2_PERFCACHE_SHARED 1
// Declared as <windows.h> declares them (no <windows.h> here: its macros).
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#  define BF2_PERFCACHE_SHARED 0
#endif

namespace dice {
namespace hfe {
namespace perfcache {

enum Item
{
    Constants = 0,      // shader constant writes equal to what the device already has
    NameTags,           // seat map copy and effect parameter lookups by name
    MarkerLabels,       // one label clone per marker per frame
    MarkerRays,         // marker line-of-sight rays reused for a short time (not identical: up to 0.1 s late)
    MapLabels,          // minimap control point names localised once
    VegShadow,          // vegetation shadow box corners per plant
    HudText,            // sprintf and strcmp per HUD character
    Preload,            // streaming preload scan every 4th frame, or at once after a camera jump or turn
    PointAtlas,         // point/spot shadow atlas bind and clear while no point or spot light is in the frame
    RoadInverse,        // inverse matrix of each road
    Lookups,            // wind manager and technique name hashes per queued mesh entry
    LabelQuads,         // minimap control point name quads replayed while nothing about the label changes
    QueueGroup,         // night maps: opaque shader queues grouped by technique and material in distance bands
    HudFlush,           // HUD quad effect parameters equal to what the effect already holds
    CullCorners,        // terrain culling tests 2 box corners per plane instead of 8
    BoxCornersKept,     // static mesh material box corners while matrix and box are unchanged
    ShaderBitsKept,     // static mesh technique lookup by shader bits
    LabelMove,          // minimap control point name quads replayed at a new place
    CullStill,          // terrain culler walk while the view is bit-identical
    NoLights,           // light gather while no light is visible
    TextNodes,          // HUD text node quads replayed while text, place, style and colour stay the same
    PointShadows,       // shadows of effect lights that no shader reads (only the shaders of the expansion pack read them)
    OldLamps,           // manyLights: the extra pass of the original game for each lamp on each thing, which gives black (Geom/ManyLightsFeed.h)
    OldShadows,         // "2026 realistic": what the shadow maps of the original game draw for places where the sun map answers (Geom/EnhancedSunMap.h)
    TerrainLayers,      // colour passes of the ground layer by layer instead of patch by patch, neighbour index ranges in one draw (Geom/TerrainLayerDraw.h)
    ItemCount
};

inline const char* itemName(int item)
{
    static const char* const names[ItemCount] = { "constants", "nametags", "markerlabels", "markerrays",
                                                  "maplabels", "vegshadow", "hudtext",
                                                  "preload", "pointatlas", "roadinverse", "lookups",
                                                  "labelquads", "queuegroup", "hudflush", "cullcorners",
                                                  "boxcorners", "shaderbits",
                                                  "labelmove", "cullstill", "nolights",
                                                  "textnodes", "pointshadows", "oldlamps", "oldshadows", "terrainlayers" };
    return names[item];
}

struct Table
{
    int                on[ItemCount];
};

inline void initialise(Table& t)
{
    for (int i = 0; i < ItemCount; ++i)
        t.on[i] = (i != Constants && i != MarkerRays && i != TerrainLayers) ? 1 : 0;
    if (const char* const off = std::getenv("BF2_PERF_OFF"))
        for (int i = 0; i < ItemCount; ++i)
            if (std::strstr(off, itemName(i)))
                t.on[i] = 0;
}

inline Table& table()
{
#if BF2_PERFCACHE_SHARED
    static Table* shared = 0;
    if (!shared)
    {
        char value[48] = { 0 };
        const unsigned long n = GetEnvironmentVariableA("BF2_PERFCACHE_TABLE", value, sizeof(value));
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
            SetEnvironmentVariableA("BF2_PERFCACHE_TABLE", value);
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

inline bool on(Item item)                  { return table().on[item] != 0; }

template <int N> bool get()                { return table().on[N] != 0; }
template <int N> void set(bool value)      { table().on[N] = value ? 1 : 0; }

} // namespace perfcache
} // namespace hfe
} // namespace dice

#endif // CORE_PERFCACHE_H
