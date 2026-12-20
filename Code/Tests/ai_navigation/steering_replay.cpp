// [TEMP] [CHOSEN, not recovered] Access calls production bodies without overriding dispatch.
#include "steering_replay.h"
namespace retail_seam { namespace ai_steering {
using namespace dice::hfe::ai;
using namespace dice::hfe;
void closest(BotNavigation& value) { value.updateClosestDistance(); }
void space(BotNavigation& value) { value.updateSpaceLeftAndRight(); }
void optimize(BotNavigation& value) { value.optimizePoints(); }
int tankDirection(Information* information,IPIControlInfo* controls,IPIMobile* mobile,IPIPhysical* physical,
                  io::PlayerInput* input,const Vec2& direction,float speed,float mode,float angle,float reference,float limit)
{ return TankControl::controlTowardsDirection(information,controls,mobile,physical,input,direction,speed,mode,angle,reference,limit); }
void tankTurn(float angle,float distance,bool forward,Information* information,IPIMobile* mobile,
              IPIControlInfo* controls,io::PlayerInput* input,bool* done)
{ TankControl::turnTowardsDirection(angle,distance,forward,information,mobile,controls,input,done); }
#define BF2_STEERING_ENTRY(type) \
bool execute(type& value,BotScript* script,Bot* bot,bool& ok,bool& done) \
{ return value.execute(script,bot,ok,done); }
BF2_STEERING_ENTRY(EntryBoatMoveTo)
BF2_STEERING_ENTRY(EntryBoatMoveToObject)
BF2_STEERING_ENTRY(EntryCarMoveTo)
BF2_STEERING_ENTRY(EntryCarMoveToObject)
BF2_STEERING_ENTRY(EntryTankMoveTo)
BF2_STEERING_ENTRY(EntryTankMoveToObject)
BF2_STEERING_ENTRY(EntryMouseTurretLookAt)
BF2_STEERING_ENTRY(EntryMouseTurretAimAt)
#undef BF2_STEERING_ENTRY
}}
