// [CHOSEN, not recovered] Modern menu: settings, server browser, profiles and statistics, read and
// written through the same engine interfaces the Flash pages use.
#ifndef MENU_MODERN_DATA_H
#define MENU_MODERN_DATA_H

#include "ModernMenuUi.h"

namespace dice { namespace hfe { namespace modern { namespace data {

void beginSettings(const std::string& group);
bool loadSetting(const std::string& key, modernmenu::Setting& out);
void storeSetting(const std::string& key, const std::string& value);
std::string applySettings(const std::string& group);
void videoPreset(int scheme);

void browse(bool lan);
bool browsing();
bool serverList(std::vector<modernmenu::ServerRow>& out, long long& revision);
void joinListed(const modernmenu::ServerRow& server, const std::string& password);

std::vector<modernmenu::ProfileRow> profiles();
bool login(int index, const std::string& password);
bool createProfile(const std::string& name);
void logOut();

bool playerStats(modernmenu::StatTable& out, std::string& reason);

} } } }

#endif
