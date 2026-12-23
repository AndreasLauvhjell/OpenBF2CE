// [CHOSEN, not recovered] BF2_DX_PASSREOPEN: a count of the writes made to the engine StateManager of this thread, and a hook that tells whether
// one more write would change nothing. The effect facade uses them to see that nothing has touched the state since its own last
// BeginPass/CommitChanges of the same pass, so that a BeginPass of the same pass can do the work of a CommitChanges only.
#pragma once
#include <cstdint>

namespace bf2d9 {

// Plain thread-local count: the manager belongs to the thread (a recording context has its own thread and manager).
inline std::uint64_t& stateWrites() { static thread_local std::uint64_t count = 0; return count; }
inline void noteStateWrite() { ++stateWrites(); }

// kind 1: render state (a = state, value); kind 3: sampler state (a = stage, b = type, value); kind 8: shader (a = 1 vertex / 0 pixel, value = object).
// True when the manager would ignore the set (the cell is not pending and already holds the value).
typedef bool (*StateRedundantProbe)(void* manager, unsigned kind, unsigned a, unsigned b, std::uintptr_t value);
inline StateRedundantProbe& stateRedundantProbe() { static StateRedundantProbe probe = nullptr; return probe; }

} // namespace bf2d9
