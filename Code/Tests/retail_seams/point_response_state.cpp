// [TEMP] [CHOSEN, not recovered] Real point response plus its TU-local tuning handles.
#include "../../BF2/Physics/PointResponsePhysics.cpp"
#include "response_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Depth,PointResponsePhysics,float,m_contactDepthSq)
RETAIL_MEMBER(Other,PointResponsePhysics,IObject*,m_contactObject)
RETAIL_MEMBER(Point,PointResponsePhysics,Vec3,m_contactPoint)
RETAIL_MEMBER(Position,PointResponsePhysics,Vec3,m_contactPosition)
RETAIL_MEMBER(Surface,PointResponsePhysics,Vec3,m_contactSurfaceSpeed)
RETAIL_MEMBER(Speed,PointResponsePhysics,Vec3,m_contactSpeed)
RETAIL_MEMBER(Scale,PointResponsePhysics,float,m_contactScale)
RETAIL_MEMBER(Fraction,PointResponsePhysics,float,m_contactFraction)
RETAIL_MEMBER(Normal,PointResponsePhysics,Vec3,m_contactNormal)
RETAIL_MEMBER(OwnMaterial,PointResponsePhysics,int,m_contactOwnMaterial)
RETAIL_MEMBER(Material,PointResponsePhysics,int,m_contactMaterial)
RETAIL_MEMBER(HasFace,PointResponsePhysics,bool,m_hasFaceInfo)
RETAIL_MEMBER(Face,PointResponsePhysics,int,m_faceInfo)
RETAIL_MEMBER(Underwater,PointResponsePhysics,float,m_underWaterDepth)
} }
namespace retail_seam {
using namespace access;
PointContactState pointContactState(const PointResponsePhysics& n)
{
    return {n.*member(Depth{}),n.*member(Other{}),n.*member(Point{}),n.*member(Position{}),
        n.*member(Surface{}),n.*member(Speed{}),n.*member(Scale{}),n.*member(Fraction{}),n.*member(Normal{}),
        n.*member(OwnMaterial{}),n.*member(Material{}),n.*member(HasFace{}),n.*member(Face{}),n.*member(Underwater{})};
}
void setPointContactState(PointResponsePhysics& n,const PointContactState& s)
{
    n.*member(Depth{})=s.depth; n.*member(Other{})=s.other;
    n.*member(Point{})=s.point; n.*member(Position{})=s.position;
    n.*member(Surface{})=s.surfaceSpeed; n.*member(Speed{})=s.speed;
    n.*member(Scale{})=s.scale; n.*member(Fraction{})=s.fraction; n.*member(Normal{})=s.normal;
    n.*member(OwnMaterial{})=s.ownMaterial; n.*member(Material{})=s.material;
    n.*member(HasFace{})=s.hasFace; n.*member(Face{})=s.face; n.*member(Underwater{})=s.underwater;
}
PointResponseTuning exchangePointResponseTuning(const PointResponseTuning& s)
{
    const PointResponseTuning previous{s_wakeSpeedThreshold,s_nudgeMagnitude,s_debugLineDistance};
    s_wakeSpeedThreshold=s.wakeSpeed; s_nudgeMagnitude=s.nudge; s_debugLineDistance=s.debugDistance;
    return previous;
}
}
