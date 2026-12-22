// [CHOSEN, not recovered] Console properties of the physics wind (Physics/PhysicsWind.h). Not a recovered
// Battlefield 2 1.50 command. Registered in every image, because wind drag runs on the server and the client.

#include "../../Core/ConsoleObjectMacro.h"
#include "../../Physics/PhysicsWind.h"
#include "../../Physics/WaterTime.h"
#include "../../Physics/WaterWaves.h"
#include "../../Physics/WaterFlow.h"
#include "../../Physics/WaterFlowTemplates.h"
#include "../../Physics/WaterFlowAutoLoad.h"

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
float getWaveWindExponent() { return world::water_waves::windExponent(); }
void  setWaveWindExponent(float v) { world::water_waves::setWindExponent(v); }
void  setWaveMinWind(float v) { world::water_waves::setMinWind(v); }
float getWaveShoreDepth() { return world::water_waves::shoreDepth(); }
void  setWaveShoreDepth(float v) { world::water_waves::setShoreDepth(v); }
bool  getFlow() { return world::water_flow::enabled(); }
void  setFlow(bool v) { world::water_flow::setEnabled(v); }
float getFlowMax() { return world::water_flow::flowMax(); }
void  setFlowMax(float v) { world::water_flow::setFlowMax(v); }
float getFlowScaleVehicle() { return world::water_flow::scale(world::water_flow::ConsumerVehicle); }
void  setFlowScaleVehicle(float v) { world::water_flow::setScale(world::water_flow::ConsumerVehicle, v); }
float getFlowScaleSoldier() { return world::water_flow::scale(world::water_flow::ConsumerSoldier); }
void  setFlowScaleSoldier(float v) { world::water_flow::setScale(world::water_flow::ConsumerSoldier, v); }
float getFlowScaleOther() { return world::water_flow::scale(world::water_flow::ConsumerOther); }
void  setFlowScaleOther(float v) { world::water_flow::setScale(world::water_flow::ConsumerOther, v); }
float getFlowRelax() { return world::water_flow::relax(); }
void  setFlowRelax(float v) { world::water_flow::setRelax(v); }
float getFlowMaxAccel() { return world::water_flow::maxAcceleration(); }
void  setFlowMaxAccel(float v) { world::water_flow::setMaxAcceleration(v); }
bool  getFlowSinkCap() { return world::water_flow::sinkCap(); }
void  setFlowSinkCap(bool v) { world::water_flow::setSinkCap(v); }
float getFlowWake() { return world::water_flow::wakeSpeed(); }
void  setFlowWake(float v) { world::water_flow::setWakeSpeed(v); }
float getFlowPulse() { return world::water_flow::pulse(); }
void  setFlowPulse(float v) { world::water_flow::setPulse(v); }
void  flowAddRiver(float cx, float cz, float halfLength, float halfWidth, float yaw, float speed)
{
    world::water_flow::addRiver(cx, cz, halfLength, halfWidth, yaw, speed);
}
void  flowAddFall(float cx, float cz, float radius, float speed, float sink)
{
    world::water_flow::addFall(cx, cz, radius, speed, sink);
}
void  flowAddTemplate(std::string name, float radius, float speed, float sink)
{
    world::water_flow::addTemplate(name, radius, speed, sink);
}
void  flowClear() { world::water_flow::clear(); }
bool  getFlowAutoLoad() { return world::water_flow::autoLoadEnabled(); }
void  setFlowAutoLoad(bool v) { world::water_flow::setAutoLoadEnabled(v); }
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
// Exponent of the wave size against the wind: size = full size * (wind / 12 m/s)^exponent below 12 m/s, 0.5..3.
// Default 1 = linear (the earlier behaviour). 1.5 = proposed: calmer small waves at 3-8 m/s, same size at 12 m/s and above.
// Set the same value on the server and on every client.
// openbf2.water.wavesWindExponent <0.5..3>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesWindExponent", float, true, getWaveWindExponent(), setWaveWindExponent, kWindConsoleTag)
// Water depth in metres at which waves reach full size, 1..50. Default 6. Waves fade to 0 at the shore.
// openbf2.water.wavesShoreDepth <m>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.wavesShoreDepth", float, true, getWaveShoreDepth(), setWaveShoreDepth,
                              kWindConsoleTag)

