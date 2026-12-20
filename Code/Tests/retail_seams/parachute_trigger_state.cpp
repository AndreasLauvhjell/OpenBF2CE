// [TEMP] [CHOSEN, not recovered] Compile the real parachute body with replay access.
#include "../../BF2/Game/Objects/Game/Parachute.cpp"
#include "exit_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
RETAIL_MEMBER(TriggerTimer,Parachute,float,m_disableTimer)
RETAIL_MEMBER(TriggerCurrent,Parachute,int,m_triggerMessage)
RETAIL_MEMBER(TriggerPrevious,Parachute,int,m_prevTriggerMessage)
struct UpdateTrigger { using Type=void (Parachute::*)(); friend Type member(UpdateTrigger); };
template struct Expose<UpdateTrigger,&Parachute::updateAnimationState>;
} }
namespace retail_seam {
ParachuteTriggerState parachuteTriggerState(const Parachute& n)
{ return {n.*member(access::TriggerTimer{}),n.*member(access::TriggerCurrent{}),n.*member(access::TriggerPrevious{})}; }
void setParachuteTriggerState(Parachute& n,ParachuteTriggerState s)
{ n.*member(access::TriggerTimer{})=s.timer; n.*member(access::TriggerCurrent{})=s.trigger; n.*member(access::TriggerPrevious{})=s.previous; }
void updateParachuteTrigger(Parachute& n) { (n.*member(access::UpdateTrigger{}))(); }
}
