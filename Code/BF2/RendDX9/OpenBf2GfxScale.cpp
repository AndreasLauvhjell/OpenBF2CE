// [CHOSEN, not recovered] OpenBF2 graphics multipliers. See OpenBf2GfxScale.h.
//
// Evidence for every field written here: META\notes\graphics\graphics-maximizing-ghidra-check.md (retail
// RendDX9.dll 1.50 and BF2.exe, read through Ghidra). Summary:
//   cull triple   m_fogOverride[0..2]  swapped into the ObjectManager by Renderer::cullStage; distance ~ constant
//   static LOD    m_lodScale8B0        read by the static mesh draw as 0x84C * 0x8B0 (FUN_100fe130)
//   bundled LOD   m_lodScale8B4        0x84C * 0x8B4 (FUN_10104ae0); shader LOD table +0x72C
//   skinned LOD   m_lodScale8B8        0x84C * 0x8B8 (FUN_101a7180)
//   terrain LOD   TerrainCuller::param18, lodDistance = max(64, round(zoom * param18 * 0.75)) (FUN_100e7080)
//   grass         UndergrowthSystem view distance scale (retail setter clamps 0..1)
//   overgrowth    OverGrowth quality scale (+0xF4, raw store), the near / full model reach
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../Core/ConsoleObject.h"
#include "../IO/Console/Console.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../Geom/UndergrowthSystem.h"
#include "../Geom/Overgrowth/OverGrowth.h"
#include "../Geom/XpLightManager.h"
#include "../Geom/DecalSystem/DecalManager.h"
#include "RendDX9Base.h"
#include "../Core/Mt/RenderThread.h"
#include "OpenBf2GfxScale.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {

extern IBase* mainConsole;   // the host console, BF2Render.cpp declares it the same way

namespace geom {
void terrainGfxWaterQualityChanged();                              // Geom/TerrainCullerConsole.cpp
bool roadCompiledRendererGfxGetLodDistanceModifier(float& out);    // Geom/RoadCompiledRenderer.cpp
bool roadCompiledRendererGfxSetLodDistanceModifier(float value);
extern IBase* g_RoadCompiledRenderer;
bool objectDrawerGfxGetCollectPlanesDistance(float& out);          // Geom/ObjectGeometryConsole.cpp
bool objectDrawerGfxSetCollectPlanesDistance(float value);
void particleSystemGfxReapply();                                   // Geom/ParticleSystem/ParticleSystemManager.cpp
extern IBase* g_UndergrowthSystem;
extern IBase* g_DecalManager;
extern IBase* g_Terrain;
extern LightManager* g_LightManager;
bool terrainCullerGetLodSwitchDistance(int& out);                 // Geom/TerrainCullerConsole.cpp
bool terrainCullerSetLodSwitchDistanceUnclamped(int value);       // Geom/TerrainCullerConsole.cpp
void terrainGfxTilingChanged();                                    // Geom/TerrainCullerConsole.cpp
}

