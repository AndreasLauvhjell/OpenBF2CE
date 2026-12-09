// [CHOSEN, not recovered] openbf2.sv.gunner.spawnprotection 0/1: whether a soldier who sits in a
// vehicle seat gets the armor-invunerable-time spawn protection (ArmorGLComp::isInvunerable).
//
//   1 (default) as retail: a soldier who spawns into a seat cannot be damaged for the first second
//   0 a seated soldier has no spawn protection, so a hit the server confirms also deals its damage
//
// Soldiers on foot and every vehicle keep the retail protection either way. The server decides
// damage, so retail clients are unaffected. Console: Game/Main/OpenBF2Console.cpp (dedicated image);
// operator file: mods/<mod>/settings/openbf2-serversettings.con.
#ifndef GAME_GAMESERVER_GUNNERSPAWNPROTECTION_H
#define GAME_GAMESERVER_GUNNERSPAWNPROTECTION_H

namespace dice {
namespace hfe {
namespace gunner_spawn_protection {

inline bool& enabledStorage()
{
    static bool enabled = true;
    return enabled;
}

// True while seated soldiers keep the retail spawn protection.
inline bool enabled() { return enabledStorage(); }

inline void setEnabled(bool enabled) { enabledStorage() = enabled; }

} // namespace gunner_spawn_protection
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_GUNNERSPAWNPROTECTION_H
