// [CHOSEN, not recovered] See EnhancedModelNormals.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedModelNormals.h"
#include "EnhancedHeightMaps.h"
#include "EnhancedShaderRedirect.h"            // enhancedFileExists
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace dice { namespace hfe { namespace geom {

namespace {

std::mutex g_lock;
bool g_read = false;
std::unordered_map<std::string, std::string> g_table;      // colour map (enhancedBaseName) -> path of the normal map
std::unordered_set<std::string> g_turned;                  // normal maps (enhancedBaseName) with red the other way round
std::unordered_set<std::string> g_fromHeight;              // normal maps with parts turned either way: the height map says which way a bump leans

// The archives are mounted at the start of the game and stay, so the table is read once.
void readTable()
{
    if (g_read || !::dice::hfe::fileManager) return;
    g_read = true;
    std::string text;
    if (enhancedReadText("objects/normals-turned.csv", text))
    {
        for (std::size_t from = 0; from < text.size();)
        {
            std::size_t to = text.find('\n', from);
            if (to == std::string::npos) to = text.size();
            const std::string line = text.substr(from, to - from);
            from = to + 1;
            const std::size_t comma = line.find(',');
            if (comma == std::string::npos || comma == 0) continue;
            if (line.compare(comma + 1, 1, "r") == 0) g_turned.insert(enhancedBaseName(line.substr(0, comma) + ".dds"));
            else if (line.compare(comma + 1, 1, "h") == 0) g_fromHeight.insert(enhancedBaseName(line.substr(0, comma) + ".dds"));
        }
        ::renddx9abi::logf("[enhanced normals] objects/normals-turned.csv: red is turned back in %u normal map(s)", static_cast<unsigned int>(g_turned.size()));
    }
    text.clear();
    if (!enhancedReadText("objects/modelnormals.csv", text))
    {
        ::renddx9abi::logf("[enhanced normals] no objects/modelnormals.csv: weapons and wrecks stay as in the original game");
        return;
    }
    unsigned int missing = 0;
    for (std::size_t from = 0; from < text.size();)
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t comma = line.find(',');
        if (comma == std::string::npos || comma == 0 || line.find(".dds", comma) == std::string::npos) continue;      // also the heading line
        const std::string file = line.substr(comma + 1, line.find(".dds", comma) + 4 - (comma + 1));
        if (enhancedFileExists(file)) g_table[enhancedBaseName(line.substr(0, comma) + ".dds")] = file;
        else ++missing;
    }
    ::renddx9abi::logf("[enhanced normals] objects/modelnormals.csv: %u normal map(s) for weapons and wrecks, %u not found", static_cast<unsigned int>(g_table.size()), missing);
}

} // namespace

bool enhancedModelNormalMap(const std::string& diffuseMap, std::string& normalMap)
{
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().modelNormals.load(std::memory_order_relaxed)) return false;
    std::lock_guard<std::mutex> guard(g_lock);
    readTable();
    const std::unordered_map<std::string, std::string>::const_iterator found = g_table.find(enhancedBaseName(diffuseMap));
    if (found == g_table.end()) return false;
    normalMap = found->second;
    return true;
}

bool enhancedNormalMapTurned(const std::string& normalMap)
{
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().modelNormals.load(std::memory_order_relaxed)) return false;
    std::lock_guard<std::mutex> guard(g_lock);
    readTable();
    return g_turned.count(enhancedBaseName(normalMap)) != 0;
}

bool enhancedNormalMapFromHeight(const std::string& normalMap)
{
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().modelNormals.load(std::memory_order_relaxed)) return false;
    std::lock_guard<std::mutex> guard(g_lock);
    readTable();
    return g_fromHeight.count(enhancedBaseName(normalMap)) != 0;
}

} } }
#endif
