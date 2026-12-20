// [TEMP] [CHOSEN, not recovered] No replacement of production methods or layout.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Magazines, AmmoComp, std::vector<int>, m_magazines)
RETAIL_MEMBER(Pending, AmmoComp, bool, m_byte20)
RETAIL_MEMBER(Accept, AmmoComp, unsigned int, m_acceptFireAtTick)
RETAIL_MEMBER(Change, AmmoComp, unsigned int, m_changeMagAtTick)
RETAIL_MEMBER(Done, AmmoComp, unsigned int, m_reloadDoneAtTick)
RETAIL_MEMBER(LastFire, AmmoComp, unsigned int, m_lastFireTick)
RETAIL_MEMBER(AutoStart, AmmoComp, unsigned int, m_autoReloadStartTick)
RETAIL_MEMBER(LastRefill, AmmoComp, unsigned int, m_lastRefillTick)
RETAIL_MEMBER(Carry, AmmoComp, float, m_refillCarry)
RETAIL_MEMBER(Left, AmmoComp, int, m_reloadStepsLeft)
RETAIL_MEMBER(Total, AmmoComp, int, m_reloadStepsTotal)
RETAIL_MEMBER(State, AmmoComp, ReloadState, m_reloadState)
RETAIL_MEMBER(Swapped, AmmoComp, bool, m_magSwapped)
RETAIL_MEMBER(Empty, AmmoComp, bool, m_outOfAmmoNotified)
RETAIL_MEMBER(CompleteSignal, AmmoComp, bool, m_signalReloadComplete)
RETAIL_MEMBER(ReloadSignal, AmmoComp, bool, m_signalReload)
RETAIL_MEMBER(AutoPending, AmmoComp, bool, m_autoReloadPending)
RETAIL_MEMBER(Link, AmmoComp, IWeaponObject*, m_linkedWeapon)
RETAIL_MEMBER(ReloadTicks, AmmoCompTemplate, int, m_reloadTimeTimes30)
RETAIL_MEMBER(FirstTicks, AmmoCompTemplate, int, m_extraReloadTimeFirstTimes30)
RETAIL_MEMBER(LastTicks, AmmoCompTemplate, int, m_lastShotExtraTimeTimes30)
RETAIL_MEMBER(MinimumTicks, AmmoCompTemplate, int, m_minimumTimeToReloadTimes30)
} }
namespace retail_seam {
using namespace access;
void setAmmoState(AmmoComp& o, const AmmoState& s) {
    o.*member(Magazines{})=s.magazines; o.*member(Pending{})=s.pendingSwap;
    o.*member(Accept{})=s.acceptFire; o.*member(Change{})=s.changeMag;
    o.*member(Done{})=s.reloadDone; o.*member(LastFire{})=s.lastFire;
    o.*member(AutoStart{})=s.autoReloadStart; o.*member(LastRefill{})=s.lastRefill;
    o.*member(Carry{})=s.refillCarry; o.*member(Left{})=s.stepsLeft;
    o.*member(Total{})=s.stepsTotal; o.*member(State{})=s.reloadState;
    o.*member(Swapped{})=s.swapped; o.*member(Empty{})=s.outOfAmmo;
    o.*member(CompleteSignal{})=s.reloadCompleteSignal; o.*member(ReloadSignal{})=s.reloadSignal;
    o.*member(AutoPending{})=s.autoReloadPending; o.*member(Link{})=s.linkedWeapon;
}
AmmoState ammoState(const AmmoComp& o) {
    return {o.*member(Magazines{}),o.*member(Pending{}),o.*member(Accept{}),o.*member(Change{}),
        o.*member(Done{}),o.*member(LastFire{}),o.*member(AutoStart{}),o.*member(LastRefill{}),
        o.*member(Carry{}),o.*member(Left{}),o.*member(Total{}),o.*member(State{}),
        o.*member(Swapped{}),o.*member(Empty{}),o.*member(CompleteSignal{}),
        o.*member(ReloadSignal{}),o.*member(AutoPending{}),o.*member(Link{})};
}
void setAmmoTicks(AmmoCompTemplate& t, int reload, int first, int last, int minimum) {
    t.*member(ReloadTicks{})=reload; t.*member(FirstTicks{})=first;
    t.*member(LastTicks{})=last; t.*member(MinimumTicks{})=minimum;
}
}
