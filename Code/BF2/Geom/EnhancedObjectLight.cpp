// [CHOSEN, not recovered] See EnhancedObjectLight.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedObjectLight.h"
#include "EnhancedHeightMaps.h"
#include "EnhancedObjectBreak.h"
#include "EnhancedRealLight.h"
#include "EnhancedShaderRedirect.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/Texture.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend
{
    void* textureManagerGetTexture(const std::string& name);                    // TextureManager.cpp
}

namespace geom {

namespace {

const int kPages = 16;

struct Place
{
    int page;
    float offset[4];                    // width, height, u, v. Height below 0: green is the root of the light of the sky (column `sky_root`)
};

struct ObjectLight
{
    std::string level;                  // that was looked for, also when it has no files
    std::unordered_map<std::string, Place> places;
    EnhancedBreakNames breaks;          // columns `breaks` and `object`: what can be destroyed
    dx9rend::EngineTexture* pages[kPages] = {};     // one reference each, until the next level
    unsigned int missed = 0;
} g_objects;                            // under the LoadLock of StaticMesh::loadLightmap

std::atomic<float> g_bounce{0.0f};      // enhancedObjectBounce

// Pages with traced lamps, and the same pages with the lamps of the original. A mesh keeps the address of its page (EngineTexture), so the two change places by changing the texture inside.
struct LampPages
{
    std::mutex mutex;                   // a level can load on another thread than the one that draws
    bool traced = false;                // the table says so
    bool shown = false;                 // the traced ones are in the pages that the meshes have
    std::vector<std::pair<dx9rend::EngineTexture*, dx9rend::EngineTexture*>> pairs;      // what the meshes have, and the other one (one reference). Empty = one set only
} g_lamps;

void changeLampPages()                  // under the mutex
{
    for (std::pair<dx9rend::EngineTexture*, dx9rend::EngineTexture*>& pair : g_lamps.pairs) std::swap(pair.first->baseTexture, pair.second->baseTexture);
    g_lamps.shown = !g_lamps.shown;
}

std::vector<std::string> splitLine(const std::string& text, std::size_t& from)
{
    std::size_t to = text.find('\n', from);
    if (to == std::string::npos) to = text.size();
    std::vector<std::string> fields(1);
    for (std::size_t i = from; i < to; ++i)
    {
        const char c = text[i];
        if (c == ',') fields.push_back(std::string());
        else if (c != '\r') fields.back() += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    from = to + 1;
    return fields;
}

void clearLevel()
{
    enhancedBreakClear();               // borrows the pages
    {
        std::lock_guard<std::mutex> lock(g_lamps.mutex);
        if (!g_lamps.pairs.empty() && !g_lamps.shown) changeLampPages();        // the texture manager knows them by their names
        for (std::pair<dx9rend::EngineTexture*, dx9rend::EngineTexture*>& pair : g_lamps.pairs) enhancedDropReference(pair.second);
        g_lamps.pairs.clear();
        g_lamps.traced = g_lamps.shown = false;
    }
    for (dx9rend::EngineTexture*& page : g_objects.pages)
    {
        enhancedDropReference(page);
        page = 0;
    }
    g_objects.places.clear();
    g_objects.breaks.clear();
    g_objects.missed = 0;
    g_bounce.store(0.0f);
}

// 0 = the level has new light maps, else the reason for the log
const char* readLevel(const std::string& base)
{
    std::string text;
    if (!enhancedReadText((base + ".objmaps.csv").c_str(), text)) return "no file";
    std::size_t from = 0;
    const std::vector<std::string> heading = splitLine(text, from);
    const char* const names[10] = { "mesh", "key", "x", "y", "z", "new_page", "new_width", "new_height", "new_u", "new_v" };
    std::size_t column[10];
    for (int n = 0; n < 10; ++n)
    {
        column[n] = heading.size();
        for (std::size_t c = 0; c < heading.size(); ++c) if (heading[c] == names[n]) column[n] = c;
        if (column[n] == heading.size()) return "a column is missing in the table";
    }
    std::size_t bounceColumn = heading.size(), breaksColumn = heading.size(), objectColumn = heading.size(), lampsColumn = heading.size(), rootColumn = heading.size();            // may be missing
    for (std::size_t c = 0; c < heading.size(); ++c)
    {
        if (heading[c] == "bounce_scale") bounceColumn = c;
        if (heading[c] == "breaks") breaksColumn = c;
        if (heading[c] == "object") objectColumn = c;
        if (heading[c] == "lamps_traced") lampsColumn = c;
        if (heading[c] == "sky_root") rootColumn = c;
    }
    float bounce = 0.0f;
    bool traced = false;

    bool used[kPages] = {};
    while (from < text.size())
    {
        const std::vector<std::string> line = splitLine(text, from);
        if (line.size() < heading.size()) continue;
        Place place;
        place.page = std::atoi(line[column[5]].c_str());
        for (int i = 0; i < 4; ++i) place.offset[i] = static_cast<float>(std::atof(line[column[6 + i]].c_str()));
        const float* const o = place.offset;
        if (place.page < 0 || place.page >= kPages || !(o[0] > 0.0f && o[1] > 0.0f && o[2] >= 0.0f && o[3] >= 0.0f && o[0] + o[2] <= 1.0f && o[1] + o[3] <= 1.0f)) return "a bad place in the table";
        // The name as the engine makes it (staticMeshLightmapObjectName): whole metres, cut towards zero.
        char where[64];
        std::snprintf(where, sizeof(where), "=%02d=%d=%d=%d", std::atoi(line[column[1]].c_str()), static_cast<int>(std::atof(line[column[2]].c_str())),
                      static_cast<int>(std::atof(line[column[3]].c_str())), static_cast<int>(std::atof(line[column[4]].c_str())));
        if (rootColumn < heading.size() && std::atoi(line[rootColumn].c_str()) != 0) place.offset[1] = -place.offset[1];
        g_objects.places[line[column[0]] + where] = place;
        used[place.page] = true;
        if (breaksColumn < heading.size() && objectColumn < heading.size() && std::atoi(line[breaksColumn].c_str()) != 0)
        {
            const std::string at(where);
            std::vector<int>& numbers = g_objects.breaks[line[column[0]] + at.substr(at.find('=', 1))];         // without the key: the whole thing and its wreck
            const int number = std::atoi(line[objectColumn].c_str());
            if (std::find(numbers.begin(), numbers.end(), number) == numbers.end()) numbers.push_back(number);
        }
        if (bounceColumn < heading.size()) bounce = static_cast<float>(std::atof(line[bounceColumn].c_str()));       // the same in every line
        if (lampsColumn < heading.size()) traced = std::atoi(line[lampsColumn].c_str()) != 0;                                                    // this one too
    }
    if (g_objects.places.empty()) return "the table is empty";
    bool both = traced;
    for (int k = 0; k < kPages && both; ++k) both = !used[k] || enhancedFileExists(base + "_objlightold-" + std::to_string(k) + ".dds");
    if (traced && !both && ::bf2gfx11::enhanced::get().tracedLamps.load(std::memory_order_relaxed) == 0) return "left out, the lamps in them are traced and openbf2.gfx.enhanced.tracedLamps is 0";

    for (int k = 0; k < kPages; ++k)
    {
        if (!used[k]) continue;
        // No second dot in the name: getTexture cuts the extension off, and the later load takes another dot for an extension and finds no file.
        const std::string file = base + "_objlight-" + std::to_string(k) + ".dds";
        if (!enhancedFileExists(file)) return "a page is missing";
        g_objects.pages[k] = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(file));
        if (!g_objects.pages[k]) return "a page can not be read";       // while a level loads there is no picture in it yet: TextureManager::sweepPass2 reads the file
    }
    if (bounce > 0.0f && bounce <= 16.0f) g_bounce.store(bounce);
    if (traced)
    {
        std::lock_guard<std::mutex> lock(g_lamps.mutex);
        g_lamps.traced = g_lamps.shown = true;
        for (int k = 0; k < kPages && both; ++k)
        {
            if (!used[k]) continue;
            dx9rend::EngineTexture* const other = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerGetTexture(base + "_objlightold-" + std::to_string(k) + ".dds"));
            if (other) g_lamps.pairs.push_back(std::make_pair(g_objects.pages[k], other));
            else both = false;
        }
        if (!both)                      // all of them or none
        {
            for (std::pair<dx9rend::EngineTexture*, dx9rend::EngineTexture*>& pair : g_lamps.pairs) enhancedDropReference(pair.second);
            g_lamps.pairs.clear();
        }
        ::renddx9abi::logf("[enhanced light] the lamps in the new light maps are traced; openbf2.gfx.enhanced.tracedLamps works %s", both ? "live" : "when a level loads");
    }
    return 0;
}

} // namespace

