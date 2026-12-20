// [CHOSEN, not recovered] Runs the active mod's optional client settings file.
// File: <GSModDirectory>/settings/openbf2-clientsettings.con (a loose file, not in a zip, so it is not
// part of the content check). Each line is a console command, for example openbf2.fineMouse 0.
// It runs once after Init.con and again after every level load, so the file wins over values typed in
// the console and over the OPENBF2_* environment variables. A missing file is not an error.
#ifndef GAME_MAIN_CLIENTSETTINGSFILE_H
#define GAME_MAIN_CLIENTSETTINGSFILE_H

namespace dice {
namespace hfe {
namespace client_settings_file {

// Runs the file when it exists. Does nothing in the dedicated server image.
void run();

} // namespace client_settings_file
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_CLIENTSETTINGSFILE_H
