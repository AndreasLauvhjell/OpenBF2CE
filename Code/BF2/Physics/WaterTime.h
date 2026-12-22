// [CHOSEN, not recovered] OpenBF2 shared simulation time and wind gusts for the real-water work.
//
// One clock for server and clients: the shared world tick count (WorldPref::getTickCount). The server
// advances it once per playing tick and resets it to 0 on a level or round reset. A client advances its own
// copy once per simulated step while the round is playing and re-anchors it to the server tick whenever the
// server sends control-object state for the local player (GameClient::handleControlObjectState). No new
// network message is used. The wall clock and any per-process random value are never used here.
//
// The gust function is a pure function of (tick, tick rate, amplitude, period). It uses integer hashing and
// float add/multiply only, so x86, x64, MSVC and GCC give the same value up to rounding of single float
// operations (about 1e-7). No sin/cos/exp calls.
//
// Switches (console, openbf2 object; the same values must be set on the server and on every client):
//   openbf2.wind.gusts          0/1 (0 = steady wind, default)
//   openbf2.wind.gustAmplitude  0..1, relative swing of the wind speed (default 0.5)
//   openbf2.wind.gustPeriod     seconds, 1..120, length of the slowest gust (default 8)

#ifndef PHYSICS_WATERTIME_H
#define PHYSICS_WATERTIME_H

namespace dice {
namespace hfe {
namespace world {
namespace water_time {

bool  gustsEnabled();
void  setGustsEnabled(bool enabled);
float gustAmplitude();
void  setGustAmplitude(float amplitude);   // clamped to 0..1
float gustPeriod();
void  setGustPeriod(float seconds);        // clamped to 1..120

// The shared tick (WorldPref::getTickCount) and the time derived from it in seconds.
unsigned int tick();
double       now();

// Simulation rate (ticks per second) used for the clock and the gust lattice. Default: the rate this build
// already used before (30 on this base, today's behaviour unchanged). A tick-rate source calls
// setTicksPerSecond(rate) once where the rate is decided, on the server and on every client from the same shared
// value; 0 restores the default. Clamped to 1..1000.
int  ticksPerSecond();
void setTicksPerSecond(int ticksPerSecond);

// Factor on the wind speed for a tick: 1 + amplitude * (2 * noise - 1), noise in 0..1 (smooth, two octaves:
// the period and one third of it). Returns 1 when gusts are off. Never below 0.
float gustFactorAtTick(unsigned int tick, int ticksPerSecond);

// gustFactorAtTick for the current shared tick and tick rate.
float gustFactor();

} // namespace water_time
} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_WATERTIME_H
