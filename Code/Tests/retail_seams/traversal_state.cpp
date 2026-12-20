// [TEMP] [CHOSEN, not recovered] Access only; calls retain production dispatch and bodies.
#include "traversal_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
using Particles=std::vector<RopeParticle>;
using Links=std::vector<RopeLink*>;
using NoArg=void(GrapplingHookRope::*)();
using Depth=void(GrapplingHookRope::*)(int);
using ParticleCollision=void(GrapplingHookRope::*)(Particles::iterator,int);
using Timers=void(GrapplingHookRope::*)(float);
using Dismount=Vec3(GrapplingHookRope::*)(const Vec3&,const Vec3&,const RopeLink&);
#define ROPE_METHOD(Tag,MethodType,Name) \
    struct Tag { using Type=MethodType; friend Type member(Tag); }; \
    template struct retail_seam::access::Expose<Tag,&GrapplingHookRope::Name>;
RETAIL_MEMBER(ParticlesField,GrapplingHookRope,Particles,m_particles)
RETAIL_MEMBER(LinksField,GrapplingHookRope,Links,m_ropeLinks)
RETAIL_MEMBER(Force,GrapplingHookRope,Vec3,m_globalForce)
RETAIL_MEMBER(Delta,GrapplingHookRope,float,m_deltaTime)
RETAIL_MEMBER(Damping,GrapplingHookRope,float,_float19C)
RETAIL_MEMBER(Rest,GrapplingHookRope,float,_float178)
RETAIL_MEMBER(Awake,GrapplingHookRope,bool,m_awake)
ROPE_METHOD(Physics,NoArg,doPhysics)
ROPE_METHOD(Constrain,NoArg,constrainParticles)
ROPE_METHOD(Hook,Depth,handleHookCollision)
ROPE_METHOD(ParticleHit,ParticleCollision,handleParticleCollision)
ROPE_METHOD(LinkHit,NoArg,handleLinkCollision)
ROPE_METHOD(TimerStep,Timers,handleTimers)
ROPE_METHOD(Pull,NoArg,pullBackRope)
ROPE_METHOD(Exit,Dismount,getDismountPosition)
#undef ROPE_METHOD
RETAIL_MEMBER(Dirty,Ladder,bool,m_boundsDirty)
RETAIL_MEMBER(Height,Ladder,float,m_ladderHeight)
RETAIL_MEMBER(Top,Ladder,float,m_absoluteTop)
RETAIL_MEMBER(Bottom,Ladder,float,m_absoluteBottom)
RETAIL_MEMBER(RealBottom,Ladder,float,m_absoluteBottomReal)
RETAIL_MEMBER(LadderField,LadderContainer,Ladder*,m_ladder)
} }
namespace retail_seam {
using namespace access;
RopeSimulationState ropeSimulationState(const GrapplingHookRope& r)
{ return {r.*member(ParticlesField{}),r.*member(LinksField{}),r.*member(Force{}),
    r.*member(Delta{}),r.*member(Damping{}),r.*member(Rest{}),r.*member(Awake{})}; }
void setRopeSimulationState(GrapplingHookRope& r,const RopeSimulationState& s)
{ r.*member(ParticlesField{})=s.particles; r.*member(LinksField{})=s.links;
  r.*member(Force{})=s.force; r.*member(Delta{})=s.dt; r.*member(Damping{})=s.damping;
  r.*member(Rest{})=s.restSquared; r.*member(Awake{})=s.awake; }
void ropeDoPhysics(GrapplingHookRope& r) { (r.*member(Physics{}))(); }
void ropeConstrain(GrapplingHookRope& r) { (r.*member(Constrain{}))(); }
void ropeHookCollision(GrapplingHookRope& r,int depth) { (r.*member(Hook{}))(depth); }
void ropeParticleCollision(GrapplingHookRope& r,unsigned index,int depth)
{ (r.*member(ParticleHit{}))((r.*member(ParticlesField{})).begin()+index,depth); }
void ropeLinkCollision(GrapplingHookRope& r) { (r.*member(LinkHit{}))(); }
void ropeTimers(GrapplingHookRope& r,float dt) { (r.*member(TimerStep{}))(dt); }
void ropePullBack(GrapplingHookRope& r) { (r.*member(Pull{}))(); }
Vec3 ropeDismount(GrapplingHookRope& r,const Vec3& a,const Vec3& b,const RopeLink& link)
{ return (r.*member(Exit{}))(a,b,link); }
void setLadderBounds(Ladder& r,float height,float top,float bottom)
{ r.*member(Dirty{})=false; r.*member(Height{})=height; r.*member(Top{})=top;
  r.*member(Bottom{})=bottom; r.*member(RealBottom{})=bottom; }
void setContainerLadder(LadderContainer& r,Ladder* ladder) { r.*member(LadderField{})=ladder; }
}
