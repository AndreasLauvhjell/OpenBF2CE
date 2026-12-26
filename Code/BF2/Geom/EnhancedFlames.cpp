// [CHOSEN, not recovered] See EnhancedFlames.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedFlames.h"
#include "EffectFlashLights.h"
#include "EnhancedRealFlash.h"                  // enhancedFireHue
#include "EnhancedShaderRedirect.h"            // enhancedTierYear
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

namespace dice { namespace hfe { namespace geom {

namespace {

const FlameTexture kTextures[] =
{
#include "EnhancedFlames.inl"
};

const float kPi = 3.14159265f;
const float kFollow = 0.03f;            // seconds: smooths the step when one picture of a flame ends
const float kMean = 2.0f;               // seconds of the mean that the flicker is measured against
const float kContrast = 2.2f;           // the pictures of a flame overlap in time, so their sum moves less than a real flame does
const float kLeast = 0.3f, kMost = 2.2f;
const float kFull = 3.0f, kHelp = 6.0f; // light * square metres of a fire that counts as it is; the most that a smaller one gets on top
const float kOut = 0.4f;                // seconds until the light of a flame that ended is gone
const float kKelvin = 1880.0f;          // the visible light of an open flame: 1883 K was the mean of burning wood seen by a camera, a candle has 1850 K
const float kDark = 0.003f;             // light (1 = open ground in the sun) at the end of the reach
const float kReachLeast = 4.0f, kReachMost = 35.0f;
const float kLongMost = 8.0f;           // metres from the middle of a long flame to its end
const int kFirst[6] = { 0, 1, 2, 0, 0, 1 }, kSecond[6] = { 0, 1, 2, 1, 2, 2 };      // of the six numbers of a shape

struct Fire
{
    const void* bundle;
    float place[3], mean[3], now[3], area, areaMean;    // now and mean: light * square metres
    float shape[6];                     // how far the pictures lie from the middle, mean of the squares: x x, y y, z z, x y, x z, y z
    float awake;                        // 0..1: how much of the flicker comes from the pictures. Slow after a pause, because the flame has to grow again
    float gone;                         // seconds since the last picture
    float seed, time;
    bool seen;                          // measured at least once, not only estimated
};
std::vector<Fire> g_fires;
std::mutex g_lock;

float noiseAt(float seed, int step)     // -1..1
{
    std::uint32_t h = static_cast<std::uint32_t>(step) * 374761393u + static_cast<std::uint32_t>(seed * 65536.0f) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f;
}
float noise(float seed, float time)
{
    const float whole = std::floor(time), part = time - whole, s = part * part * (3.0f - 2.0f * part);
    const int step = static_cast<int>(whole);
    return noiseAt(seed, step) * (1.0f - s) + noiseAt(seed, step + 1) * s;
}

// The longest direction of a flame (length 1) and how far it goes to each side beyond a round flame of the same thickness. 0 = round.
float longAxis(const float* shape, float* axis)
{
    const float m[3][3] = { { shape[0], shape[3], shape[4] }, { shape[3], shape[1], shape[5] }, { shape[4], shape[5], shape[2] } };
    const int widest = shape[1] >= shape[0] && shape[1] >= shape[2] ? 1 : shape[0] >= shape[2] ? 0 : 2;
    float v[3] = { m[0][widest], m[1][widest], m[2][widest] }, most = 0.0f;
    for (int turn = 0; turn < 16; ++turn)       // times the matrix again and again: only the longest direction is left
    {
        const float size = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(size > 1e-6f)) { axis[0] = axis[2] = 0.0f; axis[1] = 1.0f; return 0.0f; }
        for (int c = 0; c < 3; ++c) axis[c] = v[c] / size;
        for (int c = 0; c < 3; ++c) v[c] = m[c][0] * axis[0] + m[c][1] * axis[1] + m[c][2] * axis[2];
        most = v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2];
    }
    const float across = 0.5f * (shape[0] + shape[1] + shape[2] - most);
    return (std::min)(std::sqrt(3.0f * (std::max)(most - across, 0.0f)), kLongMost);      // a line from -h to h has a mean square of h h / 3
}
float brightness(const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }
char low(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

} // namespace

bool enhancedFlamesWanted()
{
    const auto& on = ::bf2gfx11::enhanced::get();
    return on.flameLight.load(std::memory_order_relaxed) > 0.0f && on.manyLights.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026;
}

const FlameTexture* enhancedFlameTexture(const char* name)
{
    if (!name) return 0;
    const char* file = name;
    for (const char* c = name; *c; ++c) if (*c == '/' || *c == '\\') file = c + 1;
    for (const FlameTexture& known : kTextures)
    {
        size_t i = 0;
        while (known.name[i] && low(file[i]) == known.name[i]) ++i;
        if (!known.name[i] && (!file[i] || file[i] == '.')) return &known;
    }
    return 0;
}

bool enhancedFlameName(const char* name)
{
    if (!name) return false;
    std::string letters(name);
    for (char& c : letters) c = low(c);
    for (const char* const other : { "exhaust", "trail", "afterburn", "flare", "decoy", "muzz", "missile", "rocket", "blink" }) if (letters.find(other) != std::string::npos) return false;
    return true;
}

void enhancedFlamesClear()
{
    std::lock_guard<std::mutex> guard(g_lock);
    g_fires.clear();
}

void enhancedFlamesUpdate(const std::vector<FlameSum>& flames, float seconds)
{
    seconds = (std::min)((std::max)(seconds, 0.0f), 0.25f);
    static std::vector<FlameSum> sums;          // the systems of one bundle together. Used again: one caller at a time
    sums.clear();
    for (const FlameSum& f : flames)
    {
        if (!(f.area > 0.0)) continue;
        FlameSum* same = 0;
        for (FlameSum& s : sums) if (s.bundle == f.bundle) { same = &s; break; }
        if (!same) { sums.push_back(f); continue; }
        if (f.awake && !same->awake) { *same = f; continue; }      // measured goes before estimated
        if (!f.awake && same->awake) continue;
        for (int c = 0; c < 3; ++c) { same->amount[c] += f.amount[c]; same->place[c] += f.place[c]; }
        same->area += f.area;
        same->spread += f.spread;
        for (int i = 0; i < 6; ++i) same->square[i] += f.square[i];
    }

    std::lock_guard<std::mutex> guard(g_lock);
    for (Fire& fire : g_fires) fire.gone += seconds;
    for (const FlameSum& s : sums)
    {
        // Pictures that lie one on the other hide each other: a flame never covers more than the space it stands in.
        double square = s.spread / s.area;
        float place[3];
        for (int c = 0; c < 3; ++c) { const double middle = s.place[c] / s.area; place[c] = static_cast<float>(middle); square -= middle * middle; }
        const float drawn = static_cast<float>(s.area), space = kPi * 2.0f * (std::max)(static_cast<float>(square), 0.01f);
        const float area = space * (1.0f - std::exp(-drawn / space)), hidden = area / drawn;
        float amount[3], shape[6];
        for (int c = 0; c < 3; ++c) amount[c] = s.amount[c] * hidden;
        for (int i = 0; i < 6; ++i) shape[i] = static_cast<float>(s.square[i] / s.area - s.place[kFirst[i]] / s.area * (s.place[kSecond[i]] / s.area));
        if (!std::isfinite(amount[0] + amount[1] + amount[2] + area + place[0] + place[1] + place[2])) continue;

        Fire* fire = 0;
        for (Fire& known : g_fires) if (known.bundle == s.bundle) { fire = &known; break; }
        if (!fire)
        {
            if (g_fires.size() >= 512) continue;
            Fire fresh;
            std::memset(&fresh, 0, sizeof(fresh));
            fresh.bundle = s.bundle;
            std::uintptr_t number = reinterpret_cast<std::uintptr_t>(s.bundle) >> 4;
            fresh.seed = static_cast<float>(number % 997u) * 0.137f + 1.0f;
            std::copy(place, place + 3, fresh.place);
            std::copy(amount, amount + 3, fresh.mean);
            std::copy(amount, amount + 3, fresh.now);
            fresh.area = fresh.areaMean = area;
            std::copy(shape, shape + 6, fresh.shape);
            g_fires.push_back(fresh);
            fire = &g_fires.back();
        }
        fire->gone = 0.0f;
        fire->time += seconds;
        if (!s.awake)                           // it goes on burning as it did, only the flicker is made up
        {
            fire->awake = (std::max)(fire->awake - 2.0f * seconds, 0.0f);
            continue;
        }
        fire->awake = (std::min)(fire->awake + 0.7f * seconds, 1.0f);
        const float follow = 1.0f - std::exp(-seconds / kFollow);
        // The first second after a pause measures a flame that is still growing.
        const float learn = (1.0f - std::exp(-seconds / kMean)) * (fire->seen ? fire->awake * fire->awake : 1.0f);
        if (fire->awake >= 1.0f) fire->seen = true;
        for (int c = 0; c < 3; ++c)
        {
            fire->place[c] += (place[c] - fire->place[c]) * follow;
            fire->now[c] += (amount[c] - fire->now[c]) * follow;
            fire->mean[c] += (amount[c] - fire->mean[c]) * learn;
        }
        fire->area += (area - fire->area) * follow;
        fire->areaMean += (area - fire->areaMean) * learn;
        for (int i = 0; i < 6; ++i) fire->shape[i] += (shape[i] - fire->shape[i]) * learn;
    }
    g_fires.erase(std::remove_if(g_fires.begin(), g_fires.end(), [](const Fire& f) { return f.gone > kOut; }), g_fires.end());
}

void enhancedFlamesCollect(std::vector<FlashItem>& out)
{
    if (!enhancedFlamesWanted()) return;
    const float wanted = ::bf2gfx11::enhanced::get().flameLight.load(std::memory_order_relaxed);
    std::lock_guard<std::mutex> guard(g_lock);
    for (const Fire& fire : g_fires)
    {
        const float usual = brightness(fire.mean);
        if (!(usual > 1e-5f) || !(fire.areaMean > 1e-3f)) continue;
        const float strength = wanted * (std::min)((std::max)(std::sqrt(kFull / usual), 1.0f), kHelp);
        const float across = 2.0f * std::sqrt(fire.areaMean / kPi);
        // A fire breathes 1.5 / sqrt(width in metres) times a second (measured for burning pools and wood of all sizes); the small tongues are faster.
        const float beat = (std::min)(1.5f / std::sqrt((std::max)(across, 0.1f)), 5.0f);
        // The light of real fires moves by about 25 % (root mean square); less than that cannot be seen by day.
        const float own = 0.45f * noise(fire.seed, fire.time * 2.0f * beat) + 0.25f * noise(fire.seed + 37.0f, fire.time * 11.0f);
        float level = (std::min)((std::max)(std::pow((std::max)(brightness(fire.now), 0.0f) / usual, kContrast), kLeast), kMost);
        level = 1.0f + (level - 1.0f) * fire.awake;                                 // from the pictures ...
        level *= 1.0f + own * (1.0f - 0.2f * fire.awake);                            // ... and from the parts of a flame that they are too coarse for
        level *= 1.0f - (std::min)(fire.gone / kOut, 1.0f);
        if (!(level > 0.0f)) continue;

        FlashItem item;
        std::memset(&item, 0, sizeof(item));
        const float shade[3] = { 1.0f, std::pow(level, 0.12f), std::pow(level, 0.3f) };      // a flame that sinks is redder
        // The pictures of a flame hold a white glow too, so their mean is as pale as 3000 K. The light gets the colour of a real flame and keeps its brightness. A flame of another colour (a mod) keeps its own.
        float hue[3];
        enhancedFireHue(kKelvin, hue);
        const bool fiery = fire.mean[0] >= fire.mean[1] && fire.mean[1] >= 0.9f * fire.mean[2];
        const float round = fire.areaMean / kPi;                                    // light at d metres = colour * round / (d^2 + round)
        for (int c = 0; c < 3; ++c)
        {
            item.light.color[c] = strength * (fiery ? usual * hue[c] : fire.mean[c]) / fire.areaMean * level * shade[c];
            item.light.position[c] = fire.place[c] + 0.18f * across * noise(fire.seed + 11.0f * static_cast<float>(c + 1), fire.time * 2.0f * beat);
        }
        const float range = (std::min)((std::max)(std::sqrt(strength * usual / kPi / kDark), kReachLeast), kReachMost);
        item.light.invRangeSq = 1.0f / (range * range);
        float axis[3];
        const float half = longAxis(fire.shape, axis);
        for (int c = 0; c < 3; ++c) item.light.direction[c] = axis[c] * round;      // its length is the size, its way the longest direction of the flame
        item.light.spotScale = 0.5f + half;     // a shader that does not know flames: (cosine + 3) * at least 0.5 = full light on all sides
        item.light.spotCosOuter = -3.0f;        // the mark of a flame (OpenBF2_ManyLightsTex.hlsli)
        item.range = range;
        item.importance = (item.light.color[0] + item.light.color[1] + item.light.color[2]) * range * range;
        item.key = static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(fire.bundle)) | 1ull;
        out.push_back(item);
    }
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
