// [TEMP] [CHOSEN, not recovered] Access only; production bodies remain in their own TU.
#include "soldier_collision_state.h"
#include "member_access.h"
#include "../../BF2/Game/Utility/Vars.h"
using namespace dice::hfe;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SoldierTerrainIntersection,SoldierResponsePhysics,bool,m_isIntersectingTerrain)
RETAIL_MEMBER(SoldierTerrainPoint,SoldierResponsePhysics,Vec3,m_intersectingTerrainPoint)
} }
namespace retail_seam {
using namespace access;
bool& soldierTerrainIntersection(SoldierResponsePhysics& n)
{ return n.*member(SoldierTerrainIntersection{}); }
Vec3& soldierTerrainPoint(SoldierResponsePhysics& n)
{ return n.*member(SoldierTerrainPoint{}); }
SoldierCollisionTuning exchangeSoldierCollisionTuning(const SoldierCollisionTuning& s)
{
    float* floats[]={Vars::getFloat("phy-soldier-feet-level",-0.04f),
        Vars::getFloat("coll-soldier-extend-ray",0.9f),
        Vars::getFloat("coll-soldier-collision-adjust-mod",2),
        Vars::getFloat("coll-soldier-pivot-height",1),
        Vars::getFloat("coll-soldier-crush-depth",0.05f),
        Vars::getFloat("phy-soldier-crush-minposspeedsqr",12),
        Vars::getFloat("phy-soldier-crush-minvehicleposspeedsqr",2)};
    int* integers[]={Vars::getInt("coll-soldier-collision-test-count",8),
        Vars::getInt("coll-soldier-collision-test-count-start-backAt",3),
        Vars::getInt("phy-soldier-take-fall-damage",1),Vars::getInt("coll-draw-soldier",0)};
    const SoldierCollisionTuning previous{*floats[0],*floats[1],*floats[2],*floats[3],
        *floats[4],*floats[5],*floats[6],*integers[0],*integers[1],*integers[2],*integers[3]};
    const float values[]={s.feetLevel,s.extendRay,s.collisionAdjust,s.pivot,s.crushDepth,
        s.crushSpeedSquared,s.vehicleSpeedSquared};
    const int counts[]={s.testCount,s.startBackAt,s.takeFallDamage,s.draw};
    for (unsigned i=0;i<7;++i) *floats[i]=values[i];
    for (unsigned i=0;i<4;++i) *integers[i]=counts[i];
    return previous;
}
}
