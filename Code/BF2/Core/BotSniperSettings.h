// [CHOSEN, not recovered] Own-use bot sniper server setting (mod/bot-sniper, no upstream issue):
// openbf2.sv.botSnipersGoForHeadshots 0/1 (Game/Main/OpenBF2Console.cpp, dedicated server,
// default 0). The engine hands it to the AI image through ai::SniperShotInfo::aimHead
// (ai::WeaponObject::getSniperShotInfo); with 1 the AI's sniper aim uses the eye point in every
// stance, overriding the aiSettings.sniperAim*Offset values.

#ifndef CORE_BOTSNIPERSETTINGS_H
#define CORE_BOTSNIPERSETTINGS_H

namespace dice {
namespace hfe {
namespace botsniper {

inline bool& goForHeadshotsFlag()
{
    static bool enabled = false;
    return enabled;
}
inline bool goForHeadshots()               { return goForHeadshotsFlag(); }
inline void setGoForHeadshots(bool on)     { goForHeadshotsFlag() = on; }

} // namespace botsniper
} // namespace hfe
} // namespace dice

#endif // CORE_BOTSNIPERSETTINGS_H
