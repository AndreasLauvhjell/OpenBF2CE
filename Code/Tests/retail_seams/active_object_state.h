// [TEMP] [CHOSEN, not recovered] Typed field access for linked object replays.
#pragma once
#include "../../BF2/Game/Objects/Game/SupplyDepot.h"
#include "../../BF2/Game/Objects/Game/Triggerable.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/GameLogic/Player.h"
#include "../../BF2/Sound/EngineSound.h"
#include "../../BF2/Game/Objects/Game/EngineBase.h"
#include "../../BF2/Game/GameServer/GameServer.h"
namespace retail_seam { namespace active {
using namespace dice::hfe;
using namespace dice::hfe::world;
std::vector<float>& ammo(SupplyDepot&);
std::vector<float>& ammoTime(SupplyDepot&);
std::vector<int>& ammoToGive(SupplyDepot&);
void motion(TriggerableTarget&,int state,float delay,const Vec3& start,const Vec3& finish,const Vec3& direction);
int state(const TriggerableTarget&);
Vec3 current(const TriggerableTarget&);
float delay(const TriggerableTarget&);
void effects(ArmorGLComp&,std::map<int,DamageEffects*>*,float previous,float current);
void water(ArmorGLComp&,bool shallow,bool deep,float shallowTimer,float deepTimer);
float shallowTimer(const ArmorGLComp&);
float deepTimer(const ArmorGLComp&);
void blur(Player&,float damage,float fade,float duration);
float blurValue(const Player&);
void tickBlur(Player&,float);
void tickVision(Player&,float);
void visionStamp(Player&,float);
float visionStamp(const Player&);
void gear(EngineBase&,int);
float soundLoad(const EngineSound&);
float soundValue(const EngineSound&,unsigned);
int noiseCountdown(const EngineSound&);
void playerCount(GameServer&,int);
} }
