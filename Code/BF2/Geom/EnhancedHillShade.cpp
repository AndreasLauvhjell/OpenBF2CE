// [CHOSEN, not recovered] See EnhancedHillShade.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedHillShade.h"
#include "EnhancedShaderRedirect.h"             // enhancedTierYear
#include "XpLightManager.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Physics/HeightmapCluster.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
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
#include <memory>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; } // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;            // ModuleGeom.cpp

namespace {

const float kStep = 4.0f;                       // metres between two places
const float kBorder = 1024.0f;                  // metres round the playable land: a low sun stands behind its mountains too
const float kDisc = 0.00465f;                   // half the width of the sun, radians
const float kNone = -1.0e9f;
const float kDeep = -2000.0f;                   // no hill

struct Hills
{
    int size = 0;                               // places on a side
    float low = 0.0f;                           // x and z of the first one
    float rise[2] = {};                         // the edge of the shade rises by rise[0] * x + rise[1] * z
    std::vector<float> lit, dark;               // heights: above `lit` the whole sun, below `dark` nothing of it
};

// Read by the threads that draw things. The last two stay alive, so a thread that has just taken the old one can finish with it.
std::atomic<const Hills*> g_hills{ 0 };
std::unique_ptr<Hills> g_keep[2];               // draw thread only, like all below
dx9rend::EngineTexture* g_texture = 0;
const void* g_sky = 0;
float g_sign[20] = {};
unsigned int g_counter = 0;

world::IHeightmapCluster* cluster()
{
    return classManager ? static_cast<world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))) : 0;
}

std::uint16_t half(float v)                     // -2000 .. 4000 metres
{
    const std::uint32_t sign = v < 0.0f ? 0x8000u : 0u;
    v = (std::min)(std::fabs(v), 60000.0f);
    if (v < 6.2e-5f) return static_cast<std::uint16_t>(sign);
    int power = 0;
    const float part = std::frexp(v, &power);   // 0.5 .. 1
    std::uint32_t bits = static_cast<std::uint32_t>(part * 2048.0f + 0.5f) - 1024u;
    std::uint32_t exponent = static_cast<std::uint32_t>(power + 14);
    if (bits >= 1024u) { bits = 0u; ++exponent; }
    return static_cast<std::uint16_t>(sign | (exponent << 10) | bits);
}

// Walks away from the sun, one row or column after the other: what shades a place comes from the row before it, a step lower.
void sweep(const std::vector<float>& ground, int size, float toSunX, float toSunZ, float tangent, std::vector<float>& out)
{
    out.assign(ground.size(), kDeep);
    const bool alongX = std::fabs(toSunX) >= std::fabs(toSunZ);
    const float main = alongX ? toSunX : toSunZ, side = (alongX ? toSunZ : toSunX) / std::fabs(main);        // places to the side per row
    const float fall = kStep * std::sqrt(1.0f + side * side) * tangent;
    const int next = main > 0.0f ? 1 : -1;                                                                   // the row nearer to the sun
    const int first = main > 0.0f ? size - 2 : 1;
    const int shift = static_cast<int>(std::floor(side));
    const float part = side - static_cast<float>(shift);
    const auto at = [&](int row, int place) { return static_cast<std::size_t>(alongX ? place : row) * size + (alongX ? row : place); };
    for (int row = first; row >= 0 && row < size; row -= next)
        for (int i = 0; i < size; ++i)
        {
            const int a = i + shift, b = a + 1;
            float above = kDeep;
            if (a >= 0 && b < size)
            {
                const std::size_t p = at(row + next, a), q = at(row + next, b);
                above = (std::max)(ground[p], out[p]) * (1.0f - part) + (std::max)(ground[q], out[q]) * part;
            }
            out[at(row, i)] = (std::max)(above - fall, kDeep);
        }
}

