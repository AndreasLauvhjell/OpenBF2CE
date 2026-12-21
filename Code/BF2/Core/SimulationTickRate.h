// [CHOSEN, not recovered] One shared source for the simulation tick rate.
// Retail Battlefield 2 1.50 hard-codes a 30 Hz tick in every image as separate literals (30.0f,
// 0.033333335f, 1.0 / 30.0, 1800, 1/15). This header names them so the rate is defined once. It
// is project policy for own use, not a recovered retail structure.
//
// The rate is a process-wide value set once before the first map loads: the dedicated server from
// openbf2.sv.tickRate at init, an OpenBF2 client from the server's connect accept. It defaults to
// 30, and at 30 every accessor returns exactly the bits of the literal it replaces. Call sites keep
// their original form (multiply by the tick length versus divide by the rate, float versus double,
// truncating casts, operand order, and any [PLATFORM] PE/ELF split); only the literal is replaced.
//
// The kRetail* constants stay fixed at 30 Hz. They are used where retail data or another image
// counts in 30 Hz ticks: demo files, the BF2Audio sound-engine frames, and seconds-valued settings.
//
// Header-only on purpose: the state lives in a function-local static (one per image, constant-
// initialised), so test executables that link a few engine TUs need no extra object.
#ifndef CORE_SIMULATIONTICKRATE_H
#define CORE_SIMULATIONTICKRATE_H

#include <cmath>

