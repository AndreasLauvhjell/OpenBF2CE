// [CHOSEN, not recovered] See WeaponLights.h.
#ifdef BF2_IMAGE_RENDDX9
#include "WeaponLights.h"
#include "EffectFlashLights.h"
#include "EnhancedRealFlash.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace dice { namespace hfe { namespace geom {

namespace {

// The bundles of the game's own weapons (Objects/Effects of bf2). The heavy ones (tank, artillery, rockets) are in EffectFlashLights.cpp. All numbers are [CHOSEN]: level 1 = the light on open ground in
// the sun. A real flash is far weaker than the sun and lasts 2 ms. This is what a camera would show in shade and at dusk; in full sun it hardly shows.
struct WeaponKind { const char* name; float level, range; };
const WeaponKind kWeapons[] = {
    { "e_muzz_ak101",         1.3f,  6.0f },
    { "e_muzz_g36",           1.1f,  5.5f },
    { "e_muzz_g3a3",          1.3f,  6.0f },
    { "e_muzz_m4",            1.1f,  5.5f },
    { "e_muzz_type95",        1.1f,  5.5f },
    { "e_muzz_mp5",           0.6f,  4.0f },      // MP7 with a silencer and P90 without one share this bundle
    { "e_muzz_pkm",           1.6f,  7.0f },
    { "e_muzz_handgun",       0.8f,  4.5f },
    { "e_muzz_shotgun",       1.8f,  7.0f },
    { "e_muzz_sniper",        1.5f,  6.5f },
    { "e_muzz_kord",          2.0f,  9.0f },
    { "e_muzz_m203",          0.6f,  4.0f },
    { "e_muzz_minigun",       1.8f,  9.0f },
    { "e_muzz_phalanx",       2.2f, 11.0f },
    { "e_muzz_coax",          1.5f,  7.0f },
    { "e_muzz_coax_fp",       1.2f,  6.0f },
    { "e_muzz_25mm",          2.4f, 11.0f },
    { "e_muzz_tunguska",      2.4f, 11.0f },
    { "e_muzz_tunguska_sa19", 3.0f, 14.0f },      // the motor of a missile that leaves its tube
    { "e_muzz_flaredispenser", 1.2f, 8.0f },
    { "e_muzz_handgunsilenced", 0.0f, 0.0f },     // no light, and the original one stays out too
};
const float kFlashColour[3] = { 1.00f, 0.80f, 0.50f };
const float kFlashTau = 0.028f;             // seconds. At 900 shots a minute a tenth is left when the next one comes, so the light of a burst does not go fully out
const float kFlashEnd = 0.12f;
const float kFarthest = 300.0f;             // metres from the camera
const size_t kMostShots = 256;

struct Shot { unsigned long long key; const WeaponKind* kind; float pos[3]; double last; unsigned count; };
std::vector<Shot> g_shots;

// Colours as measured, as light: red = strontium, 626 nm with 83 % purity (5.56 mm rounds, ndia.dtic.mil Mansfield 2017); green = barium, 554 nm with 55 % (US patent 4204895).
// Until 2026-12-26 they came from the soft edges of tracer_mg.dds, and the light of the red one was orange. The tracer that one sees is still the model of the game with its pale core.
struct TracerKind { const char* mesh; float colour[3]; float level, range; };
const TracerKind kTracers[] = {
    { "p_tracer_g",    { 0.26f, 1.00f, 0.13f }, 0.45f, 5.0f },
    { "p_tracer_r",    { 1.00f, 0.03f, 0.03f }, 0.45f, 5.0f },
    { "p_tracer_tank", { 1.00f, 0.75f, 0.20f }, 0.80f, 8.0f },
};
struct Tracer { unsigned long long key; const TracerKind* kind; float from[3], to[3]; double before, last; };
std::vector<Tracer> g_tracers;
const size_t kMostTracers = 256;

double nowSeconds()
{
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now().time_since_epoch()).count();
}
char smallLetter(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
bool sameName(const char* smallOne, const char* any)
{
    while (*smallOne && *smallOne == smallLetter(*any)) { ++smallOne; ++any; }
    return *smallOne == 0 && *any == 0;
}
float gapSquared(const float* a, const float* b)
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}

