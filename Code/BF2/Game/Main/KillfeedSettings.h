// [CHOSEN, not recovered] OpenBF2 client kill feed settings. Console (client, openbf2 object; bound in
// Game/Main/OpenBF2Console.cpp):
//   openbf2.hud.killfeed.distance.show <0|1> kill feed and "you killed" lines show the shot distance the
//                                      server sent (MSG_KILL_DISTANCE, OpenBF2 servers only): 1 (default)
//                                      shows it, 0 = retail line.
//   openbf2.hud.killfeed.headshot.show <0|1> the same lines show HEADSHOT when the killing hit's surface
//                                      material (KilledByData +4, sent by every server) is Human_head:
//                                      1 (default) shows it, 0 = retail line.
//   openbf2.hud.killfeedIcons <0|1|2>  inline icons in the kill feed (Menu/InlineIcon.h): 0 = text only,
//                                      1 = hand weapon icon and headshot icon, 2 (default) = headshot
//                                      icon only. A missing texture falls back to text.
//   openbf2.hud.killfeed.headshot.soundvolume <0-100>  volume of the 2D cue for your own headshot on an
//                                      enemy; 100 (default), 0 = off. The cue is the sound
//                                      "openbf2_headshot" when a mod defines it (Sound.addSound in
//                                      Common/Sound/OpenBf2_GameSounds.con; its own volume applies, this
//                                      setting only turns it off at 0), else the hand grenade explosion.
//                                      A mod may add variants, the first that exists wins:
//                                      openbf2_headshot_<weapon template>, openbf2_headshot_<projectile
//                                      material> (for example openbf2_headshot_shell_tank), openbf2_headshot.
//                                      Sound names in lower case.
//   openbf2.hud.killfeed.headshot.nohelmet <kit>  a kit whose soldiers wear no helmet: for such a victim each
//                                      step tries the name with "_nohelmet" first. The game has no helmet
//                                      information of its own. "0" clears the list; no argument prints it. A
//                                      mod lists its kits in Common/Material/OpenBf2_Helmets.con, run with the
//                                      HUD scripts.
//   openbf2.hud.killfeed.headshot.soundlog <0|1>  prints the played sound, the weapon, the projectile material
//                                      and the victim's kit for each own headshot; 0 (default) = off.
//   openbf2.hud.killfeed.icon.headshot <texture>  the headshot icon, relative to Menu/HUD/Texture/
//                                      (default the scoreboard death icon).
//   openbf2.hud.killfeed.icon.destroyedvehicle <texture>  the icon for the #VEHICLEICON# token (default none).
//                                      A file <name>_<type>.<ext> beside it wins for that vehicle type, <type>
//                                      being the template's ObjectTemplate.vehicleType without "VT" in lower
//                                      case (icon_vehicle_destroyed_heavytank.tga); the given file is the fallback.
//                                      A mod sets both in Menu/HUD/HudSetup/OpenBF2/Killfeed.con, run after
//                                      the HUD scripts.
//   openbf2.hud.killfeed.wallbang.show <0|1>  kill lines show #WALLBANG# when an OpenBF2 server marks a bullet
//                                      kill through a wall (KillDistance flags); 1 (default).
//   openbf2.hud.killfeed.ricochet.show <0|1>  the same for #RICOCHET#, a bullet that ricocheted; 1 (default).
//   openbf2.hud.killfeed.icon.wallbang / .icon.ricochet <texture>  their icons (default
//                                      Ingame/Killfeed/icon_wallbang.tga / icon_ricochet.tga); without the
//                                      texture or with killfeedIcons 0 the lexicon line
//                                      HUD_TEXT_KILLFEED_WALLBANG / _RICOCHET shows (default WALLBANG / RICOCHET).
//   openbf2.hud.killfeed.vehicleexplosion.show <0|1>  kill lines show #VEHICLEEXPLOSION# when an OpenBF2 server says the
//                                      blast of a destroyed vehicle did the kill (MSG_KILL_EXPLOSION); 1 (default).
//   openbf2.hud.killfeed.icon.vehicleexplosion <texture>  its icon (default Ingame/Killfeed/icon_vehicle_explosion.tga),
//                                      by vehicle type first like .icon.destroyedvehicle. The optional lexicon line
//                                      HUD_TEXT_KILLFEED_VEHICLE_EXPLOSION (default "#VEHICLEICON#") may hold
//                                      #VEHICLEICON# and #VEHICLETYPE#; without an icon it reads "#VEHICLETYPE# EXPLOSION".
//   openbf2.hud.killfeed.destroyedvehicle.show <0|1>  kill lines show "HELI DESTROYED" (and so on) when the server says
//                                      the kill destroyed the victim's vehicle (MSG_KILL_VEHICLE, OpenBF2
//                                      servers only): 1 (default) shows it, 0 = retail line.
//   openbf2.hud.killfeed.youdestroyedvehicle.show <0|1>  a personal "You destroyed ..." line after your
//                                      kill lines when you destroyed a vehicle with an enemy inside
//                                      (MSG_VEHICLE_DESTROYED, OpenBF2 servers only): 1 (default), 0 = off.
//   openbf2.hud.killfeed.distance.minrange.<headshot|vehicle|longkill> <m>  the distance shows only when
//   openbf2.hud.killfeed.distance.maxrange.<headshot|vehicle|longkill> <m>  the kill lies within the
//                                      range of its kind: a headshot (min 0), else a destroyed vehicle
//                                      (min 0), else any other kill (min 150). maxrange 0 (default) = no
//                                      upper limit. Whole metres.
//   Placement and wording: the lexicon lines HUD_HUD_KILLEDBY_*, HUD_CHAT_YOUGOTAKILLSCORE and
//   HUD_CHAT_YOUWEREKILLEDBY may hold the tokens #HEADSHOT#, #WALLBANG#, #RICOCHET#, #VEHICLE# and #DISTANCE#; nothing shows
//   where a line has none (Menu/BF2HudManagerGameLogicEvents.cpp). The optional line
//   HUD_CHAT_YOUDESTROYEDAVEHICLE words the "You destroyed" line with #VEHICLETYPE# and #DISTANCE#; it
//   and HUD_TEXT_KILLFEED_VEHICLE_DESTROYED may also hold #VEHICLEICON#.
#ifndef GAME_MAIN_KILLFEEDSETTINGS_H
#define GAME_MAIN_KILLFEEDSETTINGS_H

