// [CHOSEN, not recovered] See EnhancedRealLight.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedRealLight.h"
#include "EnhancedNight.h"                     // enhancedNightOn
#include "EnhancedObjectBreak.h"
#include "MapHeat.h"
#include "EnhancedObjectLight.h"
#include "EnhancedRoofShade.h"
#include "EnhancedShaderRedirect.h"
#include "XpLightManager.h"
#include "Terrain.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Physics/HeightmapCluster.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/IRenderer.h"              // isExpansionPack
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"       // classManager
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; extern double g_waterClock; }     // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;                // ModuleGeom.cpp

namespace {

float brightness(const Vec3& c) { return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z; }
float between(float low, float high, float v) { const float t = (std::min)(1.0f, (std::max)(0.0f, (v - low) / (high - low))); return t * t * (3.0f - 2.0f * t); }

// Light of each map, from a study of its sky, its fog and the height of its sun. Linear: sun * height + sky = 1 on open flat ground.
struct MapLight
{
    const char* map;                    // folder of the level, small letters
    float v[21];                        // sun, sky (rgb) | optical depth on the way to the sun, size of the fog droplets | fog: sun, rest light level, 5 degrees up, 20 degrees up (rgb) | dust per metre
};
const MapLight kMaps[] = {
#include "EnhancedRealMaps.inl"
};
// Blue in the light maps of a level: [0] no sky, [1] an open roof, [2] and [3] the same for the ground.
struct MapLift { const char* map; float v[4]; };
const MapLift kLifts[] = {
#include "EnhancedLightMapLift.inl"
};
const float kOtherLift[4] = { 0.37f, 1.0f, 0.5f, 0.86f };                           // for maps that the study does not know: the middle of the others
const char* const kNight[] = { "devils_perch", "leviathan", "night_flight" };       // the numbers are for a sun: at night everything stays as it is
const char kOther[] = "gulf_of_oman";   // for maps that the study does not know: a clear day

std::atomic<unsigned int> g_levelNumber{ 0 };           // goes up when a level starts to load and when it is loaded: the next level can have its sun at the same address

struct Level
{
    unsigned int number = 0;            // g_levelNumber at the last look
    const void* sky = 0;                // the sun of the level: another level has another one
    unsigned counter = 0;
    std::string name;
    const MapLight* light = 0;          // 0 = night, or no level
    bool studied = false;               // the level has values of its own in the table
    const float* lift = kOtherLift;     // [4]
} g_level;                              // draw thread only

const MapLight* find(const std::string& name)
{
    for (const MapLight& m : kMaps) if (name == m.map) return &m;
    return 0;
}

std::string levelName()
{
    std::string path;
    dx9rend::readStringSettingDefault("GLGameLevelPath", "", path);
    std::size_t end = path.size();
    while (end > 0 && (path[end - 1] == '/' || path[end - 1] == '\\')) --end;
    std::size_t begin = end;
    while (begin > 0 && path[begin - 1] != '/' && path[begin - 1] != '\\') --begin;
    std::string name = path.substr(begin, end - begin);
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return name;
}

// The light of the level that runs now. False at night, without a level and without a sun.
bool level(Vec3& toGround)
{
    world::LightSource* const sun = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!sun) return false;             // no level: getSunColor would read a null pointer
    const unsigned int number = g_levelNumber.load(std::memory_order_acquire);
    if (g_level.sky != sun || number != g_level.number || (++g_level.counter & 63u) == 0)
    {
        g_level.number = number;
        const std::string name = levelName();
        if (g_level.sky != sun || name != g_level.name)
        {
            g_level.sky = sun;
            g_level.name = name;
            const MapLight* light = find(name);
            if (!light) light = find(kOther);
            g_level.lift = kOtherLift;
            for (const MapLift& m : kLifts) if (name == m.map) g_level.lift = m.v;
            for (const char* const night : kNight) if (name == night) light = 0;
            g_level.light = light;
            g_level.studied = find(name) != 0;
            ::renddx9abi::logf("[enhanced light] map %s: %s", name.c_str(), !light ? "night, the light stays as it is" : find(name) ? "own values" : "not in the table, a clear day");
        }
    }
    if (!g_level.light || brightness(g_LightManager->getStaticSunColor()) < 0.02f) return false;       // looked at each time: a level sets its sun after the sun object is there
    toGround = sun->getDirection();
    return true;
}

// [CHOSEN] How green the light on the ground has to be so that the ground of this level is not redder than its painter meant it. On some levels (Fushe Pass) the light of the original game has more green than
// red on open ground, and the pictures of the ground are painted redder to make up for it. 0 = not green, 0.12 at most. In the picture, not in the light. The light maps hold about three quarters of the
// sun on open ground. Only the ground, the roads and the grass get it: walls, things and trees are painted the same on all levels, and all of them were 10 % too green on Fushe Pass (2026-12-23).
float greenOfLevel(float height)
{
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain) return 0.0f;
    Vec3 sun, sky;
    terrain->getSunColor(&sun);
    terrain->getGIColorTimes2(&sky);
    const float red = 0.75f * sun.x * height + sky.x, green = 0.75f * sun.y * height + sky.y, blue = 0.75f * sun.z * height + sky.z;      // the ground shader halves both numbers of the console
    if (!(red > 0.05f && blue > 0.05f)) return 0.0f;
    const float more = (std::min)(1.016f * green / red, green / std::sqrt(red * blue));           // the second one: a blue evening has more green than red too, but it is not green
    return (std::min)((std::max)(more - 1.0f, 0.0f), 0.12f);
}

// [CHOSEN] The same for yellow light (Karkand: 40 % less blue than red and green on open ground). Its ground is painted violet to make up for it. 0 = the ground stays as it is, 0.16 on Karkand, 0.05 on Mashtuur
// City. It is a third of the way in the picture and not all of it, because the ground is meant to look warm there. Only the ground and the roads get it: walls and things are the same on all levels.
float violetOfLevel(float height)
{
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain) return 0.0f;
    Vec3 sun, sky;
    terrain->getSunColor(&sun);
    terrain->getGIColorTimes2(&sky);
    const float red = 0.75f * sun.x * height + sky.x, green = 0.75f * sun.y * height + sky.y, blue = 0.75f * sun.z * height + sky.z;
    if (!(red > 0.05f && green > 0.05f && blue > 0.05f)) return 0.0f;
    return 1.0f - std::pow((std::min)((std::max)(blue / std::sqrt(red * green), 0.3f), 1.0f), 0.35f);
}

