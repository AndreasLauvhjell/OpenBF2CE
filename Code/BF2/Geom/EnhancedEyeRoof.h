// [CHOSEN, not recovered] Own feature, no part of the original game: is the eye of the player in a house or in the shade under a roof? For openbf2.gfx.enhanced.localExposureIndoors.
#pragma once

#include "../Math/Vec3.h"

namespace dice { namespace hfe { namespace geom {

/// Draw thread, once per frame. eye = place of the camera in the world, seconds = time since the last call.
/// Returns 1 in a house or in the shade under a roof, 0 in the open, and changes slowly from one to the other. At most two rays per call, none while the eye stands still (one round each second).
float enhancedEyeIndoors(const Vec3& eye, float seconds);

} } }