#include <string>

namespace dice {
namespace hfe {
namespace killfeed_settings {

// openbf2.hud.killfeed.distance.show and openbf2.hud.killfeed.headshot.show (Menu/BF2HudManagerGameLogicEvents.cpp).
bool  killfeedDistance();
void  setKillfeedDistance(bool on);
bool  killfeedHeadshot();
void  setKillfeedHeadshot(bool on);
// openbf2.hud.killfeedIcons and openbf2.hud.killfeed.headshot.soundvolume (the same file).
int   killfeedIcons();
void  setKillfeedIcons(int mode);
int   killfeedHeadshotSoundVolume();
void  setKillfeedHeadshotSoundVolume(int volume);
// openbf2.hud.killfeed.icon.headshot and .destroyedvehicle: texture paths relative to Menu/HUD/Texture/.
std::string killfeedHeadshotIcon();
void  setKillfeedHeadshotIcon(const std::string& path);
std::string killfeedVehicleIcon();
void  setKillfeedVehicleIcon(const std::string& path);
// openbf2.hud.killfeed.wallbang.show / .ricochet.show and .icon.wallbang / .icon.ricochet (the same file).
bool  killfeedWallbang();
void  setKillfeedWallbang(bool on);
bool  killfeedRicochet();
void  setKillfeedRicochet(bool on);
std::string killfeedWallbangIcon();
void  setKillfeedWallbangIcon(const std::string& path);
std::string killfeedRicochetIcon();
void  setKillfeedRicochetIcon(const std::string& path);
// [CHOSEN, not recovered] openbf2.hud.killfeed.vehicleexplosion.show and .icon.vehicleexplosion (the same file).
bool  killfeedVehicleExplosion();
void  setKillfeedVehicleExplosion(bool on);
std::string killfeedVehicleExplosionIcon();
void  setKillfeedVehicleExplosionIcon(const std::string& path);
// openbf2.hud.killfeed.headshot.nohelmet <kit> (the same file). Kit template names, compared without case;
// adding "0" clears the list. The list is returned space separated.
void  addKillfeedNoHelmetKit(const std::string& kit);
bool  isKillfeedNoHelmetKit(const std::string& kit);
std::string killfeedNoHelmetKits();
// openbf2.hud.killfeed.headshot.soundlog (the same file).
bool  killfeedHeadshotSoundLog();
void  setKillfeedHeadshotSoundLog(bool on);
// [CHOSEN, not recovered] openbf2.hud.killfeed.vehicleexplosion.show and .icon.vehicleexplosion (the same file).
bool  killfeedVehicleExplosion();
void  setKillfeedVehicleExplosion(bool on);
std::string killfeedVehicleExplosionIcon();
void  setKillfeedVehicleExplosionIcon(const std::string& path);
// openbf2.hud.killfeed.destroyedvehicle.show (the same file).
bool  killfeedVehicle();
void  setKillfeedVehicle(bool on);
// openbf2.hud.killfeed.groupkills and .groupkills.maxnames (the same file): kills of one killer with the same
// weapon and detail in one frame become one line with several victims; at most maxnames (1-64) names.
bool  killfeedGroupKills();
void  setKillfeedGroupKills(bool on);
int   killfeedGroupKillsMaxNames();
void  setKillfeedGroupKillsMaxNames(int names);
// openbf2.hud.killfeed.youdestroyedvehicle.show (the same file).
bool  killfeedYouDestroyedVehicle();
void  setKillfeedYouDestroyedVehicle(bool on);
// The kind of kill whose distance limits apply: a headshot first, then a destroyed vehicle, otherwise a
// plain (long) kill. Each kill falls in exactly one kind, so its distance is judged once.
enum KillKind
{
    KILL_HEADSHOT = 0,
    KILL_VEHICLE  = 1,
    KILL_LONG     = 2,
    KILL_KIND_COUNT
};
// openbf2.hud.killfeed.distance.minrange.<headshot|vehicle|longkill> and maxrange.<...> (whole metres;
// maxrange 0 = no upper limit). Negative values are clamped to 0.
int   killfeedMinRange(KillKind kind);
int   killfeedMaxRange(KillKind kind);
int   killfeedMinRangeHeadshot();
void  setKillfeedMinRangeHeadshot(int metres);
int   killfeedMinRangeVehicle();
void  setKillfeedMinRangeVehicle(int metres);
int   killfeedMinRangeLongkill();
void  setKillfeedMinRangeLongkill(int metres);
int   killfeedMaxRangeHeadshot();
void  setKillfeedMaxRangeHeadshot(int metres);
int   killfeedMaxRangeVehicle();
void  setKillfeedMaxRangeVehicle(int metres);
int   killfeedMaxRangeLongkill();
void  setKillfeedMaxRangeLongkill(int metres);

// [CHOSEN, not recovered] openbf2.hud.killfeed.enemycommandercolor: yellow name for an enemy commander too (off).
bool  killfeedEnemyCommanderColor();
void  setKillfeedEnemyCommanderColor(bool on);
// [CHOSEN, not recovered] openbf2.hud.killfeed.artillerydistance: show the distance of a commander's kill (off).
bool  killfeedArtilleryDistance();
void  setKillfeedArtilleryDistance(bool on);

} // namespace killfeed_settings
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_KILLFEEDSETTINGS_H