// [CHOSEN] White balance, as eyes and cameras have it. The numbers of the study leave open sunny ground with 14 % more red than green. The textures of the game were painted for a sun that is a little
// green, so ground and concrete got pink. With this gain open ground in the sun is nearly white, only a little yellow, and the shade is bluer. The brightness of open ground stays.
// In thick yellow dust (Karkand: yellow sky, 40 % less blue in the light of the original game) all of the light is yellow, and eyes take only a part of that away. With the full gain the shade there was
// blue-grey under a yellow sky. So the light keeps most of the yellow that its painter gave it, from 10 % less blue on.
float yellowOfLevel(float height)      // 1 = not yellow, 0.72 on Karkand: how much of the blue is left
{
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain) return 1.0f;
    Vec3 sun, sky;
    terrain->getSunColor(&sun);
    terrain->getGIColorTimes2(&sky);
    const float red = 0.75f * sun.x * height + sky.x, green = 0.75f * sun.y * height + sky.y, blue = 0.75f * sun.z * height + sky.z;      // as in violetOfLevel
    if (!(red > 0.05f && green > 0.05f && blue > 0.05f)) return 1.0f;
    return std::pow((std::min)((std::max)(blue / (0.9f * std::sqrt(red * green)), 0.5f), 1.0f), 0.8f);
}
// [CHOSEN] A blue morning or evening (Operation Clean Sweep, Midnight Sun): the sun is low and the light of the original game on open ground is dim and blue. Eyes do not take all of that away. With the full
// gain and an eye that opened as in the shade of a bright day, the dark blue morning was a pale and yellow day (2026-12-24).
// dim = brightness against an ordinary day, as light: 1 = a day, 0.29 on Clean Sweep. blue = how much more blue than red and green it has: 1 = none, 1.27 there. Both are 1 where the sun is higher than 37 degrees.
void duskOfLevel(float height, float& dim, float& blue)
{
    dim = blue = 1.0f;
    const float low = (std::min)((0.6f - height) / 0.2f, 1.0f);
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain || low <= 0.0f) return;
    Vec3 sun, sky;
    terrain->getSunColor(&sun);
    terrain->getGIColorTimes2(&sky);
    const Vec3 open = { 0.75f * sun.x * height + sky.x, 0.75f * sun.y * height + sky.y, 0.75f * sun.z * height + sky.z };      // as in violetOfLevel
    if (!(open.x > 0.05f && open.y > 0.05f && open.z > 0.05f)) return;
    dim = 1.0f + (std::pow((std::min)((std::max)(brightness(open) / 0.9f, 0.4f), 1.0f), 2.2f) - 1.0f) * low;
    blue = 1.0f + ((std::min)((std::max)(open.z / (1.08f * std::sqrt(open.x * open.y)), 1.0f), 1.4f) - 1.0f) * low;
}
// [CHOSEN] The last hour before sunset (Kubra Dam, sun 13 degrees up): flat ground gets little of the sun, so with that ground made white the slopes that face the sun were white too and the shade was green.
// Eyes keep that gold. 1 = the sun is lower than 13 degrees, 0 = higher than 17.
float goldOfLevel(float height) { return (std::min)((std::max)((0.30f - height) / 0.07f, 0.0f), 1.0f); }
void whiteBalance(const float* v, float height, float gain[3])
{
    const Vec3 open = { v[0] * height + v[3], v[1] * height + v[4], v[2] * height + v[5] };
    const float warm = (std::min)((std::max)((open.x / open.z - 1.0f) / 0.29f, 0.0f), 1.0f);              // 0 = grey weather, 1 = a clear day
    float dim, blue;
    duskOfLevel(height, dim, blue);
    const float gold = goldOfLevel(height) * warm;
    const Vec3 want = { (1.0f + 0.02f * warm + 0.08f * gold) / std::sqrt(blue), 1.0f, (1.0f - 0.07f * warm) * (1.0f + (yellowOfLevel(height) - 1.0f) * warm) * (1.0f - 0.13f * gold) * blue };
    const float level = brightness(open) / brightness(want);
    gain[0] = want.x * level / open.x; gain[1] = want.y * level / open.y; gain[2] = want.z * level / open.z;
}

// [CHOSEN] The sky is not the same on all sides (switch skyDirection). side = colour for a face that looks to the side: the middle of its half of the sky is low, where the air is whiter than overhead.
// Its hue comes from the light 5 and 20 degrees up in the study. That light was worked out for air without clouds, so it counts only as far as the sky is clear: with thin clouds (Songhua Stalemate) all
// walls in shade were too blue. A grey sky is darker low down (79 % on an upright face, CIE overcast sky); under a clear one obf2SkyThere (OpenBF2_RealLight.hlsli) works
// out the brightness, from the direction in which the surface sees the sky. Returns how clear the sky is: 1 on every clear day, also with a low sun, 0 with clouds, by the part of the direct sun in the light.
float skySide(const float* v, const float gain[3], float height, float side[3])
{
    const Vec3 low = { (v[14] + 2.0f * v[17]) * gain[0], (v[15] + 2.0f * v[18]) * gain[1], (v[16] + 2.0f * v[19]) * gain[2] };
    const Vec3 sun = { v[0] * gain[0] * height, v[1] * gain[1] * height, v[2] * gain[2] * height }, sky = { v[3] * gain[0], v[4] * gain[1], v[5] * gain[2] };
    const float direct = brightness(sun) / (std::max)(brightness(sun) + brightness(sky), 1e-4f);
    const float clear = (std::min)((std::max)((direct - 0.3f) / 0.2f, 0.0f), 1.0f);
    const float level = brightness(sky) * (0.79f + 0.21f * clear), scale = brightness(sky) / (std::max)(brightness(low), 1e-4f);
    const float hue = 0.6f * clear;
    const Vec3 mixed = { hue * low.x * scale + (1.0f - hue) * sky.x, hue * low.y * scale + (1.0f - hue) * sky.y, hue * low.z * scale + (1.0f - hue) * sky.z };
    const float even = level / (std::max)(brightness(mixed), 1e-4f);
    side[0] = mixed.x * even; side[1] = mixed.y * even; side[2] = mixed.z * even;
    return clear;
}

// obf2FogDroplets of OpenBF2_FogLight.hlsli at right angles to the sun.
float dropletsSide(float k, float size)
{
    const bool fine = size < 7.5f;                 // not "small": a header of Windows makes that word "char"
    const float gh = (fine ? 0.970678f : 0.988177f) * k, gd = (fine ? 0.508342f : 0.555671f) * k, alpha = fine ? 17.0681f : 21.9955f, w = fine ? 0.447829f : 0.481955f;
    const auto lobe = [](float g) { return (1.0f - g * g) * 0.0795775f * std::pow(1.0f + g * g, -1.5f); };
    return (1.0f - w) * lobe(gh) + w * lobe(gd) / (1.0f + alpha * (1.0f + 2.0f * gd * gd) / 3.0f);
}

// obf2FogCurveBack of OpenBF2_FogLight.hlsli: colour in the picture to light.
float fogLightOf(float v)
{
    v = (std::min)((std::max)(v, 0.02f), 0.97f);
    if (v >= 0.75f) v = 0.75f - 0.25f * std::log(1.0f - (v - 0.75f) / 0.25f);
    return 0.18f * std::pow(std::pow(v, 2.2f) / 0.18f, 1.0f / 1.75f);
}

} // namespace

bool enhancedRoofShadeOn() { return ::bf2gfx11::enhanced::get().realLight.load(std::memory_order_relaxed) != 0 && enhancedTierRealism() != 0; }      // EnhancedRoofShade.h
bool enhancedCrownPacked()                                                                                                                                                        // EnhancedCrown.h
{
    return ::bf2gfx11::active() && enhancedTierRealism() != 0 && dx9rend::g_Renderer && !static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isExpansionPack();
}
bool enhancedThingShadeOn()                                                                                                                                                       // EnhancedStand.h
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    const bool sharp = on.groundShadows.load(std::memory_order_relaxed) != 0 || on.sunMap.load(std::memory_order_relaxed) != 0;
    if (enhancedTierRealism() != 0) return sharp || on.realLight.load(std::memory_order_relaxed) != 0;
    return sharp && enhancedTierYear() >= 2026;             // 2026 faithful: OBF2_SHARP_SUN in OpenBF2_Strength.fxh
}

// [CHOSEN] 0.02 is real, and 0.10 is for a picture without eye adaptation. With it 0.04: after a few seconds a house looks about as bright as in the original game.
const float kInsideLeast = 0.10f, kInsideLeastEye = 0.04f;
static bool bounceFileRead();                  // below, with the files

