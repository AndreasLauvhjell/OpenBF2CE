// [CHOSEN, not recovered] DX12 renderer: the switch for textures by number (RhiTextureNumbers.h) and for many draws in one command. Only with shader model 6 and the speed set.
//
// openbf2.gfx.bindless in the console, BF2_DX12_BINDLESS at the start of the game. 0 = off (the default). 1 = the shaders of model 6 get the numbers of their textures. 2 = and draws of one pipeline
// that follow each other go to the card as one command. 1 and 2 can be changed at any time. 0 counts for pipelines that are made after it.
// Every thread may read it, any thread may write it.
#pragma once
#include <atomic>
#include <cstdlib>

namespace bf2rhi {

inline std::atomic<int>& bindlessSwitch()
{
    static std::atomic<int> mode{ [] { const char* const e = std::getenv("BF2_DX12_BINDLESS"); return e ? std::atoi(e) : 0; }() };
    return mode;
}

inline int bindlessMode() { return bindlessSwitch().load(std::memory_order_relaxed); }

} // namespace bf2rhi
