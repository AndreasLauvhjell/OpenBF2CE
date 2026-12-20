// [TEMP] [CHOSEN, not recovered] Actual ladder body with replayable cached bounds.
#include "../../BF2/Game/Objects/Game/Ladder.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(LadderDirty,Ladder,bool,m_boundsDirty)
RETAIL_MEMBER(LadderHeight,Ladder,float,m_ladderHeight)
RETAIL_MEMBER(LadderTop,Ladder,float,m_absoluteTop)
RETAIL_MEMBER(LadderBottom,Ladder,float,m_absoluteBottom)
RETAIL_MEMBER(LadderReal,Ladder,float,m_absoluteBottomReal)
}
void setLadderBounds(dice::hfe::world::Ladder& n,float height,float top,float bottom,float realBottom)
{
    n.*member(access::LadderDirty{})=false;
    n.*member(access::LadderHeight{})=height; n.*member(access::LadderTop{})=top;
    n.*member(access::LadderBottom{})=bottom; n.*member(access::LadderReal{})=realBottom;
}
}
