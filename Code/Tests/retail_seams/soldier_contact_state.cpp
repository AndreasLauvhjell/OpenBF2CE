// [TEMP] [CHOSEN, not recovered] Compile the real response with replay access.
#include "../../BF2/Physics/SoldierResponse.cpp"
#include "soldier_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SoldierContactPosition,SoldierResponsePhysics,Vec3,m_positionalAdjusts1)
RETAIL_MEMBER(SoldierContactSpeed,SoldierResponsePhysics,Vec3,m_positionalAdjusts2)
RETAIL_MEMBER(SoldierContactSurface,SoldierResponsePhysics,Vec3,m_surfacePositionalSpeed)
RETAIL_MEMBER(SoldierContactAverage,SoldierResponsePhysics,Vec3,m_positionalAdjusts3)
RETAIL_MEMBER(SoldierContactNormal,SoldierResponsePhysics,Vec3,m_feetContactNormal)
RETAIL_MEMBER(SoldierContactCount,SoldierResponsePhysics,int,m_contactCount)
RETAIL_MEMBER(SoldierContactFriction,SoldierResponsePhysics,float,m_averageFriction)
RETAIL_MEMBER(SoldierContactElasticity,SoldierResponsePhysics,float,m_averageElasticity)
RETAIL_MEMBER(SoldierContactResistance,SoldierResponsePhysics,float,m_averageResistance)
RETAIL_MEMBER(SoldierContactFlags,SoldierResponsePhysics,unsigned char,m_frictionFlags)
RETAIL_MEMBER(SoldierContactGrip,SoldierResponsePhysics,unsigned char,m_permanentGrip)
RETAIL_MEMBER(SoldierContactPrevious,SoldierResponsePhysics,bool,m_byteF9)
RETAIL_MEMBER(SoldierContactGround,SoldierResponsePhysics,bool,m_byteFA)
RETAIL_MEMBER(SoldierContactFloating,SoldierResponsePhysics,bool,m_isFloating)
} }
namespace retail_seam {
using namespace access;
SoldierContactState soldierContactState(const SoldierResponsePhysics& n)
{
    return {n.*member(SoldierContactPosition{}),n.*member(SoldierContactSpeed{}),n.*member(SoldierContactSurface{}),n.*member(SoldierContactAverage{}),n.*member(SoldierContactNormal{}),
        n.*member(SoldierContactCount{}),n.*member(SoldierContactFriction{}),n.*member(SoldierContactElasticity{}),n.*member(SoldierContactResistance{}),
        n.*member(SoldierContactFlags{}),n.*member(SoldierContactGrip{}),n.*member(SoldierContactPrevious{}),n.*member(SoldierContactGround{}),n.*member(SoldierContactFloating{})};
}
void setSoldierContactState(SoldierResponsePhysics& n,const SoldierContactState& s)
{
    n.*member(SoldierContactPosition{})=s.positionAdjust; n.*member(SoldierContactSpeed{})=s.speedAdjust; n.*member(SoldierContactSurface{})=s.surfaceSpeed;
    n.*member(SoldierContactAverage{})=s.averageSpeed; n.*member(SoldierContactNormal{})=s.normal; n.*member(SoldierContactCount{})=s.count;
    n.*member(SoldierContactFriction{})=s.friction; n.*member(SoldierContactElasticity{})=s.elasticity; n.*member(SoldierContactResistance{})=s.resistance;
    n.*member(SoldierContactFlags{})=s.flags; n.*member(SoldierContactGrip{})=s.grip; n.*member(SoldierContactPrevious{})=s.previousGround;
    n.*member(SoldierContactGround{})=s.ground; n.*member(SoldierContactFloating{})=s.floating;
}
SoldierContactTuning exchangeSoldierContactTuning(const SoldierContactTuning& s)
{
    const SoldierContactTuning old{*g_pivotHeight,*g_crouchHeight,*g_proneHeight};
    *g_pivotHeight=s.pivot; *g_crouchHeight=s.crouch; *g_proneHeight=s.prone; return old;
}
}
