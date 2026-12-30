// [CHOSEN, not recovered] DX12 renderer: the switch for shaders with the values of this level and these settings written into them (RhiSteady.h). Only with shader model 6.
//
// openbf2.gfx.steadyShaders in the console, BF2_DX12_STEADY at the start of the game. 0 = off (the default), 1 = on. Can be changed at any time.
// Every thread may read it, any thread may write it.
#pragma once
#include <atomic>
#include <cstdlib>

namespace bf2rhi {

inline std::atomic<int>& steadySwitch()
{
    static std::atomic<int> on{ [] { const char* const e = std::getenv("BF2_DX12_STEADY"); return e && std::atoi(e) > 0 ? 1 : 0; }() };
    return on;
}

inline bool steadyOn() { return steadySwitch().load(std::memory_order_relaxed) != 0; }

} // namespace bf2rhi
