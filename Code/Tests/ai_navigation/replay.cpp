// [TEMP] [CHOSEN, not recovered] Production bodies with caller-owned collaborators.
#include "replay.h"
namespace retail_seam { namespace ai_navigation {
using namespace dice::hfe;
using namespace dice::hfe::ai;
bool progress(BotNavigation& value) { return value.checkProgress(); }
bool arrived(BotNavigation& value,float distance) { return value.checkArrivedAtPoint(distance); }
bool path(BotNavigation& value,Vec2& point,bool& arrived,bool& direct,float distance)
{ return value.updatePath(point,arrived,direct,distance); }
void points(BotNavigation& value) { value.updateNavPoints(); }
float average(BAPAAimAt& value) { return value.getAveragePitchAngle(); }
void sprint(BAPAMoveTo& value,Bot* bot,bool enabled,const Vec3& point,unsigned target)
{ value.setIsSprinting(bot,enabled,point,target); }
void horn(CommunicationAgent& value,Information* target) { value.honkHorn(target); }
int resetPlane(Bot* bot,Information* info,io::PlayerInput* input,bool move,bool look,bool trigger)
{ return PlaneControl::resetControls(bot,info,input,move,look,trigger); }
int carDirection(Information* info,IPIControlInfo* controls,IPIMobile* mobile,IPIPhysical* physical,
                 io::PlayerInput* input,float speed,float mode,float angle,float reference,float limit)
{ return CarControl::controlTowardsDirection(info,controls,mobile,physical,input,speed,mode,angle,reference,limit); }
bool execute(EntryMoveToMedium& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
bool execute(EntryMoveToMediumBoat& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
bool execute(EntryMoveToObjectMedium& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
bool execute(EntryMoveToObjectMediumBoat& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
bool aimPlane(Bot* bot,Information* info,const Vec3& direction,float distance,float throttle,float clearance,
              const Vec3& forward,const Vec3& right,const Vec3& up,io::PlayerInput* input)
{ return PlaneControl::aimAtDirection(bot,info,direction,distance,throttle,clearance,forward,right,up,input); }
}}
