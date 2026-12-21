// [CHOSEN, not recovered] OpenBF2 client frame cap default. Console (client, openbf2 object; bound in
// Game/Main/OpenBF2Console.cpp):
//   openbf2.game.frameCapMin <fps>  the default frame cap is the higher of this value and the video mode's
//                                   refresh rate. 120 (default); 0 = use only the refresh rate. A cap set with
//                                   game.lockFps / vars.lockFps is kept as given (BF2Engine.cpp).
#ifndef GAME_MAIN_FRAMECAPSETTINGS_H
#define GAME_MAIN_FRAMECAPSETTINGS_H

namespace dice {
namespace hfe {
namespace frame_cap_settings {

// The minimum default frame cap in fps, 0..1000 (default 120).
int  frameCapMin();
// Stores the value clamped to 0..1000.
void setFrameCapMin(int fps);

} // namespace frame_cap_settings
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_FRAMECAPSETTINGS_H
