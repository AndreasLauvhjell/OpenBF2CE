// [TEMP] [CHOSEN, not recovered] No production bodies are replaced.
#include "active_object_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
using Floats=std::vector<float>;using Ints=std::vector<int>;using Effects=std::map<int,DamageEffects*>*;
RETAIL_MEMBER(ActiveAmmo,SupplyDepot,Floats,m_ammo)
RETAIL_MEMBER(ActiveAmmoTime,SupplyDepot,Floats,m_ammoTime)
RETAIL_MEMBER(ActiveAmmoCount,SupplyDepot,Ints,m_ammoToGive)
RETAIL_MEMBER(ActiveTargetState,TriggerableTarget,int,m_state)
RETAIL_MEMBER(ActiveTargetDelay,TriggerableTarget,float,m_delay)
RETAIL_MEMBER(ActiveTargetCurrent,TriggerableTarget,Vec3,m_current)
RETAIL_MEMBER(ActiveTargetFinish,TriggerableTarget,Vec3,m_finish)
RETAIL_MEMBER(ActiveTargetDirection,TriggerableTarget,Vec3,m_direction)
RETAIL_MEMBER(ActiveEffects,ArmorGLComp,Effects,m_effects)
RETAIL_MEMBER(ActivePreviousHp,ArmorGLComp,float,m_previousHitPoints)
RETAIL_MEMBER(ActiveHp,ArmorGLComp,float,m_hitPoints)
RETAIL_MEMBER(ActiveWater,ArmorGLComp,bool,m_collisionWithWater)
RETAIL_MEMBER(ActiveDeepWater,ArmorGLComp,bool,m_inDeepWater)
RETAIL_MEMBER(ActiveWaterTimer,ArmorGLComp,float,m_waterDamageTimer)
RETAIL_MEMBER(ActiveDeepTimer,ArmorGLComp,float,m_deepWaterDamageTimer)
RETAIL_MEMBER(ActiveGas,Player,float,m_gasDamage)
RETAIL_MEMBER(ActiveFade,Player,float,m_field2F4)
RETAIL_MEMBER(ActiveDuration,Player,float,m_field2F8)
RETAIL_MEMBER(ActiveBlur,Player,float,m_blurValue)
RETAIL_MEMBER(ActiveVisionStamp,Player,float,m_field31C)
struct ActiveBlurTick {using Type=void(Player::*)(float);friend Type member(ActiveBlurTick);};
template struct Expose<ActiveBlurTick,&Player::handleBlurryVision>;
struct ActiveVisionTick {using Type=void(Player::*)(float);friend Type member(ActiveVisionTick);};
template struct Expose<ActiveVisionTick,&Player::handleNightVision>;
RETAIL_MEMBER(ActiveGear,EngineBase,int,m_gear)
RETAIL_MEMBER(ActiveSoundLoad,EngineSound,float,m_load)
using SoundValues=float[4];
RETAIL_MEMBER(ActiveSoundValues,EngineSound,SoundValues,m_values)
RETAIL_MEMBER(ActiveNoiseCountdown,EngineSound,int,m_noiseCountdown)
RETAIL_MEMBER(ActivePlayerCount,GameServer,int,m_numPlayers)
} namespace active {
using namespace access;
std::vector<float>& ammo(SupplyDepot& o){return o.*member(ActiveAmmo{});}
std::vector<float>& ammoTime(SupplyDepot& o){return o.*member(ActiveAmmoTime{});}
std::vector<int>& ammoToGive(SupplyDepot& o){return o.*member(ActiveAmmoCount{});}
void motion(TriggerableTarget& o,int s,float d,const Vec3& start,const Vec3& finish,const Vec3& direction){
    o.*member(ActiveTargetState{})=s;o.*member(ActiveTargetDelay{})=d;o.*member(ActiveTargetCurrent{})=start;
    o.*member(ActiveTargetFinish{})=finish;o.*member(ActiveTargetDirection{})=direction;
}
int state(const TriggerableTarget& o){return o.*member(ActiveTargetState{});}
Vec3 current(const TriggerableTarget& o){return o.*member(ActiveTargetCurrent{});}
float delay(const TriggerableTarget& o){return o.*member(ActiveTargetDelay{});}
void effects(ArmorGLComp& o,Effects e,float previous,float current){o.*member(ActiveEffects{})=e;o.*member(ActivePreviousHp{})=previous;o.*member(ActiveHp{})=current;}
void water(ArmorGLComp& o,bool s,bool d,float st,float dt){o.*member(ActiveWater{})=s;o.*member(ActiveDeepWater{})=d;o.*member(ActiveWaterTimer{})=st;o.*member(ActiveDeepTimer{})=dt;}
float shallowTimer(const ArmorGLComp& o){return o.*member(ActiveWaterTimer{});}
float deepTimer(const ArmorGLComp& o){return o.*member(ActiveDeepTimer{});}
void blur(Player& o,float damage,float fade,float duration){o.*member(ActiveGas{})=damage;o.*member(ActiveFade{})=fade;o.*member(ActiveDuration{})=duration;}
float blurValue(const Player& o){return o.*member(ActiveBlur{});}
void tickBlur(Player& o,float dt){(o.*member(ActiveBlurTick{}))(dt);}
void tickVision(Player& o,float dt){(o.*member(ActiveVisionTick{}))(dt);}
void visionStamp(Player& o,float value){o.*member(ActiveVisionStamp{})=value;}
float visionStamp(const Player& o){return o.*member(ActiveVisionStamp{});}
void gear(EngineBase& o,int value){o.*member(ActiveGear{})=value;}
float soundLoad(const EngineSound& o){return o.*member(ActiveSoundLoad{});}
float soundValue(const EngineSound& o,unsigned index){return (o.*member(ActiveSoundValues{}))[index];}
int noiseCountdown(const EngineSound& o){return o.*member(ActiveNoiseCountdown{});}
void playerCount(GameServer& o,int value){o.*member(ActivePlayerCount{})=value;}
} }