namespace dice {
namespace hfe {

namespace WorldPref {
extern double mTickTime;   // Core/System.cpp; follows the tick rate
}

namespace tickrate {

/// The shipped rate. Fixed tick counts in retail code and data are counted at this rate.
constexpr int kRetailTicksPerSecond = 30;

/// The shipped constants, fixed at 30 Hz.
constexpr float  kRetailTicksPerSecondF = 30.0f;          // bits 0x41F00000
constexpr double kRetailTicksPerSecondD = 30.0;
constexpr float  kRetailTickSeconds     = 1.0f / 30.0f;   // bits 0x3D088889
constexpr double kRetailTickSecondsD    = 1.0 / 30.0;

/// The highest rate the engine accepts.
constexpr int kMaxTicksPerSecond = 480;

static_assert(kRetailTickSeconds == 0.033333335f, "1/30 float, bits 0x3D088889");

/// The current rate and the values derived from it. Written only by setTicksPerSecond.
struct State
{
    int    ticksPerSecond;   // 30
    float  ticksPerSecondF;  // 30.0f
    double ticksPerSecondD;  // 30.0
    float  tickSeconds;      // 1.0f / rate
    double tickSecondsD;     // 1.0 / rate
    float  tickMilliseconds; // 1000.0f / rate
    float  twoTickSeconds;   // 2.0f / rate
};

/// The process-wide state, constant-initialised to the shipped 30 Hz values.
inline State& state()
{
    static State value = { 30, 30.0f, 30.0, 1.0f / 30.0f, 1.0 / 30.0, 1000.0f / 30.0f, 2.0f / 30.0f };
    return value;
}

/// Simulation ticks per second as an integer (retail 30).
inline int    ticksPerSecond()   { return state().ticksPerSecond; }
/// Ticks per second as float (retail literal 30.0f).
inline float  ticksPerSecondF()  { return state().ticksPerSecondF; }
/// Ticks per second as double (retail literal 30.0).
inline double ticksPerSecondD()  { return state().ticksPerSecondD; }
/// One tick in seconds as float (retail literal 0.033333335f).
inline float  tickSeconds()      { return state().tickSeconds; }
/// One tick in seconds as double (retail literal 1.0 / 30.0).
inline double tickSecondsD()     { return state().tickSecondsD; }
/// One tick in milliseconds as float (retail folded literal 33.333332f).
inline float  tickMilliseconds() { return state().tickMilliseconds; }
/// Two ticks in seconds as float (retail literal 0.06666667f, the frame-time clamp).
inline float  twoTickSeconds()   { return state().twoTickSeconds; }
/// Ticks per minute (retail 1800, used as 1800 / roundsPerMinute).
inline int    ticksPerMinute()   { return 60 * state().ticksPerSecond; }
/// True at the shipped 30 Hz.
inline bool   isRetailRate()     { return state().ticksPerSecond == kRetailTicksPerSecond; }

/// Sets the rate (30, 60, 120, 240 or 480) and everything derived from it, including WorldPref::mTickTime.
/// Call before the first map loads; changing it while a world runs is not supported. Returns false
/// and changes nothing for an unsupported rate.
inline bool setTicksPerSecond(int ticksPerSecond)
{
    if (ticksPerSecond != 30 && ticksPerSecond != 60 && ticksPerSecond != 120 && ticksPerSecond != 240
        && ticksPerSecond != 480)
        return false;
    State& s = state();
    s.ticksPerSecond   = ticksPerSecond;
    s.ticksPerSecondF  = static_cast<float>(ticksPerSecond);
    s.ticksPerSecondD  = static_cast<double>(ticksPerSecond);
    s.tickSeconds      = 1.0f / s.ticksPerSecondF;
    s.tickSecondsD     = 1.0 / s.ticksPerSecondD;
    s.tickMilliseconds = 1000.0f / s.ticksPerSecondF;
    s.twoTickSeconds   = 2.0f / s.ticksPerSecondF;
    WorldPref::mTickTime = s.tickSecondsD;
    return true;
}

/// The length of one tick in retail ticks (30 / rate): the factor for a per-tick increment that
/// content tunes at 30 Hz, so that the sum over one second stays the same. Exactly 1.0f at 30 Hz.
inline float retailTickScale()
{
    return isRetailRate() ? 1.0f : kRetailTicksPerSecondF / state().ticksPerSecondF;
}

/// [CHOSEN, not recovered] A per-tick AMOUNT that accumulates over the tick - a mouse delta (the
/// motion since the previous tick) - read by code that treats it as the amount of one 30 Hz tick
/// (for example as a rotation speed). rate / 30, so the amount means the same per second; exactly
/// 1.0f at 30 Hz. The inverse of retailTickScale.
inline float retailTickAmountScale()
{
    return isRetailRate() ? 1.0f : state().ticksPerSecondF / kRetailTicksPerSecondF;
}

/// [CHOSEN, not recovered] 1 / deltaTime as retail code uses it to turn a per-tick change into a
/// rate (rotational speed -> acceleration), weighted by data tuned at 30 Hz (regulate*.y). Held at its
/// 30 Hz value off retail rate (1 / deltaTime x 30 / rate): that is what the term is per second at 30 Hz.
/// Exactly 1.0f / deltaTime at 30 Hz. Used by RotationalBundle::updateRegulate and
/// PlayerControlObject::regulateInput (the Windows/generic code; the x87 code multiplies by retailTickScale()).
inline float retailInverseDeltaTime(float deltaTime)
{
    const float inverse = 1.0f / deltaTime;
    return isRetailRate() ? inverse : inverse * retailTickScale();
}

/// A tick count that retail code or data counts at 30 Hz, converted to the same time at the
/// current rate (truncating). Identity at 30 Hz. Only for counts that mean a span of time.
inline int scaledRetailTicks(int retailTicks)
{
    return retailTicks * state().ticksPerSecond / kRetailTicksPerSecond;
}

/// A per-tick multiplicative factor tuned at 30 Hz (velocity damping), converted so that one
/// second of ticks at the current rate multiplies by the same amount: factor ^ (30 / rate).
/// Returns the factor unchanged at 30 Hz.
inline float perTickFactor(float retailFactor)
{
    if (isRetailRate())
        return retailFactor;
    return static_cast<float>(std::pow(static_cast<double>(retailFactor),
                                       kRetailTicksPerSecondD / state().ticksPerSecondD));
}

/// A per-tick blend toward a target (value += blend * (target - value)) that retail tunes per
/// 30 Hz tick, converted so the approach takes the same time at the current rate:
/// 1 - (1 - blend)^(30 / rate). Returns retailBlend unchanged at 30 Hz.
inline float perTickBlend(float retailBlend)
{
    if (isRetailRate())
        return retailBlend;
    return 1.0f - perTickFactor(1.0f - retailBlend);
}

/// Converts simulation ticks into 30 Hz ticks for a consumer that counts in retail ticks (the
/// BF2Audio sound-engine frames). `remainder` carries the fraction between calls; one per caller.
inline int toRetailTicks(int ticks, int& remainder)
{
    if (isRetailRate())
        return ticks;
    const int scaled = ticks * kRetailTicksPerSecond + remainder;
    remainder = scaled % state().ticksPerSecond;
    return scaled / state().ticksPerSecond;
}

/// [CHOSEN, not recovered] Every networkable keeps a ring of its last update records; remote objects
/// interpolate inside it. Retail has 4 slots, so 3 update intervals of history. With one update per
/// tick that is 100 ms at 30 Hz but only 25 ms at 120 Hz, shorter than the client interpolation
/// time. The ring therefore holds 4 x rate / 30 records (4, 8, 16) so it covers the same time at
/// every rate. Every ring is allocated at the largest depth so that indices stay inside it; the
/// depth in use follows the current rate and is exactly 4 at 30 Hz. 4 x 240 / 30 = 32 records at 240 Hz and 64 at 480 Hz.
const int kMaxNetRecordRing = 4 * kMaxTicksPerSecond / kRetailTicksPerSecond;

/// Records in use in a networkable record ring at the current tick rate (4 at 30 Hz).
inline int netRecordRingDepth()
{
    return 4 * state().ticksPerSecond / kRetailTicksPerSecond;
}

/// Index mask for the networkable record ring (3 at 30 Hz, as shipped).
inline unsigned int netRecordRingMask()
{
    return static_cast<unsigned int>(netRecordRingDepth() - 1);
}

// [CHOSEN, not recovered] True while the client re-simulates acknowledged ticks for its local vehicle
// (GameClient::handleControlObjectState). Visual-only per-tick state that is not rolled back (the
// wheel spin angle) uses it so a re-simulated tick does not advance it again. Function-local static,
// like state(): one instance per image.
inline bool& predictionReplayActive()
{
    static bool active = false;
    return active;
}

} // namespace tickrate
} // namespace hfe
} // namespace dice

#endif // CORE_SIMULATIONTICKRATE_H
