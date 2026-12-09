// [CHOSEN, not recovered] openbf2.sv.recoil.firstFrameKickRestored <0|1> (default 0).
//
// A soldier reads the weapon recoil before the weapon fires in a tick, so the first read of a shot is one tick
// later and the newest sample of the recoil graph (the biggest one) is not played. 0 keeps that, which is what
// the recovered retail code does. 1 plays that sample as well, once per shot, together with the first read.
// The amount per shot is the same at 30, 60 and 120 Hz (Game/Objects/Weapons/RecoilComponents/
// SoldierBasedRecoilComp.cpp).
//
// It is a server value because recoil moves the aim on the server and in client prediction. An OpenBF2 client
// takes the server's value where the extension channel exists; otherwise it keeps its own default 0.
// Normally set in mods/<mod>/settings/openbf2-serversettings.con.

#ifndef CORE_RECOILSETTINGS_H
#define CORE_RECOILSETTINGS_H

namespace dice {
namespace hfe {
namespace recoil_settings {

/// The value set on this server (console).
inline bool& serverValue()
{
    static bool on = false;
    return on;
}

/// A client's copy of the value of the server it is connected to.
struct ClientValue
{
    bool fromServer;
    bool on;
};

inline ClientValue& clientValue()
{
    static ClientValue value = { false, false };
    return value;
}

/// The value the recoil simulation uses in this process.
inline bool firstFrameKickRestored()
{
    return clientValue().fromServer ? clientValue().on : serverValue();
}

inline void receiveServerValue(bool on)
{
    clientValue().fromServer = true;
    clientValue().on = on;
}

inline void forgetServerValue()
{
    clientValue().fromServer = false;
    clientValue().on = false;
}

} // namespace recoil_settings
} // namespace hfe
} // namespace dice

#endif // CORE_RECOILSETTINGS_H
