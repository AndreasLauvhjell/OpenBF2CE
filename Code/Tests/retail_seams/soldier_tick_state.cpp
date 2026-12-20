// [TEMP] [CHOSEN, not recovered] Access only, without replacing production dispatch.
#include "soldier_tick_state.h"
#include "member_access.h"
#include "../../BF2/Game/Utility/Vars.h"
using namespace dice::hfe;
namespace retail_seam { namespace access {
using Objects=std::vector<IObject*>;
using Pair=float[2];
RETAIL_MEMBER(ControlWeapons,PlayerControlObject,Objects,m_weapons)
RETAIL_MEMBER(ControlUnmannedTick,PlayerControlObject,unsigned int,m_unmannedInputTick)
RETAIL_MEMBER(ControlOccupant,PlayerControlObject,int*,m_occupyingPlayer)
RETAIL_MEMBER(ControlObstruction,PlayerControlObject,float,m_listener3DObstruction)
RETAIL_MEMBER(ControlTimeout,PlayerControlObject,float,m_handleUpdateTimeout)
RETAIL_MEMBER(ControlSprint,PlayerControlObject,SprintState,m_sprintState)
RETAIL_MEMBER(ControlUnmannedEnabled,PlayerControlObject,bool,m_giveUnmannedInput)
RETAIL_MEMBER(ControlAmbient,PlayerControlObject,void*,m_ambientSoundFromTemplate)
RETAIL_MEMBER(ControlDamaged,PlayerControlObject,void*,m_ambientDamagedSoundFromTemplate)
RETAIL_MEMBER(ControlSelected,PlayerControlObject,void*,m_ambientSoundFromTemplate2)
RETAIL_MEMBER(SoldierFirstSystem,Soldier,dice::anim::IAnimationSystem*,m_animationSystem1P)
RETAIL_MEMBER(SoldierThirdSystem,Soldier,dice::anim::IAnimationSystem*,m_animationSystem3P)
RETAIL_MEMBER(SoldierUsedVehicle,Soldier,void*,m_usedVehicleWeak)
RETAIL_MEMBER(SoldierManDownStorage,Soldier,int,m_isManDown)
RETAIL_MEMBER(SoldierMedicCalls,Soldier,int,m_medicCalled)
RETAIL_MEMBER(SoldierWeaponEnableTime,Soldier,float,m_timeToEnableWeapon)
RETAIL_MEMBER(SoldierFrameX,Soldier,float,m_float318)
RETAIL_MEMBER(SoldierFrameYZ,Soldier,Pair,m_float31C)
RETAIL_MEMBER(SoldierFrameRX,Soldier,float,m_float324)
RETAIL_MEMBER(SoldierFrameRYZ,Soldier,Pair,m_float328)
RETAIL_MEMBER(SoldierFrameTX,Soldier,float,m_float330)
RETAIL_MEMBER(SoldierFrameTYZ,Soldier,Pair,m_float334)
RETAIL_MEMBER(SoldierDeploying,Soldier,bool,m_deployAnimationActive)
RETAIL_MEMBER(SoldierDeployLatch,Soldier,bool,m_byte384)
RETAIL_MEMBER(SoldierDeployTimer,Soldier,float,m_deployAnimationTimer)
} }
namespace retail_seam {
using namespace access;
std::vector<IObject*>& controlWeapons(PlayerControlObject& n) { return n.*member(ControlWeapons{}); }
unsigned& controlUnmannedTick(PlayerControlObject& n) { return n.*member(ControlUnmannedTick{}); }
int*& controlOccupyingPlayer(PlayerControlObject& n) { return n.*member(ControlOccupant{}); }
float& controlListenerObstruction(PlayerControlObject& n) { return n.*member(ControlObstruction{}); }
float& controlUpdateTimeout(PlayerControlObject& n) { return n.*member(ControlTimeout{}); }
SprintState& controlSprintState(PlayerControlObject& n) { return n.*member(ControlSprint{}); }
bool& controlUnmannedInputEnabled(PlayerControlObject& n) { return n.*member(ControlUnmannedEnabled{}); }
void*& controlAmbientSound(PlayerControlObject& n) { return n.*member(ControlAmbient{}); }
void*& controlDamagedSound(PlayerControlObject& n) { return n.*member(ControlDamaged{}); }
void*& controlSelectedSound(PlayerControlObject& n) { return n.*member(ControlSelected{}); }
dice::anim::IAnimationSystem*& soldierFirstPersonSystem(Soldier& n) { return n.*member(SoldierFirstSystem{}); }
dice::anim::IAnimationSystem*& soldierThirdPersonSystem(Soldier& n) { return n.*member(SoldierThirdSystem{}); }
void*& soldierUsedVehicle(Soldier& n) { return n.*member(SoldierUsedVehicle{}); }
int& soldierManDownStorage(Soldier& n) { return n.*member(SoldierManDownStorage{}); }
int& soldierMedicCalls(Soldier& n) { return n.*member(SoldierMedicCalls{}); }
float& soldierWeaponEnableTime(Soldier& n) { return n.*member(SoldierWeaponEnableTime{}); }
SoldierFrameState soldierFrameState(const Soldier& n)
{
    return {{n.*member(SoldierFrameX{}),(n.*member(SoldierFrameYZ{}))[0],(n.*member(SoldierFrameYZ{}))[1]},
        {n.*member(SoldierFrameRX{}),(n.*member(SoldierFrameRYZ{}))[0],(n.*member(SoldierFrameRYZ{}))[1]},
        {n.*member(SoldierFrameTX{}),(n.*member(SoldierFrameTYZ{}))[0],(n.*member(SoldierFrameTYZ{}))[1]},
        n.*member(SoldierDeploying{}),n.*member(SoldierDeployLatch{}),n.*member(SoldierDeployTimer{})};
}
void setSoldierFrameState(Soldier& n,const SoldierFrameState& s)
{
    n.*member(SoldierFrameX{})=s.position.x;
    (n.*member(SoldierFrameYZ{}))[0]=s.position.y; (n.*member(SoldierFrameYZ{}))[1]=s.position.z;
    n.*member(SoldierFrameRX{})=s.rotation.x;
    (n.*member(SoldierFrameRYZ{}))[0]=s.rotation.y; (n.*member(SoldierFrameRYZ{}))[1]=s.rotation.z;
    n.*member(SoldierFrameTX{})=s.targetRotation.x;
    (n.*member(SoldierFrameTYZ{}))[0]=s.targetRotation.y; (n.*member(SoldierFrameTYZ{}))[1]=s.targetRotation.z;
    n.*member(SoldierDeploying{})=s.deploying; n.*member(SoldierDeployLatch{})=s.deployLatch;
    n.*member(SoldierDeployTimer{})=s.deployTimer;
}
ControlInputTuning exchangeControlInputTuning(const ControlInputTuning& s)
{
    float* time=Vars::getFloat("pco-unmanned-random-input-time",10);
    float* minor=Vars::getFloat("pco-unmanned-max-minor-axis",0.4f);
    float* major=Vars::getFloat("pco-unmanned-min-major-axis",0.6f);
    const ControlInputTuning old{*time,*minor,*major};
    *time=s.time; *minor=s.minor; *major=s.major; return old;
}
SoldierFrameTuning exchangeSoldierFrameTuning(const SoldierFrameTuning& s)
{
    float* position=Vars::getFloat("soldier-mandown-speed",3);
    float* rotation=Vars::getFloat("soldier-mandown-rotspeed",1.4f);
    const SoldierFrameTuning old{*position,*rotation};
    *position=s.positionRate; *rotation=s.rotationRate; return old;
}
}
