// [CHOSEN, not recovered] The active mod's client settings file and the settings the menu stores in it.
//
// File: <GSModDirectory>/settings/openbf2-clientsettings.con (a loose file, not in a zip, so it is not
// part of the content check). Each line is a console command, for example openbf2.fineMouse 0.
// It runs once after Init.con and again after every level load, so the file wins over values typed in
// the console and over the OPENBF2_* environment variables. A missing file is not an error.
//
// The menu changes only the line of the setting it stores; every other line stays as it is.
#ifndef GAME_MAIN_CLIENTSETTINGSFILE_H
#define GAME_MAIN_CLIENTSETTINGSFILE_H

#include <string>

namespace dice {
namespace hfe {
namespace client_settings_file {

// Runs the file when it exists. Does nothing in the dedicated server image.
void run();

// Current value of "openbf2.<name>" as the console prints it; empty for a name that is not a menu
// setting.
std::string menuValue(const std::string& name);

// Sets "openbf2.<name>" and stores the line in openbf2-clientsettings.con. False for a name that is
// not a menu setting, a value with a line break, or a file that cannot be written.
bool setMenuValue(const std::string& name, const std::string& value);

} // namespace client_settings_file
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_CLIENTSETTINGSFILE_H
