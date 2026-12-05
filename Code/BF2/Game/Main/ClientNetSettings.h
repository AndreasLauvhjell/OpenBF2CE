// [CHOSEN, not recovered] OpenBF2 client network settings. No retail image has them; own-use change,
// no upstream issue yet.
//
// Console (client, openbf2 object; bound in Game/Main/OpenBF2Console.cpp):
//   openbf2.effects.bloodSync <0|1|2>  blood and flinch for the local player's hits on remote
//                                      soldiers. 0 = retail: at once, tested against the soldier's
//                                      tick position (1-2 ticks ahead of the drawn model). 1 = at
//                                      once, tested against the drawn model. 2 (default) = tested
//                                      against the drawn model and held until the server confirms
//                                      the hit: with an OpenBF2 server (CAP_HIT_DETAILS) the
//                                      server's hit point is put on the drawn model; otherwise the
//                                      local hit plays on the hit bit. Teammate hits are held
//                                      only when the server sends their details
//                                      (CAP_TEAM_HIT_DETAILS), else they play at once. Without
//                                      hit details, 2 acts like 1 when the server has
//                                      sv.hitIndicator off. With CAP_OTHERS_HIT_DETAILS
//                                      (openbf2.sv.hitDetailsToOthers) 2 also shows other shooters'
//                                      hits only from the server's details.
#ifndef GAME_MAIN_CLIENTNETSETTINGS_H
#define GAME_MAIN_CLIENTNETSETTINGS_H

namespace dice {
namespace hfe {
namespace client_net_settings {

// openbf2.effects.bloodSync: 0 retail, 1 drawn model at once, 2 drawn model after server confirmation.
// Values outside 0..2 are clamped.
int   bloodSync();
void  setBloodSync(int mode);

} // namespace client_net_settings
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_CLIENTNETSETTINGS_H
