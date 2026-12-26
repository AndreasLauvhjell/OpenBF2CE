// [CHOSEN, not recovered] See EnhancedHeightMaps.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedHeightMaps.h"
#include "EnhancedModelNormals.h"           // enhancedNormalMapFromHeight
#include "EnhancedShaderRedirect.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/Texture.h"
#include "../RendDX9/AtomicRef.h"
#include "../RendDX9/RendDX9Base.h"            // readStringSettingDefault
#include "../RendDX9/ShaderParameter.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/BfMemory.h"         // engineAlloc, engineFree
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <mutex>
#include <new>
#include <set>
#include <string>
#include <unordered_map>

namespace dice { namespace hfe {

namespace dx9rend
{
    class Effect;
    void* textureManagerGetTexture(const std::string& name);                    // TextureManager.cpp
    void* effectGetShaderParameter(Effect* effect, const std::string& name);    // Effect.cpp
}

namespace geom {

namespace {

const float kDeepest = 0.25f;       // more than a quarter of a tile is a wrong line in the table

std::mutex g_tableLock;
bool g_tableRead = false;
struct Height { float alongU, alongV; };             // full height / width of one tile, and / its height (0 = the table does not say)
std::unordered_map<std::string, Height> g_table;    // small letters, no path, no extension -> height
std::unordered_map<std::string, Height> g_beside;   // path without extension -> height in <path>_h.csv, 0 = there is no such file
bool g_patternRead = false;
std::unordered_map<std::string, int> g_patterns;    // ... -> how a texture of the ground may be moved: 0 = not at all, 1 = moved (EnhancedHeightMaps.h)
std::atomic<bool> g_listMissing{false};
std::atomic<bool> g_farMoves{false};                // the far map of the present level may be moved
std::set<std::string> g_reported;

} // namespace

std::string enhancedBaseName(const std::string& path)
{
    const std::size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.rfind('.');
    if (dot != std::string::npos) name.resize(dot);
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return name;
}

// Path without extension: what the names of the maps beside a texture start with.
std::string enhancedStem(const std::string& path)
{
    const std::size_t dot = path.rfind('.'), slash = path.find_last_of("/\\");
    return dot != std::string::npos && (slash == std::string::npos || dot > slash) ? path.substr(0, dot) : path;
}

bool enhancedReadText(const char* const enginePath, std::string& out)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(enginePath, 2, 0, 0)) return false;
    const int size = stream.getSize();
    if (size <= 0) return false;
    out.resize(static_cast<std::size_t>(size));
    return stream.read(&out[0], static_cast<unsigned int>(size)) == static_cast<unsigned int>(size);
}

namespace {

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

// The archives are mounted at the start of the game and stay, so the table is read once.
void readTable()
{
    if (g_tableRead || !::dice::hfe::fileManager) return;
    g_tableRead = true;
    unsigned files = 0, bad = 0;
    // The same names for every map. The expansion has other normal maps under some names of the original game (common_02, common_rock, military_obj_01): an archive with height maps made for
    // its objects brings a table of its own. Not chosen by IRenderer::isExpansionPack: that only says that the present level is a night map.
    const char* const places[4] = { "objects/heightmaps.csv", "common/heightmaps.csv", "objects/heightmaps-vehicles.csv", "objects/heightmaps-weapons-kits.csv" };          // the archive with the height maps can be mounted at either
    // The expansion (mods/xpack and mods made on it): one more table, read last, so its lines win over the lines of the same name above.
    std::string mod;
    ::dice::hfe::dx9rend::readStringSettingDefault("GSModDirectory", "mods/bf2", mod);
    for (char& c : mod) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool expansion = mod.find("xpack") != std::string::npos;
    for (int table = 0; table < 5; ++table)
    {
        if (table == 4 && !expansion) break;
        const char* const place = table == 4 ? "objects/heightmaps-xpack.csv" : places[table];
        std::string text;
        if (!enhancedReadText(place, text)) continue;
        ++files;
        int across = -1;                        // the column with the height along v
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
            const float ratio = static_cast<float>(std::atof(line.c_str() + comma + 1));
            if (ratio > 0.0f && ratio <= kDeepest) g_table[enhancedBaseName(line.substr(0, comma) + ".dds")] = { ratio, across < 0 ? 0.0f : static_cast<float>(std::atof(fieldOf(line, across).c_str())) };
            else ++bad;                         // also the heading line
        }
    }
    if (!files)
    {
        ::renddx9abi::logf("[enhanced parallax] no %s: only walls with a height of their own from the original game get depth", places[0]);
        return;
    }
    ::renddx9abi::logf("[enhanced parallax] %s: %u height map(s), %u line(s) without a usable height (the heading is one)", places[0], static_cast<unsigned int>(g_table.size()), bad);
}

// The list for openbf2.gfx.enhanced.groundTiling. The caller holds g_tableLock.
void readPatterns()
{
    if (g_patternRead || !::dice::hfe::fileManager) return;
    g_patternRead = true;
    std::string text;
    if (!enhancedReadText("common/groundpattern.csv", text))
    {
        g_listMissing.store(true, std::memory_order_relaxed);
        ::renddx9abi::logf("[enhanced ground] no common/groundpattern.csv: the near ground stays as without groundTiling");
        return;
    }
    unsigned moved = 0;
    for (std::size_t from = 0; from < text.size();)
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = text.substr(from, to - from);
        from = to + 1;
        const std::size_t comma = line.find(',');
        if (comma == std::string::npos || comma == 0) continue;
        // full = may be moved and turned, shift = may only be moved. Every other word (off, the heading) = lies still.
        const int mode = line.compare(comma + 1, 4, "full") == 0 ? 2 : line.compare(comma + 1, 5, "shift") == 0 ? 1 : 0;
        g_patterns[enhancedBaseName(line.substr(0, comma) + ".dds")] = mode;
        moved += mode > 0 ? 1u : 0u;
    }
    ::renddx9abi::logf("[enhanced ground] common/groundpattern.csv: %u line(s), %u texture(s) may be moved", static_cast<unsigned int>(g_patterns.size()), moved);
}

