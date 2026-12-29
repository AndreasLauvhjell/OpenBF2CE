// [CHOSEN, not recovered] See EnhancedNight.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedNight.h"
#include "EnhancedMoon.h"
#include "EnhancedObjectLight.h"
#include "EnhancedShaderRedirect.h"             // enhancedTierYear
#include "Terrain.h"
#include "XpLightManager.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/RendDX9Base.h"             // raShaderConstantsAt
#include "../Game/Main/IVideoOptions.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../RendMisc/IRenderer.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; unsigned int rendererGetNightMode(); } // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;            // ModuleGeom.cpp

namespace {

// On walls the shaders of the night take red of the light map four times, those of the day twice (RaShaderSTM.fx of both games).
const float kLampsOnWalls = 2.0f;
// On the ground: night 2 * red * SinglePointColor, day 4 * w * SunColor (TerrainShader_Hi.fx of both games). Terrain::setSunColor stores a quarter of what it gets.
const float kLampsOnGround = 0.5f * 4.0f;
// On roads: night 4 * red * SinglePointColor, day 4 * w * SunColor, the colour of the ground (RoadCompiled.fx of both games). So a road gets twice what the ground beside it gets, as much as a wall.
const float kRoadsOfGround = 2.0f;

// openbf2.gfx.enhanced.nightSky: part of the even light of the sky that is left, 2026 realistic. 1 with night vision: it has its own light. Not 0, for the moon is divided by it (enhancedNightValues).
const float kLeastSky = 0.02f;
float skyLeft()
{
    if (enhancedTierRealism() == 0 || dx9rend::rendererGetNightMode() != 0) return 1.0f;
    return (std::min)((std::max)(::bf2gfx11::enhanced::get().nightSky.load(std::memory_order_relaxed), kLeastSky), 1.0f);
}

std::atomic<bool> g_on{false};
bool g_shadersOfNight = false;                  // game thread: what the shaders that are loaded were compiled for

// The light of a night level goes slowly between a low and a high setting (LightManager::updateExpansionLighting). One line when it has moved, at most 40 in a level, so that a picture can be compared.
int g_linesLeft = 0;                            // draw thread
float g_blendSaid = -1.0f;
void sayLight(const Vec3& lamps)
{
    const float blend = dx9rend::rendererTailFloat(0x8BC);
    if (g_linesLeft <= 0 || std::fabs(blend - g_blendSaid) < 0.25f) return;
    --g_linesLeft;
    g_blendSaid = blend;
    const Vec3 sky = g_LightManager->getStaticSkyColor();
    Vec3 ground;
    static_cast<Terrain*>(g_Terrain)->getGIColorTimes2(&ground);
    ::renddx9abi::logf("[enhanced shaders] night light: low part %.2f, lamps %.3f/%.3f/%.3f, sky on walls %.3f/%.3f/%.3f, sky on ground (x2) %.3f/%.3f/%.3f",
        blend, lamps.x, lamps.y, lamps.z, sky.x, sky.y, sky.z, ground.x, ground.y, ground.z);
}

} // namespace

bool enhancedNightLoad(bool nightLevel)
{
    bool on = false;
    if (nightLevel && ::bf2gfx11::active() && ::bf2gfx11::enhanced::settings().nightShaders.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026 && dx9rend::g_Renderer)
    {
        IVideoOptions* const options = static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->getVideoOptions();
        on = options && options->getQuality(0) >= 2;
    }
    g_on.store(on, std::memory_order_release);
    g_linesLeft = on ? 40 : 0;
    g_blendSaid = -1.0f;
    if (nightLevel) ::renddx9abi::logf("[enhanced shaders] night level: %s", on ? "the shaders of the day, with the light of the night" : "the original shaders of the night");
    return on;
}

bool enhancedNightOn() { return g_on.load(std::memory_order_acquire); }

bool enhancedNightTakeChange()
{
    const bool now = enhancedNightOn();
    if (now == g_shadersOfNight) return false;
    g_shadersOfNight = now;
    ::renddx9abi::logf("[enhanced shaders] the shaders are loaded again, %s", now ? "with the code of the night" : "without the code of the night");
    return true;
}

bool enhancedNightMoonOn() { return enhancedNightOn() && enhancedTierRealism() != 0 && ::bf2gfx11::enhanced::get().moonLight.load(std::memory_order_relaxed) > 0.0f; }