float enhancedObjectBounce() { return g_bounce.load(std::memory_order_relaxed); }

bool enhancedObjectLampsTraced()
{
    std::lock_guard<std::mutex> lock(g_lamps.mutex);
    if (!g_lamps.traced) return false;
    const bool wanted = ::bf2gfx11::enhanced::get().tracedLamps.load(std::memory_order_relaxed) != 0;
    if (wanted != g_lamps.shown && !g_lamps.pairs.empty())
    {
        bool there = true;              // while a level loads the pictures are not read yet
        for (const std::pair<dx9rend::EngineTexture*, dx9rend::EngineTexture*>& pair : g_lamps.pairs) there = there && pair.first->baseTexture && pair.second->baseTexture;
        if (there) changeLampPages();
    }
    return g_lamps.shown;
}

bool enhancedObjectLight(const std::string& objectName, float offset[4], dx9rend::EngineTexture*& texture)
{
    if (!::bf2gfx11::active() || ::bf2gfx11::enhanced::get().objectLight.load(std::memory_order_relaxed) == 0 || enhancedTierRealism() == 0 || !enhancedRaOverridesMounted())
    {
        if (!g_objects.level.empty() && g_objects.level != enhancedLevelName()) { clearLevel(); g_objects.level.clear(); }      // the pages of the level before
        return false;
    }
    const std::string level = enhancedLevelName();
    if (level != g_objects.level)
    {
        clearLevel();
        g_objects.level = level;
        const char* const fault = readLevel("objects/lightmaps-new/" + level);
        ::renddx9abi::logf("[enhanced light] new light maps of the objects of %s: %s, %u place(s)", level.c_str(), fault ? fault : "read", static_cast<unsigned int>(g_objects.places.size()));
        if (fault) clearLevel();
        else enhancedBreakLevel(level, "objects/lightmaps-new/" + level + ".objbreak", g_objects.breaks, g_objects.pages, kPages);
    }
    if (g_objects.places.empty()) return false;

    std::string name(objectName);
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::unordered_map<std::string, Place>::const_iterator found = g_objects.places.find(name);
    if (found == g_objects.places.end())
    {
        if (++g_objects.missed <= 20) ::renddx9abi::logf("[enhanced light] %s has no new light map, it keeps the original one", name.c_str());
        return false;
    }
    const Place& place = found->second;
    offset[0] = -place.offset[0];       // negative = a new page
    for (int i = 1; i < 4; ++i) offset[i] = place.offset[i];
    texture = g_objects.pages[place.page];
    dx9rend::textureAddRef(texture);
    return true;
}

} } }
#endif
