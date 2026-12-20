// [TEMP] [CHOSEN, not recovered] Access only; no production method is replaced.
#include "vehicle_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(GearUpDelay,LandingGear,float,m_gearUpDelayRemaining)
RETAIL_MEMBER(GearDownDelay,LandingGear,float,m_gearDownDelayRemaining)
RETAIL_MEMBER(GearUp,LandingGear,bool,m_gearUp)
RETAIL_MEMBER(GearTick,LandingGear,unsigned int,m_lastFullUpdateTick)
RETAIL_MEMBER(WingRegulator,Wing,float,m_liftRegulator)
RETAIL_MEMBER(FloaterAngle,FloatingBundle,float,m_floaterAngle)
RETAIL_MEMBER(FloatAngle,PhysicsFloatingBundle,float,m_floaterValue)
RETAIL_MEMBER(FloatOffset,PhysicsFloatingBundle,float,m_float238)
RETAIL_MEMBER(FloatStep,PhysicsFloatingBundle,float,m_float23C)
RETAIL_MEMBER(RotorGeometry,Rotor,int,m_geomState)
RETAIL_MEMBER(RotorTimer,Rotor,float,m_spinDownTimer)
RETAIL_MEMBER(RotorSpeed,Rotor,float,m_spinDownSpeed)
RETAIL_MEMBER(RotorRotation,Rotor,Vec3,m_rotation)
RETAIL_MEMBER(RopeStart,RopeLink,RopeParticle*,m_startParticle)
RETAIL_MEMBER(RopeEnd,RopeLink,RopeParticle*,m_endParticle)
} }
namespace retail_seam {
using namespace access;
LandingGearState landingGearState(const LandingGear& o)
{ return {o.*member(GearUpDelay{}),o.*member(GearDownDelay{}),o.*member(GearUp{}),o.*member(GearTick{})}; }
void setLandingGearState(LandingGear& o,const LandingGearState& s)
{ o.*member(GearUpDelay{})=s.upDelay; o.*member(GearDownDelay{})=s.downDelay; o.*member(GearUp{})=s.up; o.*member(GearTick{})=s.tick; }
float& wingRegulator(Wing& o) { return o.*member(WingRegulator{}); }
float& floaterAngle(FloatingBundle& o) { return o.*member(FloaterAngle{}); }
FloatingState floatingState(const PhysicsFloatingBundle& o)
{ return {o.*member(FloatAngle{}),o.*member(FloatOffset{}),o.*member(FloatStep{})}; }
void setFloatingState(PhysicsFloatingBundle& o,const FloatingState& s)
{ o.*member(FloatAngle{})=s.angle; o.*member(FloatOffset{})=s.offset; o.*member(FloatStep{})=s.step; }
RotorState rotorState(const Rotor& o)
{ return {o.*member(RotorGeometry{}),o.*member(RotorTimer{}),o.*member(RotorSpeed{}),o.*member(RotorRotation{})}; }
void setRotorState(Rotor& o,const RotorState& s)
{ o.*member(RotorGeometry{})=s.geometry; o.*member(RotorTimer{})=s.timer; o.*member(RotorSpeed{})=s.speed; o.*member(RotorRotation{})=s.rotation; }
void setRopeLinkParticles(RopeLink& o,RopeParticle* start,RopeParticle* end)
{ o.*member(RopeStart{})=start; o.*member(RopeEnd{})=end; }
}
