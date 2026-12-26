// [CHOSEN, not recovered] See EnhancedSurface.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedSurface.h"
#include "EnhancedHeightMaps.h"                   // enhancedBaseName, enhancedReadText, enhancedDropReference
#include "EnhancedModelNormals.h"
#include "EnhancedShaderRedirect.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>

namespace dice { namespace hfe {

namespace dx9rend { void* textureManagerGetTexture(const std::string& name); }       // TextureManager.cpp

namespace geom {

namespace {

struct Surface { float roughness, metal; bool map; };
std::mutex g_lock;
bool g_read = false;
std::unordered_map<std::string, Surface> g_table;
std::unordered_map<std::string, bool> g_beside;             // <path of a texture without extension>_rm.dds: is it there?

void readTable()
{
    if (g_read || !::dice::hfe::fileManager) return;
    g_read = true;
    std::string text;
    if (!enhancedReadText("objects/surface.csv", text))
    {
        ::renddx9abi::logf("[enhanced surface] no objects/surface.csv: only the console values count");
        return;
    }
    unsigned bad = 0;
    for (std::size_t from = 0; from < text.size();)
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = text.substr(from, to - from);
        from = to + 1;
        const std::size_t a = line.find(','), b = a == std::string::npos ? a : line.find(',', a + 1), c = b == std::string::npos ? b : line.find(',', b + 1);
        if (c == std::string::npos || a == 0) { ++bad; continue; }
        const Surface s = { static_cast<float>(std::atof(line.c_str() + a + 1)), static_cast<float>(std::atof(line.c_str() + b + 1)), std::atoi(line.c_str() + c + 1) == 1 };
        if (s.roughness >= 0.05f && s.roughness <= 1.0f && s.metal >= 0.0f && s.metal <= 1.0f) g_table[line.substr(0, a)] = s;
        else ++bad;                             // also the heading line
    }
    ::renddx9abi::logf("[enhanced surface] objects/surface.csv: %u texture(s), %u line(s) not used (the heading is one)", static_cast<unsigned int>(g_table.size()), bad);
}

} // namespace

namespace { float sizeOfPicture(const RaMaterialParameters& material) { return enhancedSizeCode(material.detailMap.value && material.normalMap.value ? material.normalMap.value : material.diffuseMap.value); } }

void enhancedSurfaceSize(RaMaterialParameters& material)
{
    float& size = material.surfaceRow.value[3];
    if (!::bf2gfx11::active() || (size != 0.0f && size != -0.25f)) return;
    const float code = sizeOfPicture(material);
    if (code > 0.0f) size = size < 0.0f ? -code : code;
}

void enhancedSurfaceNewLevel()
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_beside.clear();
}

void enhancedBindSurface(RaMaterialParameters& material)
{
    for (float& v : material.surfaceRow.value) v = 0.0f;        // roughness 0: not known, the highlight stays
    if (::bf2gfx11::active()) material.surfaceRow.value[3] = sizeOfPicture(material);      // closeDetail; 0 while a level loads, see enhancedSurfaceSize
    if (const dx9rend::EngineTexture* const normals = material.detailMap.value ? 0 : static_cast<const dx9rend::EngineTexture*>(material.normalMap.value))      // vehicles and weapons only
        if (enhancedNormalMapTurned(normals->name)) material.surfaceRow.value[3] = material.surfaceRow.value[3] > 0.0f ? -material.surfaceRow.value[3] : -0.25f;      // below 0 = turn red round; 0.25 = no size
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().surface.load(std::memory_order_relaxed) || !enhancedRaOverridesMounted()) return;
    const dx9rend::EngineTexture* const source = static_cast<const dx9rend::EngineTexture*>(material.detailMap.value ? material.detailMap.value : material.diffuseMap.value);
    if (!source) return;
    const std::string key = enhancedBaseName(source->name);
    std::string file = enhancedStem(source->name) + "_rm.dds";    // beside the texture first: all files of an object can lie together
    Surface found = { 0.6f, 0.0f, false };                      // for a map without a line in the table: closeDetail asks how rough the whole surface is
    {
        std::lock_guard<std::mutex> guard(g_lock);
        readTable();
        const std::unordered_map<std::string, bool>::const_iterator known = g_beside.find(file);
        const bool beside = known != g_beside.end() ? known->second : (g_beside[file] = enhancedFileExists(file));
        const std::unordered_map<std::string, Surface>::const_iterator at = g_table.find(key);
        if (at == g_table.end() && !beside) return;
        if (at != g_table.end()) found = at->second;
        if (beside) found.map = true;
        else file = "objects/surface/" + key + "_rm.dds";
    }
    material.surfaceRow.value[0] = found.roughness;
    material.surfaceRow.value[1] = found.metal;
    if (!found.map || !enhancedFileExists(file)) return;
    dx9rend::EngineTexture* const map = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(file));
    if (!map) return;
    holderSetTexture(material.surfaceMap, map);
    enhancedDropReference(map);                                   // the holder has its own reference now
    material.surfaceRow.value[2] = 1.0f;
}

} } }
#endif
