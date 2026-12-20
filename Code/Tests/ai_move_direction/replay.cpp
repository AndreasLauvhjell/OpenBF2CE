// [TEMP] [CHOSEN, not recovered] Calls the production body without replacing its dispatch.
#include "replay.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/BoatControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/CommonControls.h"
namespace retail_seam { namespace ai_move_direction {
bool direction(dice::hfe::ai::BAPAMoveTo& value,dice::hfe::ai::Bot* bot,dice::hfe::Vec2 target,
               dice::hfe::Vec2& output,dice::hfe::ai::Information* information,bool flag)
{ return value.getTargetDir(bot,target,output,information,flag); }
int resetBoat(dice::hfe::ai::Bot* bot,bool move,bool look,bool trigger,bool& done)
{ return dice::hfe::ai::BoatControl::resetControls(bot,move,look,trigger,done); }
void obstacleSpace(dice::hfe::ai::Bot* bot,const dice::hfe::Vec3& origin,const dice::hfe::Vec3& direction,
                   float& front,float& back,unsigned ignore)
{ dice::hfe::ai::CommonControls::updateSpaceWithObstacles(bot,origin,direction,front,back,ignore); }
}}