// Water currents and waterfall push in physics (boats, floaters, wading soldiers). 0 = no current (retail, default).
// The flow comes only from the volumes added below; with no volume nothing happens. Same values and the same
// volumes (same order) must be set on the server and on every client.
// openbf2.water.flow <0|1>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flow", bool, true, getFlow(), setFlow, kWindConsoleTag)
// Cap of the flow speed in m/s, 0..10. Default 3.
// openbf2.water.flowMax <m/s>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowMax", float, true, getFlowMax(), setFlowMax, kWindConsoleTag)
// Factor on the push per kind of body, 0..4. Boats and floaters 1, soldiers 0.3, other 1.
// openbf2.water.flowScaleVehicle <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowScaleVehicle", float, true, getFlowScaleVehicle(), setFlowScaleVehicle,
                              kWindConsoleTag)
// openbf2.water.flowScaleSoldier <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowScaleSoldier", float, true, getFlowScaleSoldier(), setFlowScaleSoldier,
                              kWindConsoleTag)
// openbf2.water.flowScaleOther <factor>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowScaleOther", float, true, getFlowScaleOther(), setFlowScaleOther,
                              kWindConsoleTag)
// Strength of the pull toward the water velocity, per second, 0..4. Default 0.8 (a body reaches 63 % of the
// current speed in about 1.25 s).
// openbf2.water.flowRelax <1/s>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowRelax", float, true, getFlowRelax(), setFlowRelax, kWindConsoleTag)
// Upper bound of the push in m/s^2, 0..10. Default 3.
// openbf2.water.flowMaxAccel <m/s^2>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowMaxAccel", float, true, getFlowMaxAccel(), setFlowMaxAccel, kWindConsoleTag)
// 1 = bound the summed vertical push of waterfall plunge pools (and its sign) by flowMaxAccel, so overlapping pools do
// not stack without limit. Default 0 = the sum is applied as it is (earlier behaviour). Same value on server and clients.
// openbf2.water.flowSinkCap <0|1>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowSinkCap", bool, true, getFlowSinkCap(), setFlowSinkCap, kWindConsoleTag)
// Flow speed in m/s that wakes a sleeping floater sitting in the current, 0..5. Default 0.3.
// openbf2.water.flowWakeSpeed <m/s>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowWakeSpeed", float, true, getFlowWake(), setFlowWake, kWindConsoleTag)
// Relative breathing of the current around its mean (15 s period, phase from the shared tick), 0..0.5. Default 0.1.
// openbf2.water.flowPulse <0..0.5>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowPulse", float, true, getFlowPulse(), setFlowPulse, kWindConsoleTag)

// 1 = when a level loads (server and clients) clear the flow volumes and run <level>/openbf2-water-flow.con if it
// exists (silent if not). Must be set before the level loads, same value on server and clients. Default 0.
// openbf2.water.flowAutoLoad <0|1>
BF2_CONSOLE_PROPERTY_FN_NAMED("water.flowAutoLoad", bool, true, getFlowAutoLoad(), setFlowAutoLoad, kWindConsoleTag)

// Adds a river segment: centre x z, half length along the flow, half width, yaw in degrees (0 = +x, 90 = +z), speed
// in m/s at mid-stream (default 2). At most 32 volumes. Not stored in the level: put the lines in a .con that
// the server and every client run.
// openbf2.waterFlowAdd <cx> <cz> <halfLength> <halfWidth> <yawDegrees> [speed]
BF2_CONSOLE_METHOD_5_6_ACTIVE(waterFlowAdd, flowAddRiver, true, float, float, float, float, float, float, 2.0f,
                              kWindConsoleTag)
// Adds a waterfall plunge pool: centre x z, radius, outflow speed in m/s at the centre, optional sink in m/s^2
// (downward pull inside 0.4 radius, default 4).
// openbf2.waterFlowAddFall <cx> <cz> <radius> <speed> [sink]
BF2_CONSOLE_METHOD_4_5_ACTIVE(waterFlowAddFall, flowAddFall, true, float, float, float, float, float, 4.0f,
                              kWindConsoleTag)
// Gives every object of a template a waterfall plunge pool at its x/z position (no template change; same
// rows on server and clients). Up to 16 templates; clear removes them too.
// openbf2.waterFlowTemplate <templateName> <radius> <speed> <sink>
BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(waterFlowTemplate, flowAddTemplate, true, std::string, float, float, float,
                                   kWindConsoleTag)
// Removes all flow volumes.
// openbf2.waterFlowClear
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(waterFlowClear, flowClear, true, kWindConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2WindConsoleObjects()
{
    return consoleBindingList(kWindConsoleTag);
}

} // namespace hfe
} // namespace dice
