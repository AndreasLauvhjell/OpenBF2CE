// [TEMP] [CHOSEN, not recovered] Deterministic POSIX clock input for memory-only replays.
#pragma once
namespace retail_seam {
// Sets raw POSIX ticks and the production divisor in an isolated replay process.
// The optional callback runs before each clock sample.
void setSystemClock(unsigned long long ticks, unsigned long long frequency, void (*onRead)() = nullptr);
}
