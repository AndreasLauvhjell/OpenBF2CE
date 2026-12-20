// [TEMP] [CHOSEN, not recovered] Field access only; calls execute linked production bodies.
#include "object_tick_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ControllerValue,PController,float,m_value)
RETAIL_MEMBER(CaptureCounter,ControlPoint,float,m_takeOverCounter)
RETAIL_MEMBER(CaptureRate,ControlPoint,float,m_takeOverChangePerSecond)
RETAIL_MEMBER(CaptureTime,ControlPoint,float,m_takeOverChangeTime)
RETAIL_MEMBER(CapturePole,ControlPoint,float,m_flagPoleHeight)
RETAIL_MEMBER(CaptureLimits,ControlPointTemplate,Vec2,hoistMinMax)
using Flags=IObject*[3];
RETAIL_MEMBER(CaptureFlags,ControlPoint,Flags,m_flagObjects)
RETAIL_MEMBER(CaptureTeam,ControlPoint,int,m_currentFlagTeam)
RETAIL_MEMBER(TriggerSeed,Trigger,int,m_lastRandom)
RETAIL_MEMBER(TriggerStamp,Trigger,int,m_lastTriggerTick)
RETAIL_MEMBER(TargetId,TargetObject,int,m_targetObjectId)
RETAIL_MEMBER(TargetActive,TargetObject,bool,m_targetActive)
RETAIL_MEMBER(TargetRegistered,TargetObject,bool,m_registeredWithGameLogic)
RETAIL_MEMBER(TargetNotify,TargetObject,bool,m_notifyOnDeactivate)
RETAIL_MEMBER(TargetTick,TargetObject,unsigned int,m_activatedTick)
RETAIL_MEMBER(TargetEmpty,TargetObject,int,m_emptySinceTick)
RETAIL_MEMBER(TargetSeconds,TargetObjectTemplate,float,timeToLive)
RETAIL_MEMBER(TargetTicks,TargetObjectTemplate,int,timeToLiveTicks)
RETAIL_MEMBER(DepotTime,SupplyDepot,float,m_lastUpdate)
using Floats=std::vector<float>;
RETAIL_MEMBER(DepotAmmo,SupplyDepot,Floats,m_ammo)
RETAIL_MEMBER(DepotAmmoTime,SupplyDepot,Floats,m_ammoTime)
RETAIL_MEMBER(LightDirty,LightSource,bool,m_lightDirty)
} using namespace access;
float& proportionalValue(PController& o) { return o.*member(ControllerValue{}); }
float& captureCounter(ControlPoint& o) { return o.*member(CaptureCounter{}); }
float& captureRate(ControlPoint& o) { return o.*member(CaptureRate{}); }
float& captureTime(ControlPoint& o) { return o.*member(CaptureTime{}); }
float& capturePole(ControlPoint& o) { return o.*member(CapturePole{}); }
void captureLimits(ControlPointTemplate& o,const Vec2& value) { o.*member(CaptureLimits{})=value; }
void captureFlag(ControlPoint& o,IObject* flag) {
    o.*member(CaptureTeam{})=0;
    for (auto& p : o.*member(CaptureFlags{})) p=nullptr;
    (o.*member(CaptureFlags{}))[0]=flag;
}
int& triggerSeed(Trigger& o) { return o.*member(TriggerSeed{}); }
int& triggerStamp(Trigger& o) { return o.*member(TriggerStamp{}); }
void targetState(TargetObject& o,int id,bool active,bool registered,unsigned int tick,int empty) {
    o.*member(TargetId{})=id; o.*member(TargetActive{})=active;
    o.*member(TargetRegistered{})=registered; o.*member(TargetTick{})=tick;
    o.*member(TargetEmpty{})=empty;
}
bool targetNotifies(TargetObject& o) { return o.*member(TargetNotify{}); }
void targetLifetime(TargetObjectTemplate& o,float seconds,int ticks) {
    o.*member(TargetSeconds{})=seconds; o.*member(TargetTicks{})=ticks;
}
float& depotTime(SupplyDepot& o) { return o.*member(DepotTime{}); }
std::vector<float>& depotAmmo(SupplyDepot& o) { return o.*member(DepotAmmo{}); }
std::vector<float>& depotAmmoTime(SupplyDepot& o) { return o.*member(DepotAmmoTime{}); }
bool& lightDirty(LightSource& o) { return o.*member(LightDirty{}); }
}
