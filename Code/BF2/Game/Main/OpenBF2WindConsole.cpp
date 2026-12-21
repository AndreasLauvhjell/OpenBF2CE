// [CHOSEN, not recovered] Console properties of the physics wind (Physics/PhysicsWind.h). Not a recovered
// Battlefield 2 1.50 command. Registered in every image, because wind drag runs on the server and the client.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/PhysicsWind.h"
#include "../../Physics/WaterTime.h"

namespace dice {
namespace hfe {

namespace {
const char* const kWindConsoleTag = "openbf2.wind.console";

float getPhysicsWindScale() { return world::physics_wind::scale(); }
void  setPhysicsWindScale(float value) { world::physics_wind::setScale(value); }

float getWindMax() { return world::physics_wind::maxSpeed(); }
void  setWindMax(float value) { world::physics_wind::setMaxSpeed(value); }

float getSoldierScale() { return world::physics_wind::consumerScale(world::physics_wind::ConsumerSoldier); }
void  setSoldierScale(float v) { world::physics_wind::setConsumerScale(world::physics_wind::ConsumerSoldier, v); }
float getVehicleScale() { return world::physics_wind::consumerScale(world::physics_wind::ConsumerVehicle); }
void  setVehicleScale(float v) { world::physics_wind::setConsumerScale(world::physics_wind::ConsumerVehicle, v); }
float getWingScale() { return world::physics_wind::consumerScale(world::physics_wind::ConsumerWing); }
void  setWingScale(float v) { world::physics_wind::setConsumerScale(world::physics_wind::ConsumerWing, v); }
bool  getGusts() { return world::water_time::gustsEnabled(); }
void  setGusts(bool v) { world::water_time::setGustsEnabled(v); }
float getGustAmplitude() { return world::water_time::gustAmplitude(); }
void  setGustAmplitude(float v) { world::water_time::setGustAmplitude(v); }
float getGustPeriod() { return world::water_time::gustPeriod(); }
void  setGustPeriod(float v) { world::water_time::setGustPeriod(v); }
float getOtherScale() { return world::physics_wind::consumerScale(world::physics_wind::ConsumerOther); }
void  setOtherScale(float v) { world::physics_wind::setConsumerScale(world::physics_wind::ConsumerOther, v); }
} // namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// Factor on the WindManager global wind that moves physics bodies (soldiers, grenades, debris, aircraft).
// 0 = retail (no wind in physics), default. 1 = the global wind as set by WindManager.globalWindSpeed and
// WindManager.globalWindDirection. Range 0-10. Server and clients must use the same value.
// openbf2.physics.windScale <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScale", float, true, getPhysicsWindScale(), setPhysicsWindScale,
                              kWindConsoleTag)

// Upper limit of the global wind speed in m/s before any scale applies. Default 15 (storm), range 0-100.
// openbf2.physics.windMax <m/s>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windMax", float, true, getWindMax(), setWindMax, kWindConsoleTag)

// Extra factor per kind of body, multiplied with windScale. Range 0-10.
// Soldiers: default 0.3, because the retail soldier drag law pushes about 3 times harder than real life.
// openbf2.physics.windScaleSoldier <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScaleSoldier", float, true, getSoldierScale(), setSoldierScale,
                              kWindConsoleTag)
// Vehicles, crates and other mesh bodies with drag. Default 1.
// openbf2.physics.windScaleVehicle <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScaleVehicle", float, true, getVehicleScale(), setVehicleScale,
                              kWindConsoleTag)
// Aircraft wings (airflow, lift). Default 1.
// openbf2.physics.windScaleWing <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScaleWing", float, true, getWingScale(), setWingScale, kWindConsoleTag)
// Particles, shell cases, debris and other simple-drag bodies. Default 1.
// openbf2.physics.windScaleOther <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("physics.windScaleOther", float, true, getOtherScale(), setOtherScale,
                              kWindConsoleTag)

// Wind gusts: the wind speed that physics (and the water scroll) see is multiplied by a smooth noise factor
// that depends only on the shared world tick, so server and clients agree without any new network message.
// 0 = steady wind (default). Set the same value on the server and on every client.
// openbf2.wind.gusts <0|1>
BF2_CONSOLE_PROPERTY_FN_NAMED("wind.gusts", bool, true, getGusts(), setGusts, kWindConsoleTag)
// Relative swing of the wind speed with gusts on, 0..1. 0.5 = speed varies between 0.5x and 1.5x. Default 0.5.
// openbf2.wind.gustAmplitude <0..1>
BF2_CONSOLE_PROPERTY_FN_NAMED("wind.gustAmplitude", float, true, getGustAmplitude(), setGustAmplitude,
                              kWindConsoleTag)
// Length in seconds of the slowest gust, 1..120. Default 8.
// openbf2.wind.gustPeriod <seconds>
BF2_CONSOLE_PROPERTY_FN_NAMED("wind.gustPeriod", float, true, getGustPeriod(), setGustPeriod, kWindConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2WindConsoleObjects()
{
    return consoleBindingList(kWindConsoleTag);
}

} // namespace hfe
} // namespace dice
