// [TEMP] [CHOSEN, not recovered] Real parachute TU and raw countdown outputs.
#include "../../BF2/Game/Objects/Game/Parachute.cpp"
#include "soldier_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ParachuteReplayTimer,Parachute,float,m_disableTimer)
RETAIL_MEMBER(ParachuteReplayTrigger,Parachute,int,m_triggerMessage)
} }
namespace retail_seam {
float& parachuteDisableTimer(Parachute& n) { return n.*member(access::ParachuteReplayTimer{}); }
int& parachuteTrigger(Parachute& n) { return n.*member(access::ParachuteReplayTrigger{}); }
}