struct Candidate { float gap; FlashItem item; };
void addCandidate(std::vector<Candidate>& list, const float* camera, const float* at, const float* colour, float level, float range)
{
    Candidate c;
    c.gap = gapSquared(camera, at);
    if (c.gap > kFarthest * kFarthest || !(level > 0.0f)) return;
    std::memset(&c.item, 0, sizeof(c.item));
    for (int i = 0; i < 3; ++i) { c.item.light.position[i] = at[i]; c.item.light.color[i] = colour[i] * level; }
    c.item.light.invRangeSq = 1.0f / (range * range);           // a point light: spotScale stays 0
    c.item.range = range;
    c.item.importance = (colour[0] + colour[1] + colour[2]) * level * range * range;
    list.push_back(c);
}
void takeNearest(std::vector<Candidate>& list, int most, std::vector<FlashItem>& out)
{
    const size_t n = (std::min)(list.size(), static_cast<size_t>((std::max)(most, 0)));
    std::partial_sort(list.begin(), list.begin() + n, list.end(), [](const Candidate& a, const Candidate& b) { return a.gap < b.gap; });
    for (size_t i = 0; i < n; ++i) out.push_back(list[i].item);
}

int weaponCap() { return ::bf2gfx11::enhanced::get().weaponLights.load(std::memory_order_relaxed); }
int tracerCap() { return ::bf2gfx11::enhanced::get().tracerLights.load(std::memory_order_relaxed); }
bool lightsOn() { return ::bf2gfx11::enhanced::get().manyLights.load(std::memory_order_relaxed) != 0; }

} // namespace

bool weaponLightsWanted() { return weaponCap() > 0 && lightsOn(); }
bool tracerLightsWanted() { return tracerCap() > 0 && lightsOn(); }

bool weaponLightsStart(const std::string& name, unsigned long long key, float x, float y, float z)
{
    if (name.compare(0, 7, "e_muzz_") != 0 || !weaponLightsWanted()) return false;
    const WeaponKind* kind = 0;
    for (const WeaponKind& k : kWeapons) if (sameName(k.name, name.c_str())) kind = &k;
    if (!kind) return false;
    if (!(kind->level > 0.0f)) return true;
    const double now = nowSeconds();
    Shot* shot = 0;
    for (Shot& s : g_shots) if (s.key == key) shot = &s;
    if (!shot)
    {
        if (g_shots.size() >= kMostShots)       // the one that has been quiet for the longest time goes
            g_shots.erase(std::min_element(g_shots.begin(), g_shots.end(), [](const Shot& a, const Shot& b) { return a.last < b.last; }));
        g_shots.push_back(Shot());
        shot = &g_shots.back();
        shot->key = key;
        shot->count = 0;
    }
    shot->kind = kind;
    shot->pos[0] = x; shot->pos[1] = y; shot->pos[2] = z;
    shot->last = now;
    ++shot->count;
    return true;
}

void tracerLightsMove(unsigned long long key, const char* mesh, float x, float y, float z)
{
    if (!tracerLightsWanted()) return;
    const TracerKind* kind = 0;
    for (const TracerKind& k : kTracers) if (sameName(k.mesh, mesh)) kind = &k;
    if (!kind) return;
    const double now = nowSeconds();
    const float at[3] = { x, y, z };
    Tracer* tracer = 0;
    for (Tracer& t : g_tracers) if (t.key == key) tracer = &t;
    // 60 m in one step is faster than any bullet of the game: then another tracer has got the memory of an old one.
    const bool known = tracer && now - tracer->last < 0.25 && gapSquared(tracer->to, at) < 3600.0f;
    if (!tracer)
    {
        if (g_tracers.size() >= kMostTracers)
            g_tracers.erase(std::min_element(g_tracers.begin(), g_tracers.end(), [](const Tracer& a, const Tracer& b) { return a.last < b.last; }));
        g_tracers.push_back(Tracer());
        tracer = &g_tracers.back();
        tracer->key = key;
    }
    tracer->kind = kind;
    for (int i = 0; i < 3; ++i) { tracer->from[i] = known ? tracer->to[i] : at[i]; tracer->to[i] = at[i]; }
    tracer->before = known ? tracer->last : now - 1.0 / 30.0;
    tracer->last = now;
}

