// [CHOSEN, not recovered] Runs the active mod's optional client settings file after a level load.
// File: <GSModDirectory>/settings/openbf2settings.con (loose, not in a zip). Each line is a console command,
// e.g. `openbf2.audio.radioVolume 60`. A missing file is not an error. The file wins over values typed in the
// console earlier, because it runs again on every level load (settings registry rule).
#ifndef GAME_MAIN_CLIENTSETTINGSFILE_H
#define GAME_MAIN_CLIENTSETTINGSFILE_H

namespace dice {
namespace hfe {
namespace client_settings_file {

// Runs the file when it exists. Relative-path mode is restored afterwards.
void run();

} // namespace client_settings_file
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_CLIENTSETTINGSFILE_H
