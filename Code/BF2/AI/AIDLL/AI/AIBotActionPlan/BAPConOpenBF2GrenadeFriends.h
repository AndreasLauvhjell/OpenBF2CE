// [CHOSEN, not recovered] Personal mod: openbf2.sv.ai.bot.grenadeCheckAllThrows. No retail image has this
// condition. With the switch at 1, BBPFireInfantery::createFirePlan adds it to the fire condition of every
// hand-grenade fire plan that the shipped code builds without BAPConOkToThrowGrenade (the normal, non-static
// path), so those throws get the same friendly check as static attacks. With only grenadeLog 1 it is added
// as well but always holds: it then just records the aim point and throw context for the ev=detonate line.
// With grenadeTraceAllThrows 1 it also runs the vanilla throw-path trace. Its evaluate body lives in
// BAPConOkToThrowGrenade.cpp, which holds the shared check and the [AI grenade] logging, so no new AIDLL
// translation unit is needed.

#ifndef AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONOPENBF2GRENADEFRIENDS_H
#define AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONOPENBF2GRENADEFRIENDS_H

#include "../../../../Math/Vec3.h"
#include "BAPConObject.h"
#include "BAPTypes.h"
#include "BAPVariable.h"

namespace dice {
namespace hfe {

namespace ai {

class Bot;

/// Holds a hand-grenade throw while a friendly soldier is near its aim point (grenadeFriendlyRadius /
/// Height / Lead) or the aim point is closer than grenadeMinRange. No trajectory trace and no failed
/// static attack stamp: only the friendly part of BAPConOkToThrowGrenade.
class BAPConOpenBF2GrenadeFriends : public BAPConObject
{
public:
    /// `target` is the fire plan's target handle; `aimPoint` and `throwDirection` the variables
    /// BAPWrapperAiming writes the aim point and the firing direction to.
    BAPConOpenBF2GrenadeFriends(unsigned int target, BAPVariable<Vec3>* aimPoint, BAPVariable<Vec3>* throwDirection)
        : m_aimPoint(aimPoint), m_throwDirection(throwDirection)
    {
        m_object = target;
    }

    /// True when the throw may go ahead; records the aim point for grenadeWarnFriendlies / grenadeLog.
    virtual bool evaluate(Bot* bot);

    /// Reports the "Ok to throw grenade" type, so the debug name table stays in range.
    virtual BAPConditionType getConditionType() const { return BAPCTOkToThrowGrenade; }

private:
    BAPVariable<Vec3>* m_aimPoint;
    BAPVariable<Vec3>* m_throwDirection;
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONOPENBF2GRENADEFRIENDS_H
