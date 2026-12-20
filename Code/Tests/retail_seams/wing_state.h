// [TEMP] [CHOSEN, not recovered] Recorded libm return and raw wing state for replay.
#pragma once
#include "../../BF2/Physics/PhysicsWing.h"
#include "../../BF2/Physics/WingArithmetic.h"
namespace retail_seam {
#if DEDICATED && !defined(_MSC_VER)
using WingAsinAnswer=dice::hfe::world::wing_arithmetic::AsinAnswer;
WingAsinAnswer exchangeWingAsinAnswer(WingAsinAnswer);
#endif
int& wingStartTick(dice::hfe::world::PhysicsWing&);
dice::hfe::Mat4& wingMatrix(dice::hfe::world::PhysicsWing&);
}
