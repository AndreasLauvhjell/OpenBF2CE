// [CHOSEN, not recovered] OpenBF2 water shader layer. Design: WaterShader.h.
//
// Console (openbf2 object, access 1, renderer binding list):
//   openbf2.water.shader              0/1 (0 = shipped shaders): use shaders/openbf2_waterbase.fx for the 3D water
//   openbf2.water.shaderPhases        0/1: two-phase flow-style normal scroll (needs ps_2_a, ps_2_b or ps_3_0)
//   openbf2.water.shaderPhaseScale    drift of the phases as a fraction of the wind speed (0.03)
//   openbf2.water.shaderPhasePeriod   seconds of one phase cycle (10)
//   openbf2.water.shaderWaveNormal    strength of the wave slope in the pixel normal (1)
//   openbf2.water.shaderFoam          0/1: white caps from the surface compression
//   openbf2.water.shaderFoamThreshold Jacobian below which foam starts (0.7)
//   openbf2.water.shaderFoamGain      foam sharpness (3)
//   openbf2.water.shaderWaveData      written by the game each frame from the physics wave set; do not set by hand

#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/PluginAbi.h"
#if BF2_PLUGIN_ABI_NATIVE
#include "WaterShader.h"
#include "WaterWind.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../RendDX9/Ra/RaShader.h"
#include "../RendDX9/RendDX9Base.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Scene/Object/WindManager.h"
#include "../Math/Vec3.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace dice {
namespace hfe {
namespace geom {

namespace {

const char kRendererConsoleTag[] = "dx9rend.renderer";

const float kTileX = 29.13f;     // world metres per texture repeat in the water vertex shader
const float kTileZ = 31.81f;
const int   kMaxWaves = 4;

struct State
{
    bool  shader, phases, foam;
    float phaseScale, phasePeriod, waveNormal, foamThreshold, foamGain;
    int   count;                       // waves from the last wave data line
    float a[kMaxWaves][4];
    float b[kMaxWaves][4];
    float fade[4];                     // x camera fade, y open-water share, z 1/shoreDepth
    int   gridCells;
    bool  warnedNoShader, warnedNoWaves, warnedMissing;
    std::string lastData;
    State() : shader(false), phases(false), foam(false), phaseScale(0.03f), phasePeriod(10.0f), waveNormal(1.0f),
              foamThreshold(0.7f), foamGain(3.0f), count(0), gridCells(0), warnedNoShader(false), warnedNoWaves(false),
              warnedMissing(false)
    {
        std::memset(a, 0, sizeof(a));
        std::memset(b, 0, sizeof(b));
        fade[0] = 1.0f; fade[1] = 1.0f; fade[2] = 1.0f / 6.0f; fade[3] = 0.0f;
    }
};
State g_state;
std::mutex g_waveLock;               // the game thread writes the wave data (setWaveData), the draw thread reads it (waterShaderUpdate)

float clampf(float v, float lo, float hi) { return !(v >= lo) ? lo : (v > hi ? hi : v); }

bool  getShader()          { return g_state.shader; }
void  setShader(bool v)    { g_state.shader = v; }
bool  getPhases()          { return g_state.phases; }
void  setPhases(bool v)    { g_state.phases = v; }
bool  getFoam()            { return g_state.foam; }
void  setFoam(bool v)      { g_state.foam = v; }
float getPhaseScale()      { return g_state.phaseScale; }
void  setPhaseScale(float v) { g_state.phaseScale = clampf(v, 0.0f, 1.0f); }
float getPhasePeriod()     { return g_state.phasePeriod; }
void  setPhasePeriod(float v) { g_state.phasePeriod = clampf(v, 1.0f, 120.0f); }
float getWaveNormal()      { return g_state.waveNormal; }
void  setWaveNormal(float v) { g_state.waveNormal = clampf(v, 0.0f, 4.0f); }
float getFoamThreshold()   { return g_state.foamThreshold; }
void  setFoamThreshold(float v) { g_state.foamThreshold = clampf(v, 0.0f, 1.0f); }
float getFoamGain()        { return g_state.foamGain; }
void  setFoamGain(float v) { g_state.foamGain = clampf(v, 0.0f, 20.0f); }

int   getGridCells()       { return g_state.gridCells; }
void  setGridCells(int v)  { g_state.gridCells = v <= 0 ? 0 : (v >= 96 ? 128 : 64); }

std::string getWaveData()  { std::lock_guard<std::mutex> lock(g_waveLock); return g_state.lastData; }

// [CHOSEN, not recovered] openbf2.gfx.enhanced.water, the DX11/DX12 water look. D3D9 never uses the enhanced file.
bool enhancedWater()
{
    return ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().water.load(std::memory_order_relaxed) != 0;
}

// "count (dirX dirZ k phi amp hor) x4", as written by BF2Render.cpp publishWaterWaves.
void setWaveData(std::string text)
{
    std::lock_guard<std::mutex> lock(g_waveLock);
    State& s = g_state;
    s.lastData = text;
    const char* p = text.c_str();
    char* end = 0;
    const long n = std::strtol(p, &end, 10);
    if (end == p)
        return;
    p = end;
    s.count = n < 0 ? 0 : (n > kMaxWaves ? kMaxWaves : static_cast<int>(n));
    for (int i = 0; i < kMaxWaves; ++i)
    {
        float v[6];
        for (int j = 0; j < 6; ++j)
        {
            v[j] = static_cast<float>(std::strtod(p, &end));
            if (end == p)
            {
                s.count = 0;           // a damaged line: no waves rather than half a set
                return;
            }
            p = end;
        }
        s.a[i][0] = v[0]; s.a[i][1] = v[1]; s.a[i][2] = v[2]; s.a[i][3] = v[3];
        s.b[i][0] = v[4]; s.b[i][1] = v[5]; s.b[i][2] = 0.0f; s.b[i][3] = 0.0f;
    }
    // Trailing numbers: camera fade, open-water share, 1/shoreDepth. A line without them keeps the last values.
    for (int j = 0; j < 3; ++j)
    {
        const double v = std::strtod(p, &end);
        if (end == p)
            break;
        s.fade[j] = static_cast<float>(v);
        p = end;
    }
    if (s.count > 0 && !s.shader && !s.warnedNoShader)
    {
        s.warnedNoShader = true;
        ::renddx9abi::logf("[openbf2.water.shader] waves are on (physics) but openbf2.water.shader is 0: "
                           "the visible water stays flat and disagrees with the physics");
    }
}

// openbf2.water.shader* - OpenBF2 extensions on the openbf2 object; access 1. They ride on the renderer's
// binding list, so they exist while RendDX9 is loaded.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// 0 = shipped water shaders, 1 = shaders/openbf2_waterbase.fx for the 3D water (wave displacement, optional
// phases and foam). Set before the level loads or reload the effects (shadermanager.reloadAllEffects).
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shader", bool, true, getShader(), setShader, kRendererConsoleTag)
// 1 = two-phase flow-style normal scroll (needs ps_2_a, ps_2_b or ps_3_0; ps_2_0 keeps one sample).
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderPhases", bool, true, getPhases(), setPhases, kRendererConsoleTag)
// Drift of the phases as a fraction of the global wind speed, 0..1. Default 0.03.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderPhaseScale", float, true, getPhaseScale(), setPhaseScale,
                              kRendererConsoleTag)
// Seconds of one phase cycle, 1..120. Default 10.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderPhasePeriod", float, true, getPhasePeriod(), setPhasePeriod,
                              kRendererConsoleTag)
// Strength of the wave slope in the pixel normal, 0..4. Default 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderWaveNormal", float, true, getWaveNormal(), setWaveNormal,
                              kRendererConsoleTag)
