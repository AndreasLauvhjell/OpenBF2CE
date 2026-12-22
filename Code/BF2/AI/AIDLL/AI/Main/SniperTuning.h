// [CHOSEN, not recovered] Own-use bot sniper tuning (mod/bot-sniper, no upstream issue). Not
// part of the retail AI image: the values are set from the console (aiSettings.sniper*, see
// AIModule.cpp) and read by EntryTrigger::execute and BAPWrapperAiming::execute.

#ifndef AI_AIDLL_AI_MAIN_SNIPERTUNING_H
#define AI_AIDLL_AI_MAIN_SNIPERTUNING_H

#include <cstdlib>

namespace dice {
namespace hfe {
namespace ai {

struct SniperTuning
{
    // Master switch for the range scale (EntryTrigger). 0 keeps retail deviation for snipers too.
    bool accuracyFix;
    // The distance at which a sniper keeps the plain co-op/AI deviation; closer targets stay at
    // the plain value, targets out to the weapon's hold distance get the same angular hit
    // chance as at this distance.
    float referenceRange;
    // Replace the retail aim point on soldier targets by the pose's eye height plus the offsets
    // below (BAPWrapperAiming). Console name kept from the first version: sniperAimChest.
    bool aimChest;
    // Offsets from the target's eye height per pose, in metres (eye heights above the soldier
    // origin from the retail camera: standing 0.47, crouching -0.05, prone -0.63). Defaults:
    // neck (-0.15) standing and crouching, head (0) prone.
    float aimStandOffset;
    float aimCrouchOffset;
    float aimProneOffset;
    // Hold a sniper's fire press until the weapon is zoomed (EntryTrigger); not for targets closer
    // than referenceRange or a bot that is not on foot. A wait longer than zoomWaitMax seconds is
    // only counted (the press stays held).
    bool waitForZoom;
    float zoomWaitMax;
    // Fire only standing still in the sniper fire pose (EntryTrigger), same exceptions as above.
    bool steadyShot;
    // The sniper fire pose: 0 = auto (weapon AI firing pose if crouching or lying, else crouch),
    // 1 = crouch, 2 = prone.
    int firePose;
    // Bounded forced stop (EntryTrigger + BAPAMergeSoldierInputs): a sniper holding fire because
    // it moves gets its movement inputs zeroed for at most stopTime seconds, then not again for
    // stopCooldown seconds. 0 disables it.
    float stopTime;
    float stopCooldown;
    // Seconds a held sniper waits for the requested prone pose before asking for crouch.
    float poseWaitMax;
    // Seconds a held sniper may stay standing before it is allowed to fire standing (stationary
    // and zoomed only). 0 = never fire standing.
    float standFallbackTime;
    // Seconds a steady sniper waits for the zoom before pressing the zoom input itself; 0 = never.
    float zoomPressAfter;
};

// Start values: the defaults, overridden by the environment variables OPENBF2_SNIPER_FIX,
// OPENBF2_SNIPER_REF and OPENBF2_SNIPER_AIM_CHEST when they are set, so a
// start script can configure one server process without editing the shared .ai files.
inline SniperTuning makeSniperTuning()
{
    SniperTuning tuning = { true, 30.0f, true, -0.15f, -0.15f, 0.0f, true, 2.0f, true, 0 };
    tuning.stopTime = 4.0f;
    tuning.stopCooldown = 6.0f;
    tuning.poseWaitMax = 3.0f;
    tuning.standFallbackTime = 5.0f;
    tuning.zoomPressAfter = 2.0f;
    if (const char* value = std::getenv("OPENBF2_SNIPER_ZOOM_PRESS_AFTER"))
        tuning.zoomPressAfter = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_STAND_FALLBACK"))
        tuning.standFallbackTime = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_POSE_WAIT_MAX"))
        tuning.poseWaitMax = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_STOP_TIME"))
        tuning.stopTime = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_STOP_COOLDOWN"))
        tuning.stopCooldown = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_STEADY"))
        tuning.steadyShot = std::atoi(value) != 0;
    if (const char* value = std::getenv("OPENBF2_SNIPER_FIRE_POSE"))
        tuning.firePose = std::atoi(value);
    if (const char* value = std::getenv("OPENBF2_SNIPER_WAIT_ZOOM"))
        tuning.waitForZoom = std::atoi(value) != 0;
    if (const char* value = std::getenv("OPENBF2_SNIPER_ZOOM_WAIT_MAX"))
        tuning.zoomWaitMax = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_FIX"))
        tuning.accuracyFix = std::atoi(value) != 0;
    if (const char* value = std::getenv("OPENBF2_SNIPER_REF"))
        tuning.referenceRange = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_AIM_CHEST"))
        tuning.aimChest = std::atoi(value) != 0;
    if (const char* value = std::getenv("OPENBF2_SNIPER_AIM_STAND"))
        tuning.aimStandOffset = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_AIM_CROUCH"))
        tuning.aimCrouchOffset = static_cast<float>(std::atof(value));
    if (const char* value = std::getenv("OPENBF2_SNIPER_AIM_PRONE"))
        tuning.aimProneOffset = static_cast<float>(std::atof(value));
    return tuning;
}

// The single instance, shared by every translation unit of the AI image.
inline SniperTuning& sniperTuning()
{
    static SniperTuning tuning = makeSniperTuning();
    return tuning;
}

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_SNIPERTUNING_H
