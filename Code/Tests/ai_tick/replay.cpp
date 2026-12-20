// [TEMP] [CHOSEN, not recovered] No production override or substitute dispatch.
#include "replay.h"
namespace retail_seam { namespace ai_tick {
using namespace dice::hfe::ai;
bool execute(EntryPlaneAimAt& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryTankMoveToDirection& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryTankTurnTo& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryTurnToMedium& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryPlaneMoveToDirection& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryBoatMoveToDirection& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryHeliAimAt& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryKeyTurretAimAt& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToMedium& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToMediumBoat& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToMediumSoldier& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToObjectMedium& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToObjectMediumBoat& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
bool execute(EntryMoveToObjectMediumSoldier& entry,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return entry.execute(script,bot,ok,done); }
}}
