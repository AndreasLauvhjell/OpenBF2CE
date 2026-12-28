// [CHOSEN, not recovered] See EnhancedShaderRedirect.h.
#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"          // logf
#include "../../RendDX9Abi/PluginEntry.h"       // fileManager
#include "EnhancedShaderRedirect.h"
#include "EnhancedWaterDefines.h"
#include "WaterShader.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"  // stockShaders
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/fx/Sm6Twin.h"
#include "../RendMisc/IRenderer.h"              // isExpansionPack
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; }     // BF2Render.cpp

namespace geom {

namespace {
// Base names (lower case) of the stock files that have an enhanced replacement. Water files are NOT here: Real-water owns that redirect.
const char* const kRedirected[] = {
    "terrainshader_hi.fx",
    "terrainshader_shared.fx",        // this one and the next three: only the fog (add-radial-fog.py)
    "rashaderbmadditive.fx",
    "rashader1dif.fx",
    "rashader1dif1boneskinned.fx",
    "rashaderstm.fx",
    "rashaderbm.fx",
    "rashadersm.fx",
    "rashaderleaf.fx",      // also loaded as a file of its own (EffectManager::readEffectFile), not only as an include of the leaf variants
    "rashadertrunkog.fx",
    "rashadertrunkstmdetail.fx",      // also the include of TrunkSTMBase and of the shadowed trunks
    "rashaderroad.fx",                // static meshes under objects/roads/: crossings and road pieces
    "rashaderroaddetail.fx",
    "rashaderroaddetailnoblend.fx",
};

std::string lower(const std::string& s)
{
    std::string r(s);
    for (char& c : r) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return r;
}
}

bool enhancedShaderCandidate(const std::string& fileName, std::string& target)
{
    const std::string low = lower(fileName);
    const char* const xpackPrefix = "mods/xpack/shaders/";
    const char* const bf2Prefix = "shaders/";
    const bool xpack = low.compare(0, std::strlen(xpackPrefix), xpackPrefix) == 0;
    const bool bf2 = !xpack && low.compare(0, std::strlen(bf2Prefix), bf2Prefix) == 0;
    if (!xpack && !bf2)
        return false;
    const size_t prefixLength = std::strlen(xpack ? xpackPrefix : bf2Prefix);
    const std::string base = low.substr(prefixLength);
    for (const char* const name : kRedirected) {
        if (base != name) continue;
        // Keep the original case of the base name; the new files are written in that case by pack-enhanced-shaders.ps1.
        target = std::string(xpack ? "mods/xpack/shaders/obf2_xpack_" : "shaders/obf2_bf2_") + fileName.substr(prefixLength);
        return true;
    }
    return false;
}

bool enhancedTopLevelCandidate(const std::string& path, std::string& target)
{
    static const char* const kTop[] = { "particles.fx", "skydome.fx", "roadcompiled.fx", "decals.fx", "undergrowth.fx", "staticmesh.fx", "meshparticlemesh.fx", "nonscreenalignedparticles.fx", "trail.fx" };
    const char* const prefix = "mods/bf2/shaders/";
    const std::string low = lower(path);
    if (low.compare(0, std::strlen(prefix), prefix) != 0) return false;
    const std::string base = low.substr(std::strlen(prefix));
    for (const char* const name : kTop)
        if (base == name) { target = std::string(prefix) + "obf2_bf2_" + path.substr(std::strlen(prefix)); return true; }
    return false;
}

bool enhancedTopLevelCandidateBoth(const std::string& path, std::string& target)
{
    if (enhancedTopLevelCandidate(path, target)) return true;
    // Effects that have a twin for each game (generated from each game's stock file): soldier shader.
    static const char* const kBoth[] = { "skinnedmesh.fx" };
    const std::string low = lower(path);
    const char* const pre[2] = { "mods/bf2/shaders/", "mods/xpack/shaders/" };
    const char* const out[2] = { "obf2_bf2_", "obf2_xpack_" };
    for (int g = 0; g < 2; ++g) {
        if (low.compare(0, std::strlen(pre[g]), pre[g]) != 0) continue;
        const std::string base = low.substr(std::strlen(pre[g]));
        for (const char* const name : kBoth)
            if (base == name) { target = std::string(pre[g]) + out[g] + path.substr(std::strlen(pre[g])); return true; }
    }
    return false;
}

namespace {

// What the mounted tier zip says about itself (its generated OpenBF2_Tier.fxh). Lines read here, written by pack-enhanced-shaders.ps1:
//   // tier 2026
//   // content <hash over all files of the zip>
//   // override obf2_bf2_RaShaderSTM.fx          (one line per obf2_* file)
struct Override
{
    std::string name;           // "bf2_RaShaderSTM"
    std::string marker;         // "OBF2_Active_bf2_RaShaderSTM"
    bool        xpack = false;
    bool        seen = false;
    int         tier = 0;       // the value of the marker in the compiled effect
};
struct TierInfo
{
    bool                  loaded = false;
    int                   tier = 0;         // 0 = no tier zip mounted
    unsigned long long    hash = 0;
    std::vector<Override> overrides;
};

std::mutex        g_lock;                   // guards everything below
TierInfo          g_info;
std::set<std::string> g_logged;
std::atomic<int>  g_raOverrides{-1};        // -1 = the zip has not been read yet
std::atomic<int>  g_realism{0};             // line "// realism <n>" of the zip; valid when g_raOverrides is
std::atomic<int>  g_year{0};                // line "// tier <n>"; as g_realism
std::atomic<int>  g_viewsSinceNews{0};      // counts up to kQuietViews, then one SUMMARY line; back to 0 on every new override
constexpr int     kQuietViews = 300;        // two to five seconds of play

unsigned long long fnv1a(unsigned long long hash, const std::string& text)
{
    for (const char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return hash;
}

bool readText(const char* const enginePath, std::string& out)
{
    ::renddx9abi::EngineStream stream;
    if (!stream.open(enginePath, 2, 0, 0)) return false;
    const int size = stream.getSize();
    if (size <= 0) return false;
    out.resize(static_cast<std::size_t>(size));
    return stream.read(&out[0], static_cast<unsigned int>(size)) == static_cast<unsigned int>(size);
}

bool startsWith(const std::string& text, const char* const prefix) { return text.compare(0, std::strlen(prefix), prefix) == 0; }

std::atomic<bool> g_loaded{false};          // true: g_info.tier, .hash and the names in .overrides never change again

// The file is read once: archives are mounted at the start of the game and stay. Call without g_lock: the file is read before the lock is taken, because a
// file read takes locks of the engine. Two threads may both read it the first time; only the first result is kept.
void ensureLoaded()
{
    if (g_loaded.load(std::memory_order_acquire)) return;
    std::string text;
    const bool found = readText("mods/bf2/shaders/OpenBF2_Tier.fxh", text) || readText("shaders/OpenBF2_Tier.fxh", text);
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_info.loaded) return;
    struct Publish { ~Publish() { g_loaded.store(g_info.loaded, std::memory_order_release); } } publish;     // runs before the lock is released
    if (!found)
    {
        if (!::dice::hfe::fileManager) return;      // too early, ask again
        g_info.loaded = true;
        ::bf2gfx11::enhanced::stockShaders().store(true, std::memory_order_relaxed);
        ::bf2gfx11::sm6SetZip(false);
        g_raOverrides.store(0, std::memory_order_release);
        ::renddx9abi::logf("[enhanced shaders] no tier zip mounted (shaders/OpenBF2_Tier.fxh not found): stock shaders, all openbf2.gfx.enhanced switches count as off");
        return;
    }
    g_info.loaded = true;
    g_info.hash = fnv1a(14695981039346656037ull, text);
    std::string stamp;                          // the one that pack-enhanced-shaders.ps1 prints
    bool ra = false;
    int model = 5;
    for (std::size_t from = 0; from < text.size();)
    {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        from = to + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (startsWith(line, "// tier ")) g_info.tier = std::atoi(line.c_str() + 8);
        else if (startsWith(line, "// realism ")) g_realism.store(std::atoi(line.c_str() + 11), std::memory_order_relaxed);     // before g_raOverrides, which releases it
        else if (startsWith(line, "// shader model ")) model = std::atoi(line.c_str() + 16);
        else if (startsWith(line, "// content ")) stamp = line.substr(std::strlen("// content "));
        else if (startsWith(line, "// override obf2_"))
        {
            Override o;
            o.name = line.substr(std::strlen("// override obf2_"));
            const std::size_t dot = o.name.rfind('.');
            if (dot != std::string::npos) o.name.resize(dot);
            o.marker = "OBF2_Active_" + o.name;
            o.xpack = startsWith(o.name, "xpack_");
            if (lower(o.name).find("_rashader") != std::string::npos) ra = true;
            g_info.overrides.push_back(o);
        }
    }
    g_year.store(g_info.tier, std::memory_order_relaxed);
    ::bf2gfx11::sm6SetZip(model >= 6);
    ::bf2gfx11::enhanced::stockShaders().store(!ra, std::memory_order_relaxed);
    g_raOverrides.store(ra ? 1 : 0, std::memory_order_release);
    ::renddx9abi::logf("[enhanced shaders] tier zip: tier %d, shader model %d, %u override file(s), content %s, client hash %016llx", g_info.tier, model,
                       static_cast<unsigned int>(g_info.overrides.size()), stamp.empty() ? "(no stamp)" : stamp.c_str(), g_info.hash);
    if (!ra)
        ::renddx9abi::logf("[enhanced shaders] this zip has the original shaders: all openbf2.gfx.enhanced switches count as off");
    if (stamp.empty())
        ::renddx9abi::logf("[enhanced shaders] WARNING: this tier zip has no content stamp. Pack it again (pack-enhanced-shaders.ps1), or old compiled effects may be used");
}

} // namespace

bool enhancedFileExists(const std::string& enginePath)
{
    ::renddx9abi::EngineStream stream;
    return stream.open(enginePath, 2, 0, 0);
}

void enhancedLogRedirect(const char* opener, const std::string& asked, const std::string& target, bool found)
{
    std::lock_guard<std::mutex> guard(g_lock);
    if (!g_logged.insert(std::string(opener) + "|" + lower(asked)).second) return;
    ::renddx9abi::logf("[enhanced shaders] %s: %s -> %s (%s)", opener, asked.c_str(), target.c_str(), found ? "FOUND" : "missing, stock file used");
}

bool enhancedRaOverridesMounted()
{
    const int known = g_raOverrides.load(std::memory_order_acquire);
    if (known >= 0) return known != 0;
    if (!::bf2gfx11::active()) return false;
    ensureLoaded();
    return g_raOverrides.load(std::memory_order_acquire) > 0;
}

int enhancedTierRealism() { return enhancedRaOverridesMounted() ? g_realism.load(std::memory_order_relaxed) : 0; }
int enhancedTierYear() { return enhancedRaOverridesMounted() ? g_year.load(std::memory_order_relaxed) : 0; }

std::string enhancedEffectCacheTag()
{
    if (!::bf2gfx11::active())
    {
        // D3D9: only openbf2.water.shader changes shader text there. Off = the shipped folder name.
        const std::string water = waterShaderDefines() + waterShaderCacheKey();
        if (water.empty()) return water;
        const unsigned long long key = fnv1a(1469598103934665603ull, water);
        char name[32];
        std::snprintf(name, sizeof(name), "_water_%08x", static_cast<unsigned int>(key ^ (key >> 32)));
        return name;
    }
    enhancedRaOverridesMounted();                           // first: it knows whether the water switches count
    // enhancedWaterDefines always holds OBF2_SM5 here; the look defines only when a water switch is on.
    const std::string waterFiles = waterShaderCacheKey();   // empty = shipped water files
    const std::string defines = enhancedWaterDefines() + waterShaderDefines() + waterFiles;
    const bool waterLook = defines.find("OBF2_WATER_LOOK") != std::string::npos;
    if (!enhancedRaOverridesMounted() && !waterLook && waterFiles.empty()) return std::string();
    int tier = 0;
    unsigned long long hash = 0;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        tier = g_info.tier;
        hash = fnv1a(g_info.hash, defines);
    }
    char tag[48];
    std::snprintf(tag, sizeof(tag), "_obf2_%d_%08x", tier, static_cast<unsigned int>(hash ^ (hash >> 32)));
    static std::mutex tagLock;
    static std::string last;
    {
        std::lock_guard<std::mutex> guard(tagLock);
        if (last != tag) { last = tag; ::renddx9abi::logf("[enhanced shaders] compiled Ra effects use their own cache folder, tag %s", tag); }
    }
    return tag;
}

