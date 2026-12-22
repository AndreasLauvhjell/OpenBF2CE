// [CHOSEN, not recovered] OpenBF2 shared simulation time and wind gusts. See WaterTime.h.

#include "WaterTime.h"

#include "../Core/System.h"                // WorldPref::getTickCount

namespace dice {
namespace hfe {
namespace world {
namespace water_time {

namespace {

bool  g_gusts = false;                     // [CHOSEN] default off = steady wind
float g_amplitude = 0.5f;
float g_period = 8.0f;

// 32-bit integer hash (murmur3 finalizer). Integer only, identical on every compiler.
unsigned int hash32(unsigned int x)
{
    x ^= x >> 16; x *= 0x85EBCA6Bu;
    x ^= x >> 13; x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x;
}

// Lattice value in [0,1): top 24 bits of the hash, exact in a float.
float lattice(unsigned int cell, unsigned int salt)
{
    return static_cast<float>(hash32(cell * 0x9E3779B1u + salt) >> 8) * (1.0f / 16777216.0f);
}

// Smooth value noise over a lattice of `length` ticks (>= 1).
float noise(unsigned int tickValue, unsigned int length, unsigned int salt)
{
    const unsigned int cell = tickValue / length;
    const unsigned int step = tickValue - cell * length;
    const float f = static_cast<float>(step) / static_cast<float>(length);
    const float s = f * f * (3.0f - 2.0f * f);                 // smoothstep
    const float a = lattice(cell, salt);
    const float b = lattice(cell + 1u, salt);
    return a + (b - a) * s;
}

float clampf(float v, float lo, float hi)
{
    if (!(v >= lo)) v = lo;                                    // also catches NaN
    return v > hi ? hi : v;
}

} // namespace

bool  gustsEnabled() { return g_gusts; }
void  setGustsEnabled(bool enabled) { g_gusts = enabled; }
float gustAmplitude() { return g_amplitude; }
void  setGustAmplitude(float amplitude) { g_amplitude = clampf(amplitude, 0.0f, 1.0f); }
float gustPeriod() { return g_period; }
void  setGustPeriod(float seconds) { g_period = clampf(seconds, 1.0f, 120.0f); }

// [CHOSEN, not recovered] This base simulates at a fixed 30 ticks per second (the drag code uses 1/30 and 30.0f).
const int kTicksPerSecond = 30;
int g_ticksPerSecond = 0;                  // 0 = the default above

int ticksPerSecond()
{
    return g_ticksPerSecond > 0 ? g_ticksPerSecond : kTicksPerSecond;
}

void setTicksPerSecond(int ticksPerSecond)
{
    g_ticksPerSecond = ticksPerSecond <= 0 ? 0 : (ticksPerSecond > 1000 ? 1000 : ticksPerSecond);
}

unsigned int tick()
{
    return static_cast<unsigned int>(WorldPref::getTickCount());
}

double now()
{
    return static_cast<double>(tick()) / static_cast<double>(ticksPerSecond());
}

float gustFactorAtTick(unsigned int tickValue, int ticksPerSecond)
{
    if (!g_gusts || g_amplitude <= 0.0f || ticksPerSecond <= 0)
        return 1.0f;
    // Lattice lengths in whole ticks, so both sides use the same integer cells for the same period.
    unsigned int slow = static_cast<unsigned int>(g_period * static_cast<float>(ticksPerSecond) + 0.5f);
    if (slow < 1u) slow = 1u;
    unsigned int fast = slow / 3u;
    if (fast < 1u) fast = 1u;
    const float n = 0.67f * noise(tickValue, slow, 0x1234567u) + 0.33f * noise(tickValue, fast, 0x7654321u);
    const float g = 1.0f + g_amplitude * (2.0f * n - 1.0f);
    return g < 0.0f ? 0.0f : g;
}

float gustFactor()
{
    return gustFactorAtTick(tick(), ticksPerSecond());
}

} // namespace water_time
} // namespace world
} // namespace hfe
} // namespace dice
