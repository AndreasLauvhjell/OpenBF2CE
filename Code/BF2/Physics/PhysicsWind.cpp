// [CHOSEN, not recovered] OpenBF2 physics wind sampling. See PhysicsWind.h.

#include "PhysicsWind.h"

#include <math.h>

#include "BasicPhysicsSystem.h"                      // IPhysicsSystem::getWind, basicPhysicsSystem
#include "HeightmapCluster.h"                        // IHeightmapCluster::getWaterLevelInWorldCoords
#include "../Scene/Object/WindManager.h"             // WindManager::getGlobalWind, windManager
#include "WaterTime.h"                               // water_time::gustFactor

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                      // Core/Globals.cpp

namespace physics_wind {

namespace {
const float kMaxScale = 10.0f;
const float kMaxSpeedLimit = 100.0f;

float g_scale = 0.0f;                                // [CHOSEN] default off = retail
float g_consumerScale[ConsumerCount] = { 0.3f, 1.0f, 1.0f, 1.0f };   // [CHOSEN] soldier low
float g_maxSpeed = 15.0f;                            // [CHOSEN] storm level

float clampScale(float value)
{
    if (!(value >= 0.0f)) value = 0.0f;              // also catches NaN
    if (value > kMaxScale) value = kMaxScale;
    return value;
}
} // namespace

float scale() { return g_scale; }
void  setScale(float value) { g_scale = clampScale(value); }

float consumerScale(Consumer consumer)
{
    return (consumer >= 0 && consumer < ConsumerCount) ? g_consumerScale[consumer] : 0.0f;
}

void setConsumerScale(Consumer consumer, float value)
{
    if (consumer >= 0 && consumer < ConsumerCount)
        g_consumerScale[consumer] = clampScale(value);
}

float maxSpeed() { return g_maxSpeed; }

void setMaxSpeed(float value)
{
    if (!(value >= 0.0f)) value = 0.0f;
    if (value > kMaxSpeedLimit) value = kMaxSpeedLimit;
    g_maxSpeed = value;
}

bool active() { return g_scale > 0.0f; }

float clipDragStepForWind(float speed, float drag)
{
    if (speed * drag > 0.0f)                         // same sign: the retail cap (never past zero speed)
    {
        const float magnitude = speed < 0.0f ? -speed : speed;
        const float step = drag < 0.0f ? -drag : drag;
        if (step > magnitude)
            return speed;
    }
    return drag;
}

Vec3 globalWind()
{
    Vec3 global = { 0.0f, 0.0f, 0.0f };
    if (windManager == 0)
        return global;
    global = static_cast<WindManager*>(windManager)->getGlobalWind();
    const float gust = water_time::gustFactor();     // 1 unless openbf2.wind.gusts is on; shared tick, same on server and clients
    global.x *= gust; global.y *= gust; global.z *= gust;
    const float speed2 = global.x * global.x + global.y * global.y + global.z * global.z;
    if (speed2 > g_maxSpeed * g_maxSpeed)            // limit the speed, keep the direction
    {
        const float k = g_maxSpeed / sqrtf(speed2);
        global.x *= k; global.y *= k; global.z *= k;
    }
    return global;
}

Vec3 retailWind()
{
    return static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getWind();
}

Vec3 sample(const Vec3& position, Consumer consumer)
{
    // The retail call stays first and unconditional, so the call order matches retail at scale 0.
    Vec3 wind = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getWind();
    if (g_scale <= 0.0f || windManager == 0)
        return wind;
    const float factor = g_scale * consumerScale(consumer);
    if (factor <= 0.0f)
        return wind;

    if (heightmapCluster != 0)
    {
        const float water = static_cast<IHeightmapCluster*>(heightmapCluster)
                                ->getWaterLevelInWorldCoords(position.x, position.z);
        if (position.y < water)
            return wind;
    }

    const Vec3 global = globalWind();                // gust factor and windMax already applied
    wind.x += global.x * factor;
    wind.y += global.y * factor;
    wind.z += global.z * factor;
    return wind;
}

} // namespace physics_wind
} // namespace world
} // namespace hfe
} // namespace dice
