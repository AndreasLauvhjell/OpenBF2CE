// [CHOSEN, not recovered] See EnhancedHeightMaps.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedHeightMaps.h"
#include "EnhancedModelNormals.h"           // enhancedNormalMapFromHeight
#include "EnhancedShaderRedirect.h"
#include "EnhancedSurface.h"
#include "LayerParameter.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>

namespace dice { namespace hfe {

namespace geom {

namespace {

std::mutex g_tableLock;
bool g_patternRead = false;
std::unordered_map<std::string, int> g_patterns;    // name of a texture -> how the ground may move it: 0 = not at all, 1 = moved, 2 = moved and turned (EnhancedHeightMaps.h)
std::atomic<bool> g_listMissing{false};
std::atomic<bool> g_farMoves{false};                // the far map of the present level may be moved

// openbf2.gfx.enhanced.parallax asks for the height maps of the renderer (HeightMaps.h). Called before each load, because the switch can come from a file, the console or a variable.
void wantHeightMaps()
{
    setHeightMapUser(HeightMapsByShaders, ::bf2gfx11::enhanced::get().parallax.load(std::memory_order_relaxed) != 0);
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

struct Pattern { float value[4]; };                              // [0] = 1: may be moved, [1] = 1: there is no list, [2] = 1: may be turned
std::mutex g_groundLock;                                        // guards g_ground
std::unordered_map<const void*, Pattern> g_ground;              // detail map of a ground layer -> its line in the list

// The detail map of a ground layer also hands over how it may be moved.
class PatternLayer final : public LayerParameter
{
public:
    PatternLayer(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect) : LayerParameter(layer), m_pattern(parameterOf(effect, "OBF2GROUNDPATTERN")) {}
    ~PatternLayer() { m_pattern->release(); }

private:
    void textureSet(const void* texture)
    {
        Pattern pattern = { { 0.0f, 0.0f, 0.0f, 0.0f } };
        {
            std::lock_guard<std::mutex> guard(g_groundLock);
            const std::unordered_map<const void*, Pattern>::const_iterator found = g_ground.find(texture);
            if (found != g_ground.end()) pattern = found->second;
        }
        m_pattern->setValue(pattern.value, 0);
    }
    dx9rend::ShaderParameter* m_pattern;
};

// A picture that also hands over its size.
class SizedLayer final : public LayerParameter
{
public:
    SizedLayer(dx9rend::ShaderParameter* layer, dx9rend::Effect* effect, const char* semantic) : LayerParameter(layer), m_size(parameterOf(effect, semantic)) {}
    ~SizedLayer() { m_size->release(); }

private:
    void textureSet(const void* texture) { m_size->setFloat(textureSizeCode(texture)); }
    dx9rend::ShaderParameter* m_size;
};

} // namespace

void enhancedBindHeightMap(RaMaterialParameters& material)
{
    wantHeightMaps();
    if (!enhancedRaOverridesMounted() && (heightMapUsers().load(std::memory_order_relaxed) & HeightMapsByConsole) == 0) return;      // [2] of heightParams, the flag, is 0 from the start
    bindHeightMap(material);
    const dx9rend::EngineTexture* const normals = static_cast<const dx9rend::EngineTexture*>(material.normalMap.value);
    if (normals && material.heightParams.value[2] > 0.0f && enhancedNormalMapFromHeight(normals->name))
        material.heightParams.value[2] = 2.0f;                  // the shader of vehicles takes the direction of the bumps from the height map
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

void* enhancedGroundLayerHandle(void* handle, void* effect) { return wrapLayer<PatternLayer>(groundLayerHandle(handle, effect), effect); }

void* enhancedSizedLayerHandle(void* handle, void* effect, const char* semantic) { return wrapLayer<SizedLayer>(handle, effect, semantic); }

void enhancedRoadHeightLoad(const void* texture, const std::string& picture)
{
    wantHeightMaps();
    roadHeightLoad(texture, picture);
}

void enhancedGroundHeightLoad(const void* texture, const std::string& detailMap)
{
    if (!texture || !::bf2gfx11::active()) return;
    wantHeightMaps();
    groundHeightLoad(texture, detailMap);
    const int pattern = patternOf(textureBaseName(detailMap));
    const Pattern entry = { { pattern > 0 ? 1.0f : 0.0f, g_listMissing.load(std::memory_order_relaxed) ? 1.0f : 0.0f, pattern > 1 ? 1.0f : 0.0f, 0.0f } };
    std::lock_guard<std::mutex> guard(g_groundLock);
    g_ground[texture] = entry;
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
    groundHeightsClear();
    enhancedSurfaceNewLevel();
    std::lock_guard<std::mutex> guard(g_groundLock);
    g_ground.clear();
}

} } }
#endif
