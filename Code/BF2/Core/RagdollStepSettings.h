// [CHOSEN, not recovered] openbf2.ragdoll.stepCap <0|1> (default 1).
//
// Retail steps the ragdoll from a time accumulator in fixed ragdoll_dT (1/90 s) steps, independent of the
// tick rate. Off the retail rate RagDoll::update takes one step per tick when the tick is shorter than
// ragdoll_dT (120 Hz: 1/120 s). Above 120 Hz that makes the step 1/240 s or 1/480 s: the Verlet step
// (gravity x step^2) falls to the float resolution of the coordinates and the constraint passes per second
// grow with the rate, so bodies jitter, stick and go stiff.
// 1: the step is never shorter than 1 / kMaxRagdollStepsPerSecond (120 Hz), so 240 and 480 Hz run the ragdoll
// exactly as 120 Hz does (a step every 2nd or 4th tick, taken from the accumulator). 0: one step per tick at
// every rate, kept for comparison. No difference at 30, 60 and 120 Hz.
// Client and server (the client's local limbs must follow the server's step). Normally left at 1.

#ifndef CORE_RAGDOLLSTEPSETTINGS_H
#define CORE_RAGDOLLSTEPSETTINGS_H

namespace dice {
namespace hfe {
namespace ragdoll_step_settings {

constexpr float kMaxRagdollStepsPerSecond = 120.0f;

inline bool& capFlag()
{
    static bool on = true;
    return on;
}

inline bool cap()           { return capFlag(); }
inline void setCap(bool on) { capFlag() = on; }

/// Shortest ragdoll step in seconds while the cap is on, else 0 (no floor).
inline float minStepSeconds()
{
    return cap() ? 1.0f / kMaxRagdollStepsPerSecond : 0.0f;
}

} // namespace ragdoll_step_settings
} // namespace hfe
} // namespace dice

#endif // CORE_RAGDOLLSTEPSETTINGS_H
