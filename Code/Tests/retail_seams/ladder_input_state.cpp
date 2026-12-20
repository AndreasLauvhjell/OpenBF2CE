// [TEMP] [CHOSEN, not recovered] Real ladder-container TU and force access.
#include "../../BF2/Game/Objects/Game/LadderContainer.cpp"
#include "container_input_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(LadderForce,LadderContainer,float,m_force)
RETAIL_MEMBER(LadderOwner,LadderContainer,Ladder*,m_ladder)
} }
namespace retail_seam {
float& ladderInputForce(dice::hfe::world::LadderContainer& n) { return n.*member(access::LadderForce{}); }
void setLadderEntry(dice::hfe::world::LadderContainer& n,dice::hfe::world::Ladder* ladder)
{ n.*member(access::LadderOwner{})=ladder; }
}