// 2 = the texture may be moved and turned, 1 = only moved, 0 = it lies still, -1 = not in the list
int patternOf(const std::string& name)
{
    std::lock_guard<std::mutex> guard(g_tableLock);
    readPatterns();
    const std::unordered_map<std::string, int>::const_iterator found = g_patterns.find(name);
    return found == g_patterns.end() ? -1 : found->second;
}

// The height that lies beside the texture, <stem>_h.csv: one line, height / width of a tile, and if wanted a comma and height / height of a tile. alongU 0 = no file. The caller holds g_tableLock.
Height heightBeside(const std::string& stem)
{
    const std::unordered_map<std::string, Height>::const_iterator known = g_beside.find(stem);
    if (known != g_beside.end()) return known->second;
    Height height = { 0.0f, 0.0f };
    std::string text;
    if (enhancedReadText((stem + "_h.csv").c_str(), text))
    {
        const std::string line = text.substr(0, text.find('\n'));
        const float alongU = static_cast<float>(std::atof(fieldOf(line, 0).c_str())), alongV = static_cast<float>(std::atof(fieldOf(line, 1).c_str()));
        if (alongU > 0.0f && alongU <= kDeepest) height = { alongU, alongV > 0.0f ? alongV : 0.0f };
        else ::renddx9abi::logf("[enhanced parallax] %s_h.csv: no height above 0 and up to %.2f in the first line, the file is not used", stem.c_str(), kDeepest);
    }
    return g_beside[stem] = height;
}

// The height map that belongs to `source` (path of a normal map or of a ground detail map), with one reference for the caller, or null. `ratio` = its height, `alongV` = the height along v, 0 = not known.
// The file beside the texture wins over the table: two textures in different folders can have the same name, and a mod can keep all files of an object together.
dx9rend::EngineTexture* loadHeights(const std::string& source, float& ratio, float* const alongV = 0)
{
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().parallax.load(std::memory_order_relaxed)) return 0;
    const std::string key = enhancedBaseName(source), path = enhancedStem(source);
    {
        std::lock_guard<std::mutex> guard(g_tableLock);
        Height height = heightBeside(path);
        if (height.alongU <= 0.0f)
        {
            readTable();
            const std::unordered_map<std::string, Height>::const_iterator found = g_table.find(key);
            if (found == g_table.end()) return 0;
            height = found->second;
        }
        ratio = height.alongU;
        if (alongV) *alongV = height.alongV;
    }

    std::string file = path + "_h.dds";
    if (!enhancedFileExists(file)) file = path + "_h_est.dds";
    const bool exists = enhancedFileExists(file);
    {
        std::lock_guard<std::mutex> guard(g_tableLock);
        if (g_reported.insert(path).second) ::renddx9abi::logf("[enhanced parallax] %s: height %.4f, %s %s", key.c_str(), ratio, file.c_str(), exists ? "FOUND" : "missing, stays flat");
    }
    return exists ? static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(file)) : 0;
}

} // namespace

