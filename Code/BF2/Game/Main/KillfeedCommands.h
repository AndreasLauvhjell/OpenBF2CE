// [CHOSEN, not recovered] OpenBF2 client kill feed console commands (openbf2.hud.killfeed.testlines and
// .reloadlexicon). Not in retail. Client only.

#ifndef GAME_MAIN_KILLFEEDCOMMANDS_H
#define GAME_MAIN_KILLFEEDCOMMANDS_H

#include <string>

namespace dice {
namespace hfe {

// Reads the lexicon files again, in the order of BF2Engine::initLocalization (BF2Engine.cpp). The table is
// left unchanged when no file is found or a file is not UTF-16LE. report says what happened.
bool reloadLocalization(std::string& report);

namespace hud {
// Shows one page (1-4) of sample kill feed lines on the local HUD (BF2HudManagerGameLogicEvents.cpp).
// Nothing is sent or counted. Returns what to print in the console.
std::string showKillfeedTestPage(int page);
} // namespace hud

} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_KILLFEEDCOMMANDS_H
