// [TEMP] [CHOSEN, not recovered] Compile the real PCO body with replay access.
#include "../../BF2/Game/Objects/Game/PlayerControlObject.cpp"
#include "exit_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(ExitSystem,PlayerControlObject,dice::anim::IAnimationSystem*,m_activeAnimationSystem)
RETAIL_MEMBER(ExitOccupant,PlayerControlObject,int*,m_occupyingObject)
using Position=float[3];
RETAIL_MEMBER(ExitPosition,PlayerControlObject,Position,m_altExitPosition)
RETAIL_MEMBER(ExitFlag,PlayerControlObject,bool,_byte20C)
RETAIL_MEMBER(ExitRefusal,PlayerControlObjectTemplate,bool,m_dontAllowExit)
RETAIL_MEMBER(ExitRestricted,PlayerControlObjectTemplate,bool,m_hasRestrictedExit)
RETAIL_MEMBER(ExitTemplatePosition,PlayerControlObjectTemplate,dice::hfe::Vec3,m_soldierExitPosition)
} }
namespace retail_seam {
dice::anim::IAnimationSystem*& exitAnimationSystem(PlayerControlObject& n) { return n.*member(access::ExitSystem{}); }
int*& exitOccupyingObject(PlayerControlObject& n) { return n.*member(access::ExitOccupant{}); }
dice::hfe::Vec3 exitAlternatePosition(const PlayerControlObject& n)
{ const auto& p=n.*member(access::ExitPosition{}); return {p[0],p[1],p[2]}; }
bool exitHasAlternatePosition(const PlayerControlObject& n) { return n.*member(access::ExitFlag{}); }
int exchangeExitTestLod(int value)
{ const int old=*dice::hfe::world::pcoExitPositionTestLod; *dice::hfe::world::pcoExitPositionTestLod=value; return old; }
void setExitTemplate(dice::hfe::world::PlayerControlObjectTemplate& t,bool refuse,bool restricted,const dice::hfe::Vec3& p)
{ t.*member(access::ExitRefusal{})=refuse; t.*member(access::ExitRestricted{})=restricted; t.*member(access::ExitTemplatePosition{})=p; }
}
