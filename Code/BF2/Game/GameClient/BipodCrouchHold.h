// [CHOSEN, not recovered] Crouch hold for a bipod deployed crouched. Not a Battlefield 2 1.50
// feature. Client images only; the dedicated server needs nothing (it sees an ordinary "crouch
// held").
//
// Retail crouch is hold-only, so a soldier who deployed crouched had to keep the crouch key down:
// letting go stood him up and lifted the bipod. With openbf2.bipod.crouchHold 1 the deployed
// weapon tells this latch that it is deployed crouched, and the latch keeps PICrouch on in the
// sampled input (before GameClient::sampleLocalInput packs it) until the bipod lifts. A new press
// of the crouch key then ducks behind the support (the bipod component reads it through
// takeDuckPress). A prone, jump or sprint press ends the latch for that deploy.
//
// Independent of the crouch toggle setting: sampleKeys reads the PHYSICAL keys straight after
// getAutoInput, before any crouch toggle rewrites PICrouch, so a press is seen for hold and toggle
// players alike. Only prone (and moving, which the bipod itself sees) ends the deploy; crouch never does.
//
// Header only, so no source list changes. Included by GameClient.cpp and DefaultBipodComp.cpp.

#ifndef GAME_GAMECLIENT_BIPODCROUCHHOLD_H
#define GAME_GAMECLIENT_BIPODCROUCHHOLD_H

#if !DEDICATED

#include "../../IO/Input/Input.h"
#include "../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace bipodhold {

// Ticks a "deployed crouched" report stays valid without a new one.
const int kReportTicks = 6;
const float kPressedThreshold = 0.5f;

struct State
{
    bool enabled;           // openbf2.bipod.crouchHold
    int  reportLeft;        // > 0: the weapon is deployed crouched
    bool released;          // a prone, jump or sprint press ended the latch for this deploy
    bool previousCrouch;    // physical PICrouch of the last sampled tick
    bool previousLie;
    bool previousJump;
    bool previousSprint;
    int  duckPresses;       // crouch presses the bipod component has not read yet
    bool jumpSprintLifts;   // openbf2.sv.bipod.jumpSprintLifts: a jump or sprint press ends the latch
};

inline State& state()
{
    static State s = { false, 0, false, false, false, false, false, 0, false };
    return s;
}

inline bool enabled() { return state().enabled; }

inline void setJumpSprintLifts(bool on) { state().jumpSprintLifts = on; }

inline void setEnabled(bool on)
{
    State& s = state();
    s.enabled = on;
    if (!on)
    {
        s.reportLeft = 0;
        s.duckPresses = 0;
    }
}

// Called by the deployed weapon every update of the local player. `on`: deployed and crouched.
inline void report(bool on)
{
    State& s = state();
    if (on)
    {
        s.reportLeft = kReportTicks;
        return;
    }
    s.reportLeft = 0;
    s.released = false;
    s.duckPresses = 0;
}

// True once per crouch press while the latch is on.
inline bool takeDuckPress()
{
    State& s = state();
    if (s.duckPresses <= 0)
        return false;
    --s.duckPresses;
    return true;
}

inline bool pressed(const io::PlayerInput& input, io::PlayerInputMap index)
{
    const bool mapped = ((input.mappingFlags >> static_cast<unsigned int>(index)) & 1ULL) != 0;
    return mapped && input.inputs[index] > kPressedThreshold;
}

// Called once per sampled tick from GameClient::sampleLocalInput, right after getAutoInput and
// BEFORE any crouch toggle: reads the physical key edges. hasSample is false when no input sample
// was queued: no key edge is read then.
inline void sampleKeys(const io::PlayerInput& input, bool hasSample)
{
    State& s = state();
    if (!hasSample)
        return;
    const bool crouch = pressed(input, io::PICrouch);
    const bool lie = pressed(input, io::PILie);
    const bool jump = pressed(input, io::PIAction);
    const bool sprint = pressed(input, io::PISprint) || pressed(input, io::PIAltSprint);
    if (s.enabled && s.reportLeft > 0)
    {
        if (crouch && !s.previousCrouch)
            ++s.duckPresses;
        if ((lie && !s.previousLie)
            || (s.jumpSprintLifts && ((jump && !s.previousJump) || (sprint && !s.previousSprint))))
            s.released = true;
    }
    s.previousCrouch = crouch;
    s.previousLie = lie;
    s.previousJump = jump;
    s.previousSprint = sprint;
}

// Called once per sampled tick from GameClient::sampleLocalInput, before the input is packed and
// after any crouch toggle: keeps crouch held while the bipod is deployed crouched.
inline void apply(io::PlayerInput& input)
{
    State& s = state();
    if (!s.enabled || s.reportLeft <= 0)
        return;
    --s.reportLeft;
    if (s.released)
        return;
    input.setInputIsMapped(io::PICrouch, true);
    input.inputs[io::PICrouch] = 1.0f;
}

} // namespace bipodhold
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_GAMECLIENT_BIPODCROUCHHOLD_H
