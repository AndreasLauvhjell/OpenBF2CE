// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "../../BF2/Math/Vec3.h"
namespace retail_seam {
float lerpFloat(float a, float b, float t);
dice::hfe::Vec3 lerpVec3(dice::hfe::Vec3 a, dice::hfe::Vec3 b, float t);
}
