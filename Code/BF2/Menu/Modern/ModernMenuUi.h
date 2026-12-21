// [CHOSEN, not recovered] Modern menu: the border between the engine and the RmlUi layer.
//
// The engine side (ModernMenuBridge.cpp) is C++14 and knows the game. The UI side
// (ModernMenuUi.cpp, ModernMenuRenderer.cpp) is C++17 (RmlUi needs it) and knows only this header.
// Keep engine types out of this file.
#ifndef MENU_MODERN_UI_H
#define MENU_MODERN_UI_H

#include <string>
#include <vector>

namespace modernmenu {

struct RoundPlayer
{
    std::string name;
    int         score = 0;
    int         kills = 0;
    int         deaths = 0;
    int         teamScore = 0;
    bool        commander = false;
    bool        local = false;
};

struct RoundTeam
{
    std::string              name;
    std::vector<RoundPlayer> players;                  // best first
};

// One of the best players of the round, and the best player of a kit or a vehicle class.
struct RoundTopPlayer
{
    std::string name;
    int         combat = 0;
    int         teamwork = 0;
    int         command = 0;
};

struct RoundLeader
{
    std::string name;                                  // empty when nobody scored
    int         score = 0;
};

struct RoundResult
{
    std::string mapName;
    int         winner = 0;                            // 0 draw, 1 or 2
    RoundTeam   teams[2];
    std::string mode;
    std::vector<RoundTopPlayer> topPlayers;
    RoundLeader kitLeaders[7];
    RoundLeader vehicleLeaders[7];
};

// A setting of the game. choices is filled for a setting with a fixed list of values.
struct Choice
{
    std::string value;
    std::string label;
};

struct Setting
{
    std::string         value;
    std::vector<Choice> choices;
};

struct ServerRow
{
    std::string name;
    std::string map;
    std::string mode;
    std::string address;
    int         players = 0;
    int         maxPlayers = 0;
    int         ping = 0;
    int         queryPort = 0;
    int         hostPort = 0;
    bool        password = false;
    bool        favourite = false;
    std::string mod;                                   // empty until the server answers
    int         mapSize = 0;
    // What the retail menu can filter on.
    bool        ranked = false;
    bool        dedicated = false;
    bool        punkbuster = false;
    bool        voip = false;
    bool        bots = false;
    bool        pure = false;
    bool        autoRecord = false;
    bool        sameVersion = true;                    // the version of this client
    bool        sameMod = true;                        // the mod that runs now
    bool        noVehicles = false;                    // known after the server answered
};

struct ProfileRow
{
    int         index = 0;
    std::string name;
    bool        online = false;                        // needs its password
    std::string password;                              // saved with the profile, may be empty
};

struct StatLine
{
    std::string label;
    std::string value;
};

// One of the four "most played" tiles. image is "game:<file>".
struct StatTile
{
    std::string title, name, image, time;
};

// A row of an army, map, weapon, vehicle or kit list; image may be empty.
struct StatRow
{
    std::string              image;
    std::vector<std::string> cells;
};

// Everything the kit info and statistics pages show about one player.
struct StatTable
{
    std::string           nick, rankName, rankImage, nextRankName, nextRankImage;
    float                 rankProgress = -1.0f;        // 0..1 towards the next rank; below 0: unknown
    std::vector<StatLine> personal, globals, teamwork, combat;
    std::string           opponent, opponentRank, victim, victimRank;
    int                   opponentKills = 0, victimKills = 0;
    std::vector<StatTile> tiles;
    std::vector<StatRow>  armies;                      // name, time, wins, losses
    std::vector<StatRow>  maps;                        // name, time, wins, losses
    std::vector<StatRow>  weapons;                     // name, kills, deaths, accuracy, k/d, time
    std::vector<StatRow>  vehicles;                    // name, kills, road kills, deaths, k/d, time
    std::vector<StatRow>  kits;                        // name, kills, deaths, k/d, time
    std::string           accuracy;                    // overall
};

struct BoardInfo
{
    int         id = 0;
    std::string name, description;
};

struct BoardCategory
{
    std::string            name;
    std::vector<BoardInfo> boards;
};

struct BoardRow
{
    int                      position = 0, pid = 0;
    std::string              nick, flag, rank;         // flag and rank are "game:<file>"
    std::vector<std::string> values;
};

// Up to twenty places of one leaderboard.
struct BoardPage
{
    std::vector<BoardRow>    rows;
    std::vector<std::string> headers;                  // one per value of a row
    int                      total = 0;
    std::string              updated;
    int                      ownPid = 0, ownPosition = 0;
};

// type 0 medal, 1 badge (with levels), 2 ribbon.
struct AwardEntry
{
    int         id = 0, type = 0, level = 0;
    bool        owned = false;
    std::string name, description, image, lockedImage, lastDate, firstDate;
};

struct AwardSet
{
    std::vector<AwardEntry> latest, medals, badges, ribbons;   // latest: newest first
};

// A weapon or tool of a kit. image is "game:<file>".
struct KitItem
{
    std::string id;                                    // object template name
    std::string name;
    std::string description;
    std::string image;
    bool        unlock = false;                        // earned, not part of the basic kit
    int         damage = 0, accuracy = 0, rateOfFire = 0;   // 1..5 from weaponStats.con, 0 unknown
};

struct Kit
{
    std::string          name;
    std::string          description;
    std::vector<KitItem> items;
};

// A team of the game with its seven kits. id is the number in the soldier picture names.
struct Army
{
    int              id = 0;
    std::string      name;
    std::vector<Kit> kits;
};

// One action on the key binding page. negative is the second direction of an axis (left, back, down).
struct BindingRow
{
    int         input = 0;
    bool        negative = false;
    std::string label;
    std::string map;                                   // the control map that holds the action
    std::string section;
    int         column = 0;                            // 0..2 on the page
    std::string primary;                               // empty: not bound
    std::string alternate;
};

// A row of a demo, bookmark, mod, unlock or award list. id is what the action commands take.
struct ListItem
{
    int                      id = 0;
    std::vector<std::string> columns;
    bool                     enabled = true;           // the row's action can be used
    bool                     extra = false;            // demos: none; mods: has a home page
    std::string              image;                    // "game:<file of the game>", may be empty
};

// A frame of a movie that the renderer plugin plays. u and v bound the picture inside the texture.
struct VideoFrame
{
    void* texture = nullptr;                           // IDirect3DTexture9*
    int   width = 0;
    int   height = 0;
    float u = 1.0f;
    float v = 1.0f;
};

// A level that a new game can be played on. size is the player count of this layout of the map.
struct MapChoice
{
    std::string path;                                  // level directory
    std::string name;
    int         size = 0;
    std::string description;
    std::string image;                                 // "game:<file>", may be empty
};

// One map of the rotation of a hosted game.
struct RotationEntry
{
    std::string path;                                  // level directory
    std::string mode;                                  // "gpm_cq" or "gpm_coop"
    int         size = 16;
};

// A game hosted on this computer. mode is "gpm_cq" or "gpm_coop".
struct GameSetup
{
    std::string mode = "gpm_cq";
    std::string map;
    int         mapSize = 16;
    bool        bots = false;                          // false: a LAN server for players
    float       botSkill = 0.0f;                       // 0, 0.6 or 1
    int         botCount = 16;
    std::string serverName;
    std::string password;
    int         maxPlayers = 16;
    int         roundsPerMap = 1;
    int         timeLimit = 0;                         // minutes, 0 = none
    int         ticketRatio = 100;
    int         spawnTime = 15;
    int         teamRatio = 100;
    bool        friendlyFire = true;
    bool        autoBalance = true;
    bool        infantryOnly = false;
    int         reviveTime = 15;                       // seconds
    std::vector<RotationEntry> rotation;               // empty: map / mode / mapSize only
};

// What the loading screen says about the level.
struct LoadingInfo
{
    std::string map;
    std::string mode;
    std::string description;
    std::string image;                                 // "game:<file>", may be empty
    std::string welcome;                               // the server's welcome message
};

// What the pages can ask of the game. Implemented by the engine side.
class Backend
{
public:
    virtual ~Backend() {}

