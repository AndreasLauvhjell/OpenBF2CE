// [CHOSEN, not recovered] DX11/DX12 renderer: the switch for "the depth of the solid things first" (RhiDepthFirst.h, RhiEarlyDepth.h).
//
// openbf2.gfx.depthFirst in the console, BF2_DX_DEPTHFIRST at the start of the game. 0 = off (the default). It takes work from the graphics card and gives a part of it to the submit thread, so
// it is for players whose card is the slow part. Shaders and pipelines get what it needs when they are made: set it before the map loads. Then it can be changed at any time.
// Every thread may read it, any thread may write it.
#pragma once
#include <atomic>
#include <cstdlib>

namespace bf2rhi {

inline std::atomic<int>& depthFirstSwitch()
{
    static std::atomic<int> mode{ [] { const char* const e = std::getenv("BF2_DX_DEPTHFIRST"); return e ? std::atoi(e) : 0; }() };
    return mode;
}

// 0 = off, 1 = on, 2 = on, with more lines in the log.
inline int depthFirstMode() { return depthFirstSwitch().load(std::memory_order_relaxed); }

} // namespace bf2rhi
