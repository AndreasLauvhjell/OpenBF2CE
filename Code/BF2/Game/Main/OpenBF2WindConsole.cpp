// [CHOSEN, not recovered] Console properties of the physics wind (Physics/PhysicsWind.h). Not a recovered
// Battlefield 2 1.50 command. Registered in every image, because wind drag runs on the server and the client.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/PhysicsWind.h"
#include "../../Physics/WaterTime.h"
#include "../../Physics/WaterWaves.h"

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
bool  getWaves() { return world::water_waves::enabled(); }
void  setWaves(bool v) { world::water_waves::setEnabled(v); }
int   getWaveCount() { return world::water_waves::waveCount(); }
void  setWaveCount(int v) { world::water_waves::setWaveCount(v); }
float getWaveAmplitude() { return world::water_waves::amplitudeMax(); }
void  setWaveAmplitude(float v) { world::water_waves::setAmplitudeMax(v); }
float getWaveLength() { return world::water_waves::wavelengthMedian(); }
void  setWaveLength(float v) { world::water_waves::setWavelengthMedian(v); }
float getWaveSteepness() { return world::water_waves::steepness(); }
void  setWaveSteepness(float v) { world::water_waves::setSteepness(v); }
float getWaveSpread() { return world::water_waves::directionSpread(); }
void  setWaveSpread(float v) { world::water_waves::setDirectionSpread(v); }
float getWaveMinWind() { return world::water_waves::minWind(); }
void  setWaveMinWind(float v) { world::water_waves::setMinWind(v); }
float getWaveShoreDepth() { return world::water_waves::shoreDepth(); }
void  setWaveShoreDepth(float v) { world::water_waves::setShoreDepth(v); }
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

// Gerstner water waves in physics (boats, floating bodies, contact depth). 0 = flat water as retail (default).
// The visible water is not displaced by the shipped shader, so physics and picture disagree while this is on.
// Set the same values on the server and on every client. Waves follow the global wind (direction, size) and
// the shared tick (phase), and fade out near shores and on small lakes.
// openbf2.water.waves <0|1>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.waves", bool, true, getWaves(), setWaves, kWindConsoleTag)
// Number of waves in the set, 1..4. Default 3.
// openbf2.water.wavesCount <1..4>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesCount", int, true, getWaveCount(), setWaveCount, kWindConsoleTag)
// Sum of the wave heights at full wind (12 m/s), metres, 0..5. Default 0.8.
// openbf2.water.wavesAmplitude <m>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesAmplitude", float, true, getWaveAmplitude(), setWaveAmplitude,
                              kWindConsoleTag)
// Median wavelength in metres, 8..400. Default 40. The set spans a factor 1.5 between neighbouring waves.
// openbf2.water.wavesLength <m>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesLength", float, true, getWaveLength(), setWaveLength, kWindConsoleTag)
// Steepness Q, 0..0.8. Default 0.5. Higher = sharper crests. Kept below 1 so crests never form loops.
// openbf2.water.wavesSteepness <0..0.8>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesSteepness", float, true, getWaveSteepness(), setWaveSteepness,
                              kWindConsoleTag)
// Spread of the wave directions around the wind direction, degrees, 0..90. Default 40.
// openbf2.water.wavesSpread <degrees>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesSpread", float, true, getWaveSpread(), setWaveSpread, kWindConsoleTag)
// Wind speed in m/s used for the wave size when the real wind is lower, 0..30. Default 3 (maps without wind still get waves).
// openbf2.water.wavesMinWind <m/s>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesMinWind", float, true, getWaveMinWind(), setWaveMinWind, kWindConsoleTag)
// Water depth in metres at which waves reach full size, 1..50. Default 6. Waves fade to 0 at the shore.
// openbf2.water.wavesShoreDepth <m>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesShoreDepth", float, true, getWaveShoreDepth(), setWaveShoreDepth,
                              kWindConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2WindConsoleObjects()
{
    return consoleBindingList(kWindConsoleTag);
}

} // namespace hfe
} // namespace dice
