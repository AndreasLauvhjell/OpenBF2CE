// [CHOSEN, not recovered] OpenBF2 client kill feed settings. See KillfeedSettings.h.

#include "KillfeedSettings.h"

#include <set>

#include "../../Core/StringUtil.h"

namespace dice {
namespace hfe {
namespace killfeed_settings {

namespace {

struct State
{
    bool  killfeedDistance;
    bool  killfeedHeadshot;
    int   killfeedIcons;
    int   killfeedHeadshotSoundVolume;
    bool  killfeedVehicle;
    bool  killfeedYouDestroyedVehicle;
    bool  killfeedGroupKills;
    int   killfeedGroupKillsMaxNames;
    int   killfeedMinRange[KILL_KIND_COUNT];   // metres, by KillKind
    int   killfeedMaxRange[KILL_KIND_COUNT];   // metres, 0 = no limit
    std::string killfeedHeadshotIcon;
    std::string killfeedVehicleIcon;           // empty = none
    std::set<std::string> noHelmetKits;        // lower-cased kit template names
    bool  killfeedHeadshotSoundLog;
    bool  killfeedWallbang;
    bool  killfeedRicochet;
    std::string killfeedWallbangIcon;
    std::string killfeedRicochetIcon;
    bool  killfeedVehicleExplosion;
    std::string killfeedVehicleExplosionIcon;
    bool  killfeedEnemyCommanderColor;
    bool  killfeedArtilleryDistance;