float enhancedSizeCode(const void* engineTexture)
{
    if (!engineTexture) return 0.0f;
    const dx9rend::EngineTexture& t = *static_cast<const dx9rend::EngineTexture*>(engineTexture);
    if (!t.baseTexture) return 0.0f;                                // while a level loads, the pictures come last: until then width and height hold old memory
    if (t.width < 4 || t.height < 4 || t.width > 8192 || t.height > 8192 || t.width % 4 != 0 || t.height % 4 != 0) return 0.0f;
    return static_cast<float>(t.width / 4) + 4096.0f * static_cast<float>(t.height / 4);        // both fit in the 24 bits of a float
}

void enhancedDropReference(dx9rend::EngineTexture* texture)
{
    if (texture && ::renddx9ref::refDec(texture->refCount) == 0)
    {
        dx9rend::textureDtor(texture);
        ::renddx9abi::engineFree(texture);
    }
}

namespace {

struct GroundHeight { dx9rend::EngineTexture* texture; float params[4]; float pattern[4]; };       // pattern: [0] = 1: may be moved, [1] = 1: there is no list
std::mutex g_groundLock;                                        // guards g_ground; never held while a texture is loaded
std::unordered_map<const void*, GroundHeight> g_ground;         // detail map of a ground layer -> its height map
std::atomic<bool> g_groundUsed{false};                          // a level had layers: the effect can hold values that must be set back

// Stands in front of the parameter TEXLAYER3 of the ground effect (the detail map of the layer that is drawn next) and gives the effect the height map of the same layer with it.
// Everything goes on to the engine's own parameter, which stays the one that a new or reset effect fills again, so draws are recorded and replayed as before.
class GroundLayerParameter final : public dx9rend::ParameterOwner
{
public:
    // Takes over the reference of the caller to `layer`. A shader without the two names (stock files) gives parameters that do nothing.
    GroundLayerParameter(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect)
        : m_layer(layer)
        , m_map(static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string("OBF2GROUNDHEIGHTMAP"))))
        , m_params(static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string("OBF2GROUNDHEIGHTPARAMS"))))
        , m_pattern(static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string("OBF2GROUNDPATTERN"))))
    {
    }
    int          getRef() const { return m_refCount.load(); }
    int          addRef() { return ++m_refCount; }
    int          release() { const int left = --m_refCount; if (left == 0) delete this; return left; }
    void*        getD3DXParam() const { return m_layer->getD3DXParam(); }
    void         setD3DXParam(void* handle) { m_layer->setD3DXParam(handle); }
    bool         isParameterUsed() const { return m_layer->isParameterUsed(); }
    void         setValue(const void* data, unsigned int count);
    void         setBool(unsigned char value) { m_layer->setBool(value); }
    void         setInt(int value) { m_layer->setInt(value); }
    void         setFloat(float value) { m_layer->setFloat(value); }
    void         setMatrixPointerArray(const void* const* matrices, unsigned int count) { m_layer->setMatrixPointerArray(matrices, count); }
    unsigned int getTypeCode() const { return m_layer->getTypeCode(); }

private:
    ~GroundLayerParameter() { m_layer->release(); m_map->release(); m_params->release(); m_pattern->release(); }
    std::atomic<int>          m_refCount{1};
    dx9rend::ShaderParameter* m_layer;
    dx9rend::ShaderParameter* m_map;
    dx9rend::ShaderParameter* m_params;
    dx9rend::ShaderParameter* m_pattern;
};

void GroundLayerParameter::setValue(const void* data, unsigned int count)
{
    m_layer->setValue(data, count);
    if (!g_groundUsed.load(std::memory_order_acquire)) return;
    GroundHeight entry = { 0, { 0.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f, 0.0f } };     // no height map: the flag goes back to 0, so the layer stays flat
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        const std::unordered_map<const void*, GroundHeight>::const_iterator found = g_ground.find(data);
        if (found != g_ground.end()) entry = found->second;
    }
    entry.params[3] = enhancedSizeCode(data);                   // here, not when the level loads: the picture has its size only when it is there
    if (entry.texture) m_map->setValue(entry.texture, 0);
    m_params->setValue(entry.params, 0);
    m_pattern->setValue(entry.pattern, 0);
}

struct RoadHeight { dx9rend::EngineTexture* texture; float ratio; int users; };
const float kLowestRoad = 0.0005f;                              // 4 mm on a road of 8 m. Less than this (only the grain of the asphalt) is never seen, so it costs nothing
std::mutex g_roadLock;                                          // guards g_road; never held while a texture is loaded or freed
std::unordered_map<const void*, RoadHeight> g_road;             // picture of a road -> its height map; roads of one kind share both

