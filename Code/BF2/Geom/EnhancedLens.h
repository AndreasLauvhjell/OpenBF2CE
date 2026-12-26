// [CHOSEN, not recovered] Picture in picture scope and the effects of dx12-enhanced: does the calling thread work for the picture in the lens now?
// enhancedLensBegin and enhancedLensEnd (RendDX9/EnhancedDepthEffects.h) set it for the thread that draws. A thread that only fills the queues or records a list of the lens sets it itself.
// It is one value for each thread, because the main world can be prepared on another thread at the same time.
#pragma once

namespace dice { namespace hfe { namespace geom {

inline bool& enhancedLensThread()
{
    static thread_local bool inLens = false;
    return inLens;
}

} } }
