// [TEMP] [CHOSEN, not recovered] This seam precedes the engine archive on the replay link.
#include "../../BF2/Game/Objects/Projectiles/DetonationComponents/DefaultDetonationComp.cpp"
#include "detonation_math.h"
#if DEDICATED && !defined(_MSC_VER)
namespace retail_seam {
dice::hfe::Vec3 detonationOffset(const dice::hfe::Vec3& position, const dice::hfe::Vec3& normal,
                                float alongNormal, float cap, float range, float base)
{ return dice::hfe::world::detonationOffset(position,normal,alongNormal,cap,range,base); }
dice::hfe::Vec3 detonationTransform(const dice::hfe::Mat4& frame, const dice::hfe::Vec3& point)
{ return dice::hfe::world::transformPoint(frame,point); }
}
#endif