bool enhancedRealSurfaces(float (&out)[kRealSurfaceFloats])
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    if (on.realLight.load(std::memory_order_relaxed) == 0 || enhancedTierRealism() == 0) return false;
    if (!dx9rend::g_Renderer || static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isNightMap()) return false;      // = a night map: moonlight stays as it is, and its shaders do not have this
    Vec3 direction;
    if (!level(direction)) return false;
    const float* const v = g_level.light->v;
    float gain[3];
    whiteBalance(v, (std::max)(-direction.y, 0.05f), gain);
    for (int i = 0; i < 3; ++i) { out[i] = v[i] * gain[i]; out[4 + i] = v[3 + i] * gain[i]; }
    out[3] = (std::min)((std::max)(on.realLightStrength.load(std::memory_order_relaxed), 0.0f), 1.0f);
    out[7] = (std::max)(-direction.y, 0.05f);
    out[8] = g_level.lift[0];
    out[9] = (std::min)((std::max)(on.realLightContrast.load(std::memory_order_relaxed), 1.0f), 2.5f) / 2.2f;
    out[10] = 0.25f;                  // [CHOSEN] what the ground throws back of the sunlight: soil and grass 0.15 to 0.30
    std::fill(out + 11, out + kRealSurfaceFloats, 0.0f);
    if (on.skyDirection.load(std::memory_order_relaxed)) { out[27] = skySide(v, gain, out[7], out + 12); out[15] = 1.0f; }
    const float size = (std::max)(std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z), 1e-3f);
    out[24] = -direction.x / size; out[25] = -direction.y / size; out[26] = -direction.z / size;
    // The least part of the sky light in a house. With `exposure` the eye opens there, so the dark can be nearer to the real one. Switch backgroundLight: 0 takes it away where the light files of the level know
    // the light of each room. Without them the light of a room is only a curve, and it stays.
    const float eye = on.exposure.load(std::memory_order_relaxed) ? (std::min)((std::max)(on.exposureStrength.load(std::memory_order_relaxed), 0.0f), 1.0f) : 0.0f;
    out[16] = kInsideLeast + (kInsideLeastEye - kInsideLeast) * eye;
    if (bounceFileRead()) out[16] *= (std::min)((std::max)(on.backgroundLight.load(std::memory_order_relaxed), 0.0f), 1.0f);
    // Shade inside the crowns of trees (OpenBF2_Crown.hlsli): strength, and 1 = the far trees carry it in their shadow value.
    out[17] = (std::min)((std::max)(on.crownShade.load(std::memory_order_relaxed), 0.0f), 1.0f);
    out[18] = enhancedCrownPacked() ? 1.0f : 0.0f;
    out[19] = (std::min)((std::max)(on.skyShine.load(std::memory_order_relaxed), 0.0f), 2.0f);      // OpenBF2_SkyShine.hlsli
    out[20] = g_level.lift[1]; out[21] = g_level.lift[2]; out[22] = g_level.lift[3];
    out[11] = greenOfLevel(out[7]);
    out[23] = violetOfLevel(out[7]);
    return out[3] > 0.0f;
}

float enhancedGroundWarmth(float toSun[3], float& clear)
{
    Vec3 direction;
    toSun[0] = toSun[2] = clear = 0.0f; toSun[1] = 1.0f;
    if (!level(direction)) return 0.0f;
    const float size = (std::max)(std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z), 1e-3f);
    toSun[0] = -direction.x / size; toSun[1] = -direction.y / size; toSun[2] = -direction.z / size;
    const float height = (std::max)(toSun[1], 0.05f);
    float gain[3], side[3];
    whiteBalance(g_level.light->v, height, gain);
    clear = skySide(g_level.light->v, gain, height, side);
    return mapHeatOf(height, clear);
}

float enhancedLevelDim()
{
    Vec3 direction;
    if (!level(direction)) return 1.0f;
    float dim, blue;
    duskOfLevel((std::max)(-direction.y, 0.05f), dim, blue);
    return dim;
}

bool enhancedSunDisc(const Vec3& toGround, float out[8])
{
    std::fill(out, out + 8, 0.0f);
    if (::bf2gfx11::enhanced::get().glare.load(std::memory_order_relaxed) == 0) return false;
    float real[kRealSurfaceFloats];
    const float size = std::sqrt(toGround.x * toGround.x + toGround.y * toGround.y + toGround.z * toGround.z);
    if (!(size > 0.5f) || !enhancedRealSurfaces(real)) return false;                          // also: the rows that turn a place in the picture into a direction are set only with realLight
    if (g_level.light->v[7] > 7.5f) return false;                                           // grey weather: the sun is behind the clouds
    out[0] = -toGround.x / size; out[1] = -toGround.y / size; out[2] = -toGround.z / size;
    out[3] = 1.0f;
    // The disc covers 6.8e-5 of the sphere, so it is pi / 6.8e-5 = 46000 times as bright as a white ground that gets the same light. [CHOSEN] An eighth of that: with all of it the glow would hide
    // everything within 15 degrees of the sun, as in life. The flare of the original game hides about 5.
    for (int i = 0; i < 3; ++i) out[4 + i] = std::pow((std::min)(46000.0f / 8.0f * (std::max)(real[i], 0.0f), 40000.0f), 1.0f / 2.2f);
    return true;
}

void enhancedGroundSky(float out[4])
{
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain) return;
    Vec3 raw;
    const Vec3* const sky = terrain->getGIColorRaw(&raw);   // as RoadCompiledRenderer::updateFrameConstants
    out[0] = sky->x; out[1] = sky->y; out[2] = sky->z; out[3] = 1.0f;
}

bool enhancedRealFog(float out[16])
{
    std::memset(out, 0, 16 * sizeof(float));
    Vec3 direction;
    if (enhancedTierRealism() == 0 || !level(direction)) return false;
    const float* const v = g_level.light->v;
    // The sky of the level is a painted picture, and its colour at the horizon is the fog colour of the map. So at right angles to the sun complete fog must have exactly this colour, else the sky gets
    // a dark or a coloured band. The study gives how much brighter the fog is towards the sun, and the colour of that glow.
    float range[4], fog[4];
    dx9rend::raShaderConstantsGetFog(range, fog);
    const Vec3 want = { fogLightOf(fog[0]), fogLightOf(fog[1]), fogLightOf(fog[2]) };
    const float t = std::exp(-v[6]);
    const float side = dropletsSide(1.0f, v[7]) * t + (1.0f - t) * std::exp(-0.357f * v[6]) * (0.748f * dropletsSide(0.989f, v[7]) + 1.057f * dropletsSide(0.595f, v[7]));
    const float scale = brightness(want) / (std::max)(brightness(Vec3{ v[8] * side + v[11], v[9] * side + v[12], v[10] * side + v[13] }), 1e-4f);
    const float target[3] = { want.x, want.y, want.z };
    for (int i = 0; i < 3; ++i)
    {
        out[i] = v[8 + i] * scale;
        const float rest = (std::max)(target[i] - out[i] * side, 0.25f * target[i]);
        out[4 + i] = out[8 + i] = out[12 + i] = rest;           // the same at every height: higher up the painted sky has its own colour already
    }
    out[3] = v[6];
    out[7] = v[7];
    out[11] = 1.0f;                     // the values are there
    out[15] = v[20];                    // dust in the air, enough to see the rays of the sun
    if (::bf2gfx11::enhanced::get().godRays.load(std::memory_order_relaxed) != 0)
    {
        // [CHOSEN] A little more dust than without godRays, 1.2 times, but not where the map itself has thick air: 0.9 times where its fog is complete at 90 m (Strike at Karkand: 100 m). It was 2.1 times
        // there, and dark things 15 m away were milky.
        const float end = (1.0f - range[2]) / (std::max)(range[0], 1e-6f);
        out[15] *= 0.9f + 0.3f * (std::min)((std::max)((end - 90.0f) / 120.0f, 0.0f), 1.0f);
    }
    // [CHOSEN] Nobody has studied the air of a level that is not in the table (all levels of Forgotten Hope 2). It got the dusty air of Gulf of Oman, and that veil takes, calculated, 10 to 25 % of the contrast of
    // everything farther than about 100 m, also straight ahead, where the fog of the map is the same as in DX9. So there the air in the open is always clear, as with the switch clearAir.
    const float clear = g_level.studied ? ::bf2gfx11::enhanced::get().clearAir.load(std::memory_order_relaxed) : 1.0f;
    if (clear > 0.0f && out[15] > 0.0f)
    {
        // [CHOSEN] The dust of the table was chosen for rays that can be seen. On Mashtuur City it is air in which one sees 700 m, and it lies as a veil over shade 20 m away, while the light of the sun
        // on the same level is that of a thin haze. So in the open the air takes the haze that the light of the sun went through (v[6]), in a layer of 500 m: about 12 km of sight on Mashtuur City.
        const float haze = v[6] * (std::max)(-direction.y, 0.1f) / 500.0f;
        out[11] += clear * (1.0f - (std::min)(haze / out[15], 1.0f));        // obf2OpenAir of OpenBF2_FogLight.hlsli
    }
    return true;
}

