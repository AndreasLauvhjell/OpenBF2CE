// [CHOSEN, not recovered] Console properties of the ricochet rule (Game/Objects/Projectiles/
// RicochetSettings.h). Not a recovered Battlefield 2 1.50 command.
//
// Registered in every image, so a dedicated server and a listen host (a client that hosts) both read
// it. A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"
#include "../Objects/Projectiles/RicochetSettings.h"

namespace dice {
namespace hfe {

namespace {
const char* const kRicochetConsoleTag = "openbf2.ricochet.console";
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// A bounce takes baseSpeedLoss + speedLossPerDegree * grazing angle percent of the speed. extraDrag is
// added to the round's drag from its first bounce. All 0 = retail. OpenBF2 clients get the values over
// the extension channel.
// openbf2.sv.ricochet.baseSpeedLoss <percent>: default 10, 0-100.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ricochet.baseSpeedLoss", int, true, ricochet_settings::serverBaseSpeedLoss(),
                              ricochet_settings::setServerBaseSpeedLoss, kRicochetConsoleTag)
// openbf2.sv.ricochet.speedLossPerDegree <percent>: default 1.0, 0-10.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ricochet.speedLossPerDegree", float, true,
                              ricochet_settings::serverSpeedLossPerDegree(),
                              ricochet_settings::setServerSpeedLossPerDegree, kRicochetConsoleTag)
// openbf2.sv.ricochet.extraDrag <drag>: ObjectTemplate.drag units, default 0, 0-500.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ricochet.extraDrag", int, true, ricochet_settings::serverExtraDrag(),
                              ricochet_settings::setServerExtraDrag, kRicochetConsoleTag)

// Chance of a bounce for bullets on one surface material (materialManagerDefine.con): an S-curve of the
// grazing angle. criticalAngle (degrees) is where the chance is half of maxChance (0-1); width (degrees) is
// the curve width, the chance is 0 from criticalAngle + 4 * width. maxChance -1 removes the rule. No rule =
// retail. The mod's settings/openbf2-ricochet.con holds these lines.
// openbf2.sv.ricochet.material <material> <criticalAngle> <maxChance> <width>
BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(sv.ricochet.material, ricochet_settings::setServerSurface, true, int, float,
                                   float, float, kRicochetConsoleTag)
// Per bullet material 38 (small arms), 39 (.50), 40 (minigun), 41 (shotgun): the bullet's angles are the
// surface angles times angleScale (default 1.0).
// openbf2.sv.ricochet.projectile <material> <angleScale>
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(sv.ricochet.projectile, ricochet_settings::setServerProjectile, true, int,
                                   float, kRicochetConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2RicochetConsoleObjects()
{
    return consoleBindingList(kRicochetConsoleTag);
}

} // namespace hfe
} // namespace dice