bool weaponLightsReplace(const std::string& lightName)
{
    if (lightName.size() < 15) return false;                    // em_muzz_<name>_lightSource
    static const char kEnd[] = "lightsource";
    const size_t n = sizeof(kEnd) - 1, start = lightName.size() - n;
    for (size_t i = 0; i < n; ++i) if (smallLetter(lightName[start + i]) != kEnd[i]) return false;
    // em_muzz_<name>_ belongs to the effect e_muzz_<name>. Only a light that gets a new one stays out: the light of a gun that is in no list is left as it is.
    if (smallLetter(lightName[0]) != 'e' || smallLetter(lightName[1]) != 'm' || lightName[2] != '_') return false;
    size_t end = start;
    if (lightName[end - 1] == '_') --end;
    const std::string effect = "e" + lightName.substr(2, end - 2);
    for (const WeaponKind& k : kWeapons) if (sameName(k.name, effect.c_str())) return true;
    return effectFlashLightsKnow(effect);
}

void weaponLightsCollect(const float* camera, std::vector<FlashItem>& out)
{
    const double now = nowSeconds();
    const bool real = enhancedRealFlashWanted();
    static std::vector<Candidate> list;             // used again: no memory for each frame
    list.clear();
    if (!weaponLightsWanted()) g_shots.clear();
    for (size_t i = 0; i < g_shots.size();)
    {
        const Shot& s = g_shots[i];
        const float t = static_cast<float>(now - s.last);
        if (t >= kFlashEnd) { g_shots[i] = g_shots.back(); g_shots.pop_back(); continue; }
        ++i;
        const float uneven = 0.8f + 0.4f * static_cast<float>((s.count * 2654435761u) >> 24) / 255.0f;       // no two flashes are the same
        if (camera && real)
        {
            Candidate c;
            c.gap = gapSquared(camera, s.pos);
            static std::vector<FlashItem> one;
            one.clear();
            if (c.gap < kFarthest * kFarthest && enhancedRealFlashAdd(s.kind->name, s.pos, s.last, uneven, one)) for (const FlashItem& item : one) { c.item = item; list.push_back(c); }
        }
        else if (camera) addCandidate(list, camera, s.pos, kFlashColour, s.kind->level * uneven * std::exp(-t / kFlashTau), s.kind->range);
    }
    takeNearest(list, weaponCap(), out);

    list.clear();
    if (!tracerLightsWanted()) g_tracers.clear();
    for (size_t i = 0; i < g_tracers.size();)
    {
        const Tracer& t = g_tracers[i];
        const double step = (std::min)((std::max)(t.last - t.before, 0.004), 0.1), since = now - t.last;
        if (since > (std::max)(1.5 * step, 0.03)) { g_tracers[i] = g_tracers.back(); g_tracers.pop_back(); continue; }      // it hit something, or its time is over
        ++i;
        // One step behind, as the game draws moving things, and never past the last place: so no light runs on behind the wall that stopped the bullet.
        const float part = static_cast<float>((std::min)(since / step, 1.0));
        const size_t before = list.size();
        float at[3];
        for (int c = 0; c < 3; ++c) at[c] = t.from[c] + (t.to[c] - t.from[c]) * part;
        if (camera && real)
        {
            Candidate c;
            c.gap = gapSquared(camera, at);
            static std::vector<FlashItem> one;
            one.clear();
            if (c.gap < kFarthest * kFarthest) enhancedRealFlashTracer(t.kind->colour, at, t.kind->range > 6.0f, one);
            for (const FlashItem& item : one) { c.item = item; list.push_back(c); }
        }
        else if (camera) addCandidate(list, camera, at, t.kind->colour, t.kind->level, t.kind->range);
        for (size_t n = before; n < list.size(); ++n) list[n].item.key = t.key | 1ull;       // it moves, and it is the same light in each frame
    }
    takeNearest(list, tracerCap(), out);
}

} } }
#endif
