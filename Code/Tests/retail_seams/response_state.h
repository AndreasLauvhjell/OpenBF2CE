// [TEMP] [CHOSEN, not recovered] Replay inputs/observations; all calls use production bodies.
#pragma once
#include "../../BF2/Physics/ResponsePhysics.h"
#include "../../BF2/Game/Objects/EngineTemplate.h"
#include "../../BF2/Game/Objects/Game/EngineBase.h"
namespace dice { namespace hfe { namespace world {
class CarEngine;
// ELF 082AC900; the real free function is linked from Rotor.cpp.
void clipRotation(Vec3&,int);
} } }
namespace retail_seam {
struct PointContactState {
    float depth;
    dice::hfe::world::IObject* other;
    dice::hfe::Vec3 point,position,surfaceSpeed,speed;
    float scale,fraction;
    dice::hfe::Vec3 normal;
    int ownMaterial,material;
    bool hasFace;
    int face;
    float underwater;
};
PointContactState pointContactState(const dice::hfe::world::PointResponsePhysics&);
void setPointContactState(dice::hfe::world::PointResponsePhysics&,const PointContactState&);
struct PointResponseTuning { float wakeSpeed,nudge,debugDistance; };
PointResponseTuning exchangePointResponseTuning(const PointResponseTuning&);
struct ResponseContactState {
    dice::hfe::Vec3 positionAdjust,rootAdjust,speedAdjust,normal,speed,position;
    int count;
    float friction,elasticity,resistance;
    unsigned char grip;
    std::vector<dice::hfe::world::ResponsePhysics::Contact> contacts;
};
ResponseContactState responseContactState(const dice::hfe::world::ResponsePhysics&);
void setResponseContactState(dice::hfe::world::ResponsePhysics&,const ResponseContactState&);
struct ResponseSolveState {
    float peak,hardPush;
    int pushLevel;
    dice::hfe::world::ResponsePhysics::EffectRecord first,second;
};
ResponseSolveState responseSolveState(const dice::hfe::world::ResponsePhysics&);
void setResponseSolveState(dice::hfe::world::ResponsePhysics&,const ResponseSolveState&);
struct ResponseSolveTuning {
    float maximumImpulse,frictionScale,elasticityScale,hardPushAdjust,hardPushScale;
    int contactsForContact,wheelAlongNormal,hardPushLevel;
};
// Restores the production TU's mutable tuning when called with the returned state.
ResponseSolveTuning exchangeResponseSolveTuning(const ResponseSolveTuning&);
struct ResponseFrictionTuning {
    float sliding,gripping,carScale,forceScale,lateral,uphill,slope,firstGear;
    int normalPower,normalizeSlip;
    bool projectTrack;
};
ResponseFrictionTuning exchangeResponseFrictionTuning(const ResponseFrictionTuning&);
float* engineTorqueSamples(dice::hfe::world::EngineTemplate&);
float* engineGearSamples(dice::hfe::world::EngineTemplate&);
unsigned char& engineTorqueClutch(dice::hfe::world::EngineTemplate&);
struct ResponseEngineState {
    int gear;
    float input,soundInput;
    dice::hfe::Vec3 throttle;
    bool brake;
    float feedback;
    int feedbackCount;
};
ResponseEngineState responseEngineState(const dice::hfe::world::EngineBase&);
void setResponseEngineState(dice::hfe::world::EngineBase&,const ResponseEngineState&);
struct EngineControlState {
    bool running,wrecked;
    float timer,accumulated,angle,turn,load,count,soundRpm,stopTimer;
};
EngineControlState engineControlState(const dice::hfe::world::EngineBase&);
void setEngineControlState(dice::hfe::world::EngineBase&,const EngineControlState&);
float& carGearChangeRatio(dice::hfe::world::CarEngine&);
float& engineHeat(dice::hfe::world::EngineBase&);
}