    State() : killfeedDistance(true), killfeedHeadshot(true), killfeedIcons(2),
              killfeedHeadshotSoundVolume(100), killfeedVehicle(true), killfeedYouDestroyedVehicle(true),
              killfeedGroupKills(true), killfeedGroupKillsMaxNames(64),
              killfeedHeadshotSoundLog(false), killfeedWallbang(true), killfeedRicochet(true),
              killfeedVehicleExplosion(true), killfeedEnemyCommanderColor(false), killfeedArtilleryDistance(false)
    {
        killfeedMinRange[KILL_HEADSHOT] = 0;
        killfeedMinRange[KILL_VEHICLE]  = 0;
        killfeedMinRange[KILL_LONG]     = 150;
        for (int kind = 0; kind < KILL_KIND_COUNT; ++kind)
            killfeedMaxRange[kind] = 0;
        killfeedHeadshotIcon = "Ingame/Scoreboard/Icons/icon_Death.tga";   // the retail 15x15 death icon
        killfeedWallbangIcon = "Ingame/Killfeed/icon_wallbang.tga";          // the mod's own texture
        killfeedRicochetIcon = "Ingame/Killfeed/icon_ricochet.tga";
        killfeedVehicleExplosionIcon = "Ingame/Killfeed/icon_vehicle_explosion.tga";
    }
};

int clampRange(int metres) { return metres < 0 ? 0 : metres; }

State& state()
{
    static State value;
    return value;
}

} // namespace

bool killfeedEnemyCommanderColor()           { return state().killfeedEnemyCommanderColor; }
void setKillfeedEnemyCommanderColor(bool on) { state().killfeedEnemyCommanderColor = on; }
bool killfeedArtilleryDistance()             { return state().killfeedArtilleryDistance; }
void setKillfeedArtilleryDistance(bool on)   { state().killfeedArtilleryDistance = on; }
bool killfeedDistance()                     { return state().killfeedDistance; }
void setKillfeedDistance(bool on)            { state().killfeedDistance = on; }
bool killfeedHeadshot()                     { return state().killfeedHeadshot; }
void setKillfeedHeadshot(bool on)            { state().killfeedHeadshot = on; }
int  killfeedIcons()                        { return state().killfeedIcons; }
void setKillfeedIcons(int mode)              { state().killfeedIcons = mode < 0 ? 0 : (mode > 2 ? 2 : mode); }
int  killfeedHeadshotSoundVolume()          { return state().killfeedHeadshotSoundVolume; }
void setKillfeedHeadshotSoundVolume(int v)   { state().killfeedHeadshotSoundVolume = v < 0 ? 0 : (v > 100 ? 100 : v); }
std::string killfeedHeadshotIcon()          { return state().killfeedHeadshotIcon; }
void setKillfeedHeadshotIcon(const std::string& path) { state().killfeedHeadshotIcon = path; }
std::string killfeedVehicleIcon()           { return state().killfeedVehicleIcon; }
void setKillfeedVehicleIcon(const std::string& path)  { state().killfeedVehicleIcon = path; }
void addKillfeedNoHelmetKit(const std::string& kit)
{
    if (kit == "0")
        state().noHelmetKits.clear();
    else if (!kit.empty())
        state().noHelmetKits.insert(getLowerCase(kit));
}
bool isKillfeedNoHelmetKit(const std::string& kit)
{
    return state().noHelmetKits.count(getLowerCase(kit)) != 0;
}
std::string killfeedNoHelmetKits()
{
    std::string list;
    for (std::set<std::string>::const_iterator it = state().noHelmetKits.begin();
         it != state().noHelmetKits.end(); ++it)
        list += (list.empty() ? "" : " ") + *it;
    return list;
}
bool killfeedHeadshotSoundLog()              { return state().killfeedHeadshotSoundLog; }
void setKillfeedHeadshotSoundLog(bool on)     { state().killfeedHeadshotSoundLog = on; }
bool killfeedWallbang()                     { return state().killfeedWallbang; }
void setKillfeedWallbang(bool on)            { state().killfeedWallbang = on; }
bool killfeedRicochet()                     { return state().killfeedRicochet; }
void setKillfeedRicochet(bool on)            { state().killfeedRicochet = on; }
std::string killfeedWallbangIcon()          { return state().killfeedWallbangIcon; }
void setKillfeedWallbangIcon(const std::string& path) { state().killfeedWallbangIcon = path; }
std::string killfeedRicochetIcon()          { return state().killfeedRicochetIcon; }
void setKillfeedRicochetIcon(const std::string& path) { state().killfeedRicochetIcon = path; }
bool killfeedVehicleExplosion()             { return state().killfeedVehicleExplosion; }
void setKillfeedVehicleExplosion(bool on)    { state().killfeedVehicleExplosion = on; }
std::string killfeedVehicleExplosionIcon()  { return state().killfeedVehicleExplosionIcon; }
void setKillfeedVehicleExplosionIcon(const std::string& path) { state().killfeedVehicleExplosionIcon = path; }
bool killfeedVehicle()                      { return state().killfeedVehicle; }
void setKillfeedVehicle(bool on)             { state().killfeedVehicle = on; }
bool killfeedGroupKills()                   { return state().killfeedGroupKills; }
void setKillfeedGroupKills(bool on)          { state().killfeedGroupKills = on; }
int  killfeedGroupKillsMaxNames()           { return state().killfeedGroupKillsMaxNames; }
void setKillfeedGroupKillsMaxNames(int names) { state().killfeedGroupKillsMaxNames = names < 1 ? 1 : (names > 64 ? 64 : names); }
bool killfeedYouDestroyedVehicle()          { return state().killfeedYouDestroyedVehicle; }
void setKillfeedYouDestroyedVehicle(bool on) { state().killfeedYouDestroyedVehicle = on; }
int  killfeedMinRange(KillKind kind)        { return state().killfeedMinRange[kind]; }
int  killfeedMaxRange(KillKind kind)        { return state().killfeedMaxRange[kind]; }
int  killfeedMinRangeHeadshot()             { return state().killfeedMinRange[KILL_HEADSHOT]; }
void setKillfeedMinRangeHeadshot(int m)      { state().killfeedMinRange[KILL_HEADSHOT] = clampRange(m); }
int  killfeedMinRangeVehicle()              { return state().killfeedMinRange[KILL_VEHICLE]; }
void setKillfeedMinRangeVehicle(int m)       { state().killfeedMinRange[KILL_VEHICLE] = clampRange(m); }
int  killfeedMinRangeLongkill()             { return state().killfeedMinRange[KILL_LONG]; }
void setKillfeedMinRangeLongkill(int m)      { state().killfeedMinRange[KILL_LONG] = clampRange(m); }
int  killfeedMaxRangeHeadshot()             { return state().killfeedMaxRange[KILL_HEADSHOT]; }
void setKillfeedMaxRangeHeadshot(int m)      { state().killfeedMaxRange[KILL_HEADSHOT] = clampRange(m); }
int  killfeedMaxRangeVehicle()              { return state().killfeedMaxRange[KILL_VEHICLE]; }
void setKillfeedMaxRangeVehicle(int m)       { state().killfeedMaxRange[KILL_VEHICLE] = clampRange(m); }
int  killfeedMaxRangeLongkill()             { return state().killfeedMaxRange[KILL_LONG]; }
void setKillfeedMaxRangeLongkill(int m)      { state().killfeedMaxRange[KILL_LONG] = clampRange(m); }

} // namespace killfeed_settings
} // namespace hfe
} // namespace dice
