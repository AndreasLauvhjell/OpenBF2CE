// [INFERRED] Console bindings for LocalProfile and GlobalSettings script properties.
// The method set follows profile scripts and the profile writer; generated binding
// names and active-singleton checks are inferred. Both objects use end-user access.
#include "../Core/BuildConfig.h"

#if !DEDICATED

#include "LocalProfileManager.h"
#include "GlobalSettings.h"
#include "../Core/ConsoleObjectMacro.h"
#include "Main/BF2ClientSeams.h"        // g_localProfileManager, ds:0x987364

#include <string>

namespace dice {
namespace hfe {
namespace {

const char* const kLocalProfileConsoleTag = "game.localprofile";

ILocalProfileManager* localProfiles()
{
    return static_cast<ILocalProfileManager*>(g_localProfileManager);
}

// Each forwarder is the executor body the generator would have emitted: the singleton, then the
// interface call. No guard here - the row's active check is what keeps the executor away from a
// missing singleton.
void consoleProfileSetName(const std::string& value)        { localProfiles()->setName(value); }
void consoleProfileSetNick(const std::string& value)        { localProfiles()->setNick(value); }
void consoleProfileSetGamespyNick(const std::string& value) { localProfiles()->setGamespyNick(value); }
void consoleProfileSetEmail(const std::string& value)       { localProfiles()->setEmail(value); }

// saveCurrentProfile writes the password through PasswordCodec::encode, so the script's single
// argument is always the encoded form and the manager's second parameter is the "this text is
// encoded" flag it decodes on.
void consoleProfileSetPassword(const std::string& value)    { localProfiles()->setPassword(value, true); }

void consoleProfileSetTotalPlayedTime(float value)          { localProfiles()->setTotalPlayedTime(value); }
void consoleProfileSetNumTimesLoggedIn(int value)           { localProfiles()->setNumTimesLoggedIn(value); }

void consoleProfileAddDemoBookmark(const std::string& field00, const std::string& field1c,
                                   const std::string& field38, const std::string& field54)
{
    localProfiles()->addDemoBookmark(field00, field1c, field38, field54);
}

// Global.con holds the default profile selection and name prefix at the profiles root.
IGlobalSettings* globalSettings()
{
    return static_cast<IGlobalSettings*>(g_globalSettings);
}

// The interface takes these by value, as the retail setters do (retn 1Ch).
void consoleGlobalSetDefaultUser(const std::string& value) { globalSettings()->setDefaultUser(value); }
void consoleGlobalSetNamePrefix(const std::string& value)  { globalSettings()->setNamePrefix(value); }

} // namespace

// : SetConsoleClassDefaults("LocalProfile", access 1, category 0). Console dispatch is
// case-insensitive, so the scripts' exact spelling does not matter.
BF2_CONSOLE_OBJECT("LocalProfile", 1, 0)

// BF2.exe 0x00412043, 0x004120C0, 0x00412137.
BF2_CONSOLE_PROPERTY_FN_VALUE(setName, std::string, g_localProfileManager != 0,
                        localProfiles()->getName(), consoleProfileSetName, kLocalProfileConsoleTag)
// BF2.exe 0x004121AC, 0x00412229, 0x004122A3.
BF2_CONSOLE_PROPERTY_FN_VALUE(setNick, std::string, g_localProfileManager != 0,
                        localProfiles()->getNick(), consoleProfileSetNick, kLocalProfileConsoleTag)
// BF2.exe 0x00412318, 0x00412395, 0x0041240F.
BF2_CONSOLE_PROPERTY_FN_VALUE(setGamespyNick, std::string, g_localProfileManager != 0,
                        localProfiles()->getGamespyNick(), consoleProfileSetGamespyNick, kLocalProfileConsoleTag)
// BF2.exe 0x00412484, 0x00412501, 0x0041250D, 0x00412587.
BF2_CONSOLE_PROPERTY_FN_VALUE(setEmail, std::string, g_localProfileManager != 0,
                        localProfiles()->getEmail(), consoleProfileSetEmail, kLocalProfileConsoleTag)
// BF2.exe 0x004125FC, 0x0041267C, 0x004126BD.
BF2_CONSOLE_PROPERTY_SETONLY_REQUIRED_VALUE(setPassword, std::string, g_localProfileManager != 0,
                                     consoleProfileSetPassword, kLocalProfileConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setTotalPlayedTime, consoleProfileSetTotalPlayedTime,
                            g_localProfileManager != 0, float, kLocalProfileConsoleTag)
// BF2.exe 0x00412732, 0x004127A3, 0x004127F0.
BF2_CONSOLE_PROPERTY_FN(setNumTimesLoggedIn, int, g_localProfileManager != 0,
                        localProfiles()->getNumTimesLoggedIn(), consoleProfileSetNumTimesLoggedIn, kLocalProfileConsoleTag)
// BF2.exe constructor 0x412839, executor 0x41288C, gate 0x412501: the manager's +0x40 Boolean result.
// BF2.exe 0x00412839, 0x0041288C.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(save, localProfiles()->saveCurrentProfile, bool,
                                g_localProfileManager != 0, kLocalProfileConsoleTag)
// BF2.exe 0x412978 owns the four strings before dispatching +0xA4 by reference.
BF2_CONSOLE_METHOD_4_VALUE_ACTIVE(addDemoBookmark, consoleProfileAddDemoBookmark,
                     g_localProfileManager != 0,
                     std::string, std::string, std::string, std::string, kLocalProfileConsoleTag)

// : SetConsoleClassDefaults("GlobalSettings", access 1, category 0). Both objects share
// one binding list, as HeightmapConsole.cpp's pair does, so one registration covers them.
BF2_CONSOLE_OBJECT("GlobalSettings", 1, 0)

// BF2.exe 0x424C6B/0x424DAC capture the string before the void flag and by-value call.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setDefaultUser, consoleGlobalSetDefaultUser,
                            g_globalSettings != 0, std::string, kLocalProfileConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setNamePrefix, consoleGlobalSetNamePrefix,
                            g_globalSettings != 0, std::string, kLocalProfileConsoleTag)

// Handed to the console registry by ModuleGame::init (Core/ModuleRegistry.cpp), which is the module
// that registers the LocalProfileManager class and singleton in the first place. The list carries
// both objects.
ConsoleObjectList& localProfileConsoleObjects()
{
    return consoleBindingList(kLocalProfileConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !dedicated
