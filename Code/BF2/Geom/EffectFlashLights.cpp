// [CHOSEN, not recovered] See EffectFlashLights.h. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
#ifdef BF2_IMAGE_RENDDX9
#include "EffectFlashLights.h"
#include "EnhancedAirFlow.h"
#include "EnhancedFlames.h"
#include "EnhancedRealFlash.h"
#include "HeatHazeSources.h"
#include "WeaponLights.h"
#include "../Core/EnhancedFxEvents.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace dice { namespace hfe { namespace geom {

namespace {

// One kind of flash. `name` is the exact effect (EffectBundle template) name in lower case, or a prefix when it ends with '*'. The names come from the
// game's own Effects .con files (bf2 objects: e_exp_*, e_vexp_*, e_muzz_*), listed in note 08. The first match wins. Numbers are [CHOSEN] guesses, tuned later.
struct FlashKind {
    const char* name;
    float peak;       // intensity multiplier of `color` at the peak
    float range;      // metres, reach of the light (the many-lights path has no 100 m cap)
    float tau;        // seconds, decay time constant
    float duration;   // seconds, hard end
    float hot[3];     // colour at the peak (linear)
    float cool[3];    // colour late in the decay
    float hazeRadius; // metres, 0 = no heat haze with this flash. Only what burns has it: vehicles and fuel. A grenade, a shell or a bomb leaves no hot air to be seen
    float hazeStrength;
    float hazeSeconds;
};
const FlashKind kKinds[] = {
    // explosions (e_exp_*): size from the name
    { "e_exp_xlarge",   9.0f, 45.0f, 0.28f, 1.4f, {1.00f, 0.84f, 0.58f}, {1.00f, 0.38f, 0.10f},  0.0f, 0.0f, 0.0f },
    { "e_exp_large",    7.0f, 32.0f, 0.22f, 1.1f, {1.00f, 0.83f, 0.56f}, {1.00f, 0.38f, 0.10f},  0.0f, 0.0f, 0.0f },
    { "e_exp_fuel",     7.0f, 36.0f, 0.45f, 2.0f, {1.00f, 0.74f, 0.40f}, {1.00f, 0.30f, 0.06f}, 12.0f, 0.9f, 4.0f },
    { "e_exp_medium",   6.0f, 24.0f, 0.18f, 0.9f, {1.00f, 0.82f, 0.55f}, {1.00f, 0.38f, 0.10f},  0.0f, 0.0f, 0.0f },
    { "e_exp_small",    4.5f, 15.0f, 0.14f, 0.7f, {1.00f, 0.82f, 0.55f}, {1.00f, 0.38f, 0.10f},  0.0f, 0.0f, 0.0f },
    { "e_exp_air",      6.0f, 26.0f, 0.18f, 0.9f, {1.00f, 0.82f, 0.55f}, {1.00f, 0.38f, 0.10f},  0.0f, 0.0f, 0.0f },
    { "e_exp_aa_large", 5.0f, 22.0f, 0.12f, 0.6f, {1.00f, 0.80f, 0.50f}, {1.00f, 0.35f, 0.08f},  0.0f, 0.0f, 0.0f },
    { "e_exp_aa_small", 3.5f, 14.0f, 0.10f, 0.5f, {1.00f, 0.80f, 0.50f}, {1.00f, 0.35f, 0.08f},  0.0f, 0.0f, 0.0f },
    { "e_exp_claymore", 5.0f, 18.0f, 0.10f, 0.5f, {1.00f, 0.84f, 0.60f}, {1.00f, 0.40f, 0.12f},  0.0f, 0.0f, 0.0f },
    { "e_exp_mineexp",  5.0f, 18.0f, 0.12f, 0.6f, {1.00f, 0.84f, 0.60f}, {1.00f, 0.40f, 0.12f},  0.0f, 0.0f, 0.0f },
    { "e_exp_grenade",  5.0f, 18.0f, 0.12f, 0.6f, {1.00f, 0.80f, 0.50f}, {1.00f, 0.35f, 0.08f},  0.0f, 0.0f, 0.0f },
    { "e_exp_flashbang",8.0f, 30.0f, 0.08f, 0.35f, {0.85f, 0.92f, 1.00f}, {0.60f, 0.70f, 1.00f}, 0.0f, 0.0f, 0.0f },
    // vehicle explosions
    { "e_vexp_*",       7.0f, 30.0f, 0.22f, 1.1f, {1.00f, 0.82f, 0.55f}, {1.00f, 0.36f, 0.09f},  8.0f, 0.7f, 2.5f },
    // heavy muzzle flashes (the other weapons are in WeaponLights.cpp)
    { "e_muzz_tank",    5.0f, 16.0f, 0.04f, 0.15f, {1.00f, 0.86f, 0.62f}, {1.00f, 0.50f, 0.20f}, 0.0f, 0.0f, 0.0f },
    { "e_muzz_artillery",6.0f,20.0f, 0.05f, 0.2f, {1.00f, 0.86f, 0.62f}, {1.00f, 0.50f, 0.20f},  0.0f, 0.0f, 0.0f },
    { "e_muzz_rocketpod",4.0f,14.0f, 0.04f, 0.15f, {1.00f, 0.84f, 0.58f}, {1.00f, 0.45f, 0.15f}, 0.0f, 0.0f, 0.0f },
    { "e_muzz_tow",     3.5f, 12.0f, 0.04f, 0.15f, {1.00f, 0.84f, 0.58f}, {1.00f, 0.45f, 0.15f},  0.0f, 0.0f, 0.0f },
    { "e_muzz_eryx",    3.5f, 12.0f, 0.04f, 0.15f, {1.00f, 0.84f, 0.58f}, {1.00f, 0.45f, 0.15f},  0.0f, 0.0f, 0.0f },
    { "e_muzz_predator",3.5f, 12.0f, 0.04f, 0.15f, {1.00f, 0.84f, 0.58f}, {1.00f, 0.45f, 0.15f},  0.0f, 0.0f, 0.0f },
};

struct Flash { const FlashKind* kind; float pos[3]; double start; };

// Lights that stay on until the bundle stops (fires). [CHOSEN] numbers.
struct Fire { unsigned long long key; float pos[3]; double start; double stopAt; };   // stopAt < 0: still burning
std::vector<Fire> g_fires;
const size_t kMaxFires = 64;
bool isFireName(const std::string& n)
{
    return (n.compare(0, 7, "e_samb_") == 0 || n.compare(0, 9, "e_dstate_") == 0) && n.find("fire") != std::string::npos;
}

// [CHOSEN] Pushes on the plants (openbf2.gfx.enhanced.wind). Explosions: one entry each, 3 s. Helicopters: from the start to the stop of their wind effect, at the point on the ground.
struct Push { float pos[3]; float reach; double start; };
struct Draft { unsigned long long key; float pos[3]; double start; double stopAt; };    // stopAt < 0: still there
std::vector<Push> g_pushes;
std::vector<Draft> g_drafts;
const size_t kMaxPushes = 16;
const float kDraftReach = 18.0f, kDraftPower = 0.5f;
bool isDraftName(const std::string& n) { return n.compare(0, 16, "e_ade_helidraft_") == 0; }
bool pushesPlants(const FlashKind& k) { return std::strncmp(k.name, "e_muzz_", 7) != 0 && std::strcmp(k.name, "e_exp_flashbang") != 0; }

std::mutex g_lock;
std::vector<Flash> g_flashes;
const size_t kMaxFlashes = 256;

double nowSeconds()
{
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}

std::string lower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

bool effectFlashLightsKnow(const std::string& effectName)
{
    if (!::bf2gfx11::enhanced::get().effectLights.load(std::memory_order_relaxed)) return false;
    const std::string name = lower(effectName);
    for (const FlashKind& k : kKinds)
    {
        const size_t n = std::strlen(k.name);
        const bool prefix = n && k.name[n - 1] == '*';
        if (prefix ? name.compare(0, n - 1, k.name, n - 1) == 0 : name == k.name) return true;
    }
    return false;
}

void effectFlashLightsStart(const std::string& effectName, float x, float y, float z)
{
    const auto& sw = ::bf2gfx11::enhanced::get();
    if (!sw.effectLights.load(std::memory_order_relaxed) && !sw.heatHaze.load(std::memory_order_relaxed) && !sw.shockwave.load(std::memory_order_relaxed)
        && !sw.wind.load(std::memory_order_relaxed))
        return;
    const std::string name = lower(effectName);
    for (const FlashKind& k : kKinds) {
        const size_t n = std::strlen(k.name);
        const bool prefix = n && k.name[n - 1] == '*';
        if (prefix ? name.compare(0, n - 1, k.name, n - 1) != 0 : name != k.name) continue;
        const double now = nowSeconds();
        {
            std::lock_guard<std::mutex> guard(g_lock);
            // The same bundle can report twice (restart, message plus update): ignore an equal kind within 0.15 s and 1.5 m.
            for (const Flash& o : g_flashes) {
                const float dx = o.pos[0] - x, dy = o.pos[1] - y, dz = o.pos[2] - z;
                if (o.kind == &k && now - o.start < 0.15 && dx * dx + dy * dy + dz * dz < 2.25f) return;
            }
            if (g_flashes.size() >= kMaxFlashes)
                g_flashes.erase(g_flashes.begin());           // oldest goes first
            Flash f; f.kind = &k; f.pos[0] = x; f.pos[1] = y; f.pos[2] = z; f.start = now;
            g_flashes.push_back(f);   // also with the lights off: the test above needs it for haze and shock wave (only Collect turns it into a light)
            if (sw.wind.load(std::memory_order_relaxed) && pushesPlants(k))
            {
                if (g_pushes.size() >= kMaxPushes) g_pushes.erase(g_pushes.begin());
                Push p; p.pos[0] = x; p.pos[1] = y; p.pos[2] = z; p.reach = 0.7f * k.range; p.start = now;      // 10 m small, 13 m grenade, 22 m large, 31 m xlarge
                g_pushes.push_back(p);
            }
        }
        if (k.hazeRadius > 0.0f)
            heatHazeAddSource(x, y + 1.0f, z, k.hazeRadius, k.hazeStrength, k.hazeSeconds);   // no-op while openbf2.gfx.enhanced.heatHaze is off
        shockwaveAddSource(x, y + 0.5f, z, enhancedRealFlashCharge(name.c_str()), name.compare(0, 7, "e_vexp_") == 0);       // no-op while openbf2.gfx.enhanced.shockwave is off, and for shots
        return;
    }
}

void effectFlashLightsStartKeyed(const std::string& effectName, unsigned long long key, float x, float y, float z)
{
    const std::string name = lower(effectName);
    if (isDraftName(name))
    {
        if (!::bf2gfx11::enhanced::get().wind.load(std::memory_order_relaxed)) return;
        std::lock_guard<std::mutex> guard(g_lock);
        for (Draft& d : g_drafts)
            if (d.key == key) { d.stopAt = -1.0; d.pos[0] = x; d.pos[1] = y; d.pos[2] = z; return; }
        if (g_drafts.size() >= kMaxPushes) g_drafts.erase(g_drafts.begin());
        Draft d; d.key = key; d.pos[0] = x; d.pos[1] = y; d.pos[2] = z; d.start = nowSeconds(); d.stopAt = -1.0;
        g_drafts.push_back(d);
        return;
    }
    if (weaponLightsStart(name, key, x, y, z)) return;
    if (!isFireName(name))
    {
        effectFlashLightsStart(effectName, x, y, z);   // one-shot flashes and haze: its own switch checks
        return;
    }
    if (!::bf2gfx11::enhanced::get().effectLights.load(std::memory_order_relaxed) && !::bf2gfx11::enhanced::get().heatHaze.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    for (Fire& f : g_fires)
        if (f.key == key) { f.stopAt = -1.0; return; }   // restart of the same bundle: keep burning
    if (g_fires.size() >= kMaxFires)
        g_fires.erase(g_fires.begin());
    Fire f; f.key = key; f.pos[0] = x; f.pos[1] = y; f.pos[2] = z; f.start = nowSeconds(); f.stopAt = -1.0;
    g_fires.push_back(f);
}

void effectFlashLightsStop(unsigned long long key)
{
    std::lock_guard<std::mutex> guard(g_lock);
    for (Fire& f : g_fires)
        if (f.key == key && f.stopAt < 0.0) f.stopAt = nowSeconds();
    for (Draft& d : g_drafts)
        if (d.key == key && d.stopAt < 0.0) d.stopAt = nowSeconds();
}

void effectFlashLightsMove(unsigned long long key, float x, float y, float z)
{
    std::lock_guard<std::mutex> guard(g_lock);
    for (Fire& f : g_fires)
        if (f.key == key) { f.pos[0] = x; f.pos[1] = y; f.pos[2] = z; return; }
    for (Draft& d : g_drafts)
        if (d.key == key) { d.pos[0] = x; d.pos[1] = y; d.pos[2] = z; return; }
}

void effectFlashLightsPumpEvents()
{
    namespace P = ::dice::hfe::enhancedfx;
    const auto& sw = ::bf2gfx11::enhanced::get();
    P::setGlowReach(sw.vanillaLightGlow.load(std::memory_order_relaxed) ? sw.vanillaLightGlowReach.load(std::memory_order_relaxed) : 0.0f);      // 0 = not drawn
    const bool wanted = sw.effectLights.load(std::memory_order_relaxed) || sw.heatHaze.load(std::memory_order_relaxed) || sw.shockwave.load(std::memory_order_relaxed)
        || sw.wind.load(std::memory_order_relaxed) || weaponLightsWanted();
    P::want(wanted);
    static bool tracersWanted = false;
    if (tracersWanted || tracerLightsWanted())          // the first frame after "off" still empties the table
    {
        tracersWanted = tracerLightsWanted();
        P::wantTracers(tracersWanted);
        P::drainTracers([](unsigned long long key, const char* mesh, float x, float y, float z) { tracerLightsMove(key, mesh, x, y, z); });
    }
    static bool wasWanted = false;
    if (!wanted && !wasWanted) return;      // nothing was pushed: no lock while every switch is off
    wasWanted = wanted;                     // the first frame after "off" still empties the ring
    P::Event e;
    while (P::pop(e))
    {
        if (e.kind == 1) effectFlashLightsStop(e.key);
        else if (e.kind == 2 || e.kind == 3) shockwaveAddBlast(e.pos[0], e.pos[1] + 0.5f, e.pos[2], e.radius, e.damage, e.kind == 3);
        else effectFlashLightsStartKeyed(e.name, e.key, e.pos[0], e.pos[1], e.pos[2]);
    }
    // Starts first, then the positions of the fires (one slot per fire, so at most one position per fire per frame).
    P::drainMoves([](unsigned long long key, float x, float y, float z) { effectFlashLightsMove(key, x, y, z); });
    {   // Fires that went out (0.4 s ago: their light fades that long). Not only in Collect: that one leaves early with flameLight 1 or effectLights 0, and a full list would drop fires that still burn.
        const double t = nowSeconds();
        std::lock_guard<std::mutex> guard(g_lock);
        g_fires.erase(std::remove_if(g_fires.begin(), g_fires.end(), [t](const Fire& f) { return f.stopAt >= 0.0 && t - f.stopAt > 0.4; }), g_fires.end());
    }
    if (sw.heatHaze.load(std::memory_order_relaxed))                 // [CHOSEN] hot air over the fires that burn: from the flames up to 3.5 m
    {
        std::lock_guard<std::mutex> guard(g_lock);
        for (const Fire& f : g_fires)
        {
            if (f.stopAt >= 0.0) continue;
            const float from[3] = { f.pos[0], f.pos[1] + 0.8f, f.pos[2] }, to[3] = { f.pos[0], f.pos[1] + 3.5f, f.pos[2] };
            heatHazeSetSource(HazeFire, f.key, from, to, 0.7f, 1.3f, 0.6f, false);
        }
    }
    static bool reported = false;
    if (!reported && P::ring().dropped.load(std::memory_order_relaxed) > 0)
    {
        reported = true;
        std::fprintf(stderr, "[enhanced fx] event ring overflowed %u time(s): start/stop events were dropped (logged once)\n", P::ring().dropped.load(std::memory_order_relaxed));
    }
}

void effectPlantPushes(const float camera[3], float places[16], float state[4])
{
    std::memset(places, 0, 16 * sizeof(float));
    std::memset(state, 0, 4 * sizeof(float));
    struct Near { float gap; const float* pos; float reach; float state; };
    std::vector<Near> list;
    const double now = nowSeconds();
    std::lock_guard<std::mutex> guard(g_lock);
    g_pushes.erase(std::remove_if(g_pushes.begin(), g_pushes.end(), [now](const Push& p) { return now - p.start > 3.0; }), g_pushes.end());
    g_drafts.erase(std::remove_if(g_drafts.begin(), g_drafts.end(), [now](const Draft& d) { return (d.stopAt >= 0.0 && now - d.stopAt > 1.0) || now - d.start > 1800.0; }), g_drafts.end());
    if (g_pushes.empty() && g_drafts.empty()) return;
    const auto gap = [camera](const float* p) { const float x = p[0] - camera[0], y = p[1] - camera[1], z = p[2] - camera[2]; return std::sqrt(x * x + y * y + z * z); };
    for (const Push& p : g_pushes) list.push_back(Near{ gap(p.pos) - p.reach, p.pos, p.reach, static_cast<float>(now - p.start) });
    for (const Draft& d : g_drafts)
    {
        double level = (std::min)(1.0, now - d.start);                              // one second to grow, one second to fade
        if (d.stopAt >= 0.0) level *= 1.0 - (now - d.stopAt);
        if (enhancedAirRotorNear(d.pos)) level = 0.0;                               // the rotor itself is known: OpenBF2_Wind.hlsli makes its air
        if (level > 0.001) list.push_back(Near{ gap(d.pos) - kDraftReach, d.pos, kDraftReach, -kDraftPower * static_cast<float>(level) });
    }
    const size_t n = (std::min)(list.size(), static_cast<size_t>(4));
    std::partial_sort(list.begin(), list.begin() + n, list.end(), [](const Near& a, const Near& b) { return a.gap < b.gap; });
    for (size_t i = 0; i < n; ++i)
    {
        for (int c = 0; c < 3; ++c) places[i * 4 + c] = list[i].pos[c];
        places[i * 4 + 3] = list[i].reach;
        state[i] = list[i].state;
    }
}

void effectFlashLightsCollect(std::vector<FlashItem>& out)
{
    if (!::bf2gfx11::enhanced::get().effectLights.load(std::memory_order_relaxed))
        return;
    const double now = nowSeconds();
    const bool real = enhancedRealFlashWanted();
    std::lock_guard<std::mutex> guard(g_lock);
    for (size_t i = 0; i < g_flashes.size();) {
        const Flash& f = g_flashes[i];
        const float t = static_cast<float>(now - f.start);
        if (real && enhancedRealFlashAdd(f.kind->name, f.pos, f.start, 1.0f, out))
        {
            // Never before 0.2 s: effectFlashLightsStart needs the list to know a bundle that reports twice.
            if (t >= std::max(enhancedRealFlashSeconds(f.kind->name), 0.2f)) g_flashes.erase(g_flashes.begin() + i); else ++i;
            continue;
        }
        if (t >= f.kind->duration) { g_flashes.erase(g_flashes.begin() + i); continue; }
        ++i;
        // Two-frame style ramp (0.03 s) so the light does not pop, then exponential decay.
        const float ramp = std::min(1.0f, t / 0.03f);
        const float decay = std::exp(-t / f.kind->tau);
        const float level = f.kind->peak * ramp * decay;
        // Colour moves from the hot to the cool colour as the flash dies (1 at the peak, 0 late).
        const float heat = std::min(1.0f, decay * 1.25f);
        FlashItem item;
        std::memset(&item, 0, sizeof(item));
        for (int c = 0; c < 3; ++c) {
            item.light.position[c] = f.pos[c];
            item.light.color[c] = (f.kind->cool[c] + (f.kind->hot[c] - f.kind->cool[c]) * heat) * level;
        }
        item.light.invRangeSq = 1.0f / (f.kind->range * f.kind->range);   // point light: spotScale 0 from the memset
        item.range = f.kind->range;
        item.importance = (item.light.color[0] + item.light.color[1] + item.light.color[2]) * f.kind->range * f.kind->range;
        out.push_back(item);
    }
    if (enhancedFlamesWanted()) return;             // flameLight makes the light of a fire from its flame
    // Fires: warm orange, fade in 0.5 s, fade out 0.4 s after the stop event, slow flicker from two sines (phase from the key, so two fires do not pulse together).
    for (size_t i = 0; i < g_fires.size();) {
        const Fire& f = g_fires[i];
        const double age = now - f.start;
        const double sinceStop = f.stopAt >= 0.0 ? now - f.stopAt : -1.0;
        if (sinceStop > 0.4 || age > 600.0) { g_fires.erase(g_fires.begin() + i); continue; }
        ++i;
        const float phase = float(f.key % 1000ull) * 0.00628f;
        const float t = float(age);
        const float flicker = 1.0f + 0.14f * std::sin(t * 11.0f + phase) + 0.09f * std::sin(t * 5.3f + 2.0f * phase) + 0.05f * std::sin(t * 23.0f + phase);
        float level = 1.6f * std::min(1.0f, t / 0.5f) * flicker;
        if (sinceStop >= 0.0) level *= float(std::max(0.0, 1.0 - sinceStop / 0.4));
        FlashItem item;
        std::memset(&item, 0, sizeof(item));
        const float colour[3] = { 1.00f, 0.45f, 0.15f };
        const float range = 12.0f;
        for (int c = 0; c < 3; ++c) { item.light.position[c] = f.pos[c]; item.light.color[c] = colour[c] * level; }
        item.light.position[1] += 1.0f;   // a little above the ground
        item.light.invRangeSq = 1.0f / (range * range);
        item.range = range;
        item.importance = (item.light.color[0] + item.light.color[1] + item.light.color[2]) * range * range;
        out.push_back(item);
    }
}

} } }
#endif
