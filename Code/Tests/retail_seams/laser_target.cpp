// [TEMP] [CHOSEN, not recovered] Replay the production body with real weak handles.
#include "../../BF2/Game/Objects/Weapons/TargetComponents/LPTargetComp.cpp"
#include "laser_target.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
struct LaserUpdate {
    using Type = void (LPTargetComp::*)(Vec3,Vec3);
    friend Type member(LaserUpdate);
};
template struct Expose<LaserUpdate, &LPTargetComp::updateTargetObject>;
RETAIL_MEMBER(LaserTick, LPTargetComp, unsigned int, m_lastUpdateTick)
} }
namespace retail_seam {
using namespace access;
void updateLaserTarget(LPTargetComp& component, Vec3 start, Vec3 end)
{ (component.*member(LaserUpdate{}))(start,end); }
unsigned int laserTargetTick(const LPTargetComp& component)
{ return component.*member(LaserTick{}); }
}
