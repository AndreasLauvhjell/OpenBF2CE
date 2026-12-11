// [CHOSEN, not recovered] openbf2.physics.vehicleDistance: how far from the camera the client still
// runs collision, contacts and friction for mesh bodies (vehicles and other movable objects).
//
// Retail skips them beyond max(25 m, a term from the camera value) - BF2.exe CollisionTestCuller::cull
// 0x006FF430, minimum radius 25.0 (ELF ia32 0x08372AA0, g_lodCollisionMinLodDistance). A skipped
// vehicle keeps its last wheel spin, so wheels of a distant vehicle turn at a frozen speed and in a
// frozen direction. The setting replaces the 25 m minimum; 0 removes the limit. Client only: the
// culler is off on a server.

#ifndef PHYSICS_COLLISIONCULLSETTINGS_H
#define PHYSICS_COLLISIONCULLSETTINGS_H

namespace dice {
namespace hfe {
namespace collision_cull_settings {

constexpr int kRetailVehicleDistance = 25;     // metres
constexpr int kMaxVehicleDistance = 100000;    // [CHOSEN] larger than any map

inline int& vehicleDistanceValue()
{
    static int metres = kRetailVehicleDistance;
    return metres;
}

inline int vehicleDistance()
{
    return vehicleDistanceValue();
}

inline void setVehicleDistance(int metres)
{
    vehicleDistanceValue() = metres < 0 ? 0 : metres > kMaxVehicleDistance ? kMaxVehicleDistance : metres;
}

} // namespace collision_cull_settings
} // namespace hfe
} // namespace dice

#endif // PHYSICS_COLLISIONCULLSETTINGS_H
