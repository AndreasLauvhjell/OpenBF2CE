// [CHOSEN, not recovered] OpenBF2 Gerstner water waves for physics. See WaterWaves.h.

#include "WaterWaves.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "HeightmapCluster.h"      // IHeightmapCluster: still water level and terrain height
#include "PhysicsWind.h"           // physics_wind::globalWind
#include "WaterTime.h"             // water_time::now

namespace dice {
namespace hfe {
namespace world {
namespace water_waves {

namespace {

const double kPi      = 3.141592653589793;
const double kTwoPi   = 6.283185307179586;
const double kHalfPi  = 1.5707963267948966;
const double kGravity = 9.81;          // [CHOSEN] real-world g for the deep-water dispersion, not BF2's gameplay gravity
const float  kFullWind = 12.0f;        // [CHOSEN] wind speed (m/s) at which the amplitude reaches amplitudeMax
const double kMaxWaveSlope = 0.35;     // [CHOSEN] largest a*k per wave (Stokes limit is 0.446)
const double kWavelengthRatio = 1.5;   // [CHOSEN] length ratio between neighbouring waves (GPU Gems ch.1: geometric spread)

bool  g_enabled = false;
int   g_count = 3;
float g_amplitude = 0.8f;
float g_length = 40.0f;
float g_steepness = 0.5f;
float g_spread = 40.0f;
float g_minWind = 3.0f;
float g_windExponent = 1.0f;           // [CHOSEN] 1 = linear in wind (default); 1.5 = closer to the physical Hs ~ U..U^2
float g_shoreDepth = 6.0f;
unsigned int g_generation = 1;         // bumped by every setter; invalidates the per-thread wave set

float clampf(float v, float lo, float hi)
{
    if (!(v >= lo)) v = lo;            // also catches NaN
    return v > hi ? hi : v;
}

unsigned int hash32(unsigned int x)
{
    x ^= x >> 16; x *= 0x85EBCA6Bu;
    x ^= x >> 13; x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x;
}

// Value in [0,1) from a hash, exact in a double.
double unit(unsigned int h) { return static_cast<double>(h >> 8) * (1.0 / 16777216.0); }

float smooth01(float t)
{
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

double cosD(double radians) { return sinD(radians + kHalfPi); }

// ---- open-water cache: one float per 8 m lattice corner, filled on demand -------------------------------
const int kCacheSize = 8192;
const float kCellSize = 8.0f;
std::atomic<unsigned long long> g_cache[kCacheSize];

unsigned int cornerKey(int ix, int iz)
{
    return 0x40000000u | ((static_cast<unsigned int>(ix) & 0x7FFFu) << 15) | (static_cast<unsigned int>(iz) & 0x7FFFu);
}

// Share of 16 ring samples (30 m and 70 m, 8 directions) that are water at the same level as the corner.
// Computed at the corner, so the value depends only on the corner, never on which point asked first.
float computeOpenWater(const IHeightmapCluster* cluster, float cx, float cz)
{
    const float w0 = cluster->getWaterLevelInWorldCoords(cx, cz);
    if (!(w0 > -9000.0f) || cluster->getHeightInWorldCoords(cx, cz) > w0 - 0.3f)
        return 0.0f;
    static const float dirX[8] = { 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f, 0.0f, 0.70710678f };
    static const float dirZ[8] = { 0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f };
    static const float radius[2] = { 30.0f, 70.0f };
    int water = 0;
    for (int r = 0; r < 2; ++r)
    {
        for (int d = 0; d < 8; ++d)
        {
            const float px = cx + dirX[d] * radius[r];
            const float pz = cz + dirZ[d] * radius[r];
            const float w = cluster->getWaterLevelInWorldCoords(px, pz);
            const float diff = w - w0;
            if (w > -9000.0f && diff < 0.25f && diff > -0.25f && cluster->getHeightInWorldCoords(px, pz) < w0 - 0.3f)
                ++water;
        }
    }
    return smooth01((static_cast<float>(water) / 16.0f - 0.4f) / 0.4f);   // <= 40 % water: 0, >= 80 %: 1
}

float cornerOpenWater(const IHeightmapCluster* cluster, int ix, int iz)
{
    const unsigned int key = cornerKey(ix, iz);
    std::atomic<unsigned long long>& slot = g_cache[hash32(key) & (kCacheSize - 1)];
    const unsigned long long entry = slot.load(std::memory_order_relaxed);
    if (static_cast<unsigned int>(entry >> 32) == key)
    {
        const unsigned int bits = static_cast<unsigned int>(entry);
        float value;
        static_assert(sizeof(value) == sizeof(bits), "float is 32 bit");
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    const float value = computeOpenWater(cluster, static_cast<float>(ix) * kCellSize, static_cast<float>(iz) * kCellSize);
    unsigned int bits;
    std::memcpy(&bits, &value, sizeof(bits));
    slot.store((static_cast<unsigned long long>(key) << 32) | bits, std::memory_order_relaxed);
    return value;
}

// ---- per-thread wave set, rebuilt only when the wind or a setting changes ----------------------------------
struct SetCache
{
    unsigned int generation;
    float windX, windZ;
    WaveSet set;
    SetCache() : generation(0), windX(0.0f), windZ(0.0f) { set.count = 0; }
};

} // namespace

bool  enabled() { return g_enabled; }
void  setEnabled(bool on)
{
    if (on && !g_enabled)
    {
        std::fprintf(stderr,
            "[openbf2.water.waves] ON: physics now sees Gerstner waves. The visible surface moves only with "
            "openbf2.water.shader 1 (and the openbf2_waterbase.fx file in the mod's shaders folder); with "
            "openbf2.water.shader 0 physics and picture disagree.\n");
        std::fflush(stderr);
    }
    g_enabled = on;
    ++g_generation;
}
int   waveCount() { return g_count; }
void  setWaveCount(int count) { g_count = count < 1 ? 1 : (count > kMaxWaves ? kMaxWaves : count); ++g_generation; }
float amplitudeMax() { return g_amplitude; }
void  setAmplitudeMax(float v) { g_amplitude = clampf(v, 0.0f, 5.0f); ++g_generation; }
float wavelengthMedian() { return g_length; }
void  setWavelengthMedian(float v) { g_length = clampf(v, 8.0f, 400.0f); ++g_generation; }
float steepness() { return g_steepness; }
void  setSteepness(float v) { g_steepness = clampf(v, 0.0f, 0.8f); ++g_generation; }
float directionSpread() { return g_spread; }
void  setDirectionSpread(float v) { g_spread = clampf(v, 0.0f, 90.0f); ++g_generation; }
float minWind() { return g_minWind; }
void  setMinWind(float v) { g_minWind = clampf(v, 0.0f, 30.0f); ++g_generation; }
float windExponent() { return g_windExponent; }
void  setWindExponent(float v) { g_windExponent = clampf(v, 0.5f, 3.0f); ++g_generation; }
float shoreDepth() { return g_shoreDepth; }
void  setShoreDepth(float v) { g_shoreDepth = clampf(v, 1.0f, 50.0f); ++g_generation; }

double sinD(double x)
{
    double r = x - kTwoPi * std::floor(x * (1.0 / kTwoPi) + 0.5);     // -pi..pi
    if (r > kHalfPi) r = kPi - r;
    else if (r < -kHalfPi) r = -kPi - r;
    const double r2 = r * r;
    return r * (1.0 + r2 * (-1.0 / 6.0 + r2 * (1.0 / 120.0 + r2 * (-1.0 / 5040.0 + r2 * (1.0 / 362880.0
             + r2 * (-1.0 / 39916800.0 + r2 * (1.0 / 6227020800.0 + r2 * (-1.0 / 1307674368000.0))))))));
}

void buildWaveSet(WaveSet& set, float windX, float windZ)
{
    const int n = g_count;
    set.count = n;

    float speed = std::sqrt(windX * windX + windZ * windZ);
    double dirX = 1.0, dirZ = 0.0;                       // no wind: waves travel toward +x
    if (speed > 1.0e-4f)
    {
        dirX = static_cast<double>(windX) / static_cast<double>(speed);
        dirZ = static_cast<double>(windZ) / static_cast<double>(speed);
    }
    const float effective = speed > g_minWind ? speed : g_minWind;
    float scale = effective >= kFullWind ? 1.0f : effective / kFullWind;
    if (g_windExponent != 1.0f && scale > 0.0f && scale < 1.0f)   // exponent 1 keeps today's value bit for bit
        scale = static_cast<float>(std::pow(static_cast<double>(scale), static_cast<double>(g_windExponent)));
    double total = static_cast<double>(g_amplitude) * static_cast<double>(scale);

    // Wavelengths: geometric, centred on the median (half steps of sqrt(ratio) from the middle).
    const double rootRatio = std::sqrt(kWavelengthRatio);
    double length[kMaxWaves];
    double lengthSum = 0.0;
    for (int i = 0; i < n; ++i)
    {
        int halfSteps = 2 * i - (n - 1);
        double l = static_cast<double>(g_length);
        for (; halfSteps > 0; --halfSteps) l *= rootRatio;
        for (; halfSteps < 0; ++halfSteps) l /= rootRatio;
        length[i] = l;
        lengthSum += l;
    }

    // [CHOSEN] Breaking limit: every wave has a_i * k_i = total * 2 pi / lengthSum. Physical waves break near
    // a * k = 0.446 (Stokes limit, H/L = 0.142); keep each wave at or below kMaxWaveSlope. The defaults are far
    // below it (0.8 m, 40 m, 3 waves: 0.040), so only extreme console values are reduced.
    const double maxTotal = kMaxWaveSlope * lengthSum / kTwoPi;
    if (total > maxTotal)
        total = maxTotal;

    const double spreadRad = static_cast<double>(g_spread) * (kPi / 180.0);
    const double q = static_cast<double>(g_steepness);
    for (int i = 0; i < n; ++i)
    {
        Wave& w = set.wave[i];
        const double u = 2.0 * unit(hash32(static_cast<unsigned int>(i) * 7u + 1u)) - 1.0;   // -1..1, fixed per wave
        const double a = spreadRad * u;
        const double c = cosD(a), s = sinD(a);
        w.dirX = dirX * c - dirZ * s;
        w.dirZ = dirX * s + dirZ * c;
        w.k = kTwoPi / length[i];
        w.omega = std::sqrt(kGravity * w.k);
        w.phase = kTwoPi * unit(hash32(static_cast<unsigned int>(i) * 7u + 3u));
        w.amplitude = total * length[i] / lengthSum;     // constant amplitude/length ratio, sum of amplitudes = total
        w.horizontal = q / (w.k * static_cast<double>(n));
    }
}

double heightOffset(const WaveSet& set, double x, double z, double timeSeconds, double fade)
{
    if (!(fade > 0.0) || set.count <= 0)
        return 0.0;
    double x0 = x, z0 = z;
    for (int iteration = 0; iteration < kInverseIterations; ++iteration)
    {
        double sx = 0.0, sz = 0.0;
        for (int i = 0; i < set.count; ++i)
        {
            const Wave& w = set.wave[i];
            const double c = cosD(w.k * (w.dirX * x0 + w.dirZ * z0) - w.omega * timeSeconds + w.phase);
            const double h = w.horizontal * fade * c;
            sx += h * w.dirX;
            sz += h * w.dirZ;
        }
        x0 = x - sx;
        z0 = z - sz;
    }
    double height = 0.0;
    for (int i = 0; i < set.count; ++i)
    {
        const Wave& w = set.wave[i];
        height += w.amplitude * fade
                * sinD(w.k * (w.dirX * x0 + w.dirZ * z0) - w.omega * timeSeconds + w.phase);
    }
    return height;
}

bool shaderData(const IHeightmapCluster* cluster, float x, float z, ShaderData& out)
{
    out.count = 0;
    out.fade = -1.0f;
    out.open = 1.0f;
    out.shoreInv = 1.0f / g_shoreDepth;
    for (int i = 0; i < kMaxWaves; ++i)
    {
        out.a[i][0] = out.a[i][1] = out.a[i][2] = out.a[i][3] = 0.0f;
        out.b[i][0] = out.b[i][1] = 0.0f;
    }
    if (!g_enabled)
        return false;
    if (cluster)
    {
        const float still = cluster->getWaterLevelInWorldCoords(x, z);
        if (still > -9000.0f)
        {
            out.fade = fadeAt(cluster, x, z, still);
            const float shore = smooth01((still - cluster->getHeightInWorldCoords(x, z)) / g_shoreDepth);
            out.open = shore > 0.0001f ? out.fade / shore : 1.0f;   // [CHOSEN] the 8 m corner mask at the camera point
        }
    }
    const Vec3 wind = physics_wind::globalWind();
    WaveSet set;
    buildWaveSet(set, wind.x, wind.z);
    const double t = water_time::now();
    out.count = set.count;
    for (int i = 0; i < set.count; ++i)
    {
        const Wave& w = set.wave[i];
        double phi = w.phase - w.omega * t;
        phi -= kTwoPi * std::floor(phi * (1.0 / kTwoPi) + 0.5);
        out.a[i][0] = static_cast<float>(w.dirX);
        out.a[i][1] = static_cast<float>(w.dirZ);
        out.a[i][2] = static_cast<float>(w.k);
        out.a[i][3] = static_cast<float>(phi);
        out.b[i][0] = static_cast<float>(w.amplitude);
        out.b[i][1] = static_cast<float>(w.horizontal);
    }
    return true;
}

void invalidateCache()
{
    for (int i = 0; i < kCacheSize; ++i)
        g_cache[i].store(0ull, std::memory_order_relaxed);
}

float fadeAt(const IHeightmapCluster* cluster, float x, float z, float stillLevel)
{
    const float depth = stillLevel - cluster->getHeightInWorldCoords(x, z);
    const float shore = smooth01(depth / g_shoreDepth);
    if (shore <= 0.0f)
        return 0.0f;
    const float gx = x / kCellSize, gz = z / kCellSize;
    const float fx0 = std::floor(gx), fz0 = std::floor(gz);
    const int ix = static_cast<int>(fx0), iz = static_cast<int>(fz0);
    const float fx = gx - fx0, fz = gz - fz0;
    const float a = cornerOpenWater(cluster, ix, iz),     b = cornerOpenWater(cluster, ix + 1, iz);
    const float c = cornerOpenWater(cluster, ix, iz + 1), d = cornerOpenWater(cluster, ix + 1, iz + 1);
    const float open = (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fz;
    return shore * open;
}

float level(const IHeightmapCluster* cluster, float x, float z)
{
    const float still = cluster->getWaterLevelInWorldCoords(x, z);
    if (!g_enabled || !(still > -9000.0f))
        return still;
    const float fade = fadeAt(cluster, x, z, still);
    if (fade <= 0.0f)
        return still;

    thread_local SetCache cache;
    const Vec3 wind = physics_wind::globalWind();
    if (cache.generation != g_generation || cache.windX != wind.x || cache.windZ != wind.z)
    {
        buildWaveSet(cache.set, wind.x, wind.z);
        cache.generation = g_generation;
        cache.windX = wind.x;
        cache.windZ = wind.z;
    }
    return still + static_cast<float>(heightOffset(cache.set, x, z, water_time::now(), fade));
}

} // namespace water_waves
} // namespace world
} // namespace hfe
} // namespace dice
