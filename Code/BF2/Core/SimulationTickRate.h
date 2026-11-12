// [CHOSEN, not recovered] One shared source for the fixed simulation tick rate.
// Retail Battlefield 2 1.50 hard-codes a 30 Hz tick in every image as separate literals (30.0f,
// 0.033333335f, 1.0 / 30.0, 1800, 1/15). This header names them so the rate is defined once. It
// is project policy for own use, not a recovered retail structure; it changes no behaviour at the
// default rate.
//
// Phase-1 contract: every name below is a compile-time constant. At the default rate of 30 each
// one has exactly the bits of the literal it replaces, so a call site that swaps the literal for
// the name compiles to the same instructions. Call sites keep their original form (multiply by the
// tick length versus divide by the rate, float versus double, truncating casts, operand order, and
// any [PLATFORM] PE/ELF split); only the literal is renamed.
//
// BF2_SIMULATION_TICKS_PER_SECOND may be defined on the compiler command line for experiments.
// A rate other than 30 is not supported yet: wire timing, client prediction, the 16-slot
// latency-compensation history and content tuned in ticks all still assume 30 Hz.
#ifndef CORE_SIMULATIONTICKRATE_H
#define CORE_SIMULATIONTICKRATE_H

#ifndef BF2_SIMULATION_TICKS_PER_SECOND
#define BF2_SIMULATION_TICKS_PER_SECOND 30
#endif

namespace dice {
namespace hfe {
namespace tickrate {

/// Simulation ticks per second as an integer (retail 30).
constexpr int kTicksPerSecond = BF2_SIMULATION_TICKS_PER_SECOND;

/// The shipped rate. Fixed tick counts in retail code are counted at this rate.
constexpr int kRetailTicksPerSecond = 30;

/// Ticks per second as float (retail literal 30.0f).
constexpr float kTicksPerSecondF = static_cast<float>(kTicksPerSecond);

/// Ticks per second as double (retail literal 30.0).
constexpr double kTicksPerSecondD = static_cast<double>(kTicksPerSecond);

/// One tick in seconds as float (retail literal 0.033333335f, 1.0f / 30.0f).
constexpr float kTickSeconds = 1.0f / kTicksPerSecondF;

/// One tick in seconds as double (retail literal 1.0 / 30.0).
constexpr double kTickSecondsD = 1.0 / kTicksPerSecondD;

/// One tick in milliseconds as float (retail folded literal 33.333332f, 1000.0f / 30.0f).
constexpr float kTickMilliseconds = 1000.0f / kTicksPerSecondF;

/// Ticks per minute (retail literal 1800, used as 1800 / roundsPerMinute).
constexpr int kTicksPerMinute = 60 * kTicksPerSecond;

/// Two ticks in seconds as float (retail literal 0.06666667f, the 1/15 s frame-time clamp).
constexpr float kTwoTickSeconds = 2.0f / kTicksPerSecondF;

/// A tick count that retail code hard-codes at 30 Hz, converted to the same time at the current
/// rate (truncating). Identity at the default rate. Used only for counts that mean a span of time;
/// counts that size arrays or wire fields are not passed through it. A variable template rather
/// than a function, so the value is a constant even in unoptimised builds.
template <int RetailTicks>
constexpr int kScaledRetailTicks = RetailTicks * kTicksPerSecond / kRetailTicksPerSecond;

static_assert(kTicksPerSecond > 0, "the simulation rate must be positive");

#if BF2_SIMULATION_TICKS_PER_SECOND == 30
// The default rate must reproduce the shipped constants bit for bit.
static_assert(kTicksPerSecondF == 30.0f, "30.0f, bits 0x41F00000");
static_assert(kTickSeconds == 0.033333335f, "1/30 float, bits 0x3D088889");
static_assert(kTickSeconds == 1.0f / 30.0f, "1/30 float, bits 0x3D088889");
static_assert(kTickSecondsD == 1.0 / 30.0, "1/30 double");
static_assert(kTickMilliseconds == 33.333332f, "33.333332f, bits 0x42055555");
static_assert(kTwoTickSeconds == 0.06666667f, "1/15 float, bits 0x3D888889");
static_assert(kTicksPerMinute == 1800, "1800 ticks per minute");
static_assert(kScaledRetailTicks<29> == 29, "identity at the shipped rate");
#endif

} // namespace tickrate
} // namespace hfe
} // namespace dice

#endif // CORE_SIMULATIONTICKRATE_H
