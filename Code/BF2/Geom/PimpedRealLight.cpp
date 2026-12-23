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
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; }     // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;                // ModuleGeom.cpp

namespace {

float brightness(const Vec3& c) { return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z; }
float between(float low, float high, float v) { const float t = (std::min)(1.0f, (std::max)(0.0f, (v - low) / (high - low))); return t * t * (3.0f - 2.0f * t); }

// Light of each map, from a study of its sky, its fog and the height of its sun. Linear: sun * height + sky = 1 on open flat ground.
struct MapLight
{
    const char* map;                    // folder of the level, small letters
    float v[20];                        // sun, sky (rgb) | optical depth on the way to the sun, size of the fog droplets | fog: sun, rest light level, 5 degrees up, 20 degrees up (rgb)
};
const MapLight kMaps[] = {
#include "PimpedRealMaps.inl"
};
const char* const kNight[] = { "devils_perch", "leviathan", "night_flight" };       // the numbers are for a sun: at night everything stays as it is
const char kOther[] = "gulf_of_oman";   // for maps that the study does not know: a clear day

struct Level
{
    const void* sky = 0;                // the sun of the level: another level has another one
    unsigned counter = 0;
    std::string name;
    const MapLight* light = 0;          // 0 = night, or no level
    float fogScale = 1.0f;
    float lift = 0.37f;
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
    if (g_level.sky != sun || (++g_level.counter & 63u) == 0)
    {
        const std::string name = levelName();
        if (g_level.sky != sun || name != g_level.name)
        {
            g_level.sky = sun;
            g_level.name = name;
            const MapLight* light = find(name);
            g_level.fogScale = 1.0f;
            if (!light)
            {
                light = find(kOther);
                float range[4], fog[4];
                dx9rend::raShaderConstantsGetFog(range, fog);
                g_level.fogScale = std::pow((std::max)(brightness(Vec3{ fog[0], fog[1], fog[2] }), 0.01f) / 0.72f, 1.257f);     // as bright as the fog of the map
            }
            // [CHOSEN] What the light maps hold in blue where no sky is seen. Measured on two maps.
            g_level.lift = name == "mashtuur_city" ? 0.395f : name == "dragon_valley" ? 0.345f : 0.37f;
            for (const char* const night : kNight) if (name == night) light = 0;
            g_level.light = light;
            ::renddx9abi::logf("[pimped light] map %s: %s, fog x %.2f", name.c_str(), !light ? "night, the light stays as it is" : find(name) ? "own values" : "not in the table, a clear day", g_level.fogScale);
        }
    }
    if (!g_level.light || brightness(g_LightManager->getStaticSunColor()) < 0.02f) return false;       // looked at each time: a level sets its sun after the sun object is there
    toGround = sun->getDirection();
    return true;
}

} // namespace

bool pimpedRealSurfaces(float out[12])
{
    const ::bf2gfx11::pimped::Switches& on = ::bf2gfx11::pimped::get();
    if (on.realLight.load(std::memory_order_relaxed) == 0 || pimpedTierRealism() == 0) return false;
    if (!dx9rend::g_Renderer || static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isExpansionPack()) return false;      // the shaders of the expansion do not have it yet
    Vec3 direction;
    if (!level(direction)) return false;
    const float* const v = g_level.light->v;
    for (int i = 0; i < 3; ++i) { out[i] = v[i]; out[4 + i] = v[3 + i]; }
    out[3] = (std::min)((std::max)(on.realLightStrength.load(std::memory_order_relaxed), 0.0f), 1.0f);
    out[7] = (std::max)(-direction.y, 0.05f);
    out[8] = g_level.lift;
    out[9] = (std::min)((std::max)(on.realLightContrast.load(std::memory_order_relaxed), 1.0f), 2.5f) / 2.2f;
    out[10] = 0.25f;                  // [CHOSEN] what the ground throws back of the sunlight: soil and grass 0.15 to 0.30
    out[11] = 0.0f;
    return out[3] > 0.0f;
}

bool pimpedRealFog(float out[16])
{
    std::memset(out, 0, 16 * sizeof(float));
    Vec3 direction;
    if (pimpedTierRealism() == 0 || !level(direction)) return false;
    const float* const v = g_level.light->v;
    for (int row = 0; row < 4; ++row)
        for (int i = 0; i < 3; ++i) out[row * 4 + i] = v[8 + row * 3 + i] * g_level.fogScale;
    out[3] = v[6];
    out[7] = v[7];
    out[11] = 1.0f;                     // the values are there
    return true;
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
std::atomic<const void*> g_mapOwner{ 0 };        // the light manager whose baked shadow map belongs to the present level, 0 = none yet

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

void pimpedGroundShadeReady(bool ready)
{
    g_mapOwner.store(ready ? static_cast<const void*>(g_LightManager) : 0, std::memory_order_release);
}

dx9rend::EngineTexture* pimpedGroundShade(float& extent)
{
    extent = 0.0f;
    const void* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!sky || g_mapOwner.load(std::memory_order_acquire) != static_cast<const void*>(g_LightManager)) return 0;      // the light manager reads its map without a check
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
