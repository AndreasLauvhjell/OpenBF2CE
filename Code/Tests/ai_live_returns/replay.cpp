// [TEMP] [CHOSEN, not recovered] Typed replay entry points for externally supplied AI objects.
// These call production methods and require their real collaborators; they do not construct
// fake successes or bypass the named frontiers. Compilation alone is not replay acceptance.
#include "../../BF2/AI/AIDLL/AI/AIBot/BotSenses.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIArmament.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPICover.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileDummy.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIMobileReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalDummy.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIUnit.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneMoveToObject.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneRoll.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/HeliControl.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIMain.h"
#include "../../BF2/AI/AIDLL/AI/Main/BotManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/AIRadio.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTimer.h"
#include "../../BF2/AI/AIInterface/BFKnowledge/BFTerrain.h"
namespace dice { namespace hfe { namespace ai {
bool avoidRight(Bot*,float&);
}}}
namespace retail_seam { namespace ai_returns {
using namespace dice::hfe;
using namespace dice::hfe::ai;
void currentTime(IPIArmament& value) { value.IPIArmament::setTime(); }
void currentTime(IPICover& value) { value.IPICover::setTime(); }
void currentTime(IPIMobile& value) { value.IPIMobile::setTime(); }
void currentTime(IPIMobileDummy& value) { value.IPIMobileDummy::setTime(); }
void currentTime(IPIMobileKnown& value) { value.IPIMobileKnown::setTime(); }
void currentTime(IPIMobileReal& value) { value.IPIMobileReal::setTime(); }
void currentTime(IPIPhysicalDummy& value) { value.IPIPhysicalDummy::setTime(); }
void currentTime(IPIPhysicalKnown& value) { value.IPIPhysicalKnown::setTime(); }
void currentTime(IPIPhysicalReal& value) { value.IPIPhysicalReal::setTime(); }
void currentTime(IPIUnit& value) { value.IPIUnit::setTime(); }
bool currentTime(InformationKnown& value) { return value.InformationKnown::setTime(); }
void currentTime(AIRadio& value) { value.setLastUpdateTime(); }
UpdateTimeScalar currentTime(const IBFTimer& value) { return value.getUpdateTime(); }
float terrainSurface(const BFTerrain& value,float x,float z) { return value.BFTerrain::getTerrainAltitude(x,z); }
void sensing(BotSenses& value,const double& slice) { value.updateSensing(slice); }
bool moveToObject(EntryPlaneMoveToObject& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
bool roll(EntryPlaneRoll& value,BotScript* script,Bot* bot,bool& ok,bool& done)
{ return value.execute(script,bot,ok,done); }
int height(Bot* bot,float altitude,const Vec3& rotation) { return HeliControl::gotoHeight(bot,altitude,rotation); }
bool crash(Bot* bot,const Vec3& rotation,float& ground) { return HeliControl::avoidCrash(bot,rotation,ground); }
bool side(Bot* bot,float& clearance) { return avoidRight(bot,clearance); }
void shares(AIMain& value,unsigned bots,unsigned strategic) { value.setAISystemComponentsQuotient(bots,strategic); }
void sensingShares(BotManager& value,unsigned a,unsigned b) { value.setSensingQuotient(a,b); }
void systemShares(BotManager& value,unsigned a,unsigned b,unsigned c) { value.setSystemQuotient(a,b,c); }
}}
