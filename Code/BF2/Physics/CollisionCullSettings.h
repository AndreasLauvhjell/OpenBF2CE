// [CHOSEN, not recovered] openbf2.physics.vehicleDistanceScale: how far from the camera the client
// still runs collision, contacts and friction for mesh bodies (vehicles and other movable objects),
// as a multiple of the retail limit.
//
// Retail skips them beyond max(25 m, 0.06 x far plane / field of view) - BF2.exe CollisionTestCuller::cull
// 0x006FF430, minimum radius 25.0 (ELF ia32 0x08372AA0, g_lodCollisionMinLodDistance). The limit grows
// with the map's view distance and with zoom, so the setting multiplies the whole limit. A skipped
// vehicle keeps its last wheel spin, so wheels of a distant vehicle turn at a frozen speed and in a
// frozen direction. 1 = retail, 0 = no limit. Client only: the culler is off on a server.

#ifndef PHYSICS_COLLISIONCULLSETTINGS_H
#define PHYSICS_COLLISIONCULLSETTINGS_H

namespace dice {
namespace hfe {
namespace collision_cull_settings {

constexpr float kRetailVehicleDistanceScale = 1.0f;
constexpr float kMaxVehicleDistanceScale = 1000.0f;    // [CHOSEN] larger than any map

// The steps a graphics-menu list offers. The console also takes other values, and 0 (no limit), which
// costs too much frame time for a menu step.
constexpr float kVehicleDistanceScaleSteps[] = { 0.5f, 1.0f, 2.0f, 4.0f, 10.0f };

inline float& vehicleDistanceScaleValue()
{
    static float scale = kRetailVehicleDistanceScale;
    return scale;
}

inline float vehicleDistanceScale()
{
    return vehicleDistanceScaleValue();
}

// Negative and NaN values give 0 (no limit).
inline void setVehicleDistanceScale(float scale)
{
    vehicleDistanceScaleValue() = !(scale > 0.0f) ? 0.0f
        : scale > kMaxVehicleDistanceScale ? kMaxVehicleDistanceScale : scale;
}

#if !DEDICATED
// The limits in metres, for the console report. Defined in ResponsePhysicsManager.cpp, next to the
// culler that uses them.
constexpr float kRetailMinimumLimit = 25.0f;           // retail s_cullMinRadius
// The retail limit for the current camera (view distance and zoom); negative without a renderer.
float retailLimitMetres();
// False when this process is the server: the culler is then off.
bool limitActive();
#endif

} // namespace collision_cull_settings
} // namespace hfe
} // namespace dice

#endif // PHYSICS_COLLISIONCULLSETTINGS_H
