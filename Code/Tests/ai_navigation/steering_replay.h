// [TEMP] [CHOSEN, not recovered] Typed replay of navigation and movement entries.
#pragma once
#include "replay.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/TankControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryBoatMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryBoatMoveToObject.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryCarMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryCarMoveToObject.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTankMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTankMoveToObject.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMouseTurretLookAt.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMouseTurretAimAt.h"
namespace retail_seam { namespace ai_steering {
void closest(dice::hfe::ai::BotNavigation&);
void space(dice::hfe::ai::BotNavigation&);
void optimize(dice::hfe::ai::BotNavigation&);
int tankDirection(dice::hfe::ai::Information*,dice::hfe::ai::IPIControlInfo*,dice::hfe::ai::IPIMobile*,
                  dice::hfe::ai::IPIPhysical*,dice::hfe::io::PlayerInput*,const dice::hfe::Vec2&,
                  float,float,float,float,float);
void tankTurn(float,float,bool,dice::hfe::ai::Information*,dice::hfe::ai::IPIMobile*,
              dice::hfe::ai::IPIControlInfo*,dice::hfe::io::PlayerInput*,bool*);
#define BF2_STEERING_ENTRY(type) \
bool execute(dice::hfe::ai::type&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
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
