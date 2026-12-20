// [CHOSEN, not recovered] openbf2.sv.recoil.firstFrameKickRestored <0|1> (default 0).
//
// 0: the aim never gets the newest sample of the recoil graph (the biggest one): a shot first moves the aim one
// tick after it was fired. 1: every shot gets that sample as well, once, together with that first read. The
// amount per shot is the same for a single shot and a burst, and at 30, 60 and 120 Hz
// (Game/Objects/Weapons/RecoilComponents/SoldierBasedRecoilComp.cpp).
//
// Retail plays the sample for the first shot of a trigger pull only: the press fires the weapon before the
// soldier reads the recoil, while the later shots of a burst fire after it. Dropping it for first shots too is
// the owner's choice [CHOSEN, not recovered].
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

/// True while a soldier reads the recoil that turns his aim. Other readers (weapon animation) leave it false.
inline bool& aimReadActive()
{
    static bool active = false;
    return active;
}

/// Marks the aim read for the lifetime of the object. Simulation thread only.
class AimReadScope
{
public:
    AimReadScope() { aimReadActive() = true; }
    ~AimReadScope() { aimReadActive() = false; }

private:
    AimReadScope(const AimReadScope&);
    AimReadScope& operator=(const AimReadScope&);
};

} // namespace recoil_settings
} // namespace hfe
} // namespace dice

#endif // CORE_RECOILSETTINGS_H