namespace {

std::uint16_t half(float v)             // for values that are 0 or between 0.0001 and 60000
{
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    bits += 0x1000u;                    // to the nearest value: always down made the ground 3 cm too low at a height of 100 m, and the shore of the water too deep
    const std::uint32_t sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 255u) - 112;
    if (exponent <= 0) return static_cast<std::uint16_t>(sign);
    if (exponent >= 31) return static_cast<std::uint16_t>(sign | 0x7bffu);
    return static_cast<std::uint16_t>(sign | (static_cast<std::uint32_t>(exponent) << 10) | ((bits >> 13) & 0x3ffu));
}

struct GroundShade
{
    dx9rend::EngineTexture* texture = 0;
    const void* sky = 0;
    float sign[32] = {};
    float extent = 0.0f;
    unsigned int counter = 0;
    unsigned int number = 0;            // g_levelNumber at the last look
    int failedSize = 0;
} g_shade;                              // draw thread only
std::atomic<const void*> g_mapOwner{ 0 };        // the light manager whose baked shadow map belongs to the present level, 0 = none yet

world::IHeightmapCluster* cluster()
{
    return classManager ? static_cast<world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))) : 0;
}

// A few heights and shadow values of the level: another level gives other numbers.
void signature(const world::IHeightmapCluster& heights, float extent, float out[32])
{
    for (int i = 0; i < 16; ++i)
    {
        const float x = extent * (0.8f * static_cast<float>((i * 7) % 16) / 15.0f - 0.4f), z = extent * (0.8f * static_cast<float>(i) / 15.0f - 0.4f);
        out[i * 2] = static_cast<float>(heights.getWorldScaledHeightInWorldCoords(x, z));
        out[i * 2 + 1] = g_LightManager->sampleSimpleShadowMap(x, z);
    }
}

bool fillShade(const world::IHeightmapCluster& heights, dx9rend::EngineTexture* texture, int size)
{
    // The shadow map has one value per 2 m (0, 1/3, 2/3, 1). A slope that looks away from the sun has a middle value: the air above it is in the sun, so 2/3 and more count as sun.
    std::vector<float> lit(static_cast<std::size_t>(size) * size), soft(lit.size());
    const int middle = size / 2;
    for (int z = 0; z < size; ++z)
        for (int x = 0; x < size; ++x)
            lit[static_cast<std::size_t>(z) * size + x] = between(0.05f, 0.62f, g_LightManager->sampleSimpleShadowMapTexel(x - middle, z - middle));
    // The sun is not a point, and the fog spreads its light: 1 2 1 in both directions.
    for (int z = 0; z < size; ++z)
        for (int x = 0; x < size; ++x)
        {
            const float* const row = &lit[static_cast<std::size_t>(z) * size];
            soft[static_cast<std::size_t>(z) * size + x] = 0.25f * (row[x > 0 ? x - 1 : 0] + 2.0f * row[x] + row[x < size - 1 ? x + 1 : x]);
        }
    // Heights every 4 m, straight lines between them.
    const int coarse = middle + 1;
    std::vector<float> height(static_cast<std::size_t>(coarse) * coarse);
    for (int z = 0; z < coarse; ++z)
        for (int x = 0; x < coarse; ++x)
            height[static_cast<std::size_t>(z) * coarse + x] = static_cast<float>(heights.getWorldScaledHeightInWorldCoords(static_cast<float>(x * 4 - size), static_cast<float>(z * 4 - size)));

    IDirect3DTexture9* const target = static_cast<IDirect3DTexture9*>(texture->baseTexture);
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return false;
    for (int z = 0; z < size; ++z)
    {
        std::uint16_t* out = reinterpret_cast<std::uint16_t*>(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(z) * rect.Pitch);
        const float* const up = &soft[static_cast<std::size_t>(z > 0 ? z - 1 : 0) * size];
        const float* const own = &soft[static_cast<std::size_t>(z) * size];
        const float* const down = &soft[static_cast<std::size_t>(z < size - 1 ? z + 1 : z) * size];
        // The middle of a texel is 2 * x + 1 metres from the edge = 0.5 * x + 0.25 of the 4 m steps.
        const float fz = 0.5f * static_cast<float>(z) + 0.25f;
        const int iz = static_cast<int>(fz);
        const float tz = fz - static_cast<float>(iz);
        const float* const rowA = &height[static_cast<std::size_t>(iz) * coarse];
        const float* const rowB = rowA + coarse;
        for (int x = 0; x < size; ++x)
        {
            const float fx = 0.5f * static_cast<float>(x) + 0.25f;
            const int ix = static_cast<int>(fx);
            const float tx = fx - static_cast<float>(ix);
            const float h = (rowA[ix] * (1.0f - tx) + rowA[ix + 1] * tx) * (1.0f - tz) + (rowB[ix] * (1.0f - tx) + rowB[ix + 1] * tx) * tz;
            *out++ = half(0.25f * (up[x] + 2.0f * own[x] + down[x]));
            *out++ = half(h);
        }
    }
    target->UnlockRect(0);
    return true;
}

} // namespace

void enhancedGroundShadeReady(bool ready)
{
    g_mapOwner.store(ready ? static_cast<const void*>(g_LightManager) : 0, std::memory_order_release);
    g_levelNumber.fetch_add(1, std::memory_order_acq_rel);
    if (!ready) enhancedBreakNewLevel();
}

dx9rend::EngineTexture* enhancedGroundShade(float& extent)
{
    extent = 0.0f;
    const void* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!sky || g_mapOwner.load(std::memory_order_acquire) != static_cast<const void*>(g_LightManager)) return 0;      // the light manager reads its map without a check
    const unsigned int number = g_levelNumber.load(std::memory_order_acquire);
    const bool look = !g_shade.texture || sky != g_shade.sky || number != g_shade.number || (++g_shade.counter & 63u) == 0;
    if (look)
    {
        const world::IHeightmapCluster* const heights = cluster();
        if (!heights) return 0;
        const int size = (std::min)(heights->getHeightmapSize() / 2, 2048);        // as the shadow map: one value per 2 m
        if (size < 64 || size == g_shade.failedSize) return 0;
        float now[32];
        signature(*heights, static_cast<float>(size), now);
        if (!g_shade.texture || std::memcmp(now, g_shade.sign, sizeof(now)) != 0)
        {
            if (g_shade.texture && static_cast<int>(g_shade.texture->width) != size) dx9rend::textureReleaseRef(g_shade.texture);
            if (!g_shade.texture)
            {
                const int managed = dx9rend::textureManagerSwapManaged(0);
                g_shade.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_G16R16F, 1, D3DUSAGE_DYNAMIC, 0));
                dx9rend::textureManagerSwapManaged(managed);
            }
            const bool good = g_shade.texture && fillShade(*heights, g_shade.texture, size);
            ::renddx9abi::logf("[enhanced light] ground shade %dx%d for the fog: %s", size, size, good ? "made" : "FAILED, the fog has no shade from things outside the picture");
            if (!good)
            {
                g_shade.failedSize = size;
                if (g_shade.texture) dx9rend::textureReleaseRef(g_shade.texture);
                return 0;
            }
            std::memcpy(g_shade.sign, now, sizeof(now));
            g_shade.extent = static_cast<float>(size);
        }
        g_shade.sky = sky;
        g_shade.number = number;
    }
    extent = g_shade.extent;
    return g_shade.texture;
}

void enhancedFoamLight(float* sunlit, float* shade)
{
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!terrain) return;
    Vec3 sun, light;
    terrain->getSunColor(&sun);
    terrain->getGIColorTimes2(&light);
    sunlit[0] = sun.x; sunlit[1] = sun.y; sunlit[2] = sun.z;
    shade[0] = light.x; shade[1] = light.y; shade[2] = light.z;
    float real[kRealSurfaceFloats];
    if (enhancedRealSurfaces(real))
        for (int i = 0; i < 3; ++i)
        {   // the same light as on the ground beside the water. The colours of the map give blue foam in the shade
            const float dark = std::pow((std::max)(real[4 + i], 0.0f), real[9]);
            const float open = std::pow((std::max)(real[i] * real[7] + real[4 + i], 0.0f), real[9]);
            shade[i] += (dark - shade[i]) * real[3];
            sunlit[i] += (open - dark - sunlit[i]) * real[3];
        }
}

