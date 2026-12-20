// [TEMP] [CHOSEN, not recovered] Actual container initializer and its step store.
#include "../../BF2/Game/Objects/Game/GrapplingHookRopeContainer.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(SegmentStep,dice::hfe::world::GrapplingHookRopeContainer,float,_float3DC)
}
float ropeSegmentStep(const dice::hfe::world::GrapplingHookRopeContainer& n)
{ return n.*member(access::SegmentStep{}); }
}