class SizedLayerParameter final : public dx9rend::ParameterOwner
{
public:
    // Takes over the reference of the caller to `layer`. `heightMap` and `height`: for roads, else null.
    SizedLayerParameter(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect, const char* semantic, const char* heightMap, const char* height)
        : m_layer(layer)
        , m_size(static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string(semantic))))
        , m_map(heightMap ? static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string(heightMap))) : 0)
        , m_ratio(height ? static_cast<dx9rend::ShaderParameter*>(dx9rend::effectGetShaderParameter(effect, std::string(height))) : 0)
    {
    }
    int          getRef() const { return m_refCount.load(); }
    int          addRef() { return ++m_refCount; }
    int          release() { const int left = --m_refCount; if (left == 0) delete this; return left; }
    void*        getD3DXParam() const { return m_layer->getD3DXParam(); }
    void         setD3DXParam(void* handle) { m_layer->setD3DXParam(handle); }
    bool         isParameterUsed() const { return m_layer->isParameterUsed(); }
    void         setValue(const void* data, unsigned int count);
    void         setBool(unsigned char value) { m_layer->setBool(value); }
    void         setInt(int value) { m_layer->setInt(value); }
    void         setFloat(float value) { m_layer->setFloat(value); }
    void         setMatrixPointerArray(const void* const* matrices, unsigned int count) { m_layer->setMatrixPointerArray(matrices, count); }
    unsigned int getTypeCode() const { return m_layer->getTypeCode(); }

private:
    ~SizedLayerParameter() { m_layer->release(); m_size->release(); if (m_map) m_map->release(); if (m_ratio) m_ratio->release(); }
    std::atomic<int>          m_refCount{1};
    dx9rend::ShaderParameter* m_layer;
    dx9rend::ShaderParameter* m_size;
    dx9rend::ShaderParameter* m_map;
    dx9rend::ShaderParameter* m_ratio;
};

void SizedLayerParameter::setValue(const void* data, unsigned int count)
{
    m_layer->setValue(data, count);
    m_size->setFloat(enhancedSizeCode(data));
    if (!m_map || !m_ratio) return;
    RoadHeight entry = { 0, 0.0f, 0 };                          // no height map: the height goes back to 0, so the road stays flat
    {
        std::lock_guard<std::mutex> guard(g_roadLock);
        const std::unordered_map<const void*, RoadHeight>::const_iterator found = g_road.find(data);
        if (found != g_road.end()) entry = found->second;
    }
    if (entry.texture) m_map->setValue(entry.texture, 0);
    m_ratio->setFloat(entry.ratio);
}

// The counted handle of the engine round one of the two classes above. With Direct3D 9, or without memory, it gives `handle` back.
template<class Front, class... Names>
void* wrapLayer(void* handle, void* effect, Names... names)
{
    if (!handle || !effect || !::bf2gfx11::active()) return handle;
    void* const storage = ::renddx9abi::engineAlloc(sizeof(dx9rend::ShaderParameter));        // its release() gives the memory back with engineFree
    if (!storage) return handle;
    Front* const front = new Front(static_cast<dx9rend::ShaderParameter*>(handle), static_cast<dx9rend::Effect*>(effect), names...);
    dx9rend::ShaderParameter* const wrapped = new (storage) dx9rend::ShaderParameter(front);  // counts its own reference
    front->release();
    return wrapped;
}

} // namespace

void enhancedBindHeightMap(RaMaterialParameters& material)
{
    for (int i = 0; i < 3; ++i) material.heightParams.value[i] = 0.0f;      // [2] is the flag: without it the shader never reads the texture.
    dx9rend::EngineTexture* const normals = static_cast<dx9rend::EngineTexture*>(material.normalMap.value);
    if (!normals || !enhancedRaOverridesMounted()) return;
    float ratio = 0.0f, alongV = 0.0f;
    dx9rend::EngineTexture* const heights = loadHeights(normals->name, ratio, &alongV);
    if (!heights) return;
    holderSetTexture(material.heightMap, heights);
    enhancedDropReference(heights);                                     // getTexture gave one reference to us; the holder has its own now
    // The ratio is measured against the width of the tile. A texture that is not square repeats faster in one direction. The table says how much; the picture itself knows its size only when it
    // is loaded, and while a level loads that is after this call.
    if (alongV <= 0.0f) alongV = normals->baseTexture && normals->height ? ratio * static_cast<float>(normals->width) / static_cast<float>(normals->height) : ratio;
    material.heightParams.value[0] = ratio;
    material.heightParams.value[1] = alongV;
    material.heightParams.value[2] = enhancedNormalMapFromHeight(normals->name) ? 2.0f : 1.0f;      // 2: the shader of vehicles takes the direction of the bumps from the height map
}

