// [CHOSEN, not recovered] OpenBF2 server player name length. Console (dedicated server, openbf2 object; bound
// in Game/Main/OpenBF2Console.cpp):
//   openbf2.sv.maxPlayerNameLength <1-31>  names longer than this are cut when a player is created.
//                                          31 (default) is the retail fix, 23 is the retail value. The
//                                          protocol field holds 31 characters, so the value cannot go higher.
#ifndef GAME_GAMESERVER_PLAYERNAMESETTINGS_H
#define GAME_GAMESERVER_PLAYERNAMESETTINGS_H

namespace dice {
namespace hfe {
namespace player_name_settings {

// The longest player name the server keeps, 1..31 (default 31).
int  maxPlayerNameLength();
// Stores the value clamped to 1..31.
void setMaxPlayerNameLength(int length);

} // namespace player_name_settings
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_PLAYERNAMESETTINGS_H
