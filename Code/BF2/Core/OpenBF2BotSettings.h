// [CHOSEN, not recovered] Personal mod: bot setting keys kept in the engine's settings repository.

#ifndef CORE_OPENBF2BOTSETTINGS_H
#define CORE_OPENBF2BOTSETTINGS_H

namespace dice {
namespace hfe {

// Bool, default true. False filters the names listed in AI/BotNamesNsfw.ai out of the bot name
// roster. Written by openbf2.sv.ai.allowNsfwBots (Game/Main/OpenBF2BotConsole.cpp), read by
// GameLogic::load.
static const char* const kAllowNsfwBotsSetting = "openbf2AllowNsfwBots";

// Bool, true only while GameLogic::load runs AI/BotNamesNsfw.ai for that filter:
// AISettings::addBotName then removes the name.
static const char* const kFilterBotNamesSetting = "openbf2FilterBotNames";

// Strings, the faction names of the current level (gameLogic.setTeamName). Written by
// GameLogic::setTeamName, read by BotProfileManager.
static const char* const kTeam1NameSetting = "openbf2Team1Name";
static const char* const kTeam2NameSetting = "openbf2Team2Name";

} // namespace hfe
} // namespace dice

#endif // CORE_OPENBF2BOTSETTINGS_H