// True when the map fits this level now.
bool make(const world::IHeightmapCluster& heights, const Vec3& toGround)
{
    const float flat = std::sqrt(toGround.x * toGround.x + toGround.z * toGround.z);
    std::unique_ptr<Hills> fresh(new Hills);
    if (flat > 0.05f && toGround.y < -0.02f)    // a sun right overhead throws no shade from hills
    {
        const float land = 0.5f * static_cast<float>(heights.getHeightmapSize());
        if (!(land >= 128.0f)) return false;
        const float reach = land + kBorder;
        fresh->size = (std::min)(static_cast<int>(2.0f * reach / kStep), 2048);
        fresh->low = -0.5f * kStep * static_cast<float>(fresh->size - 1);
        const int size = fresh->size;
        std::vector<float> ground(static_cast<std::size_t>(size) * size);
        for (int z = 0; z < size; ++z)
            for (int x = 0; x < size; ++x)
                ground[static_cast<std::size_t>(z) * size + x] =
                    static_cast<float>(heights.getWorldScaledHeightInWorldCoords(fresh->low + kStep * static_cast<float>(x), fresh->low + kStep * static_cast<float>(z)));
        const float x = -toGround.x / flat, z = -toGround.z / flat, tangent = -toGround.y / flat;
        const float wide = kDisc * (1.0f + tangent * tangent);                    // the tangent at the upper and at the lower edge of the sun
        fresh->rise[0] = x * tangent; fresh->rise[1] = z * tangent;
        sweep(ground, size, x, z, (std::max)(tangent - wide, 0.001f), fresh->lit);
        sweep(ground, size, x, z, tangent + wide, fresh->dark);

        if (g_texture && static_cast<int>(g_texture->width) != size) dx9rend::textureReleaseRef(g_texture);
        if (!g_texture)
        {
            const int managed = dx9rend::textureManagerSwapManaged(0);
            g_texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_G16R16F, 1, D3DUSAGE_DYNAMIC, 0));
            dx9rend::textureManagerSwapManaged(managed);
        }
        IDirect3DTexture9* const target = g_texture ? static_cast<IDirect3DTexture9*>(g_texture->baseTexture) : 0;
        D3DLOCKED_RECT rect;
        if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return false;
        for (int row = 0; row < size; ++row)
        {
            std::uint16_t* out = reinterpret_cast<std::uint16_t*>(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(row) * rect.Pitch);
            for (int i = 0; i < size; ++i)
            {
                *out++ = half(fresh->lit[static_cast<std::size_t>(row) * size + i]);
                *out++ = half(fresh->dark[static_cast<std::size_t>(row) * size + i]);
            }
        }
        target->UnlockRect(0);
    }
    g_hills.store(fresh.get(), std::memory_order_release);
    g_keep[1] = std::move(g_keep[0]);
    g_keep[0] = std::move(fresh);
    return true;
}

} // namespace

const dx9rend::EngineTexture* enhancedHillShade(float (&values)[8])
{
    std::fill(values, values + 8, 0.0f);
    world::LightSource* const sun = g_LightManager ? g_LightManager->getSkyLight() : 0;
    const bool on = ::bf2gfx11::enhanced::get().hillShade.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026 && sun
        && dx9rend::g_Renderer && !static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isNightMap();        // no sun. The shaders of the expansion do not have it
    if (!on)
    {
        g_hills.store(0, std::memory_order_release);
        g_sky = 0;
        return 0;
    }
    if (sun != g_sky || (++g_counter & 63u) == 0)
    {
        const world::IHeightmapCluster* const heights = cluster();
        if (!heights) return 0;
        // Another level has other heights and another sun.
        float now[20];
        const Vec3 toGround = sun->getDirection();
        const float land = 0.5f * static_cast<float>(heights->getHeightmapSize());
        for (int i = 0; i < 16; ++i)
            now[i] = static_cast<float>(heights->getWorldScaledHeightInWorldCoords(land * (1.6f * static_cast<float>((i * 7) % 16) / 15.0f - 0.8f), land * (1.6f * static_cast<float>(i) / 15.0f - 0.8f)));
        now[16] = toGround.x; now[17] = toGround.y; now[18] = toGround.z; now[19] = land;
        if (!g_hills.load(std::memory_order_relaxed) || std::memcmp(now, g_sign, sizeof(now)) != 0)
        {
            const bool good = make(*heights, toGround);
            ::renddx9abi::logf("[enhanced light] shade of the hills %dx%d: %s", g_keep[0] ? g_keep[0]->size : 0, g_keep[0] ? g_keep[0]->size : 0, good ? "made" : "FAILED");
            if (!good) return 0;
            std::memcpy(g_sign, now, sizeof(now));
        }
        g_sky = sun;
    }
    const Hills* const hills = g_hills.load(std::memory_order_relaxed);
    if (!hills || hills->size == 0 || !g_texture) return 0;
    values[0] = 1.0f / (kStep * static_cast<float>(hills->size));                 // place in the picture = xz * [0] + [1]
    values[1] = 0.5f;
    values[2] = hills->rise[0];
    values[3] = hills->rise[1];
    values[4] = 1.0f;
    return g_texture;
}

float enhancedHillAt(const Vec3& place)
{
    const Hills* const hills = g_hills.load(std::memory_order_acquire);
    if (!hills || hills->size < 2) return kNone;
    const float x = (place.x - hills->low) / kStep, z = (place.z - hills->low) / kStep, last = static_cast<float>(hills->size - 1);
    if (!(x >= 0.0f && z >= 0.0f && x < last && z < last)) return kNone;
    const int ix = static_cast<int>(x), iz = static_cast<int>(z);
    const float fx = x - static_cast<float>(ix), fz = z - static_cast<float>(iz);
    const std::size_t a = static_cast<std::size_t>(iz) * hills->size + ix, b = a + hills->size;
    const auto read = [&](const std::vector<float>& map) { return (map[a] * (1.0f - fx) + map[a + 1] * fx) * (1.0f - fz) + (map[b] * (1.0f - fx) + map[b + 1] * fx) * fz; };
    const float lit = read(hills->lit), dark = read(hills->dark);
    if (lit < place.y - 60.0f) return kNone;    // far below: nothing on it can reach the shade
    // Whole sixteenths of a metre = the edge at x = z = 0, the rest = its width as a part of 32 metres.
    const float width = (std::min)((std::max)((lit - dark) / 32.0f, 0.02f), 0.98f);
    return std::floor((dark - hills->rise[0] * place.x - hills->rise[1] * place.z) * 16.0f) + width;
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
