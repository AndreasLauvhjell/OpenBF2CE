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

void browse(const std::string& source);
bool browsing();
bool serversPending();
bool serverList(std::vector<modernmenu::ServerRow>& out, long long& revision);
void joinListed(const modernmenu::ServerRow& server, const std::string& password);
void setFavourite(const modernmenu::ServerRow& server, bool favourite);
bool serverDetails(const modernmenu::ServerRow& server, std::vector<modernmenu::StatLine>& lines,
                   std::vector<std::vector<std::string>>& players, std::string& mapImage);
std::vector<modernmenu::BoardCategory> leaderboardCategories();
bool leaderboard(int category, int board, int position, modernmenu::BoardPage& out, std::string& reason);
// The row of one player on a board; pid 0 is the own account.
bool leaderboardPlace(int category, int board, int pid, modernmenu::BoardRow& out);
bool readGameFile(const std::string& path, std::string& data);

// ModernMenuPlay.cpp
std::vector<modernmenu::MapChoice> maps(const std::string& mode, bool bots);
modernmenu::GameSetup gameSetupDefaults();
std::string createGame(const modernmenu::GameSetup& setup);
std::string instantBattle();
std::string startBattle(const std::string& map, float skill);
std::string namePrefix();
void setNamePrefix(const std::string& prefix);
std::vector<modernmenu::Army> armies();
void resetSettings(const std::string& group);
bool deleteProfile(int index);
void clearHistory();
bool autoReady();
modernmenu::LoadingInfo loadingInfo();
// Why the game threw the player back to the menu; empty when there is nothing to tell.
bool disconnectReason(std::string& out);
// +joinServer, +hostServer and +playNow of the command line, run once after the login.
void runLaunchRequest();

std::vector<modernmenu::ProfileRow> profiles();
bool login(int index, const std::string& password, bool remember);
bool createProfile(const std::string& name);
void logOut();

bool playerStats(int pid, modernmenu::StatTable& out, std::string& reason);

// ModernMenuExtras.cpp
std::vector<modernmenu::BindingRow> bindingRows();
std::string captureBinding(const std::string& map, int input, bool negative, bool alternate);
void resetControls();
std::string loginOnline(const std::string& id, const std::string& password, bool remember);
std::string createOnlineAccount(const std::string& nick, const std::string& email, const std::string& password,
                                const std::string& country, bool remember);
std::vector<modernmenu::ListItem> demos();
void playDemo(int id);
void deleteDemo(int id);
std::vector<modernmenu::ListItem> bookmarks();
std::string downloadBookmark(int id);
void removeBookmark(int id);
std::string downloadStatus();
void cancelDownload();
std::vector<modernmenu::Choice> countries();
// The game's text for a localisation key, or fallback when there is none.
std::string localised(const std::string& key, const std::string& fallback);
bool micTest(bool on);
float micLevel();
std::vector<modernmenu::ListItem> mods();
void activateMod(int id);
void modHomepage(int id);
bool unlocks(int pid, std::vector<modernmenu::ListItem>& out, int& available, std::string& reason);
bool searchPlayers(const std::string& name, std::vector<modernmenu::ListItem>& out, std::string& reason);
std::string unlock(int id);
bool awards(int pid, modernmenu::AwardSet& out, std::string& reason);

// The control map chosen on the controls page ("InfantryPlayerInputControlMap"...).
const std::string& controlMapName();
void setControlMapName(const std::string& name);

// Selects the edit copy ("_" + name) of the chosen control map for the lifetime of the object, the
// way the Flash natives do. valid() is false when the map does not exist.
class EditedControlMap
{
public:
    EditedControlMap();
    ~EditedControlMap();
    bool valid() const { return m_valid; }

private:
    std::string m_previous;
    bool        m_valid;
};

} } } }

#endif