    // Actions (all of them are queued as menu events, nothing runs inside a UI callback).
    virtual void quit() = 0;
    virtual void resumeGame() = 0;
    virtual void leaveGame() = 0;
    virtual void joinServer(const std::string& address, int port, const std::string& password) = 0;
    virtual void useClassicMenu() = 0;

    // Games on this computer. createGame and instantBattle return a line for the player when the
    // game cannot be started (empty: started).
    virtual std::vector<MapChoice> maps(const std::string& mode, bool bots) = 0;
    virtual GameSetup gameSetupDefaults() = 0;
    virtual std::string createGame(const GameSetup& setup) = 0;
    virtual std::string instantBattle() = 0;
    // The "Instant battle" page: a map of 16 players against bots. skill 0, 0.6 or 1.
    virtual std::string startBattle(const std::string& map, float skill) = 0;

    virtual bool deleteProfile(int index) = 0;
    virtual void clearHistory() = 0;
    virtual bool autoReady() = 0;                      // join the round without the button
    virtual LoadingInfo loadingInfo() = 0;

    // Data.
    virtual bool isGameRunning() = 0;
    virtual std::string playerName() = 0;
    virtual std::string version() = 0;                 // "1.5.3153-802.0"
    // The text in front of the player name ("PREFIX" on the login page).
    virtual std::string namePrefix() = 0;
    virtual void setNamePrefix(const std::string& prefix) = 0;
    virtual std::vector<Army> armies() = 0;
    virtual bool popMessage(std::string& out) = 0;
    virtual float loadingProgress() = 0;               // 0..1
    virtual std::string loadingFile() = 0;
    virtual std::string serverName() = 0;
    virtual RoundResult roundResult() = 0;

