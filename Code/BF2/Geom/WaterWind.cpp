// [CHOSEN, not recovered] OpenBF2 wind-driven water scroll. Design: WaterWind.h.
//
// Console (openbf2 object, access 1, renderer binding list):
//   openbf2.water.windScroll          0/1 (0 = vanilla): water pattern drifts with the global wind
//   openbf2.water.windScrollScale     surface drift as a fraction of the wind speed (0.03)
//   openbf2.water.windScrollMax       limit of the wind speed in m/s used here (15)
//   openbf2.water.windGustFactor      gust factor, set by the game from the shared tick (1 = steady)
//   openbf2.water.windScrollLog       1 = write water_wind.log (own log, [TEMP])

#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/PluginAbi.h"
#if BF2_PLUGIN_ABI_NATIVE
#include "WaterWind.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../Scene/Object/WindManager.h"
#include "../Math/Vec3.h"

#include <cmath>
#include <cstdio>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char kRendererConsoleTag[] = "dx9rend.renderer";

// World metres per texture repeat in the water vertex shader (RaShaderWaterBase.fx: wPos.xz / (29.13, 31.81)).
const float kTileX = 29.13f;
const float kTileZ = 31.81f;

struct State
{
    bool   enabled;
    float  scale;
    float  maxSpeed;
    bool   log;
    float  gust;         // set by the engine each frame from the shared tick (openbf2.wind.gusts), 1 = steady
    double lastClock;
    double offsetX;      // accumulated wind drift in texture repeats, kept in 0..1
    double offsetY;
    unsigned int logCount;
    State() : enabled(false), scale(0.03f), maxSpeed(15.0f), log(false), gust(1.0f),
              lastClock(-1.0), offsetX(0.0), offsetY(0.0), logCount(0) {}
};
State g_state;

bool  getEnabled()            { return g_state.enabled; }
void  setEnabled(bool v)      { g_state.enabled = v; }
float getScale()              { return g_state.scale; }
void  setScale(float v)       { g_state.scale = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float getMaxSpeed()           { return g_state.maxSpeed; }
void  setMaxSpeed(float v)    { g_state.maxSpeed = v < 0.0f ? 0.0f : (v > 100.0f ? 100.0f : v); }
float getGust()               { return g_state.gust; }
void  setGust(float v)        { g_state.gust = v < 0.0f ? 0.0f : (v > 4.0f ? 4.0f : v); }
bool  getLog()                { return g_state.log; }
void  setLog(bool v)          { g_state.log = v; }

// openbf2.water.windScroll* - OpenBF2 extensions on the openbf2 object; access 1, so the in-game console may
// change them. They ride on the renderer's binding list, so they exist while RendDX9 is loaded.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 0 = retail water scroll, 1 = the pattern also drifts with the global wind (3D water only).
BF2_CONSOLE_PROPERTY_FN_NAMED("water.windScroll", bool, true, getEnabled(), setEnabled,
                              kRendererConsoleTag)
// Surface drift as a fraction of the wind speed, 0..1. Real wind drift is about 0.03.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.windScrollScale", float, true, getScale(), setScale,
                              kRendererConsoleTag)
// Wind speed limit in m/s for this effect, 0..100.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.windScrollMax", float, true, getMaxSpeed(), setMaxSpeed,
                              kRendererConsoleTag)
// Gust factor on the wind speed, 0..4. Written by the game each frame from the shared world tick
// (openbf2.wind.gusts); do not set it by hand. 1 = steady wind.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.windGustFactor", float, true, getGust(), setGust, kRendererConsoleTag)
// 1 = write water_wind.log in the working directory (own log file for this feature).
BF2_CONSOLE_PROPERTY_FN_NAMED("water.windScrollLog", bool, true, getLog(), setLog,
                              kRendererConsoleTag)

} // anonymous namespace

void waterWindVector(float& windX, float& windZ)
{
    windX = windZ = 0.0f;
    world::WindManager* const wind = static_cast<world::WindManager*>(static_cast<void*>(
        classManager->getSingleton(renddx9abi::HostString("WindManager"))));
    if (!wind)
        return;
    const Vec3& global = wind->getGlobalWind();
    float wx = global.x * g_state.gust;
    float wz = global.z * g_state.gust;
    const float speed = std::sqrt(wx * wx + wz * wz);
    if (speed > g_state.maxSpeed && speed > 0.0f)
    {
        const float k = g_state.maxSpeed / speed;
        wx *= k;
        wz *= k;
    }
    windX = wx;
    windZ = wz;
}

void waterWindScroll(float& scrollX, float& scrollY, float cycleTime, double clock)
{
    State& s = g_state;
    if (!s.enabled)
    {
        s.lastClock = -1.0;
        return;
    }

    // Time step. A jump (level load, pause) restarts the integration without a step.
    double dt = s.lastClock < 0.0 ? 0.0 : clock - s.lastClock;
    s.lastClock = clock;
    if (dt < 0.0 || dt > 0.5)
        dt = 0.0;

    world::WindManager* const wind = static_cast<world::WindManager*>(static_cast<void*>(
        classManager->getSingleton(renddx9abi::HostString("WindManager"))));
    if (!wind)
        return;

    // Global wind only (same source as the physics wind). Direction in the xz plane; y does not move the pattern.
    const Vec3& global = wind->getGlobalWind();
    float wx = global.x;
    float wz = global.z;
    wx *= s.gust;
    wz *= s.gust;
    const float speed = std::sqrt(wx * wx + wz * wz);
    if (speed > s.maxSpeed && speed > 0.0f)
    {
        const float k = s.maxSpeed / speed;
        wx *= k;
        wz *= k;
    }

    // Drift in texture repeats per second = scale * wind / tile size.
    s.offsetX += static_cast<double>(wx) * s.scale / kTileX * dt;
    s.offsetY += static_cast<double>(wz) * s.scale / kTileZ * dt;
    s.offsetX -= std::floor(s.offsetX);     // the texture repeats every 1.0
    s.offsetY -= std::floor(s.offsetY);

    // The shader adds scroll * cycleTime. Writing offset / cycleTime makes the added part equal the
    // offset at any cycleTime. The product stays exact in float to about 1e-7 even at the smallest cycleTime
    // after a wrap, so the pattern stays continuous across the wrap. Only an exactly zero cycleTime
    // (the first frame of a level, offset 0 then) writes nothing.
    if (cycleTime > 1.0e-6f)
    {
        scrollX += static_cast<float>(s.offsetX / cycleTime);
        scrollY += static_cast<float>(s.offsetY / cycleTime);
    }

    if (s.log && (s.logCount++ % 120u) == 0u)
    {
        std::FILE* f = std::fopen("water_wind.log", "a");
        if (f)
        {
            std::fprintf(f, "[TEMP] gust=%.2f wind=(%.2f,%.2f) offset=(%.4f,%.4f) cycle=%.4f scroll=(%.4f,%.4f)\n",
                         s.gust, wx, wz, s.offsetX, s.offsetY, cycleTime, scrollX, scrollY);
            std::fclose(f);
        }
    }
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_PLUGIN_ABI_NATIVE
#endif // BF2_IMAGE_RENDDX9
