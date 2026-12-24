// [CHOSEN, not recovered] See EnhancedRoundEnds.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedRoundEnds.h"
#include "EnhancedHeightMaps.h"                   // enhancedBaseName, enhancedReadText
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>

namespace dice { namespace hfe { namespace geom {

namespace {

struct Range { float u0, u1; };
std::mutex g_lock;
bool g_read = false;
std::unordered_map<std::string, Range> g_table;      // "<mesh>/<material>"

// The archives are mounted at the start of the game and stay, so the table is read once.
void readTable()
{
    if (g_read || !::dice::hfe::fileManager) return;
    g_read = true;
    std::string text;
    if (!enhancedReadText("objects/roundends.csv", text))
    {
        ::renddx9abi::logf("[enhanced round ends] no objects/roundends.csv: all ends stay flat");
        return;
    }
    unsigned int bad = 0;
    for (std::size_t from = 0; from < text.size();)
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        const std::string line = text.substr(from, to - from);
        from = to + 1;
        const std::size_t a = line.find(','), b = a == std::string::npos ? a : line.find(',', a + 1), c = b == std::string::npos ? b : line.find(',', b + 1);
        if (c == std::string::npos || a == 0) { ++bad; continue; }
        const Range range = { static_cast<float>(std::atof(line.c_str() + b + 1)), static_cast<float>(std::atof(line.c_str() + c + 1)) };
        if (range.u1 > range.u0) g_table[enhancedBaseName(line.substr(0, a) + ".staticmesh") + "/" + std::to_string(std::atoi(line.c_str() + a + 1))] = range;
        else ++bad;                             // also the heading line
    }
    ::renddx9abi::logf("[enhanced round ends] objects/roundends.csv: %u material(s), %u line(s) not used (the heading is one)", static_cast<unsigned int>(g_table.size()), bad);
}

} // namespace

bool enhancedRoundEnd(const std::string& meshName, unsigned int material, float& u0, float& u1)
{
    if (!::bf2gfx11::active() || !::bf2gfx11::enhanced::get().roundEnds.load(std::memory_order_relaxed)) return false;
    std::lock_guard<std::mutex> guard(g_lock);
    readTable();
    const std::unordered_map<std::string, Range>::const_iterator found = g_table.find(enhancedBaseName(meshName + ".staticmesh") + "/" + std::to_string(material));
    if (found == g_table.end()) return false;
    u0 = found->second.u0;
    u1 = found->second.u1;
    return true;
}

} } }
#endif
