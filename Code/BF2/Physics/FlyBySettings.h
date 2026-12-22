// [CHOSEN, not recovered] Settings of the bullet fly-by sphere (openbf2.flyBy.* and openbf2.sv.flyBy.*).
//
// Retail 1.50 tests each bullet's tick segment against a 2 m sphere around the soldier origin and
// plays the fly-by sound where the segment enters it. The defaults here are exactly that.
// The settings only move or resize the sphere that decides the local fly-by sound; the hit test
// does not use them.
//
// The radius belongs to the server: openbf2.sv.flyBy.radius reaches every OpenBF2 client as
// MSG_FLYBY_SETTINGS (Game/Common/OpenBF2Channel.h) after the welcome and on every change. A client
// without such a message (retail or older server, not joined) uses the retail 2 m. The centre is the
// player's own choice (openbf2.flyBy.fromHead).
//
// The server's value and the value a client received are separate variables: a listen host runs both
// in one process, and a joined client must never keep another server's radius.

#ifndef PHYSICS_FLYBYSETTINGS_H
#define PHYSICS_FLYBYSETTINGS_H

#include "../Game/Common/OpenBF2Channel.h"      // clients learn the server's radius

namespace dice {
namespace hfe {
namespace flyby {

const int kRetailRadius = 2;     // metres
const int kMaxRadius    = 100;   // [CHOSEN] clamp

inline int clampRadius(int metres)
{
    return metres < 0 ? 0 : (metres > kMaxRadius ? kMaxRadius : metres);
}

// ---- Server ----

/// openbf2.sv.flyBy.radius: metres, 0 = no fly-by sound.
inline int& serverRadius()
{
    static int value = kRetailRadius;
    return value;
}

inline void setServerRadius(int metres)
{
    serverRadius() = clampRadius(metres);
    openbf2_channel::serverFlyBySettingsChanged();
}

// ---- Client ----

struct ClientSettings
{
    bool fromHead;       // openbf2.flyBy.fromHead: false = soldier origin (retail), true = soldier camera
    bool fromServer;     // radius holds a value the current server sent
    int  radius;         // metres; kRetailRadius until a server sends one
};

inline ClientSettings& client()
{
    static ClientSettings value = { false, false, kRetailRadius };
    return value;
}

inline void setFromHead(bool on)
{
    client().fromHead = on;
}

/// The current server's radius arrived.
inline void receiveServerRadius(int metres)
{
    client().radius = clampRadius(metres);
    client().fromServer = true;
}

/// The connection is gone: back to retail.
inline void forgetServerRadius()
{
    client().radius = kRetailRadius;
    client().fromServer = false;
}

inline bool isRetail()
{
    return !client().fromHead && client().radius == kRetailRadius;
}

} // namespace flyby
} // namespace hfe
} // namespace dice

#endif // PHYSICS_FLYBYSETTINGS_H
