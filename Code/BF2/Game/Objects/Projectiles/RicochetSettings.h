// [CHOSEN, not recovered] What a ricochet costs a round (console openbf2.sv.ricochet.*).
//
// Retail 1.50 keeps the full speed of a ricocheting round. Here:
//   - the round loses baseSpeedLoss + speedLossPerDegree * grazing angle (degrees) percent of its speed;
//   - extraDrag is added to the round's physics drag from the first ricochet on (a deformed bullet);
//   - the damage follows the kinetic energy: the kept speed squared, at the bounce and along the drag.
// All three at 0 is the retail behaviour.
//
// The rule belongs to the server. Every OpenBF2 client gets it as MSG_RICOCHET_SETTINGS
// (Game/Common/OpenBF2Channel.h) after the welcome and on every change, so its own round flies like the
// server's. A client without such a message (retail or older server, not joined) uses the retail rule.
//
// The server's values and the values a client received are separate variables: a listen host runs both
// in one process, and a joined client must never keep another server's values.

#ifndef GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H
#define GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H

#include "../../Common/OpenBF2Channel.h"      // clients learn the server's value

#include <cmath>

namespace dice {
namespace hfe {
namespace ricochet_settings {

const int   kDefaultBaseSpeedLoss = 10;          // percent
const float kDefaultSpeedLossPerDegree = 1.0f;   // percent per degree
const int   kDefaultExtraDrag = 0;               // ObjectTemplate.drag units

const int   kMaxBaseSpeedLoss = 100;             // [CHOSEN] clamps
const float kMaxSpeedLossPerDegree = 10.0f;
const int   kMaxExtraDrag = 500;                 // far above this the 30 Hz drag step overshoots
const float kMaxLossPercent = 95.0f;             // a ricochet never stops the round completely

struct Rule
{
    int   baseSpeedLoss;                         // percent
    float speedLossPerDegree;                    // percent per degree of grazing angle, steps of 0.01
    int   extraDrag;                             // added to the round's drag
};

inline Rule retailRule()
{
    const Rule rule = { 0, 0.0f, 0 };
    return rule;
}

inline Rule defaultRule()
{
    const Rule rule = { kDefaultBaseSpeedLoss, kDefaultSpeedLossPerDegree, kDefaultExtraDrag };
    return rule;
}

inline int clampInt(int value, int high)
{
    return value < 0 ? 0 : (value > high ? high : value);
}

/// Clamped and rounded to the 0.01 the wire carries, so server and client compute the same.
inline float clampPerDegree(float value)
{
    if (!(value > 0.0f))                          // also catches a NaN
        return 0.0f;
    if (value > kMaxSpeedLossPerDegree)
        value = kMaxSpeedLossPerDegree;
    return static_cast<float>(static_cast<int>(value * 100.0f + 0.5f)) * 0.01f;
}

// ---- Server ----

inline Rule& serverRule()
{
    static Rule rule = defaultRule();
    return rule;
}

inline int&   serverBaseSpeedLoss()      { return serverRule().baseSpeedLoss; }
inline float& serverSpeedLossPerDegree() { return serverRule().speedLossPerDegree; }
inline int&   serverExtraDrag()          { return serverRule().extraDrag; }

inline void setServerBaseSpeedLoss(int percent)
{
    serverRule().baseSpeedLoss = clampInt(percent, kMaxBaseSpeedLoss);
    openbf2_channel::serverRicochetSettingsChanged();
}

inline void setServerSpeedLossPerDegree(float percent)
{
    serverRule().speedLossPerDegree = clampPerDegree(percent);
    openbf2_channel::serverRicochetSettingsChanged();
}

inline void setServerExtraDrag(int drag)
{
    serverRule().extraDrag = clampInt(drag, kMaxExtraDrag);
    openbf2_channel::serverRicochetSettingsChanged();
}

// ---- Client ----

/// The values the current server sent; the retail rule without them.
inline Rule& clientRule()
{
    static Rule rule = retailRule();
    return rule;
}

inline void receiveServerRule(int baseSpeedLoss, float speedLossPerDegree, int extraDrag)
{
    clientRule().baseSpeedLoss      = clampInt(baseSpeedLoss, kMaxBaseSpeedLoss);
    clientRule().speedLossPerDegree = clampPerDegree(speedLossPerDegree);
    clientRule().extraDrag          = clampInt(extraDrag, kMaxExtraDrag);
}

/// The connection is gone: back to retail.
inline void forgetServerRule()
{
    clientRule() = retailRule();
}

// ---- Rule ----

/// The share of its speed a round keeps in a bounce. sineOfGrazingAngle is
/// |velocity . normal| / (|velocity| |normal|).
inline float keptSpeed(const Rule& rule, float sineOfGrazingAngle)
{
    float sine = std::fabs(sineOfGrazingAngle);
    if (!(sine <= 1.0f))                          // also catches a NaN
        sine = 1.0f;
    float loss = static_cast<float>(rule.baseSpeedLoss)
                 + rule.speedLossPerDegree * (std::asin(sine) * 57.29578f);
    if (loss > kMaxLossPercent)
        loss = kMaxLossPercent;
    return 1.0f - loss * 0.01f;
}

} // namespace ricochet_settings
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H
