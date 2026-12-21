// [CHOSEN, not recovered] openbf2.water.flowAutoLoad: run <level>/openbf2-water-flow.con when a level loads.
#ifndef PHYSICS_WATERFLOWAUTOLOAD_H
#define PHYSICS_WATERFLOWAUTOLOAD_H

#include <string>

namespace dice {
namespace hfe {
namespace world {
namespace water_flow {

bool autoLoadEnabled();
void setAutoLoadEnabled(bool on);

// Called by GameLogic::load after the level archives are mounted, on the server and on every client.
// Switch off: does nothing (volumes added by hand stay). Switch on: clears the table, then runs
// <levelPath>/openbf2-water-flow.con when it exists (silent when it does not), and prints what was loaded
// to stderr. Same file, same order on every side, so the table is identical.
void autoLoadForLevel(const std::string& levelPath);

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice

#endif