    // The Join button of the loading screen.
    virtual bool canJoinGame() = 0;
    virtual void joinGame() = 0;

    // Settings. group is "video", "audio", "game" or "controls"; key is "group.name".
    // beginSettings drops values that were not applied. applySettings saves the profile and returns
    // a line for the player (empty: nothing to say).
    virtual void beginSettings(const std::string& group) = 0;
    virtual bool loadSetting(const std::string& key, Setting& out) = 0;
    virtual void storeSetting(const std::string& key, const std::string& value) = 0;
    virtual std::string applySettings(const std::string& group) = 0;
    virtual void videoPreset(int scheme) = 0;          // 0 low, 1 medium, 2 high
    virtual void resetSettings(const std::string& group) = 0;   // the game defaults of one page

    // Key bindings of the control map chosen with the setting controls.map. captureBinding blocks
    // until the player presses a key (at most 10 seconds); it returns a line for the player.
    virtual std::vector<BindingRow> bindingRows() = 0;
    virtual std::string captureBinding(const std::string& map, int input, bool negative, bool alternate) = 0;
    virtual void resetControls() = 0;                  // all maps back to the game defaults

    // Online accounts. An empty answer means success.
    virtual std::string loginOnline(const std::string& id, const std::string& password, bool remember) = 0;
    virtual std::string createOnlineAccount(const std::string& nick, const std::string& email,
                                            const std::string& password, const std::string& country,
                                            bool remember) = 0;

    // Countries of the create account page: value = two letter code, label = name. An entry with an
    // empty value separates the four pinned countries from the alphabetical list.
    virtual std::vector<Choice> countries() = 0;

    // The voice chat microphone test: the player hears the own voice; micLevel is the capture level
    // from 0 to 1. micTest returns whether a test runs now.
    virtual bool micTest(bool on) = 0;
    virtual float micLevel() = 0;

    // Recorded demos, and the bookmarks of demos that a server offered for download.
    virtual std::vector<ListItem> demos() = 0;
    virtual void playDemo(int id) = 0;
    virtual void deleteDemo(int id) = 0;
    virtual std::vector<ListItem> bookmarks() = 0;
    virtual std::string downloadBookmark(int id) = 0;
    virtual void removeBookmark(int id) = 0;
    virtual std::string downloadStatus() = 0;          // empty: no download
    virtual void cancelDownload() = 0;

    virtual std::vector<ListItem> mods() = 0;
    virtual void activateMod(int id) = 0;              // the game restarts
    virtual void modHomepage(int id) = 0;

    // Unlocks and awards of the logged in online account. False: reason says why.
    virtual bool unlocks(int pid, std::vector<ListItem>& out, int& available, std::string& reason) = 0;
    // Online accounts whose name matches (the statistics server search). id: the profile id.
    virtual bool searchPlayers(const std::string& name, std::vector<ListItem>& out, std::string& reason) = 0;
    virtual std::string unlock(int id) = 0;
    virtual bool awards(int pid, AwardSet& out, std::string& reason) = 0;   // pid 0: the own account

