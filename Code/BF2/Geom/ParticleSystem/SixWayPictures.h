// [CHOSEN, not recovered] Own feature, no part of the original game: smoke with light from six sides
// (openbf2.gfx.enhanced.sixWaySmoke, zips of 2026, off by default).
//
// Beside a smoke picture X.dds can lie X_6a.dds and X_6b.dds. They say how bright each pixel is in the light from the right, the left, above, below, behind and in front
// (tools/gfx11/six-way-smoke/README.md). Particles.fx mixes the six values by the real direction of the light. The opacity stays that of X.dds.
//
// load runs when an effect template gets its texture, find and clear with the other particle code. The pictures live until the level ends.
#pragma once
#include <string>

namespace dice { namespace hfe {
namespace dx9rend { struct EngineTexture; }
namespace geom { namespace sixway {

struct Pictures { dx9rend::EngineTexture* a; dx9rend::EngineTexture* b; };

/// Loads the two pictures that belong to `texture`, if both files exist. `name`: the file of the texture, without ".dds".
void load(dx9rend::EngineTexture* texture, const std::string& name);
/// The pictures of a texture that particles use, null = it has none or the switch is off.
const Pictures* find(const void* texture);
void clear();

} } } }
