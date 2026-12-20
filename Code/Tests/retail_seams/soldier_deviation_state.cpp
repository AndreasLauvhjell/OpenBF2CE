// [TEMP] [CHOSEN, not recovered] Snapshots leave production dispatch unchanged.
#include "component_state.h"
#include "member_access.h"
using dice::hfe::world::SoldierDeviationComp;
namespace retail_seam { namespace access {
RETAIL_MEMBER(TurnDeviation, SoldierDeviationComp, float, m_turnDeviation)
RETAIL_MEMBER(SpeedDeviation, SoldierDeviationComp, float, m_speedDeviation)
RETAIL_MEMBER(MiscDeviation, SoldierDeviationComp, float, m_miscDeviation)
RETAIL_MEMBER(PoseModifier, SoldierDeviationComp, float, m_poseModifier)
RETAIL_MEMBER(ZoomModifier, SoldierDeviationComp, float, m_zoomModifier)
RETAIL_MEMBER(Zoomed, SoldierDeviationComp, bool, m_zoomed)
RETAIL_MEMBER(AIDeviation, SoldierDeviationComp, float, m_aiDeviation)
} }
namespace retail_seam {
using namespace access;
void setSoldierDeviationState(SoldierDeviationComp& o, const SoldierDeviationState& s) {
    o.*member(TurnDeviation{})=s.turn; o.*member(SpeedDeviation{})=s.speed;
    o.*member(MiscDeviation{})=s.misc; o.*member(PoseModifier{})=s.pose;
    o.*member(ZoomModifier{})=s.zoom; o.*member(Zoomed{})=s.zoomed; o.*member(AIDeviation{})=s.ai;
}
SoldierDeviationState soldierDeviationState(const SoldierDeviationComp& o) {
    return {o.*member(TurnDeviation{}),o.*member(SpeedDeviation{}),o.*member(MiscDeviation{}),
        o.*member(PoseModifier{}),o.*member(ZoomModifier{}),o.*member(Zoomed{}),o.*member(AIDeviation{})};
}
}
