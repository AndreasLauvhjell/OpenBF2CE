#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// [CHOSEN, not recovered] openbf2.gfx.heightMaps: see HeightMaps.h.

#ifdef BF2_IMAGE_RENDDX9

#include "HeightMaps.h"
#include "LayerParameter.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/AtomicRef.h"
#include "../RendDX9/RendDX9Base.h"             // readStringSettingDefault
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/BfMemory.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager

#include <cctype>
#include <cstdlib>
#include <mutex>
#include <set>
#include <unordered_map>

namespace dice { namespace hfe {

namespace dx9rend { void* textureManagerGetTexture(const std::string& name); }   // TextureManager.cpp

namespace geom {

std::atomic<int>& heightMapUsers() { static std::atomic<int> users{0}; return users; }

void setHeightMapUser(HeightMapUser user, bool on)
{
    if (on) heightMapUsers().fetch_or(user, std::memory_order_relaxed);
    else heightMapUsers().fetch_and(~static_cast<int>(user), std::memory_order_relaxed);
}

bool heightMapsOn() { return ::bf2gfx11::active() && heightMapUsers().load(std::memory_order_relaxed) != 0; }

std::string textureBaseName(const std::string& path)
{
    const std::size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot != std::string::npos) name.resize(dot);
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

std::string textureStem(const std::string& path)
{
    const std::size_t dot = path.rfind('.'), slash = path.find_last_of("/\\");
    return dot != std::string::npos && (slash == std::string::npos || dot > slash) ? path.substr(0, dot) : path;
}

bool readMountedText(const char* const enginePath, std::string& out)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(enginePath, 2, 0, 0)) return false;
    const int size = stream.getSize();
    if (size <= 0) return false;
    out.resize(static_cast<std::size_t>(size));
    return stream.read(&out[0], static_cast<unsigned int>(size)) == static_cast<unsigned int>(size);
}

bool mountedFileExists(const std::string& enginePath)
{
    ::renddx9abi::EngineStream stream;
    return stream.open(enginePath, 2, 0, 0);
}

void dropTextureReference(dx9rend::EngineTexture* const texture)
{
    if (texture && ::renddx9ref::refDec(texture->refCount) == 0)
    {
        dx9rend::textureDtor(texture);
        ::renddx9abi::engineFree(texture);
    }
}

float textureSizeCode(const void* const engineTexture)
{
    if (!engineTexture) return 0.0f;
    const dx9rend::EngineTexture& t = *static_cast<const dx9rend::EngineTexture*>(engineTexture);
    if (!t.baseTexture) return 0.0f;                                // while a level loads, the pictures come last: until then width and height hold old memory
    if (t.width < 4 || t.height < 4 || t.width > 8192 || t.height > 8192 || t.width % 4 != 0 || t.height % 4 != 0) return 0.0f;
    return static_cast<float>(t.width / 4) + 4096.0f * static_cast<float>(t.height / 4);        // both fit in the 24 bits of a float
}

namespace {

const float kDeepest = 0.25f;                                   // more than a quarter of a tile is a wrong number
const float kLowestRoad = 0.0005f;                              // 4 mm on a road of 8 m. Less than this (only the grain of the asphalt) is never seen, so it costs nothing

struct Height { float alongU, alongV; };                        // full height / width of one tile, and / its height (0 = not known)
std::mutex g_tableLock;                                         // guards all of this block
bool g_tableRead = false;
std::unordered_map<std::string, Height> g_table;                // textureBaseName -> height
std::unordered_map<std::string, Height> g_beside;               // path without extension -> height in <path>_h.csv, alongU 0 = there is no such file
std::set<std::string> g_reported;

// Field `number` of a line of a table, from 0. A field with a comma in it stands between quotation marks.
std::string fieldOf(const std::string& line, int number)
{
    std::string out;
    bool quoted = false;
    for (const char c : line)
    {
        if (c == '"') quoted = !quoted;
        else if (c == ',' && !quoted) { if (number-- == 0) return out; }
        else if (number == 0 && c != '\r') out += c;
    }
    return number == 0 ? out : std::string();
}

float numberOf(const std::string& text) { return static_cast<float>(std::atof(text.c_str())); }

// The tables for a whole mod. The archives are mounted at the start of the game and stay, so they are read once. The caller holds g_tableLock.
void readTables()
{
    if (g_tableRead || !::dice::hfe::fileManager) return;
    g_tableRead = true;
    unsigned files = 0, bad = 0;
    // An archive can be mounted at Objects or at Common. The last table is for the expansion (mods/xpack and mods made on it), which has other
    // textures under some names of the original game: its lines win over the lines of the same name above.
    const char* const places[5] = { "objects/heightmaps.csv", "common/heightmaps.csv", "objects/heightmaps-vehicles.csv", "objects/heightmaps-weapons-kits.csv", "objects/heightmaps-xpack.csv" };
    std::string mod;
    ::dice::hfe::dx9rend::readStringSettingDefault("GSModDirectory", "mods/bf2", mod);
    for (char& c : mod) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const int count = mod.find("xpack") != std::string::npos ? 5 : 4;
    for (int table = 0; table < count; ++table)
    {
        std::string text;
        if (!readMountedText(places[table], text)) continue;
        ++files;
        int across = -1;                                        // the column with the height along v
        const std::string heading = text.substr(0, text.find('\n'));
        for (int i = 0; i < 64 && across < 0; ++i) if (fieldOf(heading, i) == "height_ratio_v") across = i;
        for (std::size_t from = 0; from < text.size();)
        {
            std::size_t to = text.find('\n', from);
            if (to == std::string::npos) to = text.size();
            const std::string line = text.substr(from, to - from);
            from = to + 1;
            const std::size_t comma = line.find(',');
            if (comma == std::string::npos || comma == 0) continue;
            const Height height = { numberOf(line.substr(comma + 1)), across < 0 ? 0.0f : numberOf(fieldOf(line, across)) };
            if (height.alongU > 0.0f && height.alongU <= kDeepest) g_table[textureBaseName(line.substr(0, comma) + ".dds")] = height;
            else ++bad;                                         // also the heading line
        }
    }
    if (files) ::renddx9abi::logf("[heightMaps] %u table(s), %u height(s), %u line(s) without a usable height (a heading is one)", files, static_cast<unsigned int>(g_table.size()), bad);
}

// The height that lies beside the texture, <stem>_h.csv: one line, height / width of a tile, and if wanted a comma and height / height of a tile.
// alongU 0 = no file. The caller holds g_tableLock.
Height heightBeside(const std::string& stem)
{
    const std::unordered_map<std::string, Height>::const_iterator known = g_beside.find(stem);
    if (known != g_beside.end()) return known->second;
    Height height = { 0.0f, 0.0f };
    std::string text;
    if (readMountedText((stem + "_h.csv").c_str(), text))
    {
        const std::string line = text.substr(0, text.find('\n'));
        const float alongU = numberOf(fieldOf(line, 0)), alongV = numberOf(fieldOf(line, 1));
        if (alongU > 0.0f && alongU <= kDeepest) { height.alongU = alongU; height.alongV = alongV > 0.0f ? alongV : 0.0f; }
        else ::renddx9abi::logf("[heightMaps] %s_h.csv: no height above 0 and up to %.2f in the first line, the file is not used", stem.c_str(), kDeepest);
    }
    g_beside[stem] = height;
    return height;
}

// The height map that belongs to the texture `source`, with one reference for the caller, or null. `ratio` = its height, `alongV` = the height along v,
// 0 = not known. The file beside the texture wins over the tables: two textures in different folders can have the same name, and a mod can keep all
// files of an object together.
dx9rend::EngineTexture* loadHeights(const std::string& source, float& ratio, float* const alongV = 0)
{
    if (!heightMapsOn()) return 0;
    const std::string stem = textureStem(source);
    {
        std::lock_guard<std::mutex> guard(g_tableLock);
        Height height = heightBeside(stem);
        if (height.alongU <= 0.0f)
        {
            readTables();
            const std::unordered_map<std::string, Height>::const_iterator found = g_table.find(textureBaseName(source));
            if (found == g_table.end()) return 0;
            height = found->second;
        }
        ratio = height.alongU;
        if (alongV) *alongV = height.alongV;
    }

    std::string file = stem + "_h.dds";
    if (!mountedFileExists(file)) file = stem + "_h_est.dds";   // a height map that a tool estimated
    const bool exists = mountedFileExists(file);
    {
        std::lock_guard<std::mutex> guard(g_tableLock);
        if (g_reported.insert(stem).second) ::renddx9abi::logf("[heightMaps] height %.4f, %s %s", ratio, file.c_str(), exists ? "FOUND" : "missing, stays flat");
    }
    return exists ? static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(file)) : 0;
}

struct GroundHeight { dx9rend::EngineTexture* texture; float ratio; };
std::mutex g_groundLock;                                        // guards g_ground; never held while a texture is loaded or freed
std::unordered_map<const void*, GroundHeight> g_ground;         // detail map of a ground layer -> its height map
std::atomic<int> g_groundCount{0};

struct RoadHeight { dx9rend::EngineTexture* texture; float ratio; int users; };
std::mutex g_roadLock;                                          // guards g_road; never held while a texture is loaded or freed
std::unordered_map<const void*, RoadHeight> g_road;             // picture of a road -> its height map; roads of one kind share both
std::atomic<int> g_roadCount{0};

class GroundLayer final : public LayerParameter
{
public:
    GroundLayer(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect)
        : LayerParameter(layer), m_map(parameterOf(effect, "OBF2GROUNDHEIGHTMAP")), m_params(parameterOf(effect, "OBF2GROUNDHEIGHTPARAMS")) {}
    ~GroundLayer() { m_map->release(); m_params->release(); }

private:
    void textureSet(const void* texture);
    dx9rend::ShaderParameter* m_map;
    dx9rend::ShaderParameter* m_params;
};

void GroundLayer::textureSet(const void* const texture)
{
    GroundHeight entry = { 0, 0.0f };                           // no height map: the flag goes back to 0, so the layer stays flat
    if (g_groundCount.load(std::memory_order_acquire) != 0)
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        const std::unordered_map<const void*, GroundHeight>::const_iterator found = g_ground.find(texture);
        if (found != g_ground.end()) entry = found->second;
    }
    // Detail maps of the ground are square. The size is read here, not when the level loads: the picture has its size only when it is there.
    const float params[4] = { entry.ratio, entry.ratio, entry.texture ? 1.0f : 0.0f, textureSizeCode(texture) };
    if (entry.texture) m_map->setValue(entry.texture, 0);
    m_params->setValue(params, 0);
}

