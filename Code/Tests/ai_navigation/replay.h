// [TEMP] [CHOSEN, not recovered] Typed access to real AI navigation and plan bodies.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIBot/BotNavigation.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAAimAt.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPAMoveTo.h"
#include "../../BF2/AI/AIDLL/AI/AIBot/CommunicationAgent.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/CarControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/PlaneControl.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToMedium.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToMediumBoat.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToObjectMedium.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryMoveToObjectMediumBoat.h"
namespace retail_seam { namespace ai_navigation {
bool progress(dice::hfe::ai::BotNavigation&);
bool arrived(dice::hfe::ai::BotNavigation&, float);
bool path(dice::hfe::ai::BotNavigation&, dice::hfe::Vec2&, bool&, bool&, float);
void points(dice::hfe::ai::BotNavigation&);
float average(dice::hfe::ai::BAPAAimAt&);
void sprint(dice::hfe::ai::BAPAMoveTo&, dice::hfe::ai::Bot*, bool, const dice::hfe::Vec3&, unsigned);
void horn(dice::hfe::ai::CommunicationAgent&, dice::hfe::ai::Information*);
int resetPlane(dice::hfe::ai::Bot*, dice::hfe::ai::Information*, dice::hfe::io::PlayerInput*, bool, bool, bool);
int carDirection(dice::hfe::ai::Information*, dice::hfe::ai::IPIControlInfo*, dice::hfe::ai::IPIMobile*,
                 dice::hfe::ai::IPIPhysical*, dice::hfe::io::PlayerInput*, float, float, float, float, float);
bool execute(dice::hfe::ai::EntryMoveToMedium&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToMediumBoat&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToObjectMedium&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool execute(dice::hfe::ai::EntryMoveToObjectMediumBoat&,dice::hfe::ai::BotScript*,dice::hfe::ai::Bot*,bool&,bool&);
bool aimPlane(dice::hfe::ai::Bot*,dice::hfe::ai::Information*,const dice::hfe::Vec3&,float,float,float,
              const dice::hfe::Vec3&,const dice::hfe::Vec3&,const dice::hfe::Vec3&,dice::hfe::io::PlayerInput*);
}}
