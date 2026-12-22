// [CHOSEN, not recovered] Personal mod: the bot aircraft sortie log of the dedicated server. No retail
// image has it. It writes "[AI plane]" lines to stderr; every line carries p= (player id, the [EV]
// p= space) and t= (server clock seconds). The line formats are listed in OpenBF2AiPlaneSortieLog.cpp.
//
// The sorties follow the engine events GameServer already posts (ECGame 9 enter vehicle, ECGame 11
// exit vehicle, ECGameLogic 3 KilledBy), one explicit call from GameLogicDamage::serverGiveDamage at
// the VehicleDestroyed script event and one per-frame call from GameServer::update (clock + 1 Hz
// samples). Dedicated server image only. Logging only: nothing here changes game state. Switch:
// openbf2.sv.ailog.plane (default 0).

#ifndef GAME_MAIN_OPENBF2AIPLANESORTIELOG_H
#define GAME_MAIN_OPENBF2AIPLANESORTIELOG_H

#include <list>

namespace dice {
namespace hfe {

namespace world { class IObject; class IPlayer; }

/// Registers the sortie log's event listener and publishes the sortie block for the AIDLL.
/// Called by the GameServer constructor; repeated calls are harmless.
void openbf2PlaneSortieLogInstall();

/// Ends every open sortie as "left" and unregisters the listener. Called by GameServer::shutdown.
void openbf2PlaneSortieLogUninstall();

/// Once per server frame (GameServer::update): publishes the clock for the AIDLL lines and runs the
/// 1 Hz samples (crash snapshot ring, airborne time and speeds, near misses).
void openbf2PlaneSortieLogUpdate();

/// openbf2.sv.ailog.plane: false silences every [AI plane] line (counting goes on).
void openbf2PlaneSortieLogSetEnabled(bool enabled);
bool openbf2PlaneSortieLogEnabled();

/// A vehicle just died in serverGiveDamage (the VehicleDestroyed script event). `vehicle` is the
/// damaged object's armor owner, `attacker`, `sourceObject`, `weapon` and `material` are
/// serverGiveDamage's arguments, `victims` the seat players it is about to kill and `victimsKilled`
/// false when a team kill that is not allowed spares them. Logs jetDestroyed for a jet and ends its
/// bot pilot's sortie when the pilot dies with it.
void openbf2PlaneSortieVehicleDied(world::IObject* vehicle, world::IPlayer* attacker,
                                   world::IObject* sourceObject, world::IObject* weapon, int material,
                                   const std::list<world::IPlayer*>& victims, bool victimsKilled);

} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_OPENBF2AIPLANESORTIELOG_H
