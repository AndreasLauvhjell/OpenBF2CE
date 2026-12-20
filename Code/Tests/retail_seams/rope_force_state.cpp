// [TEMP] [CHOSEN, not recovered] Actual rope body; no ownership transfers.
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
#include "traversal_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using namespace dice::hfe::world;
using dice::hfe::Vec3;
using Particles=std::vector<RopeParticle>;
using Links=std::vector<RopeLink*>;
RETAIL_MEMBER(RopeParticles,GrapplingHookRope,Particles,m_particles)
RETAIL_MEMBER(RopeLinks,GrapplingHookRope,Links,m_ropeLinks)
RETAIL_MEMBER(RopeScalar,GrapplingHookRope,float,m_creationScalar)
RETAIL_MEMBER(RopeDirection,GrapplingHookRope,Vec3,m_creationDirection)
struct Throw { using Type=void (GrapplingHookRope::*)(); friend Type member(Throw); };
template struct Expose<Throw,&GrapplingHookRope::throwRope>;
struct Drop { using Type=void (GrapplingHookRope::*)(); friend Type member(Drop); };
template struct Expose<Drop,&GrapplingHookRope::dropRope>;
struct Height { using Type=int (GrapplingHookRope::*)(Links::iterator,int,float,float,float); friend Type member(Height); };
template struct Expose<Height,&GrapplingHookRope::findLinkIndexWithinHeightRange>;
}
using dice::hfe::world::GrapplingHookRope;
std::vector<dice::hfe::world::RopeParticle>& ropeParticles(GrapplingHookRope& n) { return n.*member(access::RopeParticles{}); }
std::vector<dice::hfe::world::RopeLink*>& ropeLinks(GrapplingHookRope& n) { return n.*member(access::RopeLinks{}); }
void setRopeCreation(GrapplingHookRope& n,float scalar,const dice::hfe::Vec3& direction)
{ n.*member(access::RopeScalar{})=scalar; n.*member(access::RopeDirection{})=direction; }
void throwRope(GrapplingHookRope& n) { (n.*member(access::Throw{}))(); }
void dropRope(GrapplingHookRope& n) { (n.*member(access::Drop{}))(); }
int ropeHeightIndex(GrapplingHookRope& n,unsigned index,int direction,float height,float minimum,float maximum)
{ return (n.*member(access::Height{}))(ropeLinks(n).begin()+index,direction,height,minimum,maximum); }
}