namespace dx9rend {
extern IBase* g_ObjectDrawer;                                             // BF2Render.cpp
extern void* g_OverGrowth;
namespace gfx {

namespace {

const char kGfxConsoleTag[] = "openbf2.gfx";

struct Settings
{
    bool  enabled;
    int   anisotropy;      // 0 = vanilla clamps, 1..16 = one limit for all four groups
    float lodMult, lodMultStatic, lodMultVehicle, lodMultSoldier;
    float cullMult, clutterMult, pcoCullMult;
    float terrainLodMult;
    float grassMult, grassMaxMult;
    float overgrowthMult;
    float lightCullMult;
    float terrainTileNearMult, terrainTileFarMult;
    float roadLodMult;
    float occlusionPlanesMult;
    float overgrowthDistMult;
    float particleLodMult;
    float particlePoolMult;
    float particleDistMult;
    float decalPoolMult;
    float decalDistMult;
    float decalLifeMult;
    int   waterQualityMin;   // 0 = off, 1..3 = floor for the water quality
};

const Settings kDefaults = {
    false, 0,
    1.0f, 1.0f, 1.0f, 1.0f,          // lodMult, Static, Vehicle, Soldier
    1.0f, 1.0f, 1.0f,                // cullMult, clutterMult, pcoCullMult
    1.0f,                            // terrainLodMult
    1.0f, 1.0f,                      // grassMult, grassMaxMult
    1.0f,                            // overgrowthMult
    1.0f,                            // lightCullMult
    1.0f, 1.0f,                      // terrainTileNearMult, terrainTileFarMult
    1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,   // roadLod, occlusionPlanes, overgrowthDist, particleLod/Pool/Dist, decalPool/Dist/Life
    0                                // waterQualityMin
};

Settings g_set = kDefaults;
// Lines of the settings file that belong to other branches (openbf2.shadows.*, openbf2.physics.*): key after `openbf2.`
// and value. They are typed into the console by forwardOtherSettings().
std::vector<std::pair<std::string, std::string> > g_forward;
bool     g_loaded = false;
int      g_lastAnisoSeen = 0;          // the effective limit the shader defines were last built for
std::atomic<float> g_tileNear(1.0f);     // the multipliers the game thread applied last (read by the terrain draw)
std::atomic<float> g_tileFar(1.0f);
std::atomic<bool> g_pending(false);     // a console setter stored a value; applyFrame applies it
float    g_poolScale = 1.0f;           // the grass scale the undergrowth pool was sized for
void*    g_seenCuller = 0;
void*    g_seenUndergrowth = 0;
void*    g_seenOvergrowth = 0;
void*    g_seenLights = 0;
void*    g_seenDrawer = 0;
void*    g_seenRoads = 0;

const float kMultMin = 0.1f;
const float kMultMax = 32.0f;
#if defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__)
const float kGrassPoolCap = 6.0f;      // x64
#else
const float kGrassPoolCap = 3.0f;      // x86: 2 GB address space
#endif

// ---- log ------------------------------------------------------------------------------------------------
void gfxLog(const char* fmt, ...)
{
    static const char* path = 0;
    if (!path)
    {
        const char* env = std::getenv("BF2_GFX_LOG");
        path = (env && *env) ? env : "openbf2-gfx.log";
    }
    FILE* f = std::fopen(path, "ab");
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    std::vfprintf(f, fmt, args);
    va_end(args);
    std::fputc('\n', f);
    std::fclose(f);
}

float clampMult(float v, const char* name)
{
    if (!std::isfinite(v))
    {
        gfxLog("[gfx] %s is not a finite number, using 1", name);
        return 1.0f;
    }
    const float c = (std::min)((std::max)(v, kMultMin), kMultMax);
    if (c != v)
        gfxLog("[gfx] %s %g is outside %g..%g, using %g", name, v, kMultMin, kMultMax, c);
    return c;
}

// The multiplier that counts: 1 while the master switch is off.
float eff(float m) { return g_set.enabled ? m : 1.0f; }

// ---- base value tracking ----------------------------------------------------------------------------------
// VideoOptions::apply rewrites some of the fields (cull triple, +0x8B0, overgrowth, grass scale) and leaves others
// alone (+0x8B4, +0x8B8, shader LOD tables, terrain LOD while no quality change). `base` is the value the game would
// use without us. A current value that differs from what we wrote last was changed by someone else (apply, a
// renderer.* console command, a new object): that value is the new base. Multiplier 1 writes the base back.
struct Track { float base; float written; bool have; };

void applyTracked(Track& t, float& cur, float mult)
{
    if (!t.have || cur != t.written) { t.base = cur; t.have = true; }
    cur = t.base * mult;
    t.written = cur;
}

Track tLight, tPlanes, tRoad;
std::atomic<int> g_waterMinApplied(0);   // the water quality floor the terrain last read (the draw thread may read it)
const float kOvergrowthDistCap = 4.0f;   // cells grow with the distance; instances per cell grow with the area
float g_particleDistApplied = 1.0f, g_particleLodApplied = 1.0f;   // what the particle manager last got
#if defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__)
const float kParticlePoolCap = 8.0f;
#else
const float kParticlePoolCap = 4.0f;   // x86: 4000+ records of 148-200 bytes plus their vertex buffers
#endif
Track tDecalLife, tDecalFade;
const unsigned int kDecalPoolRetail = 2048;
#if defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__)
const float kDecalPoolCap = 8.0f;      // x64: 16384 records, 1.4 MB
#else
const float kDecalPoolCap = 4.0f;      // x86: 8192 records, 0.7 MB
#endif
Track tCull, tPco, tMin, tLodStatic, tLodBundled, tLodSkinned, tOver, tGrass, tTerrain;
Track tTabStatic[4], tTabBundled[4];

// ---- file reader ------------------------------------------------------------------------------------------
std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool parseBool(const std::string& v, bool& out)
{
    if (v == "1" || v == "true" || v == "on")  { out = true;  return true; }
    if (v == "0" || v == "false" || v == "off") { out = false; return true; }
    return false;
}

bool assignByName(Settings& s, const std::string& name, const std::string& value)
{
    char* end = 0;
    const double d = std::strtod(value.c_str(), &end);
    const bool number = end != value.c_str();
    if (number && !std::isfinite(d)) return false;     // nan, inf: refused, the line is logged as a bad value
    const float f = static_cast<float>(d);
    if (name == "enabled")       { bool b; if (!parseBool(value, b)) return false; s.enabled = b; return true; }
    if (!number) return false;
    if (name == "anisotropy")    { s.anisotropy = static_cast<int>((std::min)((std::max)(d, 0.0), 16.0)); return true; }
    if (name == "lodMult")        { s.lodMult = clampMult(f, "lodMult"); return true; }
    if (name == "lodMultStatic")  { s.lodMultStatic = clampMult(f, "lodMultStatic"); return true; }
    if (name == "lodMultVehicle") { s.lodMultVehicle = clampMult(f, "lodMultVehicle"); return true; }
    if (name == "lodMultSoldier") { s.lodMultSoldier = clampMult(f, "lodMultSoldier"); return true; }
    if (name == "cullMult")       { s.cullMult = clampMult(f, "cullMult"); return true; }
    if (name == "clutterMult")    { s.clutterMult = clampMult(f, "clutterMult"); return true; }
    if (name == "pcoCullMult")    { s.pcoCullMult = clampMult(f, "pcoCullMult"); return true; }
    if (name == "terrainLodMult") { s.terrainLodMult = clampMult(f, "terrainLodMult"); return true; }
    if (name == "grassMult")      { s.grassMult = clampMult(f, "grassMult"); return true; }
    if (name == "grassMaxMult")   { s.grassMaxMult = clampMult(f, "grassMaxMult"); return true; }
    if (name == "overgrowthMult") { s.overgrowthMult = clampMult(f, "overgrowthMult"); return true; }
    if (name == "terrainTileNearMult") { s.terrainTileNearMult = clampMult(f, "terrainTileNearMult"); return true; }
    if (name == "terrainTileFarMult")  { s.terrainTileFarMult = clampMult(f, "terrainTileFarMult"); return true; }
    if (name == "decalLifeMult") { s.decalLifeMult = clampMult(f, "decalLifeMult"); return true; }
    if (name == "decalDistMult") { s.decalDistMult = clampMult(f, "decalDistMult"); return true; }
    if (name == "decalPoolMult") { s.decalPoolMult = clampMult(f, "decalPoolMult"); return true; }
    if (name == "particleDistMult") { s.particleDistMult = clampMult(f, "particleDistMult"); return true; }
    if (name == "particlePoolMult") { s.particlePoolMult = clampMult(f, "particlePoolMult"); return true; }
    if (name == "particleLodMult") { s.particleLodMult = clampMult(f, "particleLodMult"); return true; }
    if (name == "overgrowthDistMult") { s.overgrowthDistMult = clampMult(f, "overgrowthDistMult"); return true; }
    if (name == "occlusionPlanesMult") { s.occlusionPlanesMult = clampMult(f, "occlusionPlanesMult"); return true; }
    if (name == "roadLodMult") { s.roadLodMult = clampMult(f, "roadLodMult"); return true; }
    if (name == "waterQualityMin") { s.waterQualityMin = static_cast<int>((std::min)((std::max)(d, 0.0), 3.0)); return true; }
    if (name == "lightCullMult")  { s.lightCullMult = clampMult(f, "lightCullMult"); return true; }
    return false;
}

void logSettings(const char* why)
{
    gfxLog("[gfx] %s: enabled=%d anisotropy=%d lodMult=%g static=%g vehicle=%g soldier=%g cullMult=%g clutterMult=%g "
           "pcoCullMult=%g terrainLodMult=%g grassMult=%g grassMaxMult=%g overgrowthMult=%g lightCullMult=%g tileNear=%g tileFar=%g",
           why, g_set.enabled ? 1 : 0, g_set.anisotropy, g_set.lodMult, g_set.lodMultStatic, g_set.lodMultVehicle,
           g_set.lodMultSoldier, g_set.cullMult, g_set.clutterMult, g_set.pcoCullMult, g_set.terrainLodMult,
           g_set.grassMult, g_set.grassMaxMult, g_set.overgrowthMult, g_set.lightCullMult, g_set.terrainTileNearMult, g_set.terrainTileFarMult);
    gfxLog("[gfx] %s: decalLifeMult=%g", why, g_set.decalLifeMult);
    gfxLog("[gfx] %s: decalDistMult=%g", why, g_set.decalDistMult);
    gfxLog("[gfx] %s: decalPoolMult=%g", why, g_set.decalPoolMult);
    gfxLog("[gfx] %s: particleDistMult=%g", why, g_set.particleDistMult);
    gfxLog("[gfx] %s: particlePoolMult=%g", why, g_set.particlePoolMult);
    gfxLog("[gfx] %s: particleLodMult=%g", why, g_set.particleLodMult);
    gfxLog("[gfx] %s: overgrowthDistMult=%g", why, g_set.overgrowthDistMult);
    gfxLog("[gfx] %s: occlusionPlanesMult=%g", why, g_set.occlusionPlanesMult);
    gfxLog("[gfx] %s: roadLodMult=%g", why, g_set.roadLodMult);
    gfxLog("[gfx] %s: waterQualityMin=%d", why, g_set.waterQualityMin);
}

// Lines: `openbf2.gfx.<name> <value>` (or `<name> <value>`). `rem`, `//` and `#` start a comment line.
void readFile()
{
    std::string mod;
    readStringSettingDefault("GSModDirectory", "mods/bf2", mod);
    const std::string path = mod + "/settings/openbf2-graphics.con";
    FILE* f = std::fopen(path.c_str(), "rb");
    g_loaded = true;
    if (!f)
    {
        gfxLog("[gfx] no settings file %s: values stay as they are (console only)", path.c_str());
        return;
    }
    Settings s = g_set;
    std::string text;
    char buf[512];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    std::fclose(f);
    int line = 0, used = 0;
    std::vector<std::pair<std::string, std::string> > fwd;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        const std::string raw = trim(text.substr(pos, e - pos));
        pos = e + 1;
        ++line;
        if (raw.empty() || raw[0] == '#' || raw.compare(0, 2, "//") == 0 || raw.compare(0, 3, "rem") == 0)
            continue;
        size_t sp = raw.find_first_of(" \t");
        if (sp == std::string::npos) { gfxLog("[gfx] %s:%d: no value", path.c_str(), line); continue; }
        std::string key = raw.substr(0, sp);
        const std::string value = trim(raw.substr(sp));
        if (key.compare(0, 12, "openbf2.gfx.") == 0) key = key.substr(12);
        else if (key.compare(0, 8, "openbf2.") == 0)
        {
            // Settings of other features (openbf2.shadows.*, openbf2.physics.*) may stand in this file as a
            // reminder. They belong to their own branches and are not read here: one log line, no warning.
            // The setting of a known other feature goes to that feature's own console command (forwardOtherSettings).
            if (key.compare(0, 16, "openbf2.shadows.") == 0 || key.compare(0, 16, "openbf2.physics.") == 0)
            {
                fwd.push_back(std::make_pair(key.substr(8), value));
                continue;
            }
            gfxLog("[gfx] %s:%d: %s belongs to another feature, ignored here", path.c_str(), line, key.c_str());
            continue;
        }
        if (assignByName(s, key, value)) ++used;
        else gfxLog("[gfx] %s:%d: unknown setting or bad value '%s %s'", path.c_str(), line, key.c_str(), value.c_str());
    }
    g_set = s;
    g_forward = fwd;                   // the file wins over values typed before, like the gfx settings
    gfxLog("[gfx] read %s: %d settings, %d lines for other features", path.c_str(), used, static_cast<int>(fwd.size()));
    logSettings("after file");
}

// ---- apply ------------------------------------------------------------------------------------------------
int effectiveAnisotropy() { return (g_set.enabled && g_set.anisotropy > 0) ? g_set.anisotropy : 0; }

// Settings of other branches in the same file. Each is typed into the main console as `openbf2.<key> <value>`, so the
// owner's own setter runs (openbf2.shadows.* in the light manager, openbf2.physics.* in the game image). One try per line:
// the console answer goes to the gfx log, so a command that does not exist in this build shows up there. Only while the
// master switch is on, and only once the renderer exists (the shadow commands need the light manager).
void forwardOtherSettings()
{
    if (!g_set.enabled || g_forward.empty() || !mainConsole)
        return;
    io::Console* const console = reinterpret_cast<io::Console*>(mainConsole);
    const std::vector<std::pair<std::string, std::string> > lines = g_forward;
    g_forward.clear();                 // before the calls: a command that triggers an apply must not run the lines twice
    for (size_t i = 0; i < lines.size(); ++i)
    {
        std::string answer;
        console->executeLine("openbf2." + lines[i].first + " " + lines[i].second, answer, false, false, false, false, false);
        gfxLog("[gfx] forwarded openbf2.%s %s -> %s", lines[i].first.c_str(), lines[i].second.c_str(), answer.c_str());
    }
}

void applyAll()
{
    forwardOtherSettings();
    if (!rendererPublishedForGfx())
        return;

    // Object cull (Renderer::cullStage swaps this triple into the ObjectManager): distance ~ constant.
    applyTracked(tCull, rendererGfxCullConst(), eff(g_set.cullMult));
    applyTracked(tPco, rendererGfxCullConstPCO(), eff(g_set.cullMult) * eff(g_set.pcoCullMult));
    applyTracked(tMin, rendererGfxMinCullDistance(), eff(g_set.clutterMult));

    // Mesh LOD switch distance, per class. The shader LOD tables move with the class.
    const float mStatic = eff(g_set.lodMult) * eff(g_set.lodMultStatic);
    const float mVehicle = eff(g_set.lodMult) * eff(g_set.lodMultVehicle);
    const float mSoldier = eff(g_set.lodMult) * eff(g_set.lodMultSoldier);
    applyTracked(tLodStatic, rendererGfxLodScaleStatic(), mStatic);
    applyTracked(tLodBundled, rendererGfxLodScaleBundled(), mVehicle);
    applyTracked(tLodSkinned, rendererGfxLodScaleSkinned(), mSoldier);
    float* const tabStatic = rendererGfxShaderLodTable(0);
    float* const tabBundled = rendererGfxShaderLodTable(2);
    for (int i = 0; i < 4; ++i)
    {
        applyTracked(tTabStatic[i], tabStatic[i], mStatic);
        applyTracked(tTabBundled[i], tabBundled[i], mVehicle);
    }

    // Terrain LOD distance (param18 only; the 64 floor and the retail 64..1000 setter range do not apply here).
    int cur = 0;
    if (::dice::hfe::geom::terrainCullerGetLodSwitchDistance(cur))
    {
        float v = static_cast<float>(cur);
        applyTracked(tTerrain, v, eff(g_set.terrainLodMult));
        const int out = (std::min)(static_cast<int>(v + 0.5f), 100000);
        if (out != cur)
            ::dice::hfe::geom::terrainCullerSetLodSwitchDistanceUnclamped(out);
        // [CHOSEN] keep the tracked value in step with the rounded store, so the next pass does not see a change.
        tTerrain.written = static_cast<float>(out);
    }

    // Grass: scale of the draw radius. Limited to the scale the patch pool was sized for.
    ::dice::hfe::geom::UndergrowthSystem* const grass =
        static_cast< ::dice::hfe::geom::UndergrowthSystem*>(::dice::hfe::geom::g_UndergrowthSystem);
    if (grass)
    {
        float v = grass->getViewDistanceScale();
        const float cap = g_poolScale;
        Track& t = tGrass;
        if (!t.have || v != t.written) { t.base = v; t.have = true; }
        float want = t.base * eff(g_set.grassMult);
        if (want > cap)
        {
            gfxLog("[gfx] grass scale %g is above the pool's %g; using %g (set grassMaxMult and reload the level)",
                   want, cap, cap);
            want = cap;
        }
        grass->setViewDistanceScaleUnclamped(want);
        t.written = want;
    }

    // Overgrowth: near / full model reach (the outer limit is the map's Overgrowth.viewDistance).
    ::dice::hfe::geom::OverGrowth* const over = static_cast< ::dice::hfe::geom::OverGrowth*>(g_OverGrowth);
    if (over)
    {
        float v = over->getQualityScale();
        applyTracked(tOver, v, eff(g_set.overgrowthMult));
        over->setQualityScale(v);
    }

    // Terrain texture tile counts: the terrain draw reads these two (terrainTileNear / terrainTileFar). A change
    // makes the terrain upload its tiling constants again.
    {
        const float nearMult = eff(g_set.terrainTileNearMult), farMult = eff(g_set.terrainTileFarMult);
        if (nearMult != g_tileNear.load() || farMult != g_tileFar.load())
        {
            g_tileNear.store(nearMult);
            g_tileFar.store(farMult);
            ::dice::hfe::geom::terrainGfxTilingChanged();
        }
    }

    // Decals (bullet holes, scorch marks): life time and fade distance, through the manager's own setters (they
    // recompute the dependent fade values). The pool is sized at construction (decalPoolCount) and does not change here.
    ::dice::hfe::geom::DecalManager* const decals = static_cast< ::dice::hfe::geom::DecalManager*>(
        static_cast< ::dice::hfe::geom::IDecalManager*>(::dice::hfe::geom::g_DecalManager));
    if (decals)
    {
        float life = decals->getTimeToLive();
        applyTracked(tDecalLife, life, eff(g_set.decalLifeMult));
        if (life != decals->getTimeToLive()) decals->setTimeToLive(life);
        float fade = decals->getFadeDistance();
        applyTracked(tDecalFade, fade, eff(g_set.decalDistMult));
        if (fade != decals->getFadeDistance()) decals->setFadeDistance(fade);
    }

    // Particles: the multipliers go into the profile the manager applies (particleProfileAdjust). A live change applies the
    // last profile again; pool counts stay (they are built once).
    if (eff(g_set.particleDistMult) != g_particleDistApplied || eff(g_set.particleLodMult) != g_particleLodApplied)
        ::dice::hfe::geom::particleSystemGfxReapply();      // calls particleProfileAdjust, which records the values

    // Water quality floor: the terrain reads it through waterQuality() when it (re)reads video option 0. A live change makes it
    // read again; the water shaders are set up again like after a menu change.
    {
        const int want = g_set.enabled ? g_set.waterQualityMin : 0;
        if (want != g_waterMinApplied.load())
        {
            g_waterMinApplied.store(want);
            ::dice::hfe::geom::terrainGfxWaterQualityChanged();
        }
    }

    // Roads: draw distance = terrain LOD switch distance x this factor (vanilla 1.3). terrainLodMult already moves the road with
    // the terrain; this one moves the road on its own.
    {
        float v = 0.0f;
        if (::dice::hfe::geom::roadCompiledRendererGfxGetLodDistanceModifier(v))
        {
            applyTracked(tRoad, v, eff(g_set.roadLodMult));
            ::dice::hfe::geom::roadCompiledRendererGfxSetLodDistanceModifier(v);
        }
    }

    // Occlusion: how far from the camera objects still count as occluders (vanilla 60 m).
    {
        float v = 0.0f;
        if (::dice::hfe::geom::objectDrawerGfxGetCollectPlanesDistance(v))
        {
            applyTracked(tPlanes, v, eff(g_set.occlusionPlanesMult));
            ::dice::hfe::geom::objectDrawerGfxSetCollectPlanesDistance(v);
        }
    }

    // Dynamic light distance (muzzle flash, explosion, vehicle lights): the far distance the light manager clips the
    // view frustum to. 0 means no dynamic lights at all (lighting quality 0) and stays 0.
    ::dice::hfe::geom::LightManager* const lights = ::dice::hfe::geom::g_LightManager;
    if (lights)
    {
        float v = lights->getLightCullDistance();
        applyTracked(tLight, v, eff(g_set.lightCullMult));
        lights->setLightCullDistance(v);
    }
}

} // anonymous namespace

void ensureLoaded()
{
    if (!g_loaded) readFile();
}

namespace {
// The draw (render thread) and the packet extract (second thread) read the settings, the terrain, the decals and the road values.
// Everything that changes them waits until both threads are idle. No-op in the render modes that post nothing and when the threads
// are not started; skipped on the render thread itself. Game thread only.
void quiesceDraw()
{
    ::dice::hfe::mt::RenderThread::instance().waitIdleFromOtherThread();
    ::dice::hfe::mt::RenderThread::extract().waitIdleFromOtherThread();
}
} // anonymous namespace

void onLevelLoad()
{
    quiesceDraw();     // readFile replaces the settings the draw reads
    readFile();
    // The pool is sized when UndergrowthSystem::load runs (it reads the file itself). If this level load event came
    // after that and the file wants a bigger pool than was built, say so: the value is cut at apply.
    const float want = (std::max)(eff(g_set.grassMult), eff(g_set.grassMaxMult));
    if (want > g_poolScale && g_poolScale < kGrassPoolCap)
        gfxLog("[gfx] level load: the file wants grass scale %g but the pool was built for %g (pool too small, value cut)",
               want, g_poolScale);
}

void onVideoOptionsApplied()
{
    quiesceDraw();
    ensureLoaded();
    applyAll();
}



// True when applyFrame has work: a console setter raised the flag, or the game made one of the watched objects since the last apply
// (terrain, grass, overgrowth, lights, object drawer, roads get their multipliers here). Reads only; game thread.
bool framePending()
{
    if (g_pending.load())
        return true;
    return ::dice::hfe::geom::g_Terrain != g_seenCuller || ::dice::hfe::geom::g_UndergrowthSystem != g_seenUndergrowth
        || g_OverGrowth != g_seenOvergrowth || ::dice::hfe::geom::g_LightManager != g_seenLights
        || g_ObjectDrawer != g_seenDrawer || ::dice::hfe::geom::g_RoadCompiledRenderer != g_seenRoads;
}

// Called at the top of renderFrame when framePending() is true, before the frame touches anything: waits for the draw and the
// extract, then applies. The flag is cleared before the apply, so a write that arrives during it raises it again and is not lost.
void applyFrame()
{
    if (!rendererPublishedForGfx())
        return;                 // the flag stays up; the next frame tries again
    quiesceDraw();
    g_pending.exchange(false);
    g_seenCuller = ::dice::hfe::geom::g_Terrain; g_seenUndergrowth = ::dice::hfe::geom::g_UndergrowthSystem;
    g_seenOvergrowth = g_OverGrowth; g_seenLights = ::dice::hfe::geom::g_LightManager;
    g_seenDrawer = g_ObjectDrawer; g_seenRoads = ::dice::hfe::geom::g_RoadCompiledRenderer;
    applyAll();
}

namespace {
float tileCount(float count, float mult)
{
    if (mult == 1.0f)
        return count;                       // exact vanilla, also for a value that is not a whole number
    const float scaled = std::floor(count * mult + 0.5f);
    return scaled >= 1.0f ? scaled : 1.0f;     // also for 0, negative and NaN
}
} // anonymous namespace
float terrainTileNear(float count) { return tileCount(count, g_tileNear.load()); }
float terrainTileFar(float count)  { return tileCount(count, g_tileFar.load()); }

bool consumeShaderDefinesDirty()
{
    const int now = effectiveAnisotropy();
    if (now == g_lastAnisoSeen) return false;
    g_lastAnisoSeen = now;
    gfxLog("[gfx] anisotropy limit is now %d: shader defines and effects are rebuilt", now);
    return true;
}

int anisotropyLimit(AnisoGroup, int deviceMax, int retailClamp)
{
    const int over = effectiveAnisotropy();
    const int limit = over > 0 ? over : retailClamp;
    return deviceMax < limit ? deviceMax : limit;
}

void particleProfileAdjust(float& distanceFactor, float (&lodScales)[3], int& pool04, int& pool08, int& pool0C, int& pool30)
{
    ensureLoaded();
    const float dist = eff(g_set.particleDistMult), lod = eff(g_set.particleLodMult), pool = eff(g_set.particlePoolMult);
    g_particleDistApplied = dist;
    g_particleLodApplied = lod;
    distanceFactor *= dist;
    if (lod != 1.0f)
        for (int i = 0; i < 3; ++i)
            lodScales[i] = (std::min)(1.0f, lodScales[i] * lod);   // a tier cannot reach past the view distance
    if (pool != 1.0f)
    {
        float scale = (std::min)(pool, kParticlePoolCap);
        if (scale != pool)
            gfxLog("[gfx] particle pool scale %g capped to %g for this build", pool, kParticlePoolCap);
        int* const counts[4] = { &pool04, &pool08, &pool0C, &pool30 };
        for (int i = 0; i < 4; ++i)
            *counts[i] = static_cast<int>(static_cast<float>(*counts[i]) * scale + 0.5f);
        gfxLog("[gfx] particle pools (used if the pools are not built yet): %d / %d / %d / %d (scale %g)", pool04, pool08,
               pool0C, pool30, scale);
    }
}

void overgrowthLoadAdjust(float& viewDistance, float& closeDistPercentage, float extent)
{
    ensureLoaded();
    float m = eff(g_set.overgrowthDistMult);
    static float s_lastOut = 0.0f;       // a reload of the same overgrowth must not scale the value twice
    if (m == 1.0f || viewDistance == s_lastOut)
        return;
    if (m > kOvergrowthDistCap)
    {
        gfxLog("[gfx] overgrowthDistMult %g capped to %g", m, kOvergrowthDistCap);
        m = kOvergrowthDistCap;
    }
    float want = viewDistance * m;
    // The cell size is viewDistance / 4 and must stay below the map extent (the cell count is floor(extent / cell size)).
    if (extent > 0.0f && want > extent * 2.0f)
        want = extent * 2.0f;
    if (want <= viewDistance)
        return;
    const float used = want / viewDistance;
    gfxLog("[gfx] overgrowth outer distance %g -> %g m (x%g, cell size about %g m, same 10 x 10 cell grid); near reach unchanged",
           viewDistance, want, used, want / 4.0f);
    // The near / full-model reach is zoom * quality * closeDistPercentage * viewDistance: keep it as it was.
    closeDistPercentage /= used;
    viewDistance = want;
    s_lastOut = want;
}

int waterQuality(int menuQuality)
{
    // No file read here: the draw thread can call this. Before the first VideoOptions::apply the floor is 0, and the apply
    // that follows sees the change and makes the terrain read again.
    // The floor is the value applyAll stored while the draw was idle; the draw never sees a half-applied change.
    const int floorQuality = g_waterMinApplied.load();
    return (floorQuality > menuQuality) ? floorQuality : menuQuality;
}

unsigned int decalPoolCount(unsigned int retailCount)
{
    readFile();                              // the manager is built before the level load events
    float scale = eff(g_set.decalPoolMult);
    if (scale > kDecalPoolCap)
    {
        gfxLog("[gfx] decal pool scale %g capped to %g for this build", scale, kDecalPoolCap);
        scale = kDecalPoolCap;
    }
    const unsigned int count = static_cast<unsigned int>(static_cast<float>(retailCount) * scale + 0.5f);
    if (count != retailCount)
        gfxLog("[gfx] decal pool: scale %g, %u records (retail %u), %u bytes", scale, count, retailCount, count * 88u);
    return count < 2u ? retailCount : count;
}

int undergrowthPoolRadius(int retailRadius, float viewDistance, float cellSize)
{
    // Read the file here, so the pool never depends on the order of the level load events.
    readFile();
    float scale = (std::max)(eff(g_set.grassMult), eff(g_set.grassMaxMult));
    if (g_set.enabled) scale = (std::max)(scale, g_set.grassMaxMult);
    scale = (std::max)(scale, 1.0f);
    if (scale > kGrassPoolCap)
    {
        gfxLog("[gfx] grass pool scale %g capped to %g for this build", scale, kGrassPoolCap);
        scale = kGrassPoolCap;
    }
    g_poolScale = scale;
    if (scale <= 1.0f || cellSize <= 0.0f)
        return retailRadius;
    // +1 ring: rebuildPatches computes its span from the reciprocal cell size, which can round one cell higher.
    const int radius = static_cast<int>(std::ceil(static_cast<double>(viewDistance * scale / cellSize))) + 1;
    const int patches = (2 * radius + 1) * (2 * radius + 1) + 4;
    const int retailPatches = (2 * retailRadius + 1) * (2 * retailRadius + 1) + 4;
    gfxLog("[gfx] undergrowth pool: scale %g, radius %d -> %d, patches %d (retail %d)", scale, retailRadius, radius,
           patches, retailPatches);
    return radius;
}

namespace {

// ---- console ----------------------------------------------------------------------------------------------
// [CHOSEN] Console setters only store the value and raise the flag. applyAll() runs from gfx::applyFrame() (game thread,
// Renderer::cullStage, before the next draw and its list jobs start), never from the console call itself.
void reapply() { g_pending.store(true); }

void setEnabled(bool v)       { g_set.enabled = v; logSettings("console enabled"); reapply(); }
void setAniso(int v)          { g_set.anisotropy = (std::min)((std::max)(v, 0), 16); logSettings("console anisotropy"); }
#define GFX_FLOAT_SETTER(fn, field, name) \
    void fn(float v) { g_set.field = clampMult(v, name); logSettings("console " name); reapply(); }
GFX_FLOAT_SETTER(setLodMult, lodMult, "lodMult")
GFX_FLOAT_SETTER(setLodStatic, lodMultStatic, "lodMultStatic")
GFX_FLOAT_SETTER(setLodVehicle, lodMultVehicle, "lodMultVehicle")
GFX_FLOAT_SETTER(setLodSoldier, lodMultSoldier, "lodMultSoldier")
GFX_FLOAT_SETTER(setCull, cullMult, "cullMult")
GFX_FLOAT_SETTER(setClutter, clutterMult, "clutterMult")
GFX_FLOAT_SETTER(setPco, pcoCullMult, "pcoCullMult")
GFX_FLOAT_SETTER(setTerrainLod, terrainLodMult, "terrainLodMult")
GFX_FLOAT_SETTER(setGrass, grassMult, "grassMult")
GFX_FLOAT_SETTER(setGrassMax, grassMaxMult, "grassMaxMult")
GFX_FLOAT_SETTER(setOvergrowth, overgrowthMult, "overgrowthMult")
GFX_FLOAT_SETTER(setLightCull, lightCullMult, "lightCullMult")
GFX_FLOAT_SETTER(setTileNear, terrainTileNearMult, "terrainTileNearMult")
GFX_FLOAT_SETTER(setTileFar, terrainTileFarMult, "terrainTileFarMult")
GFX_FLOAT_SETTER(setDecalLife, decalLifeMult, "decalLifeMult")
GFX_FLOAT_SETTER(setDecalDist, decalDistMult, "decalDistMult")
GFX_FLOAT_SETTER(setDecalPool, decalPoolMult, "decalPoolMult")
GFX_FLOAT_SETTER(setParticleDist, particleDistMult, "particleDistMult")
GFX_FLOAT_SETTER(setParticlePool, particlePoolMult, "particlePoolMult")
GFX_FLOAT_SETTER(setParticleLod, particleLodMult, "particleLodMult")
GFX_FLOAT_SETTER(setOvergrowthDist, overgrowthDistMult, "overgrowthDistMult")
GFX_FLOAT_SETTER(setOcclusion, occlusionPlanesMult, "occlusionPlanesMult")
GFX_FLOAT_SETTER(setRoadLod, roadLodMult, "roadLodMult")
void setWaterMin(int v) { g_set.waterQualityMin = (std::min)((std::max)(v, 0), 3); logSettings("console waterQualityMin"); reapply(); }
#undef GFX_FLOAT_SETTER

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enabled", bool, true, g_set.enabled, setEnabled, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.anisotropy", int, true, g_set.anisotropy, setAniso, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lodMult", float, true, g_set.lodMult, setLodMult, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lodMultStatic", float, true, g_set.lodMultStatic, setLodStatic, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lodMultVehicle", float, true, g_set.lodMultVehicle, setLodVehicle, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lodMultSoldier", float, true, g_set.lodMultSoldier, setLodSoldier, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.cullMult", float, true, g_set.cullMult, setCull, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.clutterMult", float, true, g_set.clutterMult, setClutter, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.pcoCullMult", float, true, g_set.pcoCullMult, setPco, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.terrainLodMult", float, true, g_set.terrainLodMult, setTerrainLod, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.grassMult", float, true, g_set.grassMult, setGrass, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.grassMaxMult", float, true, g_set.grassMaxMult, setGrassMax, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.overgrowthMult", float, true, g_set.overgrowthMult, setOvergrowth, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.terrainTileNearMult", float, true, g_set.terrainTileNearMult, setTileNear, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.terrainTileFarMult", float, true, g_set.terrainTileFarMult, setTileFar, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.decalLifeMult", float, true, g_set.decalLifeMult, setDecalLife, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.decalDistMult", float, true, g_set.decalDistMult, setDecalDist, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.decalPoolMult", float, true, g_set.decalPoolMult, setDecalPool, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.particleDistMult", float, true, g_set.particleDistMult, setParticleDist, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.particlePoolMult", float, true, g_set.particlePoolMult, setParticlePool, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.particleLodMult", float, true, g_set.particleLodMult, setParticleLod, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.overgrowthDistMult", float, true, g_set.overgrowthDistMult, setOvergrowthDist, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.occlusionPlanesMult", float, true, g_set.occlusionPlanesMult, setOcclusion, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.roadLodMult", float, true, g_set.roadLodMult, setRoadLod, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.waterQualityMin", int, true, g_set.waterQualityMin, setWaterMin, kGfxConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lightCullMult", float, true, g_set.lightCullMult, setLightCull, kGfxConsoleTag)

} // anonymous namespace

bool registerConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(consoleBindingList(kGfxConsoleTag));
}

bool unregisterConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(consoleBindingList(kGfxConsoleTag));
}

} // namespace gfx
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
