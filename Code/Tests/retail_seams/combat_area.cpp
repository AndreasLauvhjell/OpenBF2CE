// [TEMP] [CHOSEN, not recovered] Forward to the production file-local helpers.
#include "../../BF2/Game/GameLogic/GameLogicConsole.cpp"
#include "combat_area.h"
#include "squad_console.h"
namespace retail_seam {
dice::hfe::CombatArea* activeCombatArea() { return dice::hfe::CAM_acc_active(); }
dice::hfe::SquadManager* serverSquadManager() { return dice::hfe::getServerSquadManager(); }
}
