// [CHOSEN, not recovered] Personal mod: the openbf2.sv.ai.sight.* console properties for bot sight
// (Core/BotSightSettings.h). Dedicated server image only. The properties join the `openbf2` console
// object through the same binding list as Game/Main/OpenBF2Console.cpp (tag "openbf2.console").

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../Core/BotSightSettings.h"

namespace dice {
namespace hfe {

namespace {

const char* const kBotSightConsoleTag = "openbf2.console";   // OpenBF2Console.cpp's list

botsight::Settings& sight() { return botsight::hostSettings(); }

void setMultiPoint(bool on)        { sight().multiPoint = on; }
void setSmoke(bool on)             { sight().smoke = on; }
void setFoliage(bool on)           { sight().foliage = on; }
void setSmokeRadius(float v)       { sight().smokeRadius = botsight::clampMin(v, 0.0f); }
void setSmokeGrowTime(float v)     { sight().smokeGrowTime = botsight::clampMin(v, 0.0f); }
void setSmokeGrenadeTime(float v)  { sight().smokeGrenadeTime = botsight::clampMin(v, 1.0f); }
void setSmokeVehicleTime(float v)  { sight().smokeVehicleTime = botsight::clampMin(v, 1.0f); }
void setSmokeBlockLength(float v)  { sight().smokeBlockLength = botsight::clampMin(v, 0.1f); }
void setSmokeInsideRange(float v)  { sight().smokeInsideRange = botsight::clampMin(v, 0.0f); }
void setFoliageDepth(float v)      { sight().foliageDepth = botsight::clampMin(v, 0.0f); }
void setFoliageRevealRange(float v){ sight().foliageRevealRange = botsight::clampMin(v, 0.0f); }
void setFoliageRevealTime(float v) { sight().foliageRevealTime = botsight::clampMin(v, 0.0f); }

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.multiPoint", bool, true,
                              sight().multiPoint, setMultiPoint, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smoke", bool, true,
                              sight().smoke, setSmoke, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.foliage", bool, true,
                              sight().foliage, setFoliage, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeRadius", float, true,
                              sight().smokeRadius, setSmokeRadius, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeGrowTime", float, true,
                              sight().smokeGrowTime, setSmokeGrowTime, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeGrenadeTime", float, true,
                              sight().smokeGrenadeTime, setSmokeGrenadeTime, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeVehicleTime", float, true,
                              sight().smokeVehicleTime, setSmokeVehicleTime, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeBlockLength", float, true,
                              sight().smokeBlockLength, setSmokeBlockLength, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.smokeInsideRange", float, true,
                              sight().smokeInsideRange, setSmokeInsideRange, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.foliageDepth", float, true,
                              sight().foliageDepth, setFoliageDepth, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.foliageRevealRange", float, true,
                              sight().foliageRevealRange, setFoliageRevealRange, kBotSightConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.sight.foliageRevealTime", float, true,
                              sight().foliageRevealTime, setFoliageRevealTime, kBotSightConsoleTag)

} // namespace hfe
} // namespace dice

#endif // DEDICATED
