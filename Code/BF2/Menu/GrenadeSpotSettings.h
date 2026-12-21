// [CHOSEN, not recovered] Grenade spotting range (Menu/BF2HudManagerSpottedTarget.cpp). Console, client,
// on the "openbf2" object (Game/Main/OpenBF2Console.cpp), normally set in
// mods/<mod>/settings/openbf2-clientsettings.con:
//   openbf2.spot.grenadeRange <m>  a live grenade farther than this from your eyes cannot be spotted with
//                                  the comm rose; whole metres, default 20 (1..100).
//   openbf2.spot.grenade 0/1           grenade spotting on (default 1).
//   openbf2.spot.ownGrenade 0/1        your own grenade can be spotted (default 1, for testing alone).
//   openbf2.spot.grenadeLaunchers 0/1  rounds from grenade launchers can be spotted (default 0).
#ifndef MENU_GRENADESPOTSETTINGS_H
#define MENU_GRENADESPOTSETTINGS_H

namespace dice {
namespace hfe {
namespace grenade_spot_settings {

inline int& rangeValue()
{
    static int value = 20;
    return value;
}
inline int  grenadeRange() { return rangeValue(); }
inline void setGrenadeRange(int metres) { rangeValue() = metres < 1 ? 1 : (metres > 100 ? 100 : metres); }

inline bool& grenadeValue()   { static bool value = true;  return value; }
inline bool& ownValue()       { static bool value = true;  return value; }
inline bool& launchersValue() { static bool value = false; return value; }
inline bool grenade()                 { return grenadeValue(); }
inline void setGrenade(bool on)       { grenadeValue() = on; }
inline bool ownGrenade()              { return ownValue(); }
inline void setOwnGrenade(bool on)    { ownValue() = on; }
inline bool grenadeLaunchers()        { return launchersValue(); }
inline void setGrenadeLaunchers(bool on) { launchersValue() = on; }

} // namespace grenade_spot_settings
} // namespace hfe
} // namespace dice

#endif // MENU_GRENADESPOTSETTINGS_H
