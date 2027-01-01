#ifndef BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H
#define BF2_GEOM_PARTICLESYSTEM_PARTICLESWITCHES_H

// [CHOSEN, not recovered] Room for much more smoke, dust and fire than the original game has. All renderers.
//
// The game keeps at most 1000 pictures of smoke in the whole level. When 85 % of them are in use, every effect makes fewer. With more of them the work for each picture counts: it was written for 1000.

#include <atomic>

namespace dice {
namespace hfe {
namespace geom {
namespace particles {

// openbf2.gfx.particleRoom, 1 (default) to 16: so many times the particles of the original game fit into a level. Set it before the map loads.
inline std::atomic<int>& room() { static std::atomic<int> value(1); return value; }
// openbf2.gfx.particleFast, 0 (default) or 1, live: the same picture with less work of the processor (ParticleRendererFast.inl).
inline std::atomic<int>& fast() { static std::atomic<int> value(0); return value; }
// openbf2.gfx.smokeLayers, 0 (default) or 1, live, DX11 and DX12: no light for pictures that lie hidden behind thick smoke (RendDX9/SmokeLayers.h).
inline std::atomic<int>& layers() { static std::atomic<int> value(0); return value; }
// openbf2.gfx.smokeCorners, 0 (default) or 1, live: the empty corners of smoke, dust and fire are not drawn (RendDX9/SmokeCorners.h).
inline std::atomic<int>& corners() { static std::atomic<int> value(0); return value; }
// openbf2.gfx.smokeLightMap, 0 (default) or 1, live, DX11 and DX12: the light of each picture of smoke is worked out once in a small texture and not for each pixel (RendDX9/SmokeLayers.h).
inline std::atomic<int>& lightMap() { static std::atomic<int> value(0); return value; }

} } } } // namespace dice::hfe::geom::particles

#endif
