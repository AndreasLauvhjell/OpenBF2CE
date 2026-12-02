// [CHOSEN, not recovered] OpenBF2 client radio message volume. Console (client, openbf2 object; bound in
// Game/Main/OpenBF2Console.cpp):
//   openbf2.audio.radioVolume <0-100>  scales the radio message voice and its filter sound on top of the
//                                      effects volume and the mod's messages.setVolumes radio value.
//                                      100 (default) = retail loudness, 0 = silent.
// The value lives in this module, not in VoiceMessages, so the retail VoiceMessages layout is unchanged.
#ifndef GAME_MAIN_RADIOVOLUMESETTINGS_H
#define GAME_MAIN_RADIOVOLUMESETTINGS_H

namespace dice {
namespace hfe {
namespace radio_volume_settings {

// The player's radio volume, 0-100 (default 100).
int  radioVolume();
// Stores the clamped value and re-applies it to the running VoiceMessages, if any.
void setRadioVolume(int percent);
// The player's scale as a factor in [0, 1]. VoiceMessages::setVolumes multiplies it into the mod value.
float radioScale();

} // namespace radio_volume_settings
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_RADIOVOLUMESETTINGS_H