    // Server browser. serverList copies the rows when they changed since revision.
    virtual void browse(const std::string& source) = 0;   // inet, lan, history or favourites
    virtual bool browsing() = 0;
    virtual bool serversPending() = 0;                    // saved servers still to be asked
    virtual bool serverList(std::vector<ServerRow>& out, long long& revision) = 0;
    virtual void joinListed(const ServerRow& server, const std::string& password) = 0;
    // Favourite servers are saved in the profile.
    virtual void setFavourite(const ServerRow& server, bool favourite) = 0;
    // Asks the server itself (waits for the answer). players: name, team, score, deaths.
    virtual bool serverDetails(const ServerRow& server, std::vector<StatLine>& lines,
                               std::vector<std::vector<std::string>>& players, std::string& mapImage) = 0;

    // Profiles.
    virtual bool loggedIn() = 0;
    virtual std::vector<ProfileRow> profiles() = 0;
    // remember: keep the password of an online profile in the profile, or forget it.
    virtual bool login(int index, const std::string& password, bool remember) = 0;
    virtual bool createProfile(const std::string& name) = 0;
    virtual void logOut() = 0;

    // Statistics of the logged in online account. False: reason says why.
    virtual bool playerStats(int pid, StatTable& out, std::string& reason) = 0;
    // One board of the statistics server: 0 overall, 2 commander, 3 teamwork (top 20).
    // columns: place, name, score, time; image: the rank icon.
    virtual std::vector<BoardCategory> leaderboardCategories() = 0;
    virtual bool leaderboard(int category, int board, int position, BoardPage& out, std::string& reason) = 0;
    // The row of one player on a board; pid 0 is the own account.
    virtual bool leaderboardPlace(int category, int board, int pid, BoardRow& out) { return false; }
    // openbf2.menu.leaderboardScroll: one list that grows while it is scrolled, instead of pages.
    virtual bool leaderboardScroll() { return true; }
    // openbf2.menu.creditsPhotoSeconds: the time between two new photos in the credits. The movie
    // counts six of its timer ticks, 0.8 seconds.
    virtual float creditsPhotoSeconds() { return 0.8f; }

    // A file from the game's search paths and archives, for "game:" image sources.
    virtual bool readGameFile(const std::string& path, std::string& data) = 0;

    // A menu sound by its name in MenuSounds.con.
    virtual void playSound(const std::string& name) = 0;
    // The game's text for a localisation key, or fallback when there is none.
    virtual std::string gameText(const std::string& key, const std::string& fallback) { return fallback; }
    // The retail menu movie. False when there is none.
    virtual bool gameVideoFrame(VideoFrame& out) = 0;

    virtual void log(const std::string& line) = 0;
};

enum class Page { MainMenu, Loading, EndOfRound };

class Ui
{
public:
    // Each page directory may hold mainmenu.rml, loading.rml, endofround.rml and their style sheets; a
    // file in an earlier directory wins. What no directory has comes from the game's own file system
    // as ModernMenu/<name> (a mounted client zip). No directories at all = zip only.
    // Returns null when RmlUi, the fonts or the device cannot be set up (the reason is logged).
    static Ui* create(Backend& backend, void* d3dDevice, const std::vector<std::string>& pageDirectories);
    virtual ~Ui() {}

    // Draws one page into the current D3D9 scene. Returns false when the page cannot be shown;
    // the caller then draws the classic menu.
    virtual bool draw(Page page, void* d3dDevice) = 0;

    // Mouse positions are in viewport (back buffer) pixels.
    virtual void mouseMove(int x, int y) = 0;
    virtual void mouseButton(bool down) = 0;
    virtual void character(unsigned char c, bool control, bool shift) = 0;

    // Reloads the pages from disk on the next draw.
    virtual void reload() = 0;

    // [TEMP] For the journey tests (Code/Tests/ModernMenu): the page is driven by what its elements
    // do instead of by coordinates. False: no such element on the shown page.
    virtual bool testClick(const std::string& onclick) = 0;
    virtual bool testSet(const std::string& id, const std::string& value) = 0;
    virtual std::string testText(const std::string& id) = 0;
};

} // namespace modernmenu

#endif
