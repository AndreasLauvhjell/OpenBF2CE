// [TEMP] [CHOSEN, not recovered] Real mesh response with access to its contact accumulators.
#include "../../BF2/Physics/ResponsePhysics.cpp"
#include "response_state.h"
#include "../../BF2/Game/Objects/Game/CarEngine.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(PositionAdjust,ResponsePhysics,Vec3,m_positionalAdjusts)
RETAIL_MEMBER(RootAdjust,ResponsePhysics,Vec3,m_rootPositionalAdjusts)
RETAIL_MEMBER(SpeedAdjust,ResponsePhysics,Vec3,m_speedAdjusts)
RETAIL_MEMBER(AverageNormal,ResponsePhysics,Vec3,m_averageNormal)
RETAIL_MEMBER(AverageSpeed,ResponsePhysics,Vec3,m_averageSpeed)
RETAIL_MEMBER(AveragePosition,ResponsePhysics,Vec3,m_averagePosition)
RETAIL_MEMBER(Count,ResponsePhysics,int,m_contactCount)
RETAIL_MEMBER(Friction,ResponsePhysics,float,m_averageFriction)
RETAIL_MEMBER(Elasticity,ResponsePhysics,float,m_averageElasticity)
RETAIL_MEMBER(Resistance,ResponsePhysics,float,m_averageResistance)
RETAIL_MEMBER(Grip,ResponsePhysics,unsigned char,m_grip)
RETAIL_MEMBER(Peak,ResponsePhysics,float,m_peakAdjustSq)
RETAIL_MEMBER(HardPush,ResponsePhysics,float,m_hardPush)
RETAIL_MEMBER(PushLevel,ResponsePhysics,int,m_pushLevel)
RETAIL_MEMBER(FirstEffect,ResponsePhysics,ResponsePhysics::EffectRecord,m_effect0)
RETAIL_MEMBER(SecondEffect,ResponsePhysics,ResponsePhysics::EffectRecord,m_effect1)
using Contacts=std::vector<ResponsePhysics::Contact>;
RETAIL_MEMBER(ContactVector,ResponsePhysics,Contacts,m_contacts)
RETAIL_MEMBER(TorqueCurve,EngineTemplate,OverTimeDistribution,m_distributionA)
RETAIL_MEMBER(GearCurve,EngineTemplate,OverTimeDistribution,m_distributionB)
RETAIL_MEMBER(TorqueClutch,EngineTemplate,unsigned char,m_newCar2UseClutchedTorque)
RETAIL_MEMBER(EngineGear,EngineBase,int,m_gear)
RETAIL_MEMBER(EngineInput,EngineBase,float,m_input)
RETAIL_MEMBER(EngineSoundInput,EngineBase,float,m_soundInput)
RETAIL_MEMBER(EngineThrottle,RotationalBundle,Vec3,m_rotationInput)
RETAIL_MEMBER(EngineBrake,EngineBase,bool,m_byte1DC)
RETAIL_MEMBER(EngineFeedback,EngineBase,float,m_dword1EC)
RETAIL_MEMBER(EngineFeedbackCount,EngineBase,int,m_dword1F0)
RETAIL_MEMBER(EngineRunning,EngineBase,bool,m_engineRunning)
RETAIL_MEMBER(EngineHeat,EngineBase,float,m_heat)
RETAIL_MEMBER(EngineWrecked,EngineBase,bool,m_wrecked)
RETAIL_MEMBER(EngineTimer,EngineBase,float,m_runningTimer)
RETAIL_MEMBER(EngineAccumulated,EngineBase,float,m_accumulatedInput)
RETAIL_MEMBER(EngineAngle,EngineBase,float,m_currentAngle)
RETAIL_MEMBER(EngineTurn,EngineBase,float,m_float1D4)
RETAIL_MEMBER(EngineLoad,EngineBase,float,m_float1C8)
RETAIL_MEMBER(EngineLoadCount,EngineBase,float,m_float1D0)
RETAIL_MEMBER(EngineSoundRpm,EngineBase,float,m_soundRpm)
RETAIL_MEMBER(EngineStopTimer,EngineBase,float,m_float1F4)
RETAIL_MEMBER(CarChangeRatio,CarEngine,float,m_gearChangeRatio)
} }
namespace retail_seam {
using namespace access;
EngineControlState engineControlState(const EngineBase& e)
{
    return {e.*member(EngineRunning{}),e.*member(EngineWrecked{}),e.*member(EngineTimer{}),
        e.*member(EngineAccumulated{}),e.*member(EngineAngle{}),e.*member(EngineTurn{}),
        e.*member(EngineLoad{}),e.*member(EngineLoadCount{}),e.*member(EngineSoundRpm{}),e.*member(EngineStopTimer{})};
}
void setEngineControlState(EngineBase& e,const EngineControlState& s)
{
    e.*member(EngineRunning{})=s.running;e.*member(EngineWrecked{})=s.wrecked;e.*member(EngineTimer{})=s.timer;
    e.*member(EngineAccumulated{})=s.accumulated;e.*member(EngineAngle{})=s.angle;e.*member(EngineTurn{})=s.turn;
    e.*member(EngineLoad{})=s.load;e.*member(EngineLoadCount{})=s.count;e.*member(EngineSoundRpm{})=s.soundRpm;
    e.*member(EngineStopTimer{})=s.stopTimer;
}
float& carGearChangeRatio(CarEngine& e) { return e.*member(CarChangeRatio{}); }
float& engineHeat(EngineBase& e) { return e.*member(EngineHeat{}); }
float* engineTorqueSamples(EngineTemplate& t) { return (t.*member(TorqueCurve{})).m_samples; }
float* engineGearSamples(EngineTemplate& t) { return (t.*member(GearCurve{})).m_samples; }
unsigned char& engineTorqueClutch(EngineTemplate& t) { return t.*member(TorqueClutch{}); }
ResponseEngineState responseEngineState(const EngineBase& e)
{
    return {e.*member(EngineGear{}),e.*member(EngineInput{}),e.*member(EngineSoundInput{}),
        e.*member(EngineThrottle{}),e.*member(EngineBrake{}),e.*member(EngineFeedback{}),e.*member(EngineFeedbackCount{})};
}
void setResponseEngineState(EngineBase& e,const ResponseEngineState& s)
{
    e.*member(EngineGear{})=s.gear;e.*member(EngineInput{})=s.input;e.*member(EngineSoundInput{})=s.soundInput;
    e.*member(EngineThrottle{})=s.throttle;e.*member(EngineBrake{})=s.brake;
    e.*member(EngineFeedback{})=s.feedback;e.*member(EngineFeedbackCount{})=s.feedbackCount;
}
ResponseFrictionTuning exchangeResponseFrictionTuning(const ResponseFrictionTuning& s)
{
    ResponseFrictionTuning old{s_slidingFrictionFactor,s_grippingFrictionFactor,s_carFrictionScale,s_frictionForceScale,
        s_lateralAmplification,s_uphillDriveReduction,s_slopeDriveGain,s_firstGearSlopeTorqueMod,
        s_normalPowerExtra,s_normaliseSlipBySpeed,s_projectTrackForce};
    s_slidingFrictionFactor=s.sliding;s_grippingFrictionFactor=s.gripping;s_carFrictionScale=s.carScale;s_frictionForceScale=s.forceScale;
    s_lateralAmplification=s.lateral;s_uphillDriveReduction=s.uphill;s_slopeDriveGain=s.slope;s_firstGearSlopeTorqueMod=s.firstGear;
    s_normalPowerExtra=s.normalPower;s_normaliseSlipBySpeed=s.normalizeSlip;s_projectTrackForce=s.projectTrack;
    return old;
}
ResponseSolveState responseSolveState(const ResponsePhysics& n)
{
    return {n.*member(Peak{}),n.*member(HardPush{}),n.*member(PushLevel{}),
        n.*member(FirstEffect{}),n.*member(SecondEffect{})};
}
void setResponseSolveState(ResponsePhysics& n,const ResponseSolveState& s)
{
    n.*member(Peak{})=s.peak; n.*member(HardPush{})=s.hardPush; n.*member(PushLevel{})=s.pushLevel;
    n.*member(FirstEffect{})=s.first; n.*member(SecondEffect{})=s.second;
}
ResponseSolveTuning exchangeResponseSolveTuning(const ResponseSolveTuning& s)
{
    ResponseSolveTuning old{s_maxImpulseSq,s_frictionScale,s_elasticityScale,s_hardPushAdjust,
        s_hardPushScale,s_contactsForHasContact,s_wheelAdjustAlongNormal,s_hardPushLevel};
    s_maxImpulseSq=s.maximumImpulse; s_frictionScale=s.frictionScale; s_elasticityScale=s.elasticityScale;
    s_hardPushAdjust=s.hardPushAdjust; s_hardPushScale=s.hardPushScale;
    s_contactsForHasContact=s.contactsForContact; s_wheelAdjustAlongNormal=s.wheelAlongNormal;
    s_hardPushLevel=s.hardPushLevel;
    return old;
}
ResponseContactState responseContactState(const ResponsePhysics& n)
{
    return {n.*member(PositionAdjust{}),n.*member(RootAdjust{}),n.*member(SpeedAdjust{}),
        n.*member(AverageNormal{}),n.*member(AverageSpeed{}),n.*member(AveragePosition{}),
        n.*member(Count{}),n.*member(Friction{}),n.*member(Elasticity{}),n.*member(Resistance{}),
        n.*member(Grip{}),n.*member(ContactVector{})};
}
void setResponseContactState(ResponsePhysics& n,const ResponseContactState& s)
{
    n.*member(PositionAdjust{})=s.positionAdjust; n.*member(RootAdjust{})=s.rootAdjust;
    n.*member(SpeedAdjust{})=s.speedAdjust; n.*member(AverageNormal{})=s.normal;
    n.*member(AverageSpeed{})=s.speed; n.*member(AveragePosition{})=s.position;
    n.*member(Count{})=s.count; n.*member(Friction{})=s.friction;
    n.*member(Elasticity{})=s.elasticity; n.*member(Resistance{})=s.resistance;
    n.*member(Grip{})=s.grip; n.*member(ContactVector{})=s.contacts;
}
}
