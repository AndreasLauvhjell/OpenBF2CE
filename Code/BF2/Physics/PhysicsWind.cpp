// [CHOSEN, not recovered] OpenBF2 physics wind sampling. See PhysicsWind.h.

#include "PhysicsWind.h"

#include "BasicPhysicsSystem.h"                      // IPhysicsSystem::getWind, basicPhysicsSystem
#include "HeightmapCluster.h"                        // IHeightmapCluster::getWaterLevelInWorldCoords
#include "../Scene/Object/WindManager.h"             // WindManager::getGlobalWind, windManager

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                      // Core/Globals.cpp

namespace physics_wind {

namespace {
float g_scale = 0.0f;                                // [CHOSEN] default off = retail
const float kMaxScale = 10.0f;
} // namespace

float scale() { return g_scale; }

void setScale(float value)
{
    if (!(value >= 0.0f)) value = 0.0f;              // also catches NaN
    if (value > kMaxScale) value = kMaxScale;
    g_scale = value;
}

Vec3 sample(const Vec3& position)
{
    // The retail call stays first and unconditional, so the call order matches retail at scale 0.
    Vec3 wind = static_cast<IPhysicsSystem*>(basicPhysicsSystem)->getWind();
    if (g_scale <= 0.0f || windManager == 0)
        return wind;

    if (heightmapCluster != 0)
    {
        const float water = static_cast<IHeightmapCluster*>(heightmapCluster)
                                ->getWaterLevelInWorldCoords(position.x, position.z);
        if (position.y < water)
            return wind;
    }

    const Vec3& global = static_cast<WindManager*>(windManager)->getGlobalWind();
    wind.x += global.x * g_scale;
    wind.y += global.y * g_scale;
    wind.z += global.z * g_scale;
    return wind;
}

} // namespace physics_wind
} // namespace world
} // namespace hfe
} // namespace dice
