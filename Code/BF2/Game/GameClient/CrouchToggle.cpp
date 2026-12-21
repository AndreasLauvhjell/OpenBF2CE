// [CHOSEN, not recovered] Crouch toggle for the local human player. See CrouchToggle.h.
// Client images only; the dedicated server compiles this file empty.

#include "CrouchToggle.h"

#if !DEDICATED

#include "../../IO/Input/PlayerInput.h"
#include "../Objects/IPlayer.h"
#include "../Objects/IObject.h"
#include "../../Core/TempCrouchToggleLog.h"   // [TEMP] BF2_LOG_CROUCHTOGGLE

namespace dice {
namespace hfe {
namespace crouch_toggle {

namespace {

// A button reads as pressed in this tree when it is bound and its value is above one half
// (Input<T,N>::setInput stores a pressed button as 1.0f).
const float kPressedThreshold = 0.5f;

struct State
{
    bool            enabled;        // openbf2.controls.crouchToggle; 0 = retail hold behaviour
    bool            latched;        // crouch is forced on
    bool            previousCrouch; // physical PICrouch in the last sampled tick
    bool            previousLie;    // physical PILie in the last sampled tick
    bool            previousJump;   // physical PIAction in the last sampled tick
    world::IObject* soldier;        // the local soldier the latch belongs to
};

State& state()
{
    static State s = { false, false, false, false, false, 0 };
    return s;
}

bool pressed(const io::PlayerInput& input, io::PlayerInputMap index)
{
    const bool mapped = ((input.mappingFlags >> static_cast<unsigned int>(index)) & 1ULL) != 0;
    return mapped && input.inputs[index] > kPressedThreshold;
}

void reset(const char* reason)
{
    State& s = state();
    if (!s.latched)
        return;
    s.latched = false;
    if (tempcrouchtoggle::on())                                     // [TEMP]
        tempcrouchtoggle::write("reset reason=%s", reason);
}

} // namespace

bool enabled()
{
    return state().enabled;
}

void setEnabled(bool on)
{
    State& s = state();
    if (tempcrouchtoggle::on())                                     // [TEMP]
        tempcrouchtoggle::write("setting crouchToggle=%d (was %d)", on ? 1 : 0, s.enabled ? 1 : 0);
    if (!on)
        reset("setting off");
    s.enabled = on;
}

void apply(world::IPlayer* local, io::PlayerInput& input, bool hasSample)
{
    State& s = state();
    if (!s.enabled || !local)
    {
        reset(local ? "setting off" : "no local player");
        return;
    }

    world::IObject* const soldier = local->getDefaultVehicle();
    if (soldier != s.soldier)
    {
        reset("new soldier or level load");
        s.soldier = soldier;
        s.previousCrouch = s.previousLie = s.previousJump = false;
        if (tempcrouchtoggle::on())                                 // [TEMP]
            tempcrouchtoggle::write("soldier changed soldier=%p crouchToggle=%d",
                                    static_cast<void*>(soldier), s.enabled ? 1 : 0);
    }

    world::IObject* const controlled = local->getVehicle();
    if (!soldier || !local->getIsAlive())
        reset("dead or no soldier");
    else if (controlled && controlled != soldier)
        reset("in vehicle");
    else if (hasSample)
    {
        const bool crouch = pressed(input, io::PICrouch);
        const bool lie    = pressed(input, io::PILie);
        const bool jump   = pressed(input, io::PIAction);

        if (crouch && !s.previousCrouch)
        {
            s.latched = !s.latched;
            if (tempcrouchtoggle::on())                             // [TEMP]
                tempcrouchtoggle::write("flip latched=%d", s.latched ? 1 : 0);
        }
        if (lie && !s.previousLie)
            reset("prone press");
        if (jump && !s.previousJump)
            reset("jump press");

        s.previousCrouch = crouch;
        s.previousLie    = lie;
        s.previousJump   = jump;
    }

    if (s.latched)
    {
        input.setInputIsMapped(io::PICrouch, true);
        input.inputs[io::PICrouch] = 1.0f;
    }
}

} // namespace crouch_toggle
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
