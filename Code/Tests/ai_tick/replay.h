// [TEMP] [CHOSEN, not recovered] Typed calls into the production AI tick bodies.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryBoatMoveToDirection.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryHeliAimAt.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryKeyTurretAimAt.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneMoveToDirection.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneAimAt.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTankMoveToDirection.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTankTurnTo.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryTurnToMedium.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToMedium.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToMediumBoat.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToMediumSoldier.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToObjectMedium.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToObjectMediumBoat.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToObjectMediumSoldier.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/BoatControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/CarControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/CommonControls.h"
namespace retail_seam { namespace ai_tick {
bool execute(dice::hfe::ai::EntryPlaneAimAt&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryTankMoveToDirection&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryTankTurnTo&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryTurnToMedium&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryPlaneMoveToDirection&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryBoatMoveToDirection&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryHeliAimAt&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryKeyTurretAimAt&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToMedium&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToMediumBoat&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToMediumSoldier&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToObjectMedium&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToObjectMediumBoat&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToObjectMediumSoldier&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
}}
