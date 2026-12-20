// [TEMP] [CHOSEN, not recovered] The real lift body with a recorded ASINF return.
#include "wing_state.h"
#if DEDICATED && !defined(_MSC_VER)
namespace {
retail_seam::WingAsinAnswer asinAnswer=dice::hfe::world::wing_arithmetic::libraryAsin;
bf2x87::Real replayAsin(float value) { return asinAnswer(value); }
}
#define BF2_WING_ASIN replayAsin
#endif
#include "../../BF2/Physics/PhysicsWing.cpp"
#undef BF2_WING_ASIN
#include "member_access.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(WingTick,dice::hfe::world::PhysicsWing,int,m_startTick)
RETAIL_MEMBER(WingMatrix,dice::hfe::world::PhysicsWing,dice::hfe::Mat4,m_matrix)
} }
namespace retail_seam {
using namespace access;
#if DEDICATED && !defined(_MSC_VER)
WingAsinAnswer exchangeWingAsinAnswer(WingAsinAnswer value)
{ const auto old=asinAnswer; asinAnswer=value; return old; }
#endif
int& wingStartTick(dice::hfe::world::PhysicsWing& w) { return w.*member(WingTick{}); }
dice::hfe::Mat4& wingMatrix(dice::hfe::world::PhysicsWing& w) { return w.*member(WingMatrix{}); }
}
