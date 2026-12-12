// [CHOSEN, not recovered] Client physics settings on the `openbf2` console object. OpenBF2 extension;
// no retail image defines these commands.

#if !DEDICATED

#include "../../Core/ConsoleObjectMacro.h"
#include "../../IO/Console/Console.h"          // io::mainConsole->output
#include "../../Physics/CollisionCullSettings.h"

#include <cstdio>

namespace dice {
namespace hfe {
namespace {
const char* const kOpenBf2PhysicsConsoleTag = "openbf2.physics.console";

// One line with the scale and the limits in metres, on every set and query.
void reportVehicleDistance()
{
    const float scale = collision_cull_settings::vehicleDistanceScale();
    const float retail = collision_cull_settings::retailLimitMetres();
    const float base = retail > 0.0f ? retail : collision_cull_settings::kRetailMinimumLimit;
    char now[64];
    if (scale > 0.0f)
        std::snprintf(now, sizeof(now), "limit now %.0f m", base * scale);
    else
        std::snprintf(now, sizeof(now), "no limit now");
    char line[256];
    std::snprintf(line, sizeof(line), "vehicleDistanceScale %g: retail limit %.0f m%s, %s%s", scale, base,
                  retail > 0.0f ? "" : " minimum (no camera yet)", now,
                  collision_cull_settings::limitActive() ? "" : " (not used: this game is the server)");
    if (io::mainConsole)
        io::mainConsole->output(std::string(line) + "\n");
}

float queryVehicleDistanceScale()
{
    reportVehicleDistance();
    return collision_cull_settings::vehicleDistanceScale();
}

void changeVehicleDistanceScale(float scale)
{
    collision_cull_settings::setVehicleDistanceScale(scale);
    reportVehicleDistance();
}
} // anonymous namespace

// openbf2.physics.vehicleDistanceScale <factor> - 1 (default) = retail, 0 = no limit
// (Physics/CollisionCullSettings.h).
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.vehicleDistanceScale", float, true,
                              queryVehicleDistanceScale(), changeVehicleDistanceScale, kOpenBf2PhysicsConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp), client images only.
ConsoleObjectList& openBf2PhysicsConsoleObjects()
{
    return consoleBindingList(kOpenBf2PhysicsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