float enhancedSeaLevel()
{
    world::IHeightmapCluster* const heights = g_Terrain ? cluster() : 0;
    return heights ? heights->getSeaWaterLevel() : -10000.0f;
}

dx9rend::EngineTexture* enhancedWaterFoam(float values[16])
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    const float strength = on.waterFoam.load(std::memory_order_relaxed);
    Terrain* const terrain = static_cast<Terrain*>(g_Terrain);
    if (!(strength > 0.0f) || !on.water.load(std::memory_order_relaxed) || !terrain) return 0;
    float extent = 0.0f;
    dx9rend::EngineTexture* const map = enhancedGroundShade(extent);
    if (!map || !(extent > 0.0f)) return 0;
    // [CHOSEN] Levels at the open sea. The others have lakes, rivers and harbours: a thin line of foam only.
    static const char* const kSea[] = { "wake_island_2007", "operation_clean_sweep", "gulf_of_oman", "sharqi_peninsula" };
    static const void* seenSky = 0;                          // draw thread only
    static unsigned int counter = 0, seenNumber = 0;
    static bool sea = false;
    const void* const sky = g_LightManager->getSkyLight();   // enhancedGroundShade gives no map without a light manager
    const unsigned int number = g_levelNumber.load(std::memory_order_acquire);
    if (sky != seenSky || number != seenNumber || (++counter & 63u) == 0)
    {
        const std::string name = levelName();
        seenSky = sky;
        seenNumber = number;
        sea = false;
        for (const char* const level : kSea) if (name == level) sea = true;
    }
    values[0] = 0.5f / extent;
    values[1] = static_cast<float>(std::fmod(dx9rend::g_waterClock, 100.0) / 100.0);
    values[2] = strength;
    values[3] = sea ? 1.0f : 0.0f;
    enhancedFoamLight(values + 4, values + 8);
    float real[kRealSurfaceFloats];
    const bool known = enhancedRealSurfaces(real) && real[15] > 0.5f;
    values[7] = known ? 1.0f : 0.0f;                         // for the sun on the water
    values[11] = known ? real[27] : 0.0f;                    // how clear the sky is
    world::IHeightmapCluster* const heights = cluster();     // not 0: the map was made from it
    values[12] = heights ? heights->getSeaWaterLevel() : 0.0f;
    values[13] = sea ? 0.45f : 0.15f;                        // [CHOSEN] metres over the water that waves keep wet
    values[14] = heights && values[12] > -1000.0f ? strength : 0.0f;         // a level without water has -10000
    values[15] = 0.0f;
    return map;
}

namespace {

struct SunShade
{
    dx9rend::EngineTexture* texture = 0;
    std::string name;                   // level that was looked for, also when it has no file
    float values[8] = {};
} g_sunShade;                           // draw thread only

struct SunShadeHead                     // the first 64 bytes of the file
{
    char magic[8];
    std::int32_t width, height;
    float lowX, lowZ, step, least, reach, toSun[3], leaf, unused[3];
};
static_assert(sizeof(SunShadeHead) == 64, "file format");

// 0 when the file fits, else the reason for the log. `found` tells apart a level without a file, which is no fault.
const char* readSunShade(const std::string& path, const Vec3& toGround, bool& found)
{
    ::renddx9abi::EngineStream stream;
    found = stream.open(path, 2, 0, 0);
    if (!found) return "no file";
    SunShadeHead head;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, "SUNSHD01", 8) != 0) return "not a sun shadow map";
    if (head.width < 64 || head.height < 64 || head.width > 4096 || head.height > 4096) return "bad size";
    if (static_cast<long long>(size) != 64LL + 4LL * head.width * head.height) return "cut off";
    for (const float v : { head.lowX, head.lowZ, head.step, head.least, head.reach, head.toSun[0], head.toSun[1], head.toSun[2] }) if (!std::isfinite(v)) return "bad numbers";
    if (head.step < 0.1f || head.step > 64.0f || head.reach <= 0.0f) return "bad numbers";
    if (-(head.toSun[0] * toGround.x + head.toSun[1] * toGround.y + head.toSun[2] * toGround.z) < 0.995f) return "made for another sun";      // 6 degrees: the shade would lie beside the things
    std::vector<unsigned char> texels(static_cast<std::size_t>(size) - sizeof(head));
    if (stream.read(texels.data(), static_cast<unsigned int>(texels.size())) != texels.size()) return "cut off";

    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_sunShade.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(head.width, head.height, D3DFMT_G16R16, 1, D3DUSAGE_DYNAMIC, 0));
    dx9rend::textureManagerSwapManaged(managed);
    IDirect3DTexture9* const target = g_sunShade.texture ? static_cast<IDirect3DTexture9*>(g_sunShade.texture->baseTexture) : 0;
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return "no texture";
    const std::size_t row = static_cast<std::size_t>(head.width) * 4;
    for (int z = 0; z < head.height; ++z)
        std::memcpy(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(z) * rect.Pitch, &texels[static_cast<std::size_t>(z) * row], row);
    target->UnlockRect(0);
    const float values[8] = { head.lowX, head.lowZ, 1.0f / head.step, head.least, head.reach, static_cast<float>(head.width), static_cast<float>(head.height), 1.0f };
    std::memcpy(g_sunShade.values, values, sizeof(values));
    return 0;
}

} // namespace

dx9rend::EngineTexture* enhancedSunShade(float values[8])
{
    std::memset(values, 0, 8 * sizeof(float));
    Vec3 toGround;
    if (enhancedTierRealism() == 0 || !level(toGround)) return 0;
    if (g_sunShade.name != g_level.name)
    {
        g_sunShade.name = g_level.name;
        if (g_sunShade.texture) dx9rend::textureReleaseRef(g_sunShade.texture);
        const char* fault = 0;
        for (const char* const place : { "objects/sunshade/", "common/sunshade/" })
        {
            bool found = false;
            fault = readSunShade(place + g_level.name + ".sunshade", toGround, found);
            if (!fault || found) break;
        }
        if (fault && g_sunShade.texture) dx9rend::textureReleaseRef(g_sunShade.texture);
        ::renddx9abi::logf("[enhanced light] sun shadow map of %s: %s", g_level.name.c_str(), fault ? fault : "read");
    }
    if (!g_sunShade.texture) return 0;
    std::memcpy(values, g_sunShade.values, sizeof(g_sunShade.values));
    return g_sunShade.texture;
}

dx9rend::EngineTexture* enhancedFarShade(float values[12])
{
    std::memset(values, 0, 12 * sizeof(float));
    Vec3 toGround;
    if (::bf2gfx11::enhanced::get().farShade.load(std::memory_order_relaxed) == 0 || !level(toGround)) return 0;
    dx9rend::EngineTexture* const map = enhancedSunShade(values);
    if (!map) return 0;
    values[8] = -toGround.x;
    values[9] = -toGround.y;
    values[10] = -toGround.z;
    return map;
}

