// [CHOSEN, not recovered] DX12 renderer: the switch for "a thing whose pipeline is not ready is left out for a moment" (RhiPipelineCache.h).
//
// On D3D12 the graphics driver compiles the shaders of a thing when it is drawn for the first time: 0.1 to 0.5 s for a large shader of 2026 on an old card. The first frame after a level load needs
// dozens, and without this the game stands still until the last one is there (seen on a GTX 1060: 55 pipelines, 25 s). With it other threads make them, the frame goes on, and each thing appears
// when its pipeline is ready.
//
// openbf2.gfx.drawLater in the console, BF2_DX12_DRAWLATER at the start of the game. 0 = off (the default), 1 = on. Can be changed at any time. It counts for things of the world picture only:
// what goes into a picture that is kept (shadow maps), into the HUD or over the whole screen always waits, because a gap there would stay or would be wrong.
// BF2_DX12_PIPEAHEAD (on by default) makes it rarely necessary: the pipelines of the games before are made while the level loads.
#pragma once
#include <atomic>
#include <cstdlib>

namespace bf2rhi {

inline std::atomic<int>& drawLaterSwitch()
{
    static std::atomic<int> on{ [] { const char* const e = std::getenv("BF2_DX12_DRAWLATER"); return e && std::atoi(e) > 0 ? 1 : 0; }() };
    return on;
}

inline bool drawLaterOn() { return drawLaterSwitch().load(std::memory_order_relaxed) != 0; }

} // namespace bf2rhi