class RoadLayer final : public LayerParameter
{
public:
    RoadLayer(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect, const char* size, const char* map, const char* height)
        : LayerParameter(layer), m_size(parameterOf(effect, size)), m_map(parameterOf(effect, map)), m_height(parameterOf(effect, height)) {}
    ~RoadLayer() { m_size->release(); m_map->release(); m_height->release(); }

private:
    void textureSet(const void* texture);
    dx9rend::ShaderParameter* m_size;
    dx9rend::ShaderParameter* m_map;
    dx9rend::ShaderParameter* m_height;
};

void RoadLayer::textureSet(const void* const texture)
{
    m_size->setFloat(textureSizeCode(texture));
    RoadHeight entry = { 0, 0.0f, 0 };                          // no height map: the height goes back to 0, so the road stays flat
    if (g_roadCount.load(std::memory_order_acquire) != 0)
    {
        std::lock_guard<std::mutex> guard(g_roadLock);
        const std::unordered_map<const void*, RoadHeight>::const_iterator found = g_road.find(texture);
        if (found != g_road.end()) entry = found->second;
    }
    if (entry.texture) m_map->setValue(entry.texture, 0);
    m_height->setFloat(entry.ratio);
}

} // namespace

void bindHeightMap(RaMaterialParameters& material)
{
    for (int i = 0; i < 3; ++i) material.heightParams.value[i] = 0.0f;      // [2] is the flag: without it the shader never reads the texture
    dx9rend::EngineTexture* const normals = static_cast<dx9rend::EngineTexture*>(material.normalMap.value);
    if (!normals) return;
    float ratio = 0.0f, alongV = 0.0f;
    dx9rend::EngineTexture* const heights = loadHeights(normals->name, ratio, &alongV);
    if (!heights) return;
    holderSetTexture(material.heightMap, heights);
    dropTextureReference(heights);                              // getTexture gave one reference to us; the holder has its own now
    // The height is measured against the width of the tile. A texture that is not square repeats faster in one direction. The table can say how much;
    // the picture itself knows its size only when it is loaded, and while a level loads that is after this call.
    if (alongV <= 0.0f) alongV = normals->baseTexture && normals->height ? ratio * static_cast<float>(normals->width) / static_cast<float>(normals->height) : ratio;
    material.heightParams.value[0] = ratio;
    material.heightParams.value[1] = alongV;
    material.heightParams.value[2] = 1.0f;
}

