// [CHOSEN, not recovered] State of the hud-extras switches. See HudExtrasSettings.h.
#include "HudExtrasSettings.h"

namespace dice {
namespace hfe {
namespace menu {
namespace hud_extras {

namespace {

struct State
{
    bool passengerVehicleIcon;
    bool newPlayerBlink;
    bool commanderOnlyYellow;
    State() : passengerVehicleIcon(true), newPlayerBlink(true), commanderOnlyYellow(true) {}
};

// Function-local so it is constructed before first use, whatever the static initialisation order.
State& state()
{
    static State s;
    return s;
}

} // namespace

bool passengerVehicleIcon()            { return state().passengerVehicleIcon; }
void setPassengerVehicleIcon(bool on)  { state().passengerVehicleIcon = on; }

bool newPlayerBlink()                  { return state().newPlayerBlink; }
void setNewPlayerBlink(bool on)        { state().newPlayerBlink = on; }

bool commanderOnlyYellow()             { return state().commanderOnlyYellow; }
void setCommanderOnlyYellow(bool on)   { state().commanderOnlyYellow = on; }

} // namespace hud_extras
} // namespace menu
} // namespace hfe
} // namespace dice
