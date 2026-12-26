// [CHOSEN, not recovered] Picture in picture scope and the effects of dx12-enhanced: does the calling thread work for the picture in the lens now?
// It is one answer for each thread, because the main world of the next frame can be prepared on another thread at the same time. It is also right on the threads that record a part of the lens.
#pragma once

namespace dice { namespace hfe {
namespace dx9rend { bool pipScopeInLens(); }            // RendDX9/PipScope.cpp
namespace geom {

inline bool enhancedLensThread() { return dx9rend::pipScopeInLens(); }

} } }
