// [CHOSEN, not recovered] Client physics settings on the `openbf2` console object. OpenBF2 extension;
// no retail image defines these commands.

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/CollisionCullSettings.h"

namespace dice {
namespace hfe {
namespace {
const char* const kOpenBf2PhysicsConsoleTag = "openbf2.physics.console";
} // anonymous namespace

// openbf2.physics.vehicleDistanceScale <factor> - 1 (default) = retail, 0 = no limit
// (Physics/CollisionCullSettings.h).
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.vehicleDistanceScale", float, true,
                              collision_cull_settings::vehicleDistanceScale(),
                              collision_cull_settings::setVehicleDistanceScale, kOpenBf2PhysicsConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp), client images only.
ConsoleObjectList& openBf2PhysicsConsoleObjects()
{
    return consoleBindingList(kOpenBf2PhysicsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
