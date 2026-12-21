// [CHOSEN, not recovered] Live switches for the weapon callouts. Console, on the "openbf2" object
// (Game/Main/OpenBF2Console.cpp). Your own soldier is decided on your client (openbf2.callout.*,
// openbf2.audio.ownSpotCleanVoice); bots are decided on the server (openbf2.sv.callout.*).
//   callout.reload            1  the "reloading" shout
//   callout.reloadLaunchers   0  the "reloading" shout of grenade launchers
//   callout.reloadMinInterval 3  seconds between two reload shouts of one weapon (client, 0..60)
//   callout.packOnlyWhenEmpty 1  "out of ammo" / "out of heal" only when no further pack can be thrown
//   callout.recharging        0  the "recharging" shout of the shock paddles
//   audio.ownSpotCleanVoice   1  your own spot shout uses the clean voice file (client)
//   audio.ownRequestCleanVoice 1  your own requests, orders and confirms use the clean voice file (client)
#ifndef GAME_OBJECTS_CALLOUTSETTINGS_H
#define GAME_OBJECTS_CALLOUTSETTINGS_H

#include <cctype>
#include <string>

namespace dice {
namespace hfe {
namespace callout_settings {

struct Settings {
    bool reload;
    bool reloadLaunchers;
    int  reloadMinSeconds;
    bool packOnlyWhenEmpty;
    bool recharging;
    bool ownSpotCleanVoice;
    bool ownRequestCleanVoice;
};

inline Settings& settings()
{
    static Settings value = { true, false, 3, true, false, true, true };
    return value;
}

inline void setReload(bool on)            { settings().reload = on; }
inline void setReloadLaunchers(bool on)   { settings().reloadLaunchers = on; }
inline void setReloadMinSeconds(int s)    { settings().reloadMinSeconds = s < 0 ? 0 : (s > 60 ? 60 : s); }
inline void setPackOnlyWhenEmpty(bool on) { settings().packOnlyWhenEmpty = on; }
inline void setRecharging(bool on)        { settings().recharging = on; }
inline void setOwnSpotCleanVoice(bool on) { settings().ownSpotCleanVoice = on; }
inline void setOwnRequestCleanVoice(bool on) { settings().ownRequestCleanVoice = on; }

// Grenade launchers and their rounds by template name: usrgl_/rurgl_ and sasgr_ weapons, 40mm_ rounds.
// A rifle with an underslung launcher (usrif_m203, rurif_gp30) is the rifle, not the launcher.
inline bool isLauncherName(std::string name)
{
    for (std::string::size_type i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    return name.compare(0, 5, "40mm_") == 0 || name.find("rgl_") != std::string::npos
        || name.compare(0, 6, "sasgr_") == 0;
}

} // namespace callout_settings
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_CALLOUTSETTINGS_H
