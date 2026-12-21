// [CHOSEN, not recovered] Personal mod: per-name bot profiles (join chance, map list, skill, kits,
// team, squad leader rule, commander wish). No original image has this class. With nothing configured, every AI path behaves as
// before. Console: openbf2.sv.ai.profile.* (see BotProfileManager.cpp).

#ifndef AI_AIDLL_AI_MAIN_BOTPROFILEMANAGER_H
#define AI_AIDLL_AI_MAIN_BOTPROFILEMANAGER_H

#include <list>
#include <map>
#include <string>
#include <vector>

#include "../../../AIInterface/OpenBF2BotCommanderWish.h"

namespace dice {
namespace hfe {

class ConsoleObject;

namespace ai {

class Bot;
class IAISettings;

/// Owns the configured bot profiles and the join decisions of the current bot population.
/// BF2AI::init creates the single instance and BF2AI::clear deletes it.
class BotProfileManager : public ::dice::hfe::IOpenBf2BotCommanderWish
{
public:
    BotProfileManager();
    ~BotProfileManager();

    /// Creates a profile for the full roster name ("first last", as addBotName stores it).
    /// An existing profile is kept unchanged.
    void add(const std::string& name);

    // The setters need an existing profile and a valid value; otherwise they only log.
    void setChance(const std::string& name, float chance);
    /// @param levelFolders One or more level folder names, separated by commas.
    void setMapChance(const std::string& name, const std::string& levelFolders, float chance);
    /// For levels outside the profile's map list. 0 keeps the bot out there; 1 (default) leaves
    /// it to setChance, or to the normal roster rotation without one.
    void setAppearsOnOtherMaps(const std::string& name, int appears);
    void setSkill(const std::string& name, float skill);
    /// @param kits One or more spellings of operator>>(KitType), separated by commas: Specops,
    /// Sniper, Assault, Support, Engineer, Medic or AT. They replace the allowed kits.
    void setKit(const std::string& name, const std::string& kits);
    /// @param team 1 or 2, or factions separated by commas (US, EU, CH, MEC; USMC and PLA are
    /// accepted). The bot plays on the side with such a faction and stays out of a level without
    /// one.
    void setTeam(const std::string& name, const std::string& team);

    /// @param value 0 or 1. A 0 bot hands the leadership to another member of its squad; alone in
    /// a squad it stays leader. A 1 bot takes it from a bot leader, never from a human and never
    /// from another 1 bot. It changes no squad, so further 1 bots stay normal members.
    void setSquadLeader(const std::string& name, const std::string& value);

    /// @param wants Not 0: the bot asks for the commander seat (openbf2.sv.ai.botCommander).
    /// While a new population fills, such bots without a team rule are spread over both teams.
    void setWantsCommander(const std::string& name, int wants);

    /// @param never Not 0: the bot never takes the commander seat. It wins over wantsCommander;
    /// a profile with both logs a warning.
    void setNeverCommander(const std::string& name, int never);

    /// IOpenBf2BotCommanderWish: true for a bot whose profile has wantsCommander and not
    /// neverCommander.
    virtual bool botWantsCommander(int playerId);

    /// True for a bot whose profile has neverCommander. Not yet asked by the bot commander: the
    /// wish interface has no such question (META notes ai/bot-commander-wish-interface.md).
    bool botRefusesCommander(int playerId);

    /// Called each AI frame; about once a second it applies the squad leader rules.
    void updateSquadLeaders(double gameTime);

    /// Called before bots are added. With no active bot a new population starts, and every
    /// profile draws again whether it joins.
    void beginSpawn(int activeBots);

    /// Writes the name of the next bot into name. A joining profile that is not in the game goes
    /// first (certain ones before drawn ones), then the next roster name that no join rule
    /// controls and no faction rule excludes. Leaves name empty when no profile has such a rule,
    /// so addBot draws as before.
    void chooseBotName(std::string& name);

    /// Called with the name and the side addBot chose, before the bot is activated. A team rule
    /// replaces the side. While a new population fills, a joining profile without one goes to the
    /// side with fewer profiled bots; the game's own balance then fills up around them.
    void chooseTeam(const std::string& name, int& side);

    /// True when a team rule holds this player's bot on its side on this level.
    bool isTeamLocked(const std::string& playerName);

    /// [TEMP] Logs one name of the NSFW filter; removed is false when the roster lacked it.
    static void noteFilteredName(const std::string& name, bool removed);

    /// The profile skill of this bot, or aiSettings' bot skill.
    static float botSkill(const Bot* bot);

    /// chosenKit, unless the bot's profile does not allow it; then a random allowed kit. The
    /// caller still runs the normal kit selection first, so its random draws are unchanged.
    static int botKit(const Bot* bot, int chosenKit);

    static BotProfileManager* m_instance;

private:
    struct Profile
    {
        Profile();

        std::string name;                       // full roster name
        std::string playerName;                 // the name as the game server stores it
        float chance;                           // negative: not set
        std::map<std::string, float> mapChance; // lower-case level folder -> chance
        bool appearsOnOtherMaps;
        float skill;                            // negative: not set
        std::vector<int> kits;                  // allowed KitType values; empty: not set
        int team;                               // 1 or 2; 0: not set
        std::vector<std::string> factions;      // upper case; empty: not set
        int squadLeader;                        // kLeader... in the cpp; no rule, 0 or 1
        std::string leaderRefusal;              // [TEMP] the last refusal logged
        bool wantsCommander;
        bool neverCommander;

        // Join decision of the current population.
        bool decided;
        bool controlled;                        // a join rule applies on this level
        bool joins;
        float effectiveChance;
        bool skillLogged;                       // [TEMP] one skill line per population
        bool wishLogged;                        // [TEMP] one wish line per population
    };

    Profile* findByName(const std::string& name);
    Profile* findByPlayerName(const std::string& playerName);
    Profile* findByBot(const Bot* bot);
    Profile* findForSetter(const char* command, const std::string& name);
    void decide(IAISettings* settings);
    void countFixedSides();
    int spreadSide(const Profile& profile);
    Profile* findBotByPlayerId(int playerId);
    void warnCommanderConflict(const Profile& profile);
    void updateFlags();
    static int sideFor(const Profile& profile);
    void applySquadLeaderRule(Profile& profile);

    std::vector<Profile> m_profiles;            // in add order
    bool m_hasJoinRule;
    bool m_hasSkill;
    bool m_hasKit;
    bool m_hasTeam;
    bool m_hasFaction;
    bool m_hasSquadRule;
    bool m_hasCommanderWish;
    bool m_hasNeverCommander;
    double m_squadCheckTime;                    // game time of the last squad leader pass

    // Team placement of the current population.
    bool m_initialFill;                         // the population started empty
    bool m_sidesCounted;
    bool m_pickedByRule;                        // the last chosen name joined by a join rule
    int m_ruleBots[3];                          // profiled bots per side; [0] is unused
    int m_wishBots[3];                          // of those, the ones that want to be commander
};

/// The console bindings of this file; AIModule registers and unregisters them.
std::list<ConsoleObject*>& botProfileConsoleObjects();

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_BOTPROFILEMANAGER_H
