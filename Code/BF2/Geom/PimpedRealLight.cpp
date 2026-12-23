// [CHOSEN, not recovered] See PimpedRealLight.h.
#ifdef BF2_IMAGE_RENDDX9
#include "PimpedRealLight.h"
#include "PimpedShaderRedirect.h"
#include "XpLightManager.h"
#include "Terrain.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Physics/HeightmapCluster.h"
#include "../Platform/Gfx11/PimpedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/IRenderer.h"              // isExpansionPack
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"       // classManager
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; }     // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;                // ModuleGeom.cpp

namespace {

float brightness(const Vec3& c) { return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z; }
float between(float low, float high, float v) { const float t = (std::min)(1.0f, (std::max)(0.0f, (v - low) / (high - low))); return t * t * (3.0f - 2.0f * t); }

// One colour of the map. `map` = what the map set, `ours` = what we set. When the game sets a new one (next level), the value is neither and becomes the new `map`.
struct Colour
{
    Vec3 map, ours;
    bool changed = false;
    // Returns true when `now` must be written.
    bool next(Vec3& now, float factor)
    {
        if (!changed || std::memcmp(&now, &ours, sizeof(Vec3)) != 0) map = now;
        const bool on = factor != 1.0f;
        Vec3 want = map;
        if (on) { want.x *= factor; want.y *= factor; want.z *= factor; }
        const bool write = std::memcmp(&now, &want, sizeof(Vec3)) != 0;
        changed = on;
        ours = want;
        now = want;
        return write;
    }
};
Colour g_colours[8];                    // draw thread only
float g_sky = 1.0f;

// The sun and the sky of a clear day: 111,000 lux from the sun, 20,000 lux in the shade. The maps have about 2 to 1 in place of 5 to 1. The picture has no exposure control yet, so this goes
// a part of the way: open ground in the sun keeps about its brightness and the shade gets darker. A map whose own sun is weak against its sky is an overcast one: there the light gets softer.
const float kSunnySun = 0.15f, kSunnySky = -0.28f;          // change of the light at strength 1
const float kOvercastSun = -0.20f, kOvercastSky = 0.08f;

} // namespace

float pimpedRealLightSky() { return g_sky; }

void pimpedRealLightTick()
{
    static bool used = false;           // was on at least once: the colours may have to go back
    const ::bf2gfx11::pimped::Switches& on = ::bf2gfx11::pimped::get();
    const bool wanted = ::bf2gfx11::active() && on.realLight.load(std::memory_order_relaxed) != 0 && pimpedTierRealism() != 0;
    if (!wanted && !used) return;
    if (!g_LightManager || !g_LightManager->getSkyLight() || !g_Terrain || !dx9rend::g_Renderer) return;             // no level: getSunColor would read a null pointer
    if (static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isExpansionPack()) return;                           // night maps blend these colours by themselves
    used = true;
    LightManager& light = *g_LightManager;
    Terrain& ground = *terrain();

    Vec3 groundSun, groundSky;
    ground.getSunColor(&groundSun);
    ground.getGIColorTimes2(&groundSky);
    // Which kind of day the map shows. From the colours of the map, never from ours.
    const Vec3 mapSun = g_colours[0].changed && std::memcmp(&groundSun, &g_colours[0].ours, sizeof(Vec3)) == 0 ? g_colours[0].map : groundSun;
    const Vec3 mapSky = g_colours[1].changed && std::memcmp(&groundSky, &g_colours[1].ours, sizeof(Vec3)) == 0 ? g_colours[1].map : groundSky;
    const float sunny = between(0.7f, 1.3f, brightness(mapSun) / (std::max)(brightness(mapSky), 0.01f));
    const float strength = wanted ? on.realLightStrength.load(std::memory_order_relaxed) : 0.0f;
    const float sun = 1.0f + strength * (kOvercastSun + (kSunnySun - kOvercastSun) * sunny);
    const float sky = 1.0f + strength * (kOvercastSky + (kSunnySky - kOvercastSky) * sunny);
    g_sky = sky;

    bool any = false;
    if (g_colours[0].next(groundSun, sun)) { ground.setSunColor(groundSun.x, groundSun.y, groundSun.z); ground.getSunColor(&g_colours[0].ours); any = true; }     // the getter gives the rounded value
    if (g_colours[1].next(groundSky, sky)) { ground.setGIColor(groundSky.x, groundSky.y, groundSky.z); ground.getGIColorTimes2(&g_colours[1].ours); any = true; }
    Vec3 c = light.getStaticSunColor();   if (g_colours[2].next(c, sun)) { light.setStaticSunColor(c); any = true; }       // houses, trunks
    c = light.getStaticSkyColor();        if (g_colours[3].next(c, sky)) { light.setStaticSkyColor(c); any = true; }
    c = light.getTreeSunColor();          if (g_colours[4].next(c, sun)) { light.setTreeSunColor(c); any = true; }         // leaves
    c = light.getTreeAmbientColor();      if (g_colours[5].next(c, sky)) { light.setTreeAmbientColor(c); any = true; }
    c = light.getSunColor();              if (g_colours[6].next(c, sun)) { light.setSunColor(c); any = true; }             // vehicles, soldiers, weapons
    c = light.getAmbientColor();          if (g_colours[7].next(c, sky)) { light.setAmbientColor(c); any = true; }         // soldiers (vehicles: pimpedRealLightSky)
    if (any)
        ::renddx9abi::logf("[pimped light] sunny %.2f: sun x %.3f, sky x %.3f (ground sun %.3f %.3f %.3f, sky %.3f %.3f %.3f)", sunny, sun, sky, groundSun.x, groundSun.y, groundSun.z,
                           groundSky.x, groundSky.y, groundSky.z);
    if (!wanted) used = false;          // everything is back
}

void pimpedFogLight(float sun[4], float sky[4])
{
    for (int i = 0; i < 4; ++i) sun[i] = sky[i] = 0.5f;
    if (!g_LightManager || !g_LightManager->getSkyLight()) return;
    const Vec3 a = g_colours[2].changed ? g_colours[2].map : g_LightManager->getStaticSunColor(), b = g_colours[3].changed ? g_colours[3].map : g_LightManager->getStaticSkyColor();
    const float la = (std::max)(brightness(a), 0.01f), lb = (std::max)(brightness(b), 0.01f);
    const float share = (std::min)(0.65f, (std::max)(0.15f, la / (la + 1.6f * lb)));      // how much of the light in the fog comes straight from the sun: about one half on a sunny map
    sun[0] = share * a.x / la; sun[1] = share * a.y / la; sun[2] = share * a.z / la; sun[3] = share;
    sky[0] = (1.0f - share) * b.x / lb; sky[1] = (1.0f - share) * b.y / lb; sky[2] = (1.0f - share) * b.z / lb; sky[3] = 1.0f - share;
}

namespace {

std::uint16_t half(float v)             // for values that are 0 or between 0.0001 and 60000
{
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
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
    int failedSize = 0;
} g_shade;                              // draw thread only

const world::IHeightmapCluster* cluster()
{
    return classManager ? static_cast<const world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))) : 0;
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

dx9rend::EngineTexture* pimpedGroundShade(float& extent)
{
    extent = 0.0f;
    const void* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!sky) return 0;
    const bool look = !g_shade.texture || sky != g_shade.sky || (++g_shade.counter & 63u) == 0;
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
            ::renddx9abi::logf("[pimped light] ground shade %dx%d for the fog: %s", size, size, good ? "made" : "FAILED, the fog has no shade from things outside the picture");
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
    }
    extent = g_shade.extent;
    return g_shade.texture;
}

} } }
#endif
