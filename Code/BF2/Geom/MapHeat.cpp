// [CHOSEN, not recovered] See MapHeat.h.
#ifdef BF2_IMAGE_RENDDX9
#include "MapHeat.h"
#include "EnhancedRealLight.h"
#include "../Physics/HeightmapCluster.h"
#include "../Physics/MaterialManager.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"       // classManager
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <mutex>

namespace dice { namespace hfe { namespace geom {

namespace {
std::mutex g_lock;
std::map<std::string, float> g_temperatures;
std::map<std::string, std::string> g_materials;
unsigned int g_changed = 1;                     // counts on with each command

std::string lower(std::string text)
{
    for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}

template <class T> bool lineOf(const std::map<std::string, T>& lines, const std::string& level, T& out)
{
    typename std::map<std::string, T>::const_iterator found = lines.find(level);
    if (found == lines.end()) found = lines.find("all");
    if (found == lines.end()) return false;
    out = found->second;
    return true;
}

// The values of the level that runs now. Looked up when a command came or the level changed; the name of the level costs a read of the settings, so it is asked for once in 64 frames.
struct Now
{
    unsigned int changed = 0, counter = 0;
    std::string level, materials;
    bool warm = false, listed = false;
    float celsius = 0.0f;
    unsigned int number = 0;                    // counts on with each new value
} g_now;                                        // draw thread only

void look()
{
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_temperatures.empty() && g_materials.empty() && !g_now.warm && !g_now.listed) return;
    if (g_now.changed == g_changed && (++g_now.counter & 63u) != 0) return;
    const std::string level = enhancedLevelName();
    if (g_now.changed == g_changed && level == g_now.level) return;
    g_now.changed = g_changed;
    g_now.level = level;
    g_now.warm = lineOf(g_temperatures, level, g_now.celsius);
    g_now.listed = lineOf(g_materials, level, g_now.materials);
    ++g_now.number;
}

struct Ground
{
    dx9rend::EngineTexture* texture = 0;
    int size = 0;
    unsigned int number = 0;
    bool good = false;
} g_ground;                                     // draw thread only

template <class T> T* singleton(const char* name)
{
    return classManager ? static_cast<T*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString(name)))) : 0;
}

// The numbers of the materials in the list. A name that the game does not know is told in the log and left out.
void numbersOf(const std::string& list, bool (&wanted)[256])
{
    std::fill(wanted, wanted + 256, false);
    world::MaterialManager* const manager = singleton<world::MaterialManager>("MaterialManager");
    std::size_t from = 0;
    while (from < list.size())
    {
        const std::size_t to = (std::min)(list.find_first_of("/,;", from), list.size());
        const std::string one = list.substr(from, to - from);
        from = to + 1;
        if (one.empty()) continue;
        const bool number = one.find_first_not_of("0123456789") == std::string::npos;
        const unsigned int id = number ? static_cast<unsigned int>(std::atoi(one.c_str())) : manager ? manager->getMaterialId(renddx9abi::HostString(one.c_str())) : 0u;
        if (id > 255u || (id == 0u && !number)) ::renddx9abi::logf("[enhanced heat] mapMirageMaterials: no material \"%s\"", one.c_str());
        else wanted[id] = true;
    }
}

bool fill(dx9rend::EngineTexture* texture, int size)
{
    const world::IHeightmapCluster* const ground = singleton<world::IHeightmapCluster>("HeightmapCluster");
    IDirect3DTexture9* const target = static_cast<IDirect3DTexture9*>(texture->baseTexture);
    D3DLOCKED_RECT rect;
    if (!ground || !target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return false;
    bool wanted[256];
    numbersOf(g_now.materials, wanted);
    unsigned int found[256] = {}, all = 0;
    for (int z = 0; z < size; ++z)
    {
        std::uint16_t* out = reinterpret_cast<std::uint16_t*>(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(z) * rect.Pitch);
        for (int x = 0; x < size; ++x)
        {   // a texel is 4 m, the first one begins at the corner of the map
            const unsigned char id = ground->getMaterialInWorldCoords(static_cast<float>(x * 4 - size * 2 + 2), static_cast<float>(z * 4 - size * 2 + 2));
            ++found[id];
            ++all;
            *out++ = wanted[id] ? 0x3c00u : 0u;                 // 1 and 0 as 16 bit floats
            *out++ = 0u;
        }
    }
    target->UnlockRect(0);
    std::string text;
    for (int i = 0; i < 256; ++i)
        if (found[i] * 200u > all) text += " " + std::to_string(i) + (wanted[i] ? "* " : " ") + std::to_string(found[i] * 100u / all) + " %,";
    ::renddx9abi::logf("[enhanced heat] level %s, materials of the ground (* = shows a mirage):%s", g_now.level.c_str(), text.c_str());
    return true;
}
} // namespace

void mapHeatSetTemperature(const std::string& level, float celsius)
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_temperatures[lower(level)] = celsius;
    ++g_changed;
}

void mapHeatSetMaterials(const std::string& level, const std::string& materials)
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_materials[lower(level)] = materials;
    ++g_changed;
}

float mapHeatOf(float sun, float clear)
{
    look();
    // The ground gets its heat from the sun, the temperature says how much of that is left over: 5 degrees and less = none, 35 = a hot day.
    return sun * (g_now.warm ? (std::min)((std::max)((g_now.celsius - 5.0f) / 30.0f, 0.0f), 1.3f) : clear);
}

dx9rend::EngineTexture* mapMirageGround(int size)
{
    look();
    size /= 2;                                  // one value per 4 m
    if (!g_now.listed || size < 32) return 0;
    if (g_ground.texture && g_ground.size == size && g_ground.number == g_now.number) return g_ground.good ? g_ground.texture : 0;
    if (g_ground.texture && g_ground.size != size) dx9rend::textureReleaseRef(g_ground.texture);
    if (!g_ground.texture)
    {
        const int managed = dx9rend::textureManagerSwapManaged(0);
        g_ground.texture = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_G16R16F, 1, D3DUSAGE_DYNAMIC, 0));
        dx9rend::textureManagerSwapManaged(managed);
        if (!g_ground.texture) return 0;
    }
    g_ground.size = size;
    g_ground.number = g_now.number;
    g_ground.good = fill(g_ground.texture, size);
    return g_ground.good ? g_ground.texture : 0;
}

} } }
#endif
