// [TEMP] [CHOSEN, not recovered] Real suspension implementation and sleep override handles.
#include "../../BF2/Physics/PhysicsSpring.cpp"
#include "spring_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Relation,PhysicsSpring,Vec3,m_relationToParentPosition)
RETAIL_MEMBER(Deflection,PhysicsSpring,Vec3,m_deflection)
RETAIL_MEMBER(Auxiliary,PhysicsSpring,float,m_float24C)
RETAIL_MEMBER(Spin,PhysicsSpring,float,m_wheelSpin)
RETAIL_MEMBER(Angle,PhysicsSpring,float,m_wheelAngle)
} }
namespace retail_seam {
using namespace access;
SpringState springState(const PhysicsSpring& n)
{ return {n.*member(Relation{}),n.*member(Deflection{}),n.*member(Auxiliary{}),n.*member(Spin{}),n.*member(Angle{})}; }
void setSpringState(PhysicsSpring& n,const SpringState& s)
{
    n.*member(Relation{})=s.relation; n.*member(Deflection{})=s.deflection;
    n.*member(Auxiliary{})=s.auxiliary; n.*member(Spin{})=s.spin; n.*member(Angle{})=s.angle;
}
SpringTuning exchangeSpringTuning(const SpringTuning& s)
{
    const SpringTuning previous{*g_phyForceSleeping,*g_phyForceAwake};
    *g_phyForceSleeping=s.forceSleeping; *g_phyForceAwake=s.forceAwake;
    return previous;
}
}
