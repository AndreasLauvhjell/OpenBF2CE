// [TEMP] [CHOSEN, not recovered] Calls the production detonation arithmetic for replay.
#pragma once
#include "../../BF2/Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace retail_seam {
dice::hfe::Vec3 detonationOffset(const dice::hfe::Vec3& position, const dice::hfe::Vec3& normal,
                                float alongNormal, float cap, float range, float base);
dice::hfe::Vec3 detonationTransform(const dice::hfe::Mat4&, const dice::hfe::Vec3&);
}
#endif
