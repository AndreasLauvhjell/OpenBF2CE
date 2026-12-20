// [TEMP] [CHOSEN, not recovered] Real production body and its file-local controls.
#include "../../BF2/Game/Objects/Weapons/AmmoComponents/ReplenishingAmmoComp.cpp"
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(AbilityStopped, ReplenishingAmmoComp, bool, m_abilityStopped)
RETAIL_MEMBER(ReleaseRequired, ReplenishingAmmoComp, bool, m_releaseRequired)
RETAIL_MEMBER(RefreshTimer, ReplenishingAmmoComp, float, m_targetRefreshTimer)
using ObjectList = std::vector<WeakPtr<IObject>>;
RETAIL_MEMBER(AbilityObjects, ReplenishingAmmoComp, ObjectList, m_abilityObjects)
} }
namespace retail_seam {
using namespace access;
void setReplenishingState(ReplenishingAmmoComp& o, const ReplenishingState& s) {
    o.*member(AbilityStopped{})=s.stopped; o.*member(ReleaseRequired{})=s.releaseRequired;
    o.*member(RefreshTimer{})=s.refreshTimer; o.*member(AbilityObjects{})=s.objects;
}
ReplenishingState replenishingState(const ReplenishingAmmoComp& o) {
    return {o.*member(AbilityStopped{}),o.*member(ReleaseRequired{}),
            o.*member(RefreshTimer{}),o.*member(AbilityObjects{})};
}
void setReplenishingFrequencies(float idle, float active) {
    *dice::hfe::world::noTargetRefreshFrequency=idle;
    *dice::hfe::world::targetRefreshFrequency=active;
}
void replenishingFrequencies(float& idle, float& active) {
    idle=*dice::hfe::world::noTargetRefreshFrequency;
    active=*dice::hfe::world::targetRefreshFrequency;
}
}
