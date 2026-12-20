// [TEMP] [CHOSEN, not recovered] Field access compiled against real force-object definitions.
#include "force_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ForceInput,ForceObject,float,m_input)
RETAIL_MEMBER(ForceDeadline,ForceObject,int,m_dword144)
RETAIL_MEMBER(ForceAxis,ForceObjectTemplate,int,input)
RETAIL_MEMBER(ForceMagnitude,ForceObjectTemplate,float,force)
using Rotation=float[3];
RETAIL_MEMBER(ForceRotation,ForceObjectTemplate,Rotation,rotationalForce)
RETAIL_MEMBER(ForceConstant,ForceObjectTemplate,float,constantForce)
RETAIL_MEMBER(ForceDelay,ForceObjectTemplate,float,startDelay)
RETAIL_MEMBER(ForceCounter,ForceObjectTemplate,bool,isCounterForce)
RETAIL_MEMBER(ForceRelative,ForceObjectTemplate,bool,useAbsoluteDirection)
RETAIL_MEMBER(ForceOccupied,ForceObjectTemplate,bool,onlyWhenOccupied)
} }
namespace retail_seam {
using namespace access;
float& forceInput(ForceObject& o) { return o.*member(ForceInput{}); }
int& forceDeadline(ForceObject& o) { return o.*member(ForceDeadline{}); }
void setForceSettings(ForceObjectTemplate& t,const ForceSettings& s)
{
    t.*member(ForceAxis{})=s.input; t.*member(ForceMagnitude{})=s.force;
    auto& rotation=t.*member(ForceRotation{});
    rotation[0]=s.rotation.x; rotation[1]=s.rotation.y; rotation[2]=s.rotation.z;
    t.*member(ForceConstant{})=s.constant; t.*member(ForceDelay{})=s.delay;
    t.*member(ForceCounter{})=s.counter; t.*member(ForceRelative{})=s.relative;
    t.*member(ForceOccupied{})=s.occupied;
}
}
