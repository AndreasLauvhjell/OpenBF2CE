// [TEMP] [CHOSEN, not recovered] Typed access to the production movement statement.
#ifndef BF2_TEST_AI_MOVE_DIRECTION_REPLAY_H
#define BF2_TEST_AI_MOVE_DIRECTION_REPLAY_H
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAMoveTo.h"
namespace retail_seam { namespace ai_move_direction {
bool direction(dice::hfe::ai::BAPAMoveTo&,dice::hfe::ai::Bot*,dice::hfe::Vec2,
               dice::hfe::Vec2&,dice::hfe::ai::Information*,bool);
int resetBoat(dice::hfe::ai::Bot*,bool,bool,bool,bool&);
void obstacleSpace(dice::hfe::ai::Bot*,const dice::hfe::Vec3&,const dice::hfe::Vec3&,float&,float&,unsigned);
}}
#endif
