// [CHOSEN, not recovered] Retail fix "Getting up from prone no longer flashes the new pose"
// (docs/retail-fixes.md). Not a Battlefield 2 1.50 setting.
//
// Retail stops every player when a soldier leaves prone and starts the get-up bundle at its fade-in
// weight of zero, so the destination pose shows through for the first 0.1 s. With the switch on,
// AnimationSystem::setTriggerPose starts the get-up players at full weight.
//
// Switch: openbf2.anim.proneTransitionFix (client), openbf2.sv.anim.proneTransitionFix (dedicated
// server), Game/Main/OpenBF2AnimConsole.cpp. Default 1 = fixed, 0 = retail.

#ifndef ANIMATION_BONEANIMATION_PRONETRANSITIONFIX_H
#define ANIMATION_BONEANIMATION_PRONETRANSITIONFIX_H

namespace dice {
namespace anim {
namespace prone_transition {

inline bool& enabledRef()
{
    static bool on = true;
    return on;
}

inline bool enabled() { return enabledRef(); }
inline void setEnabled(bool on) { enabledRef() = on; }

} // namespace prone_transition
} // namespace anim
} // namespace dice

#endif // ANIMATION_BONEANIMATION_PRONETRANSITIONFIX_H