namespace {

struct GroundShadow
{
    dx9rend::EngineTexture* texture = 0;
    std::string name;                   // level that was looked for, also when it has no file
    float values[8] = {};
    unsigned int serial = 0;            // counts the maps that were read
    int skip = 0;                       // lightMapDetail when it was read: the texture starts this many levels below the file
} g_groundShadow;                       // draw thread only

struct GroundShadowHead                 // the first 48 bytes of the file
{
    char magic[8];
    std::int32_t width, height;
    float lowX, lowZ, step, toSun[3], unused[2];
};
static_assert(sizeof(GroundShadowHead) == 48, "file format");

// 0 when the file fits, else the reason for the log. `found` tells apart a level without a file, which is no fault.
const char* readGroundShadow(const std::string& path, const Vec3& toGround, int skip, bool& found)
{
    ::renddx9abi::EngineStream stream;
    found = stream.open(path, 2, 0, 0);
    if (!found) return "no file";
    GroundShadowHead head;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, "SUNGRD01", 8) != 0) return "not a ground shadow map";
    if (head.width < 64 || head.height < 64 || head.width > 16384 || head.height > 16384) return "bad size";
    if (static_cast<long long>(size) != 48LL + static_cast<long long>(head.width) * head.height) return "cut off";
    for (const float v : { head.lowX, head.lowZ, head.step, head.toSun[0], head.toSun[1], head.toSun[2] }) if (!std::isfinite(v)) return "bad numbers";
    if (head.step < 0.025f || head.step > 64.0f) return "bad numbers";
    if (-(head.toSun[0] * toGround.x + head.toSun[1] * toGround.y + head.toSun[2] * toGround.z) < 0.995f) return "made for another sun";
    int width = head.width, height = head.height;
    std::vector<unsigned char> texels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    if (stream.read(texels.data(), static_cast<unsigned int>(texels.size())) != texels.size()) return "cut off";

    // The next level in the same memory: each texel is the mean of four, and it is written in front of those that are still to be read.
    const auto halve = [&]()
    {
        const int nextWidth = (std::max)(width / 2, 1), nextHeight = (std::max)(height / 2, 1);
        for (int z = 0; z < nextHeight; ++z)
        {
            const std::size_t row = static_cast<std::size_t>((std::min)(2 * z, height - 1)) * width, below = static_cast<std::size_t>((std::min)(2 * z + 1, height - 1)) * width;
            for (int x = 0; x < nextWidth; ++x)
            {
                const int left = (std::min)(2 * x, width - 1), right = (std::min)(2 * x + 1, width - 1);
                texels[static_cast<std::size_t>(z) * nextWidth + x] = static_cast<unsigned char>((texels[row + left] + texels[row + right] + texels[below + left] + texels[below + right] + 2) / 4);
            }
        }
        width = nextWidth;
        height = nextHeight;
    };
    for (int i = 0; i < skip; ++i) halve();
    const float across = static_cast<float>(width), deep = static_cast<float>(height);

    unsigned int levels = 1;
    for (int side = (std::max)(width, height); side > 1; side /= 2) ++levels;
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_groundShadow.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_A8, levels, D3DUSAGE_DYNAMIC, 0));
    dx9rend::textureManagerSwapManaged(managed);
    IDirect3DTexture9* const target = g_groundShadow.texture ? static_cast<IDirect3DTexture9*>(g_groundShadow.texture->baseTexture) : 0;
    if (!target) return "no texture";
    for (unsigned int l = 0; l < levels; ++l)
    {
        D3DLOCKED_RECT rect;
        if (FAILED(target->LockRect(l, &rect, 0, D3DLOCK_DISCARD))) return "no texture";
        for (int z = 0; z < height; ++z)
            std::memcpy(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(z) * rect.Pitch, &texels[static_cast<std::size_t>(z) * width], static_cast<std::size_t>(width));
        target->UnlockRect(l);
        halve();
    }
    const float values[8] = { head.lowX, head.lowZ, 1.0f / (head.step * static_cast<float>(head.width)), 1.0f / (head.step * static_cast<float>(head.height)), across, deep, 1.0f, 0.0f };
    std::memcpy(g_groundShadow.values, values, sizeof(values));
    return 0;
}

} // namespace

dx9rend::EngineTexture* enhancedGroundShadow(float values[8])
{
    std::memset(values, 0, 8 * sizeof(float));
    Vec3 toGround;
    if (::bf2gfx11::enhanced::get().groundShadows.load(std::memory_order_relaxed) == 0 || enhancedTierYear() < 2026 || !level(toGround)) return 0;
    const int skip = (std::min)((std::max)(::bf2gfx11::enhanced::get().lightMapDetail.load(std::memory_order_relaxed), 0), 2);
    if (g_groundShadow.name != g_level.name || g_groundShadow.skip != skip)
    {
        g_groundShadow.name = g_level.name;
        g_groundShadow.skip = skip;
        if (g_groundShadow.texture) dx9rend::textureReleaseRef(g_groundShadow.texture);
        const char* fault = 0;
        for (const char* const place : { "objects/sunshade/", "common/sunshade/" })
        {
            bool found = false;
            fault = readGroundShadow(place + g_level.name + ".sunground", toGround, skip, found);
            if (!fault || found) break;
        }
        if (fault && g_groundShadow.texture) dx9rend::textureReleaseRef(g_groundShadow.texture);
        if (!fault) ++g_groundShadow.serial;
        ::renddx9abi::logf("[enhanced light] ground shadows of %s: %s", g_level.name.c_str(), fault ? fault : "read");
    }
    if (!g_groundShadow.texture) return 0;
    std::memcpy(values, g_groundShadow.values, sizeof(g_groundShadow.values));
    return g_groundShadow.texture;
}

unsigned int enhancedGroundShadowSerial() { return g_groundShadow.serial; }

int enhancedGroundShadowSkip() { return g_groundShadow.skip; }

namespace {

struct BounceMap
{
    dx9rend::EngineTexture* texture = 0;
    std::string name;                   // level that was looked for, also when it has no file
    float place[kBouncePlaceFloats] = {};
    float lamps[3] = {};                // night: SinglePointColor that the file was made with, by day 0
    int fine = 0;                       // 1 = looked for NAME.bounce2 first, 2 = for NAME.bounce3 and then NAME.bounce2
    unsigned int number = 0;            // g_levelNumber when the files were looked for
} g_bounceMap;                          // draw thread only

struct BounceHead                       // the first 100 bytes of the file
{
    char magic[8];
    std::int32_t nx, nz, layers;
    float lowX, lowZ, step, first, stretch, growth, most[3], ground, groundStep, light[9];
};
static_assert(sizeof(BounceHead) == 100, "file format");

struct GroundHead                      // the first 44 bytes of NAME.groundlight, the light on the ground itself
{
    char magic[8];
    std::int32_t nx, nz, fine;          // the points of the bounce file it belongs to, and how many points it has in place of one, in each direction
    float lowX, lowZ, step, most[3];
};
static_assert(sizeof(GroundHead) == 44, "file format");
const int kGroundFine = 4;              // OBF2_GROUND_FINE in OpenBF2_BounceMap.hlsli

// 0 when there is one that fits, else the reason for the log. out: the sky of all points, then what comes back.
const char* readGroundLight(const std::string& path, const BounceHead& bounce, std::vector<unsigned char>& out)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(path, 2, 0, 0)) return "no file";
    GroundHead head;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, "GROUND01", 8) != 0) return "not a ground light file";
    if (head.nx != bounce.nx || head.nz != bounce.nz || head.fine != kGroundFine || head.lowX != bounce.lowX || head.lowZ != bounce.lowZ || head.step != bounce.step) return "made for another bounce file";
    for (int i = 0; i < 3; ++i)
        if (!(std::fabs(head.most[i] - bounce.most[i]) <= 0.01f * bounce.most[i])) return "made for another bounce file";
    if (bounce.layers < kGroundFine || bounce.nz * 8 > 16384) return "too large";
    const std::size_t bytes = static_cast<std::size_t>(head.nx) * head.nz * (kGroundFine * kGroundFine * 2);
    if (static_cast<unsigned long long>(size) != sizeof(head) + bytes) return "cut off";
    out.resize(bytes);
    if (stream.read(out.data(), static_cast<unsigned int>(bytes)) == bytes) return 0;
    out.clear();
    return "cut off";
}

// toGround all 0 = a night level: only lamps may have made that light, and the direction in the file must be 0/0/0 too. The files before v4 were calculated with a sun by mistake.
bool anotherSun(const float* toSun, const Vec3& toGround)      // three numbers
{
    if (toGround.x == 0.0f && toGround.y == 0.0f && toGround.z == 0.0f) return toSun[0] != 0.0f || toSun[1] != 0.0f || toSun[2] != 0.0f;
    return -(toSun[0] * toGround.x + toSun[1] * toGround.y + toSun[2] * toGround.z) < 0.995f;
}

// The file of a night level has no sun (anotherSun). The three numbers after the direction, by day the colour of the sun, are SinglePointColor as the file was made with.
void keepLamps(const BounceHead& head)
{
    const bool night = head.light[0] == 0.0f && head.light[1] == 0.0f && head.light[2] == 0.0f;
    for (int i = 0; i < 3; ++i) g_bounceMap.lamps[i] = night && std::isfinite(head.light[3 + i]) ? head.light[3 + i] : 0.0f;
}

