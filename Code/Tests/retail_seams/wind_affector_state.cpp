// [TEMP] [CHOSEN, not recovered] Compile the real wind TU with timer replay access.
#include "../../BF2/Game/Objects/WindAffector.cpp"
#include "wind_affector_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(WindTime,dice::hfe::world::WindAffector,float,m_remainingBlowTime)
} }
namespace retail_seam {
float& windBlowTime(dice::hfe::world::WindAffector& n) { return n.*member(access::WindTime{}); }
}
