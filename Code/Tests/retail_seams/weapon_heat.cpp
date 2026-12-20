// [TEMP] [CHOSEN, not recovered] The real weapon is supplied by FireDelayFixture.
#include "component_state.h"
#include "member_access.h"
using dice::hfe::world::GenericFireArm;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ForcedPlayer, GenericFireArm, dice::hfe::WeakPtr<dice::hfe::world::IPlayer>, m_player)
RETAIL_MEMBER(Heat, GenericFireArm, float, m_heat)
RETAIL_MEMBER(Baseline, GenericFireArm, float, m_float1A4)
RETAIL_MEMBER(HeatTick, GenericFireArm, int, m_heatSetTick)
} }
namespace retail_seam {
void setWeaponForcedPlayer(dice::hfe::world::GenericFireArm& object, dice::hfe::world::IPlayer* player)
{
    using namespace access;
    dice::hfe::WeakPtr<dice::hfe::world::IPlayer> value;
    if (player)
        value.m_ctrl=new dice::hfe::WeakPtr<dice::hfe::world::IPlayer>::Ctrl{1,player};
    object.*member(ForcedPlayer{})=value;
}
using namespace access;
void setWeaponHeat(GenericFireArm& o, const WeaponHeatState& s) {
    o.*member(Heat{})=s.heat; o.*member(Baseline{})=s.baseline; o.*member(HeatTick{})=s.tick;
}
WeaponHeatState weaponHeat(const GenericFireArm& o) {
    return {o.*member(Heat{}),o.*member(Baseline{}),o.*member(HeatTick{})};
}
}