// 1 = white caps where the Gerstner surface is compressed.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderFoam", bool, true, getFoam(), setFoam, kRendererConsoleTag)
// Surface compression (Jacobian, 1 = flat water) below which foam starts, 0..1. Default 0.7.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderFoamThreshold", float, true, getFoamThreshold(), setFoamThreshold,
                              kRendererConsoleTag)
// Foam sharpness, 0..20. Default 3.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderFoamGain", float, true, getFoamGain(), setFoamGain, kRendererConsoleTag)
// Cells per side of the sea water grid: 0 = automatic (128 with openbf2.water.shader 1, else 64 retail), 64 or 128. A finer grid resolves shorter waves (4x the
// vertices). Read once when the grid is built: set it in the client settings file before the first level.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderGridCells", int, true, getGridCells(), setGridCells, kRendererConsoleTag)
// Wave constants, written by the game each frame from the physics wave set; do not set by hand.
BF2_CONSOLE_PROPERTY_FN_NAMED("water.shaderWaveData", std::string, true, getWaveData(), setWaveData,
                              kRendererConsoleTag)

bool sameName(const char* a, const char* b) { return ::_stricmp(a, b) == 0; }

} // anonymous namespace

const char* waterShaderInclude(const char* fileName)
{
    if (!fileName)
        return 0;
    if (sameName(fileName, "shaders/openbf2_orig_waterbase.fx"))
        return "shaders/RaShaderWaterBase.fx";
    if (sameName(fileName, "mods/xpack/shaders/openbf2_orig_waterbase.fx"))
        return "mods/xpack/shaders/RaShaderWaterBase.fx";
    // Order for the vanilla base: openbf2.gfx.enhanced.water 1 -> the DX12 thread's file; else openbf2.water.shader 1 ->
    // ours; else stock. The enhanced file is written for the vanilla form only, so the expansion-pack base ignores
    // openbf2.gfx.enhanced.water: it follows water.shader 1 -> openbf2_waterbase_xpack.fx, else stock.
    if (sameName(fileName, "shaders/RaShaderWaterBase.fx"))
    {
        if (enhancedWater())
            return "shaders/openbf2_waterbase_enhanced.fx";
        return g_state.shader ? "shaders/openbf2_waterbase.fx" : 0;
    }
    // The expansion-pack water files include the base by its full mods/xpack/ path and use a different base
    // (per-vertex depth input, depth transparency): they get their own file.
    if (sameName(fileName, "mods/xpack/shaders/RaShaderWaterBase.fx"))
        return g_state.shader ? "mods/xpack/shaders/openbf2_waterbase_xpack.fx" : 0;
    return 0;
}

