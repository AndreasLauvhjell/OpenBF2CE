// [CHOSEN, not recovered] See MapHeat.h.
#ifdef BF2_IMAGE_RENDDX9
#include "MapHeat.h"
#include "EnhancedHeightMaps.h"                   // enhancedReadText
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
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>

namespace dice { namespace hfe { namespace geom {

namespace {
struct Values
{
    bool warm = false, listed = false;          // false = the level does not say
    float celsius = 0.0f;
    std::string materials;
};

std::mutex g_lock;
struct Try
{
    unsigned int level = 0;                     // enhancedLevelNumber() when the command came
    Values values;
} g_try;                                        // under g_lock
std::atomic<unsigned int> g_tried{0};           // counts on with each command

struct Now
{
    bool looked = false;
    unsigned int level = 0, tried = 0;          // at the last look
    unsigned int number = 0;                    // counts on with each new value
    std::string name;
    Values file, values;
} g_now;                                        // draw thread only

// heat/<level>.heat.txt: a word, a blank, the value. Lines with # and empty lines are left out.
Values readFile(const std::string& level)
{
    Values values;
    std::string text;
    const std::string file = "objects/heat/" + level + ".heat.txt";
    if (!enhancedReadText(file.c_str(), text))
    {
        ::renddx9abi::logf("[enhanced heat] %s: no file, the sun and the clouds decide", file.c_str());
        return values;
    }
    const char* const blank = " \t\r";
    std::size_t from = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;            // some editors begin a text with these
    while (from < text.size())
    {
        const std::size_t to = (std::min)(text.find('\n', from), text.size());
        std::string line = text.substr(from, to - from);
        from = to + 1;
        line.erase(line.find_last_not_of(blank) + 1);
        line.erase(0, (std::min)(line.find_first_not_of(blank), line.size()));
        if (line.empty() || line[0] == '#') continue;
        const std::size_t end = (std::min)(line.find_first_of(blank), line.size());
        std::string word = line.substr(0, end);
        for (char& c : word) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const std::size_t start = line.find_first_not_of(blank, end);
        const std::string value = start == std::string::npos ? std::string() : line.substr(start);
        char* rest = 0;
        const float number = std::strtof(value.c_str(), &rest);
        if (word == "temperature" && rest != value.c_str() && number > -100.0f && number < 100.0f) { values.warm = true; values.celsius = number; }
        else if (word == "materials" && !value.empty()) { values.listed = true; values.materials = value; }
        else ::renddx9abi::logf("[enhanced heat] %s: can not read the line \"%s\"", file.c_str(), line.c_str());
    }
    ::renddx9abi::logf("[enhanced heat] %s: read, temperature %s, materials %s", file.c_str(), values.warm ? std::to_string(static_cast<int>(values.celsius)).c_str() : "not given",
                       values.listed ? values.materials.c_str() : "not given");
    return values;
}

// The values of the level that runs now. The file is read again with each level load, also of the same level.
void look()
{
    const unsigned int level = enhancedLevelNumber(), tried = g_tried.load(std::memory_order_acquire);
    if (g_now.looked && g_now.level == level && g_now.tried == tried) return;
    if (!g_now.looked || g_now.level != level)
    {
        g_now.name = enhancedLevelName();
        g_now.file = readFile(g_now.name);
    }
    g_now.looked = true;
    g_now.level = level;
    g_now.tried = tried;
    g_now.values = g_now.file;
    ++g_now.number;
    std::lock_guard<std::mutex> guard(g_lock);
    if (tried == 0 || g_try.level != level) return;
    if (g_try.values.warm) { g_now.values.warm = true; g_now.values.celsius = g_try.values.celsius; }
    if (g_try.values.listed) { g_now.values.listed = true; g_now.values.materials = g_try.values.materials; }
}

// The values of the console for this level; those of the level before are gone. Under g_lock.
Values& tryNow()
{
    const unsigned int level = enhancedLevelNumber();
    if (g_try.level != level) g_try = Try();
    g_try.level = level;
    return g_try.values;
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
        std::string one = list.substr(from, to - from);
        from = to + 1;
        one.erase(one.find_last_not_of(' ') + 1);
        one.erase(0, (std::min)(one.find_first_not_of(' '), one.size()));
        if (one.empty()) continue;
        const bool number = one.find_first_not_of("0123456789") == std::string::npos;
        const unsigned int id = number ? static_cast<unsigned int>(std::atoi(one.c_str())) : manager ? manager->getMaterialId(renddx9abi::HostString(one.c_str())) : 0u;
        if (id > 255u || (id == 0u && !number)) ::renddx9abi::logf("[enhanced heat] the game has no material \"%s\"", one.c_str());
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
    numbersOf(g_now.values.materials, wanted);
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
    ::renddx9abi::logf("[enhanced heat] level %s, materials of the ground (* = shows a mirage):%s", g_now.name.c_str(), text.c_str());
    return true;
}
} // namespace

void mapHeatTryTemperature(float celsius)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Values& values = tryNow();
    values.warm = true;
    values.celsius = celsius;
    g_tried.fetch_add(1, std::memory_order_acq_rel);
}

void mapHeatTryMaterials(const std::string& materials)
{
    std::lock_guard<std::mutex> guard(g_lock);
    Values& values = tryNow();
    values.listed = true;
    values.materials = materials;
    g_tried.fetch_add(1, std::memory_order_acq_rel);
}

float mapHeatOf(float sun, float clear)
{
    look();
    // The ground gets its heat from the sun, the temperature says how much of that is left over: 5 degrees and less = none, 35 = a hot day.
    return sun * (g_now.values.warm ? (std::min)((std::max)((g_now.values.celsius - 5.0f) / 30.0f, 0.0f), 1.3f) : clear);
}

dx9rend::EngineTexture* mapMirageGround(int size)
{
    look();
    size /= 2;                                  // one value per 4 m
    if (!g_now.values.listed || size < 32) return 0;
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
