// [CHOSEN, not recovered] Console properties of the physics wind (Physics/PhysicsWind.h). Not a recovered
// Battlefield 2 1.50 command. Registered in every image, because wind drag runs on the server and the client.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/PhysicsWind.h"

namespace dice {
namespace hfe {

namespace {
const char* const kWindConsoleTag = "openbf2.wind.console";

float getPhysicsWindScale() { return world::physics_wind::scale(); }
void  setPhysicsWindScale(float value) { world::physics_wind::setScale(value); }
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// Factor on the WindManager global wind that moves physics bodies (soldiers, grenades, debris, aircraft).
// 0 = retail (no wind in physics), default. 1 = the global wind as set by WindManager.globalWindSpeed and
// WindManager.globalWindDirection. Range 0-10. Server and clients must use the same value.
// openbf2.physics.windScale <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScale", float, true, getPhysicsWindScale(), setPhysicsWindScale,
                              kWindConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2WindConsoleObjects()
{
    return consoleBindingList(kWindConsoleTag);
}

} // namespace hfe
} // namespace dice