// The game changes the colour of the lamps while it runs (LightManager::updateExpansionLighting, night vision): what ground and walls throw back changes with it.
// The files hold the light of the lamps only.
void followLamps(float* place)      // kBouncePlaceFloats numbers
{
    const Vec3 now = g_LightManager->getSinglePointColor();
    const float live[3] = { now.x, now.y, now.z };
    for (int i = 0; i < 3; ++i)
        if (g_bounceMap.lamps[i] > 0.01f) place[8 + i] *= (std::min)((std::max)(live[i] / g_bounceMap.lamps[i], 0.0f), 20.0f);
}

// 0 when the file fits, else the reason for the log. `found` tells apart a level without a file, which is no fault. groundPath = the file of the ground, groundFault = why it is not used, or 0.
const char* readBounceMap(const std::string& path, const std::string& groundPath, const Vec3& toGround, bool& found, const char*& groundFault)
{
    ::renddx9abi::EngineStream stream;
    found = stream.open(path, 2, 0, 0);
    if (!found) return "no file";
    BounceHead head;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, "BOUNCE01", 8) != 0) return "not a bounce light file";
    if (head.nx < 8 || head.nz < 8 || head.layers < 2 || head.layers > 32 || head.nx > 8192 || head.nz > 4096 || head.nx * head.layers > 16384) return "bad size";
    const std::size_t flat = static_cast<std::size_t>(head.nx) * head.nz, points = flat * head.layers;
    if (static_cast<unsigned long long>(size) != sizeof(head) + 2ULL * flat + 11ULL * points) return "cut off";
    for (const float v : { head.lowX, head.lowZ, head.step, head.first, head.stretch, head.growth, head.most[0], head.most[1], head.most[2], head.ground, head.groundStep, head.light[0], head.light[1], head.light[2] })
        if (!std::isfinite(v)) return "bad numbers";
    if (head.step < 0.1f || head.stretch <= 0.0f || head.growth <= 0.0f) return "bad numbers";
    if (anotherSun(head.light, toGround)) return toGround.y == 0.0f ? "made with a sun, but this is a night level" : "made for another sun";
    std::vector<unsigned char> data(static_cast<std::size_t>(size) - sizeof(head));
    if (stream.read(data.data(), static_cast<unsigned int>(data.size())) != data.size()) return "cut off";
    const unsigned char* const ground = data.data();                    // 2 bytes for each point of the ground, low byte first
    const unsigned char* const sky = ground + 2 * flat;                 // 4
    const unsigned char* const back = sky + 4 * points;                 // 4
    const unsigned char* const turn = back + 4 * points;                // 2
    const unsigned char* const walls = turn + 2 * points;               // 1

    std::vector<unsigned char> fine;
    groundFault = readGroundLight(groundPath, head, fine);
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_bounceMap.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(head.nx * head.layers, head.nz * (fine.empty() ? 4 : 8), D3DFMT_A8R8G8B8, 1, D3DUSAGE_DYNAMIC, 0));
    dx9rend::textureManagerSwapManaged(managed);
    IDirect3DTexture9* const target = g_bounceMap.texture ? static_cast<IDirect3DTexture9*>(g_bounceMap.texture->baseTexture) : 0;
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return "no texture";
    unsigned char* const bits = static_cast<unsigned char*>(rect.pBits);
    const auto put = [&](int block, int layer, int x, int z, unsigned char r, unsigned char g, unsigned char b, unsigned char a)
    {
        unsigned char* const out = bits + static_cast<std::ptrdiff_t>(block * head.nz + z) * rect.Pitch + (static_cast<std::ptrdiff_t>(layer) * head.nx + x) * 4;
        out[0] = b; out[1] = g; out[2] = r; out[3] = a;                 // A8R8G8B8 in memory
    };
    for (int layer = 0; layer < head.layers; ++layer)
        for (int z = 0; z < head.nz; ++z)
            for (int x = 0; x < head.nx; ++x)
            {
                const std::size_t here = static_cast<std::size_t>(z) * head.nx + x, i = static_cast<std::size_t>(layer) * flat + here;
                put(0, layer, x, z, sky[4 * i], sky[4 * i + 1], sky[4 * i + 2], sky[4 * i + 3]);
                put(1, layer, x, z, back[4 * i], back[4 * i + 1], back[4 * i + 2], back[4 * i + 3]);
                put(2, layer, x, z, turn[2 * i], turn[2 * i + 1], walls[i], 0);
                put(3, layer, x, z, ground[2 * here + 1], ground[2 * here], 0, 0);      // the shader reads the first picture only
            }
    if (!fine.empty())
    {
        const int width = head.nx * kGroundFine, height = head.nz * kGroundFine;
        const unsigned char* const seen = fine.data();
        const unsigned char* const thrown = seen + static_cast<std::size_t>(width) * height;
        for (int z = 0; z < height; ++z)
        {
            unsigned char* const row = bits + static_cast<std::ptrdiff_t>(4 * head.nz + z) * rect.Pitch;
            std::memset(row, 0, static_cast<std::size_t>(head.nx) * head.layers * 4);
            for (int x = 0; x < width; ++x)
            {
                const std::size_t i = static_cast<std::size_t>(z) * width + x;
                row[4 * x + 2] = seen[i];
                row[4 * x + 1] = thrown[i];
            }
        }
    }
    target->UnlockRect(0);
    const float place[16] = { head.lowX, head.lowZ, 1.0f / head.step, fine.empty() ? 1.0f : 3.0f, static_cast<float>(head.nx), static_cast<float>(head.nz), static_cast<float>(head.layers), head.first,
                              head.most[0], head.most[1], head.most[2], head.stretch, head.ground, head.groundStep * 65535.0f, head.growth, 0.0f };
    std::memset(g_bounceMap.place, 0, sizeof(g_bounceMap.place));
    std::memcpy(g_bounceMap.place, place, sizeof(place));
    g_bounceMap.place[16] = 1.0f / static_cast<float>(head.nx * head.layers);
    g_bounceMap.place[17] = 1.0f / static_cast<float>(head.nz * (fine.empty() ? 4 : 8));
    keepLamps(head);
    return 0;
}

struct FineHead                         // NAME.bounce2: the head of a bounce file with another magic, this, and then the whole picture, ready to use (A8R8G8B8 as it lies in memory)
{
    std::int32_t width, height, ground, blocksAt;   // ground = 1: the picture has the light on the ground itself; blocksAt = row where the picture of the blocks starts
    float low[3], block;                            // lowest corner of the blocks in the world, metres on a side
    std::int32_t many[3], across;                   // blocks in x, y (up) and z; layers of blocks that lie side by side in their picture
};
static_assert(sizeof(FineHead) == 48, "file format");

