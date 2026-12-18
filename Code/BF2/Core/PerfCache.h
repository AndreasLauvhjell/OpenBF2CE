// [TEMP] [CHOSEN, not recovered] Switches and counters of the 004C per-frame caches. Each cache skips work
// that retail repeats every frame. Console: openbf2.perf.cache.<name> 0|1 (client). The environment variable
// BF2_PERF_CACHE forces all switches at startup: 0 = all off, 1 = all on, unset = the defaults below.
// openbf2.perf.cache.verify 1 does the old work as well, uses its result and counts differences; "skipped" then
// counts the work the cache would have saved.
// BF2_PERFCACHE_LOG names the log file (one row every 10 s).
//
// BF2.exe and RendDX9.dll are separate images. The first image that calls table() allocates the shared table
// and publishes its address in the process environment, as Core/FrameTiming.h does.
// [RETIRE-WHEN: perf-cache-measured]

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
    // 004F low-risk items.
    Preload,            // streaming preload scan every 4th frame, or at once after a camera jump or turn
    PointAtlas,         // point/spot shadow atlas bind and clear while no point or spot light is in the frame
    RoadInverse,        // inverse matrix of each road
    Lookups,            // wind manager and technique name hashes per queued mesh entry
    LabelQuads,         // minimap control point name quads replayed while nothing about the label changes
    QueueGroup,         // night maps: opaque shader queues grouped by technique and material in distance bands
    HudFlush,           // HUD quad effect parameters equal to what the effect already holds
    // 004H.
    CullCorners,        // terrain culling tests 2 box corners per plane instead of 8
    BoxCornersKept,     // static mesh material box corners while matrix and box are unchanged
    ShaderBitsKept,     // static mesh technique lookup by shader bits
    LabelMove,          // minimap control point name quads replayed at a new place
    CullStill,          // terrain culler walk while the view is bit-identical
    NoLights,           // light gather while no light is visible
    TextNodes,          // HUD text node quads replayed while text, place, style and colour stay the same
    ListReplay,         // [TEMP] count only, no switch effect: list boxes replayed (skipped) and painted (done)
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
                                                  "textnodes", "listreplay" };
    return names[item];
}

struct Table
{
    int                on[ItemCount];
    int                verify;
    unsigned long long skipped[ItemCount];      // work avoided
    unsigned long long done[ItemCount];         // work still performed
    unsigned long long mismatches[ItemCount];   // verify mode: the cached answer differed
};

inline void initialise(Table& t)
{
    std::memset(&t, 0, sizeof(t));
    // Default 1 only where the picture is the same by construction.
    t.on[NameTags] = t.on[MarkerLabels] = t.on[MapLabels] = t.on[VegShadow] = t.on[HudText] = 1;
    for (int i = Preload; i < ItemCount; ++i)
        t.on[i] = 1;
    const char* const forced = std::getenv("BF2_PERF_CACHE");
    if (forced && (forced[0] == '0' || forced[0] == '1'))
        for (int i = 0; i < ItemCount; ++i)
            t.on[i] = forced[0] - '0';
    // BF2_PERF_F: 0 or 1 forces the 004F items only. BF2_PERF_OFF: names to switch off, comma separated.
    const char* const added = std::getenv("BF2_PERF_F");
    if (added && (added[0] == '0' || added[0] == '1'))
        for (int i = Preload; i < CullCorners; ++i)
            t.on[i] = added[0] - '0';
    if (const char* const off = std::getenv("BF2_PERF_OFF"))
        for (int i = 0; i < ItemCount; ++i)
            if (std::strstr(off, itemName(i)))
                t.on[i] = 0;
    const char* const check = std::getenv("BF2_PERF_VERIFY");
    t.verify = check && check[0] == '1';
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
inline bool verify()                       { return table().verify != 0; }
inline void skipped(Item item, unsigned n = 1)  { table().skipped[item] += n; }
inline void done(Item item, unsigned n = 1)     { table().done[item] += n; }
inline void mismatch(Item item)            { ++table().mismatches[item]; }

template <int N> bool get()                { return table().on[N] != 0; }
template <int N> void set(bool value)      { table().on[N] = value ? 1 : 0; }
inline bool getVerify()                    { return verify(); }
inline void setVerify(bool value)          { table().verify = value ? 1 : 0; }

/// Assumed cost of one skipped piece of work in microseconds. These are estimates, not measurements; compare
/// frame times with the switch on and off for the real gain.
inline double assumedMicroseconds(int item)
{
    static const double cost[ItemCount] = { 0.1, 0.2, 0.3, 4.0, 1.0, 0.05, 0.1,
                                            80.0, 10.0, 0.5, 0.1, 15.0, 0.5, 0.1, 0.3, 0.2, 0.2, 60.0, 250.0, 0.3 };
    return cost[item];
}

/// Called once per main loop frame by the executable. Writes one row every 10 s: for each item the switch,
/// and work skipped / done / mismatches per frame since the last row.
inline void frameEnd(double nowSeconds)
{
    static std::FILE* const file = std::getenv("BF2_PERFCACHE_LOG")
        ? std::fopen(std::getenv("BF2_PERFCACHE_LOG"), "a") : 0;
    if (!file)
        return;
    static double windowStart = nowSeconds;
    static unsigned frames = 0;
    static Table last = table();
    ++frames;
    if (nowSeconds - windowStart < 10.0)
        return;
    const Table& t = table();
    std::fprintf(file, "[TEMP perfcache] frames %u seconds %.1f verify %d", frames, nowSeconds - windowStart,
                 t.verify);
    for (int i = 0; i < ItemCount; ++i)
    {
        const double skippedPerFrame = static_cast<double>(t.skipped[i] - last.skipped[i]) / frames;
        std::fprintf(file, " | %s on %d skipped/f %.1f done/f %.1f estMs/f %.4f mismatch %llu", itemName(i), t.on[i],
                     skippedPerFrame, static_cast<double>(t.done[i] - last.done[i]) / frames,
                     skippedPerFrame * assumedMicroseconds(i) / 1000.0, t.mismatches[i] - last.mismatches[i]);
    }
    std::fprintf(file, "\n");
    std::fflush(file);
    last = t;
    frames = 0;
    windowStart = nowSeconds;
}

} // namespace perfcache
} // namespace hfe
} // namespace dice

#endif // CORE_PERFCACHE_H