void enhancedDeepenHeightMap(RaMaterialParameters& material, const std::string& meshName)
{
    const float kSacks = 1.8f;
    const dx9rend::EngineTexture* const normals = static_cast<const dx9rend::EngineTexture*>(material.normalMap.value);
    if (!normals || material.heightParams.value[2] <= 0.5f) return;
    if (enhancedBaseName(meshName + ".staticmesh").find("sandbag") == std::string::npos) return;
    if (enhancedBaseName(normals->name).compare(0, 15, "military_obj_01") != 0) return;      // the shelters have planks too
    material.heightParams.value[0] *= kSacks;
    material.heightParams.value[1] *= kSacks;
    material.heightParams.value[2] = kSacks;                       // the shader of walls: how much deeper than the map says, for its open sky (obf2Deeper)
}

void* enhancedGroundLayerHandle(void* handle, void* effect) { return wrapLayer<GroundLayerParameter>(handle, effect); }

void* enhancedSizedLayerHandle(void* handle, void* effect, const char* semantic) { return wrapLayer<SizedLayerParameter>(handle, effect, semantic, static_cast<const char*>(0), static_cast<const char*>(0)); }

void* enhancedRoadLayerHandle(void* handle, void* effect, const char* size, const char* heightMap, const char* height)
{
    return wrapLayer<SizedLayerParameter>(handle, effect, size, heightMap, height);
}

void enhancedRoadHeightLoad(const void* texture, const std::string& picture)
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
    if (ratio < kLowestRoad) { enhancedDropReference(heights); return; }
    std::lock_guard<std::mutex> guard(g_roadLock);
    g_road[texture] = { heights, ratio, 1 };                    // roads are loaded by one thread, so nobody else has put it in since the look above
}

void enhancedRoadHeightRelease(const void* texture)
{
    dx9rend::EngineTexture* old = 0;
    {
        std::lock_guard<std::mutex> guard(g_roadLock);
        const std::unordered_map<const void*, RoadHeight>::iterator found = g_road.find(texture);
        if (found == g_road.end() || --found->second.users > 0) return;
        old = found->second.texture;
        g_road.erase(found);
    }
    enhancedDropReference(old);
}

void enhancedGroundHeightLoad(const void* texture, const std::string& detailMap)
{
    float ratio = 0.0f;
    if (!texture || !::bf2gfx11::active()) return;
    dx9rend::EngineTexture* const heights = loadHeights(detailMap, ratio);
    const int pattern = patternOf(enhancedBaseName(detailMap));
    const GroundHeight entry = { heights, { ratio, ratio, heights ? 1.0f : 0.0f, 0.0f },         // detail maps of the ground are square
                                 { pattern > 0 ? 1.0f : 0.0f, g_listMissing.load(std::memory_order_relaxed) ? 1.0f : 0.0f, pattern > 1 ? 1.0f : 0.0f, 0.0f } };
    dx9rend::EngineTexture* old = 0;
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        GroundHeight& slot = g_ground[texture];                 // a new entry starts with zeros
        old = slot.texture;
        slot = entry;
    }
    if (old) enhancedDropReference(old);
    g_groundUsed.store(true, std::memory_order_release);
}

void enhancedFarMapLoad(const std::string& levelPath, const std::string& farMap)
{
    if (!::bf2gfx11::active()) return;
    // All levels use the same file name, so the list can name the level before it.
    std::string level = levelPath;
    while (!level.empty() && (level.back() == '/' || level.back() == '\\')) level.pop_back();
    level = enhancedBaseName(level);
    const std::string file = enhancedBaseName(farMap);
    const std::string names[4] = { level + "_" + file, level + "_lowdetailtexture", file, "lowdetailtexture" };
    int mode = -1;
    for (const std::string& name : names)
        if (mode < 0) mode = patternOf(name);
    g_farMoves.store(mode > 0, std::memory_order_relaxed);
}

bool enhancedFarMapMoves() { return g_farMoves.load(std::memory_order_relaxed); }

void enhancedGroundHeightsClear()
{
    std::unordered_map<const void*, GroundHeight> old;
    {
        std::lock_guard<std::mutex> guard(g_groundLock);
        old.swap(g_ground);
    }
    for (const std::pair<const void* const, GroundHeight>& entry : old)
        if (entry.second.texture) enhancedDropReference(entry.second.texture);
}

} } }
#endif
