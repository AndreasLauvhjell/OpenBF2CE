// [TEMP] [CHOSEN, not recovered] Access to the real detonation clocks and radius flag.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(DetonationPoll, DefaultDetonationComp, float, m_pollTimer)
RETAIL_MEMBER(DetonationTrigger, DefaultDetonationComp, float, m_float28)
RETAIL_MEMBER(DetonationRadiusTriggered, DefaultDetonationComp, bool, m_byte2C)
RETAIL_MEMBER(DetonationArming, DefaultDetonationComp, float, m_timeUntilCanDetonate)
struct DetonationTargetCall {
    using Type = bool (DefaultDetonationComp::*)(dice::hfe::world::IObject*);
    friend Type member(DetonationTargetCall);
};
template struct Expose<DetonationTargetCall,&DefaultDetonationComp::checkIfObjectCanTrigger>;
} }
namespace retail_seam {
using namespace access;
void setDetonationState(DefaultDetonationComp& object, const DetonationState& state)
{
    object.*member(DetonationPoll{}) = state.pollTimer;
    object.*member(DetonationTrigger{}) = state.triggerTimer;
    object.*member(DetonationRadiusTriggered{}) = state.radiusTriggered;
    object.*member(DetonationArming{}) = state.armingTimer;
}
DetonationState detonationState(const DefaultDetonationComp& object)
{
    return {object.*member(DetonationPoll{}), object.*member(DetonationTrigger{}),
            object.*member(DetonationRadiusTriggered{}), object.*member(DetonationArming{})};
}
bool checkDetonationTarget(DefaultDetonationComp& object, dice::hfe::world::IObject* candidate)
{ return (object.*member(DetonationTargetCall{}))(candidate); }
}