// The same as readBounceMap for NAME.bounce2, or for NAME.bounce3 with directions = true: the same file with two more rows of pictures in each block (OpenBF2_BounceFine.hlsli).
const char* readBounceFine(const std::string& path, bool directions, const Vec3& toGround, bool& found)
{
    ::renddx9abi::EngineStream stream;
    found = stream.open(path, 2, 0, 0);
    if (!found) return "no file";
    BounceHead head;
    FineHead more;
    const int size = stream.getSize();
    if (size < static_cast<int>(sizeof(head) + sizeof(more)) || stream.read(&head, sizeof(head)) != sizeof(head) || std::memcmp(head.magic, directions ? "BOUNCE03" : "BOUNCE02", 8) != 0 || stream.read(&more, sizeof(more)) != sizeof(more))
        return "not a fine bounce light file";
    if (more.width < 64 || more.height < 64 || more.width > 16384 || more.height > 8192 || head.nx < 8 || head.nz < 8 || head.layers < 2 || head.layers > 32) return "bad size";      // higher: the shader could miss the middle of a row where it reads whole numbers
    const int rows = more.ground == 1 ? 8 : 4;
    if (head.nx > more.width / head.layers || head.nz > more.height / rows) return "bad size";
    if (more.many[0] < 1 || more.many[1] < 1 || more.many[2] < 1 || more.across < 1 || more.many[0] > more.width / more.across || more.many[1] > 1024 || more.many[2] > 8192 ||
        more.blocksAt < head.nz * rows || more.blocksAt > more.height - more.many[2] * ((more.many[1] + more.across - 1) / more.across)) return "bad size";
    const std::size_t line = static_cast<std::size_t>(more.width) * 4, bytes = line * more.height;
    if (static_cast<unsigned long long>(size) != sizeof(head) + sizeof(more) + static_cast<unsigned long long>(bytes)) return "cut off";
    for (const float v : { head.lowX, head.lowZ, head.step, head.first, head.stretch, head.growth, head.most[0], head.most[1], head.most[2], head.ground, head.groundStep, head.light[0], head.light[1], head.light[2],
                           more.low[0], more.low[1], more.low[2], more.block })
        if (!std::isfinite(v)) return "bad numbers";
    if (head.step < 0.1f || head.stretch <= 0.0f || head.growth <= 0.0f || more.block < 0.1f) return "bad numbers";
    if (anotherSun(head.light, toGround)) return toGround.y == 0.0f ? "made with a sun, but this is a night level" : "made for another sun";
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_bounceMap.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(more.width, more.height, D3DFMT_A8R8G8B8, 1, D3DUSAGE_DYNAMIC, 0));
    dx9rend::textureManagerSwapManaged(managed);
    IDirect3DTexture9* const target = g_bounceMap.texture ? static_cast<IDirect3DTexture9*>(g_bounceMap.texture->baseTexture) : 0;
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return "no texture";
    std::vector<unsigned char> some(line * 64);         // 64 rows at a time: no second copy of the whole picture in memory
    bool whole = true;
    for (int row = 0; row < more.height && whole; row += 64)
    {
        const int many = (std::min)(64, more.height - row);
        const unsigned int want = static_cast<unsigned int>(line * many);
        whole = stream.read(some.data(), want) == want;
        for (int i = 0; i < many && whole; ++i)
            std::memcpy(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(row + i) * rect.Pitch, some.data() + line * i, line);
    }
    target->UnlockRect(0);
    if (!whole) return "cut off";
    const float place[kBouncePlaceFloats] = {
        head.lowX, head.lowZ, 1.0f / head.step, more.ground == 1 ? 3.0f : 1.0f, static_cast<float>(head.nx), static_cast<float>(head.nz), static_cast<float>(head.layers), head.first,
        head.most[0], head.most[1], head.most[2], head.stretch, head.ground, head.groundStep * 65535.0f, head.growth, 0.0f,
        1.0f / static_cast<float>(more.width), 1.0f / static_cast<float>(more.height), directions ? 9.0f : 1.0f, static_cast<float>(more.blocksAt), more.low[0], more.low[1], more.low[2], 1.0f / more.block,
        static_cast<float>(more.many[0]), static_cast<float>(more.many[1]), static_cast<float>(more.many[2]), static_cast<float>(more.across) };
    std::memcpy(g_bounceMap.place, place, sizeof(place));
    keepLamps(head);
    return 0;
}

} // namespace

// The light files of this level are in use.
static bool bounceFileRead() { return g_bounceMap.texture && g_bounceMap.name == g_level.name && ::bf2gfx11::enhanced::get().globalLight.load(std::memory_order_relaxed) != 0; }

dx9rend::EngineTexture* enhancedBounceMap(float place[kBouncePlaceFloats])
{
    std::memset(place, 0, kBouncePlaceFloats * sizeof(float));
    Vec3 toGround;
    if (enhancedTierRealism() == 0 || ::bf2gfx11::enhanced::get().globalLight.load(std::memory_order_relaxed) == 0) return 0;
    const bool day = level(toGround), night = enhancedNightOn();       // level() finds the name of the level too
    if (night)
    {
        if (!g_LightManager || !g_LightManager->getSkyLight()) return 0;
        toGround.x = toGround.y = toGround.z = 0.0f;
    }
    else if (!day) return 0;
    const int wantFine = ::bf2gfx11::enhanced::get().bounceFine.load(std::memory_order_relaxed) == 0 ? 0 : ::bf2gfx11::enhanced::get().bounceDirections.load(std::memory_order_relaxed) ? 2 : 1;
    // A frame drawn while the level loads can ask before client_dx12.zip of the level is there: look again when the level is loaded.
    const bool again = !g_bounceMap.texture && g_bounceMap.number != g_level.number;
    if (g_bounceMap.name != g_level.name || g_bounceMap.fine != wantFine || again)
    {
        g_bounceMap.number = g_level.number;
        g_bounceMap.name = g_level.name;
        g_bounceMap.fine = wantFine;
        if (g_bounceMap.texture) dx9rend::textureReleaseRef(g_bounceMap.texture);
        const char* fault = 0;
        const char* groundFault = 0;
        bool fineRead = false;
        for (int kind = wantFine; kind > 0 && !fineRead; --kind)
        {
            for (const std::string where : { "objects/bounce/", "common/bounce/" })
            {
                bool found = false;
                fault = readBounceFine(where + g_level.name + (kind == 2 ? ".bounce3" : ".bounce2"), kind == 2, toGround, found);
                if (!fault || found) break;
            }
            if (fault && g_bounceMap.texture) dx9rend::textureReleaseRef(g_bounceMap.texture);
            fineRead = !fault;
            ::renddx9abi::logf("[enhanced light] fine bounce light of %s%s: %s", g_level.name.c_str(), kind == 2 ? " with more directions" : "", fault ? fault : "read");
        }
        if (!fineRead) for (const std::string where : { "objects/bounce/", "common/bounce/" })
        {
            bool found = false;
            fault = readBounceMap(where + g_level.name + ".bounce", where + g_level.name + ".groundlight", toGround, found, groundFault);
            if (!fault || found) break;
        }
        if (fault && g_bounceMap.texture) dx9rend::textureReleaseRef(g_bounceMap.texture);
        ::renddx9abi::logf("[enhanced light] bounce light of %s: %s", g_level.name.c_str(), fault ? fault : "read");
        if (!fault) ::renddx9abi::logf("[enhanced light] light on the ground of %s: %s", g_level.name.c_str(), groundFault ? groundFault : "read");
    }
    if (!g_bounceMap.texture) return 0;
    std::memcpy(place, g_bounceMap.place, sizeof(g_bounceMap.place));
    if (night)                                                  // OBF2_NightBounce
    {
        const Vec3 before = { place[8], place[9], place[10] };
        followLamps(place);
        const Vec3 now = { place[8], place[9], place[10] };
        place[15] = enhancedObjectBounce() * brightness(now) / (std::max)(brightness(before), 1e-4f);        // light of the lamps in new light maps
        if (::bf2gfx11::enhanced::get().bumpLight.load(std::memory_order_relaxed)) place[3] += 1.0f;         // OBF2_NightWallBumps
        return g_bounceMap.texture;
    }
    if (::bf2gfx11::enhanced::get().bumpLight.load(std::memory_order_relaxed)) place[3] += 1.0f;
    if (place[18] > 6.0f || (place[18] > 0.5f && ::bf2gfx11::enhanced::get().bounceSky.load(std::memory_order_relaxed))) place[18] += 2.775f;     // fitted on five maps against traced light; only for the fine points. NAME.bounce3 is made for this rule
    float gain[3];
    whiteBalance(g_level.light->v, (std::max)(-toGround.y, 0.05f), gain);
    const Vec3 raw = { place[8], place[9], place[10] };
    for (int i = 0; i < 3; ++i) place[8 + i] *= gain[i];        // the file was made with the numbers of the study
    const Vec3 shown = { place[8], place[9], place[10] };
    place[15] = enhancedObjectBounce() * brightness(shown) / (std::max)(brightness(raw), 1e-4f);        // and so were the new light maps
    return g_bounceMap.texture;
}

std::string enhancedLevelName() { return levelName(); }

unsigned int enhancedLevelNumber() { return g_levelNumber.load(std::memory_order_acquire); }

} } }
#endif