void enhancedNightFrame()
{
    if (!enhancedNightOn() || !g_LightManager || !g_Terrain) return;
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    const Vec3 lamps = g_LightManager->getSinglePointColor();
    sayLight(lamps);
    Vec3 now;
    terrain->getSunColor(&now);
    // setSunColor holds each colour between 0 and 4.
    const auto held = [](float c) { return (std::min)((std::max)(c * kLampsOnGround, 0.0f), 4.0f); };
    const float r = held(lamps.x), g = held(lamps.y), b = held(lamps.z);
    // Only when it is new: it makes the terrain set its light again.
    if (std::fabs(now.x - r) + std::fabs(now.y - g) + std::fabs(now.z - b) > 1e-4f) terrain->setSunColor(r, g, b);
}

void enhancedNightRoad(Vec3& sun)
{
    if (!enhancedNightOn()) return;
    sun.x *= kRoadsOfGround; sun.y *= kRoadsOfGround; sun.z *= kRoadsOfGround;
}

bool enhancedNightValues(float (&out)[kNightFloats])
{
    if (!enhancedNightOn() || !g_LightManager) return false;
    float colour[4];
    std::memcpy(colour, dx9rend::raShaderConstantsAt(0xE4), sizeof(colour));      // AmbientIlluminationColor. Night vision changes it and the range
    float range[4];
    dx9rend::raShaderConstantsAmbientIlluminationRange(range);
    const Vec3& lamps = g_LightManager->getSinglePointColor();
    const float bounce = enhancedTierRealism() != 0 ? (std::min)((std::max)(::bf2gfx11::enhanced::get().nightBounce.load(std::memory_order_relaxed), 0.0f), 1000.0f) : 0.0f;
    const float moon = enhancedNightMoonOn() ? ::bf2gfx11::enhanced::get().moonLight.load(std::memory_order_relaxed) : 0.0f;
    Vec3 moonColour = { 0.0f, 0.0f, 0.0f };
    world::LightSource* const sun = moon > 0.0f ? g_LightManager->getSkyLight() : 0;            // black at night, and it stands where the moon is
    if (sun) moonColour = enhancedMoonLight(lamps, sun->getDirection());
    // OBF2_NightAmbient is max(w * range.y + range.w, least) - (w * range.x + range.z)^3, and every surface multiplies its sky light, its glint and the moon with it. So the third root goes into the
    // cube, and all of it gets `left` times as much without another number in the shaders. The moon has a switch of its own, so it is divided by the same.
    const float left = skyLeft(), root = std::cbrt(left), moonNow = moon / left;
    // The last number: the picture goes through the night vision tube (openbf2_nightvision.fx), which has to know a lamp from a wall in its light.
    const bool tube = enhancedTierRealism() != 0 && ::bf2gfx11::enhanced::get().nightVision.load(std::memory_order_relaxed) != 0 && dx9rend::rendererGetNightMode() != 0;
    const float values[kNightFloats] = { 1.0f, kLampsOnWalls, colour[3] * left, g_LightManager->getOccludedSkyNightIntensity(), range[0] * root, range[1] * left, range[2] * root, range[3] * left,
        lamps.x, lamps.y, lamps.z, bounce, moonColour.x * moonNow, moonColour.y * moonNow, moonColour.z * moonNow, moon > 0.0f ? 1.0f : 0.0f,
        (std::min)((std::max)(::bf2gfx11::enhanced::get().lampSeen.load(std::memory_order_relaxed), 0.0f), 2.0f),
        ::bf2gfx11::enhanced::get().lampSilhouettes.load(std::memory_order_relaxed) != 0 ? 1.0f : 0.0f, left, tube ? 1.0f : 0.0f,
        enhancedTierRealism() != 0 ? 1.0f - (std::min)((std::max)(::bf2gfx11::enhanced::get().backgroundLight.load(std::memory_order_relaxed), 0.0f), 1.0f) : 0.0f,
        enhancedObjectLampsTraced() ? 1.0f : 0.0f, 0.0f, 0.0f };
    std::memcpy(out, values, sizeof(out));
    return true;
}

void enhancedNightThings(float (&night)[kNightFloats])
{
    if (night[0] > 0.5f) night[2] = skyLeft();
}

float enhancedNightAir() { return enhancedNightOn() ? skyLeft() : 1.0f; }

Vec3 enhancedNightEffects(const Vec3& light)
{
    if (!enhancedNightOn()) return light;
    const float left = skyLeft();
    Vec3 now;
    now.x = light.x * left; now.y = light.y * left; now.z = light.z * left;
    return now;
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