int waterShaderGridCells()
{
    // 0 = automatic: 128 while openbf2.water.shader is on (short waves need the density), else the retail 64.
    if (g_state.gridCells == 0)
        return g_state.shader ? 128 : 64;
    return g_state.gridCells;
}

void waterShaderMissing(const char* replacement)
{
    if (g_state.warnedMissing)
        return;
    g_state.warnedMissing = true;
    ::renddx9abi::logf("[openbf2.water.shader] %s not found in the mod's shaders folder: the shipped water shader "
                       "is used (copy Code/BF2/RendDX9/Shaders/openbf2_waterbase.fx there)", replacement);
}

std::string waterShaderCacheKey()
{
    std::string key;
    if (g_state.shader) key += "water.shader\n";
    if (enhancedWater())  key += "enhanced.water\n";
    return key;
}

std::string waterShaderDefines()
{
    std::string text;
    if (!g_state.shader)
        return text;
    if (g_state.phases) text += "#define OPENBF2_WATER_PHASES 1\n";
    // With openbf2.gfx.enhanced.water 1 our foam term is skipped: the enhanced file's coastal foam replaces it.
    if (g_state.foam && !enhancedWater()) text += "#define OPENBF2_WATER_FOAM 1\n";
    return text;
}

void waterShaderUpdate(dx9rend::Ra::RaShader* const* shaders, int count, double clock)
{
    State& s = g_state;
    if (!s.shader)
        return;
    int waveCount;
    float waveA[kMaxWaves][4], waveB[kMaxWaves][4], fade[4];        // one whole line of the game thread, never half of two
    {
        std::lock_guard<std::mutex> lock(g_waveLock);
        waveCount = s.count;
        std::memcpy(waveA, s.a, sizeof(waveA));
        std::memcpy(waveB, s.b, sizeof(waveB));
        std::memcpy(fade, s.fade, sizeof(fade));
    }
    if (waveCount == 0 && !s.warnedNoWaves)
    {
        s.warnedNoWaves = true;
        ::renddx9abi::logf("[openbf2.water.shader] on, but no wave data (openbf2.water.waves is 0): the surface stays "
                           "flat; only phases/foam can show");
    }

    // Phase of the flow cycle in double precision, so a long session does not lose float digits.
    const double period = static_cast<double>(s.phasePeriod);
    const double cycles = clock / period;
    const double whole = std::floor(cycles);
    float phase[4];
    phase[0] = static_cast<float>(cycles - whole);
    phase[1] = static_cast<float>(std::fmod(whole, 256.0));
    float wx = 0.0f, wz = 0.0f;
    waterWindVector(wx, wz);
    phase[2] = static_cast<float>(static_cast<double>(wx) * s.phaseScale / kTileX * period);
    phase[3] = static_cast<float>(static_cast<double>(wz) * s.phaseScale / kTileZ * period);

    float bFaded[16];
    for (int i = 0; i < kMaxWaves; ++i)
    {
        bFaded[i * 4 + 0] = waveB[i][0] * fade[0]; bFaded[i * 4 + 1] = waveB[i][1] * fade[0];
        bFaded[i * 4 + 2] = 0.0f;                  bFaded[i * 4 + 3] = 0.0f;
    }
    const float psCtl[4] = { waveCount > 0 ? s.waveNormal : 0.0f, s.foamThreshold, s.foamGain, 0.0f };
    const float foamColor[4] = { 0.95f, 0.97f, 1.0f, 1.0f };

    for (int i = 0; i < count; ++i)
    {
        bool seen = false;
        for (int j = 0; j < i; ++j)
            seen = seen || shaders[j] == shaders[i];
        if (!shaders[i] || seen || !shaders[i]->m_effect)
            continue;
        void* const fx = shaders[i]->m_effect;
        dx9rend::effectSetFloatsByName(fx, "OpenBF2WaveA", &waveA[0][0], 16);
        dx9rend::effectSetFloatsByName(fx, "OpenBF2WaveB", bFaded, 16);   // camera fade applied (terrain water file)
        dx9rend::effectSetFloatsByName(fx, "OpenBF2WaveU", &waveB[0][0], 16);   // unfaded (per-vertex shore file)
        dx9rend::effectSetFloatsByName(fx, "OpenBF2Fade", fade, 4);
        dx9rend::effectSetFloatsByName(fx, "OpenBF2PsCtl", psCtl, 4);
        dx9rend::effectSetFloatsByName(fx, "OpenBF2Phase", phase, 4);
        dx9rend::effectSetFloatsByName(fx, "OpenBF2FoamColor", foamColor, 4);
    }
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_PLUGIN_ABI_NATIVE
#endif // BF2_IMAGE_RENDDX9
