// [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, "A bot's weapon key selects once"):
// the state of openbf2.sv.ai.bot.weaponKeyOnce, read by GameLogic::selectWeapon and set by
// Game/Main/OpenBF2BotWeaponKeyConsole.cpp. On unless the console turns it off.

#ifndef GAME_GAMELOGIC_BOTWEAPONKEYONCE_H
#define GAME_GAMELOGIC_BOTWEAPONKEYONCE_H

namespace dice {
namespace hfe {
namespace botweaponkey {

/// The switch itself. True: a bot's select key for an already selected weapon does nothing.
inline bool& once()
{
    static bool value = true;
    return value;
}

} // namespace botweaponkey
} // namespace hfe
} // namespace dice

#endif // GAME_GAMELOGIC_BOTWEAPONKEYONCE_H
