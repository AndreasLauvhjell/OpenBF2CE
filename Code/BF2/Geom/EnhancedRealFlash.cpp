// [CHOSEN, not recovered] See EnhancedRealFlash.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedRealFlash.h"
#include "EffectFlashLights.h"
#include "EnhancedShaderRedirect.h"            // enhancedTierYear
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace dice { namespace hfe { namespace geom {

namespace {

const float kPi = 3.14159265f;
const float kHelp = 8.0f, kHelpFull = 10.0f, kHelpFade = 0.7f;     // small sources: times the real light. Falls from light * area = kHelpFull on and reaches 1 near 200, a bomb of 250 kg
const float kDark = 0.003f;                     // light (1 = open ground in the sun) at the end of the reach
const float kReachLeast = 3.0f, kReachMost = 150.0f;
const float kEye = 0.016f;                      // seconds. The eye adds up the light of a shorter flash, so it is shown that long with the same sum: else it would be one far too bright picture at 165 pictures a second
const float kEmbers = 0.22f, kEmbersSlow = 5.0f;     // [CHOSEN] switch flashFade 1, the explosion of a wreck: this part of the light of a ball falls so many times slower, so the eye has time to see it fade
// Kelvin of the visible light. The hottest soot gives nearly all of it, so it is yellower than the mean heat of the ball (1470 to 1590 K for fuel). Before 26 December 2026 these were 1800, 1400 and 1550: far too deep an orange.
const float kBallHot = 2090.0f, kBallLate = 1980.0f, kFuelBall = 1850.0f;
const float kWhite = 0.12f;                     // part of white in each colour: a pure black body of 1600 K has no blue at all, and film never shows it like that

// Shots and motors: one cloud that glows for a while and stops. kelvin, light M on the surface (1 = white wall in the sun), S = square metres / pi, seconds.
struct Glow { const char* name; float kelvin, light, area, seconds; };
const Glow kGlows[] =
{
    // The game draws a flame on all rifles without a silencer, so they count as rifles without a flash hider.
    { "e_muzz_ak101",         1800.0f, 1.7f, 0.013f,  0.002f },
    { "e_muzz_g36",           1800.0f, 1.7f, 0.010f,  0.002f },
    { "e_muzz_g3a3",          1800.0f, 1.7f, 0.016f,  0.002f },
    { "e_muzz_m4",            1800.0f, 1.7f, 0.010f,  0.002f },
    { "e_muzz_type95",        1800.0f, 1.7f, 0.010f,  0.002f },
    { "e_muzz_mp5",           1700.0f, 0.74f, 0.0032f, 0.001f },
    { "e_muzz_pkm",           1800.0f, 1.7f, 0.016f,  0.002f },
    { "e_muzz_handgun",       1700.0f, 0.74f, 0.0032f, 0.001f },
    { "e_muzz_shotgun",       1700.0f, 0.74f, 0.013f, 0.002f },
    { "e_muzz_sniper",        1800.0f, 1.7f, 0.024f,  0.002f },
    { "e_muzz_kord",          1750.0f, 1.1f, 0.038f,  0.003f },
    { "e_muzz_m203",          1700.0f, 0.74f, 0.0064f, 0.002f },
    { "e_muzz_minigun",       1800.0f, 1.7f, 0.016f,  0.002f },
    { "e_muzz_phalanx",       1700.0f, 0.99f, 0.10f,  0.004f },
    { "e_muzz_coax",          1800.0f, 1.7f, 0.016f,  0.002f },
    { "e_muzz_coax_fp",       1800.0f, 1.7f, 0.016f,  0.002f },
    { "e_muzz_25mm",          1700.0f, 0.99f, 0.16f,  0.005f },
    { "e_muzz_tunguska",      1700.0f, 0.99f, 0.16f,  0.005f },
    // Motors while they leave the tube: seconds = the time near it.
    { "e_muzz_tunguska_sa19", 2400.0f, 21.0f, 0.19f,  0.10f },
    { "e_muzz_flaredispenser",2200.0f, 30.0f, 0.038f, 0.10f },
    { "e_muzz_rocketpod",     2300.0f, 11.0f, 0.08f,  0.06f },
    { "e_muzz_predator",      2300.0f, 11.0f, 0.08f,  0.08f },
    { "e_muzz_eryx",          2300.0f, 11.0f, 0.08f,  0.08f },
    { "e_muzz_tow",           2000.0f, 1.7f, 0.064f,  0.10f },
    // The gas of a large gun burns in the air before it. Measured at a howitzer: 1200 to 1600 K, 35 to 40 square metres, 100 ms.
    { "e_muzz_tank",          1600.0f, 0.8f, 8.0f,    0.08f },
    { "e_muzz_artillery",     1600.0f, 0.8f, 12.0f,   0.10f },
    { "e_exp_flashbang",      5500.0f, 2500.0f, 0.01f, 0.015f },
};

// Explosions: kilograms of explosive, and of fuel that burns as a ball afterwards. air = true: it does not lie on the ground.
struct Blast { const char* name; float explosive, fuel; bool air; };
const Blast kBlasts[] =
{
    { "e_exp_xlarge",   89.0f, 0.0f,  false },
    { "e_exp_large",    10.0f, 0.0f,  false },
    { "e_exp_fuel",     0.0f,  20.0f, false },
    { "e_exp_medium",   2.5f,  0.0f,  false },
    { "e_exp_small",    0.5f,  0.0f,  false },
    { "e_exp_air",      3.0f,  0.0f,  true },
    { "e_exp_aa_large", 3.0f,  0.0f,  true },
    { "e_exp_aa_small", 0.1f,  0.0f,  true },
    { "e_exp_claymore", 0.68f, 0.0f,  false },
    { "e_exp_mineexp",  8.0f,  0.0f,  false },
    { "e_exp_grenade",  0.18f, 0.0f,  false },
    { "e_vexp_*",       2.5f,  20.0f, false },
};

// Motors in flight, and decoy flares. The hot spot is the one part of each trail that burns as long as the motor does. A guess from temperature and size: no measured light was found.
const Glow kMotors[] =
{
    { "em_missile_trail_hotspot",    2300.0f, 8.0f,  0.17f,  0.0f },     // Hellfire, Maverick, Sidewinder, Igla and the like share this trail
    { "em_dumbrocket_trail_hotspot", 2300.0f, 11.0f, 0.08f,  0.0f },
    { "em_tow_trail_hotspot",        2000.0f, 1.7f,  0.064f, 0.0f },
    { "em_predator_trail_hotspot",   2300.0f, 11.0f, 0.08f,  0.0f },
    { "em_eryx_trail_hotspot",       2300.0f, 11.0f, 0.08f,  0.0f },
    { "em_flare_decoy_star",         2200.0f, 30.0f, 0.038f, 0.0f },
};
std::vector<RealMotor> g_motors;
std::mutex g_motorLock;

// Times and radii of a blast. NASA's fit for the ball of high explosive, D (ft) = 8.5 W(lb)^0.341, the usual rules for fuel, D = 5.8 kg^(1/3) and t = 0.45 kg^(1/3).
struct Ball { float radius, grow, fade, flashArea, flashSeconds, light; };
Ball ballOf(float kg)
{
    const float q = std::pow(kg / 0.05f, 1.0f / 3.0f);
    Ball b;
    b.radius = 1.2954f * std::pow(kg * 2.2046f, 0.341f);
    b.grow = 0.02f * std::sqrt(q);
    b.fade = 0.04f * std::pow(kg / 0.2f, 0.31f);            // time in which its light falls by e
    b.flashArea = 0.09f * q * q;
    b.flashSeconds = 0.0005f * q;
    b.light = (std::min)(2.4f * std::pow(kg / 1.5f, 0.09f), 3.5f);      // it cools while it grows: a large ball keeps more of its heat
    return b;
}

double g_from = 0.0, g_to = 0.0;                // the time that this picture stands for

const Glow* glowOf(const char* name)
{
    for (const Glow& g : kGlows) if (!std::strcmp(g.name, name)) return &g;
    return 0;
}
const Blast* blastOf(const char* name)
{
    for (const Blast& b : kBlasts)
    {
        const size_t n = std::strlen(b.name);
        if (b.name[n - 1] == '*' ? !std::strncmp(b.name, name, n - 1) : !std::strcmp(b.name, name)) return &b;
    }
    return 0;
}

// Colour of a black body with brightness 1, and a little white.
void hueOf(float kelvin, float* out)
{
    static const float kHue[][4] =
    {
        { 1400.0f, 3.339f, 0.406f, 0.0f }, { 1600.0f, 2.990f, 0.509f, 0.0f }, { 1800.0f, 2.708f, 0.593f, 0.0f }, { 2000.0f, 2.474f, 0.661f, 0.019f },
        { 2200.0f, 2.277f, 0.715f, 0.064f }, { 2400.0f, 2.113f, 0.759f, 0.113f }, { 2600.0f, 1.973f, 0.795f, 0.164f }, { 5500.0f, 1.139f, 0.973f, 0.861f },
    };
    const int most = static_cast<int>(sizeof(kHue) / sizeof(kHue[0])) - 1;
    int i = 0;
    while (i < most - 1 && kelvin > kHue[i + 1][0]) ++i;
    const float part = (std::min)((std::max)((kelvin - kHue[i][0]) / (kHue[i + 1][0] - kHue[i][0]), 0.0f), 1.0f);
    for (int c = 0; c < 3; ++c) out[c] = kWhite + (1.0f - kWhite) * (kHue[i][c + 1] + (kHue[i + 1][c + 1] - kHue[i][c + 1]) * part);
}

float helpFor(float light, float area) { return (std::min)((std::max)(kHelp * std::pow((std::max)(light * area, 1e-6f) / kHelpFull, -kHelpFade), 1.0f), kHelp); }

// light = mean over the picture, peak = the highest: the reach belongs to the peak, so that it does not jump about.
void add(std::vector<FlashItem>& out, const float* place, float up, const float* hue, float light, float peak, float area)
{
    const float strength = ::bf2gfx11::enhanced::get().realFlash.load(std::memory_order_relaxed) * helpFor(peak, area);
    if (!(light * strength > 1e-4f) || !(area > 0.0f)) return;
    FlashItem item;
    std::memset(&item, 0, sizeof(item));
    for (int c = 0; c < 3; ++c) { item.light.position[c] = place[c]; item.light.color[c] = hue[c] * light * strength; }
    item.light.position[1] += up;
    const float range = (std::min)((std::max)(std::sqrt(strength * light * area / kDark), kReachLeast), kReachMost);
    item.light.invRangeSq = 1.0f / (range * range);
    item.light.direction[0] = area;
    item.light.spotScale = 0.5f;                // a shader that does not know it: (cosine + 4) / 2 = full light on all sides
    item.light.spotCosOuter = -4.0f;            // the mark: a glowing surface on the scale of real light (OpenBF2_ManyLightsTex.hlsli)
    item.range = range;
    item.importance = light * strength * area;
    out.push_back(item);
}

const float kStand = 0.35f, kStandMost = 1.5f;  // the shadow of an explosion comes from this part of the radius of its ball above the ground, metres at most: the part of it that everybody sees

// All lights of one explosion, from `first` on, get one picture of the walls.
void standsAt(std::vector<FlashItem>& out, size_t first, const Blast& blast, const float* place, double start)
{
    const float radius = (std::max)(blast.explosive > 0.0f ? ballOf(blast.explosive).radius : 0.0f, 2.9f * std::cbrt(blast.fuel));
    std::uint64_t key = 14695981039346656037ull;
    const auto mix = [&key](const void* data, size_t bytes) { for (size_t i = 0; i < bytes; ++i) key = (key ^ static_cast<const unsigned char*>(data)[i]) * 1099511628211ull; };
    mix(place, 3 * sizeof(float));
    mix(&start, sizeof(start));
    for (size_t i = first; i < out.size(); ++i)
    {
        FlashItem& item = out[i];
        item.key = key | 1u;
        for (int c = 0; c < 3; ++c) item.blastPlace[c] = place[c];
        if (!blast.air) item.blastPlace[1] += (std::min)(kStand * radius, kStandMost);
        item.blastReach = kReachMost;
    }
}

// Mean of exp(-t / fade) over the picture, for a light that lives from 0 to the end. from and to = age at the beginning and at the end of the picture.
float meanFade(float from, float to, float fade, float whole)
{
    from = (std::max)(from, 0.0f);
    return to > from ? fade * (std::exp(-from / fade) - std::exp(-to / fade)) / whole : 0.0f;
}

// Switch flashFade, only for the second explosion, the one of a wreck (e_vexp_tank_2nd, e_vexp_armoredcar_2nd, e_vexp_heli_generic_2nd, e_vexp_airgeneric_2nd). The fire of the wreck goes out with it, so its light ended at
// once and the place was dark while the ball was still in the picture. It gets a flash that stays for a moment and then a slow end. All other explosions keep the times of a real one. 0 = this one too.
float longer(const char* effect)
{
    const size_t n = std::strlen(effect);
    if (n < 11 || std::strncmp(effect, "e_vexp_", 7) != 0 || std::strcmp(effect + n - 4, "_2nd") != 0) return 0.0f;
    return (std::min)((std::max)(::bf2gfx11::enhanced::get().flashFade.load(std::memory_order_relaxed), 0.0f), 2.0f);
}
float fuelSeconds(float kilograms, float slow) { return 0.45f * std::cbrt(kilograms) * (1.0f + 1.5f * slow); }

} // namespace

void enhancedFireHue(float kelvin, float (&out)[3]) { hueOf(kelvin, out); }

bool enhancedRealFlashWanted()
{
    const auto& on = ::bf2gfx11::enhanced::get();
    return on.realFlash.load(std::memory_order_relaxed) > 0.0f && on.manyLights.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026;
}

void enhancedRealFlashFrame(double now)
{
    static double last = 0.0;
    const double step = (std::min)((std::max)(now - last, 0.001), 0.1);
    last = now;
    // This picture stands for the time until the next one, which most likely takes as long as the one before. It begins where the last one ended, so no flash is lost and none counts twice.
    g_from = (std::min)((std::max)(g_to, now - 0.1), now + 0.5 * step);
    g_to = (std::max)(now + step, g_from + 0.5 * step);
}

float enhancedRealFlashCharge(const char* effect)
{
    const Blast* const b = blastOf(effect);
    return b ? b->explosive + 0.05f * b->fuel : 0.0f;
}

float enhancedRealFlashSeconds(const char* effect)
{
    if (const Glow* const g = glowOf(effect)) return (std::max)(g->seconds, kEye);
    const Blast* const b = blastOf(effect);
    if (!b) return 0.0f;
    const float slow = longer(effect);
    return (std::max)(b->explosive > 0.0f ? (slow > 0.0f ? 4.0f * kEmbersSlow : 5.0f) * ballOf(b->explosive).fade : 0.0f, fuelSeconds(b->fuel, slow));
}

bool enhancedRealFlashAdd(const char* effect, const float* place, double start, float uneven, std::vector<FlashItem>& out)
{
    const float from = static_cast<float>(g_from - start), to = static_cast<float>(g_to - start), whole = (std::max)(to - from, 1e-4f);
    float hue[3];
    if (const Glow* const g = glowOf(effect))
    {
        const float seconds = (std::max)(g->seconds, kEye), part = (std::min)(to, seconds) - (std::max)(from, 0.0f);
        if (part > 0.0f) { hueOf(g->kelvin, hue); add(out, place, 0.0f, hue, g->light * g->seconds / seconds * uneven * (std::min)(part / whole, 1.0f), g->light, g->area); }
        return true;
    }
    const Blast* const b = blastOf(effect);
    if (!b) return false;
    if (!(to > 0.0f)) return true;
    const size_t first = out.size();
    const float slow = longer(effect);
    if (b->explosive > 0.0f)
    {
        const Ball ball = ballOf(b->explosive);
        const float shown = (std::max)(ball.flashSeconds, kEye), mean = 350.0f * ball.flashSeconds / shown, seconds = shown * (1.0f + slow), flash = (std::min)(to, seconds) - (std::max)(from, 0.0f);
        if (flash > 0.0f) { hueOf(2600.0f, hue); add(out, place, b->air ? 0.0f : std::sqrt(ball.flashArea), hue, mean * uneven * flash / whole, mean, ball.flashArea); }
        const float age = (std::max)(0.5f * ((std::max)(from, 0.0f) + to), 0.0f), radius = ball.radius * (std::min)((std::max)(age / ball.grow, 0.3f), 1.0f);
        const float level = meanFade(from, to, ball.fade, whole) + kEmbers * slow * meanFade(from, to, kEmbersSlow * ball.fade, whole);
        // The colour that cameras measured in visible light: 2090 K at the highest (225 g of an RDX explosive), then about 1980 K until the light is gone (C-4). It gets weaker, not redder.
        hueOf(kBallHot - (kBallHot - kBallLate) * (std::min)(age / (2.0f * ball.fade), 1.0f), hue);
        if (level > 0.007f) add(out, place, b->air ? 0.0f : 0.6f * radius, hue, ball.light * uneven * level, ball.light, radius * radius);
    }
    if (b->fuel > 0.0f)
    {
        // Grows in the first third of its time, fades in the last, and rises with the heat. With flashFade it is brightest when it is young and fades all the way.
        const float seconds = fuelSeconds(b->fuel, slow), soft = (std::min)(slow, 1.0f), age = (std::max)(0.5f * ((std::max)(from, 0.0f) + to), 0.0f) / seconds;
        const float grown = (std::min)((std::max)(3.0f * age, 0.2f), 1.0f), radius = 2.9f * std::cbrt(b->fuel) * grown, left = (std::max)(1.0f - age, 0.0f);
        const float level = (1.0f - soft) * (std::min)(3.0f * left, 1.0f) + soft * 1.4f * left * std::sqrt(left);
        hueOf(kFuelBall, hue);
        if (level > 0.007f) add(out, place, b->air ? 0.0f : radius * (0.6f + 0.6f * age), hue, 0.37f * uneven * level, 0.37f, radius * radius);
    }
    standsAt(out, first, *b, place, start);
    return true;
}

void enhancedRealFlashTracer(const float* colour, const float* place, bool large, std::vector<FlashItem>& out)
{
    const float most = 0.2126f * colour[0] + 0.7152f * colour[1] + 0.0722f * colour[2];
    const float hue[3] = { colour[0] / most, colour[1] / most, colour[2] / most };
    add(out, place, 0.0f, hue, 7.0f, 7.0f, large ? 0.0026f : 0.00021f);
    // About 100 candela. Measured: 20 to 60 for tracers of 5.56 mm (ndia.dtic.mil, Mansfield 2017); the machine guns that fire most of ours hold more of the mix. A shell of a tank: about 1200, a guess.
}

int enhancedRealFlashMotor(const char* system)
{
    for (int k = 0; system && k < static_cast<int>(sizeof(kMotors) / sizeof(kMotors[0])); ++k)
    {
        const char* const known = kMotors[k].name;
        size_t i = 0;
        while (known[i] && (system[i] >= 'A' && system[i] <= 'Z' ? static_cast<char>(system[i] + 32) : system[i]) == known[i]) ++i;
        if (!known[i] && !system[i]) return k;
    }
    return -1;
}

void enhancedRealFlashMotors(const std::vector<RealMotor>& motors)
{
    std::lock_guard<std::mutex> guard(g_motorLock);
    g_motors = motors;
}

void enhancedRealFlashMotorsCollect(std::vector<FlashItem>& out)
{
    if (!enhancedRealFlashWanted()) return;
    std::lock_guard<std::mutex> guard(g_motorLock);
    for (const RealMotor& m : g_motors)
    {
        const Glow& g = kMotors[m.kind];
        float hue[3];
        hueOf(g.kelvin, hue);
        // Solid fuel burns unevenly. The light of the time that this picture stands for: a slow wave and a fast one, different for each motor.
        const float t = static_cast<float>(std::fmod(g_from, 1000.0)), own = static_cast<float>((reinterpret_cast<std::uintptr_t>(m.key) >> 4) % 97u);
        const float uneven = 1.0f + 0.08f * std::sin(43.0f * t + own) + 0.06f * std::sin(17.0f * t + 2.0f * own);
        const size_t before = out.size();
        add(out, m.place, 0.0f, hue, g.light * uneven, g.light, g.area);
        for (size_t i = before; i < out.size(); ++i) out[i].key = static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(m.key)) | 1ull;
    }
}

} } }
#endif