void groundHeightLoad(const void* const texture, const std::string& detailMap)
{
    float ratio = 0.0f;
    dx9rend::EngineTexture* const heights = texture ? loadHeights(detailMap, ratio) : 0;
    if (!heights) return;
    dx9rend::EngineTexture* old = 0;
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        GroundHeight& slot = g_ground[texture];                 // a new entry starts with zeros
        old = slot.texture;
        slot.texture = heights;
        slot.ratio = ratio;
        g_groundCount.store(static_cast<int>(g_ground.size()), std::memory_order_release);
    }
    dropTextureReference(old);
}

void groundHeightsClear()
{
    std::unordered_map<const void*, GroundHeight> old;
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        old.swap(g_ground);
        g_groundCount.store(0, std::memory_order_release);
    }
    for (const std::pair<const void* const, GroundHeight>& entry : old) dropTextureReference(entry.second.texture);
    std::lock_guard<std::mutex> guard(g_tableLock);
    g_beside.clear();                                           // the next level can bring files of its own (client_dx12.zip)
}

void* groundLayerHandle(void* handle, void* effect) { return wrapLayer<GroundLayer>(handle, effect); }

void roadHeightLoad(const void* const texture, const std::string& picture)
{
    if (!texture) return;
    {
        std::lock_guard<std::mutex> guard(g_roadLock);
        const std::unordered_map<const void*, RoadHeight>::iterator found = g_road.find(texture);
        if (found != g_road.end()) { ++found->second.users; return; }
    }
    float ratio = 0.0f;
    dx9rend::EngineTexture* const heights = loadHeights(picture, ratio);
    if (!heights) return;
    if (ratio < kLowestRoad) { dropTextureReference(heights); return; }
    std::lock_guard<std::mutex> guard(g_roadLock);
    const RoadHeight entry = { heights, ratio, 1 };             // roads are loaded by one thread, so nobody else has put it in since the look above
    g_road[texture] = entry;
    g_roadCount.store(static_cast<int>(g_road.size()), std::memory_order_release);
}

void roadHeightRelease(const void* const texture)
{
    dx9rend::EngineTexture* old = 0;
    {
        std::lock_guard<std::mutex> guard(g_roadLock);
        const std::unordered_map<const void*, RoadHeight>::iterator found = g_road.find(texture);
        if (found == g_road.end() || --found->second.users > 0) return;
        old = found->second.texture;
        g_road.erase(found);
        g_roadCount.store(static_cast<int>(g_road.size()), std::memory_order_release);
    }
    dropTextureReference(old);
}

void* roadLayerHandle(void* handle, void* effect, int picture)
{
    return picture == 0 ? wrapLayer<RoadLayer>(handle, effect, "OBF2ROADSIZE0", "OBF2ROADHEIGHTMAP0", "OBF2ROADHEIGHT0")
                        : wrapLayer<RoadLayer>(handle, effect, "OBF2ROADSIZE1", "OBF2ROADHEIGHTMAP1", "OBF2ROADHEIGHT1");
}

} } }

#endif