void enhancedNoteEffect(ID3DXEffect* effect, const char* system)
{
    if (!effect || !::bf2gfx11::active()) return;
    ensureLoaded();
    if (!g_loaded.load(std::memory_order_acquire)) return;
    for (Override& o : g_info.overrides)                    // the list and the names are fixed now; only seen and tier need the lock
    {
        const D3DXHANDLE handle = effect->GetParameterByName(0, o.marker.c_str());
        if (!handle) continue;
        INT tier = 0;
        effect->GetInt(handle, &tier);
        {
            std::lock_guard<std::mutex> guard(g_lock);
            if (o.seen && o.tier == tier) continue;
            o.seen = true;
            o.tier = tier;
        }
        D3DXHANDLE technique = effect->GetCurrentTechnique();
        if (!technique) technique = effect->GetTechnique(0);
        D3DXTECHNIQUE_DESC desc;
        const bool named = technique && SUCCEEDED(effect->GetTechniqueDesc(technique, &desc)) && desc.Name;
        ::renddx9abi::logf("[enhanced shaders] ACTIVE %s tier %d technique %s (%s)%s", o.name.c_str(), static_cast<int>(tier), named ? desc.Name : "?", system,
                           tier == g_info.tier ? "" : " WRONG TIER: the compiler did not see the tier of the zip");
        g_viewsSinceNews.store(0, std::memory_order_relaxed);
    }
}

void enhancedSummaryTick()
{
    const int views = g_viewsSinceNews.load(std::memory_order_relaxed);
    if (views > kQuietViews || !::bf2gfx11::active()) return;
    g_viewsSinceNews.store(views + 1, std::memory_order_relaxed);
    if (views < kQuietViews) return;
    ensureLoaded();
    std::lock_guard<std::mutex> guard(g_lock);
    const bool xpack = dx9rend::g_Renderer && static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isExpansionPack();
    unsigned int active = 0, total = 0;
    std::string missing;
    for (const Override& o : g_info.overrides)
    {
        if (o.xpack != xpack) continue;
        ++total;
        if (o.seen && o.tier == g_info.tier) { ++active; continue; }
        missing += missing.empty() ? "; not active: " : ", ";
        missing += o.name;
        if (o.seen) missing += " (wrong tier)";
    }
    ::renddx9abi::logf("[enhanced shaders] SUMMARY: %u of %u overrides active, tier %d%s", active, total, g_info.tier, missing.c_str());
}

} } }
#endif
