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
// Chance per surface material (openbf2.sv.ricochet.material, MSG_RICOCHET_SURFACES). Retail decides a
// bounce from the angle alone and never bounces off some materials. A surface material with a rule here
// gets a chance instead: maxChance up to fullDegree of grazing angle (from the surface), falling in a
// straight line to 0 at cutoffDegree. Rules apply to bullets only (projectile materials 38-41). Shells,
// materials without a rule and an empty table keep the retail decision.
//
// The server's values and the values a client received are separate variables: a listen host runs both
// in one process, and a joined client must never keep another server's values.

#ifndef GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H
#define GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H

#include "../../Common/OpenBF2Channel.h"      // clients learn the server's value

#include <cmath>
#include <map>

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

// ---- Chance per surface material ----

const int kFirstBulletMaterial = 38;             // small arms, .50, minigun, shotgun
const int kLastBulletMaterial = 41;
const int kMaxMaterial = 0xFFFF;                 // the wire carries 16 bits

/// Whole percent and whole degrees, as the wire carries them, so server and client compute the same.
struct SurfaceRule
{
    int maxChance;                               // percent, 0-100
    int fullDegree;                              // grazing angle up to which the chance is maxChance
    int cutoffDegree;                            // grazing angle from which the chance is 0
};

typedef std::map<int, SurfaceRule> SurfaceTable; // by surface material id

inline SurfaceTable& serverSurfaces()
{
    static SurfaceTable table;
    return table;
}

inline SurfaceTable& clientSurfaces()
{
    static SurfaceTable table;
    return table;
}

inline int roundedDegree(float degree)
{
    return degree > 0.0f ? (degree < 90.0f ? static_cast<int>(degree + 0.5f) : 90) : 0;   // NaN: 0
}

inline SurfaceRule surfaceRule(int maxChancePercent, int fullDegree, int cutoffDegree)
{
    SurfaceRule rule;
    rule.maxChance    = clampInt(maxChancePercent, 100);
    rule.fullDegree   = clampInt(fullDegree, 90);
    rule.cutoffDegree = clampInt(cutoffDegree, 90);
    if (rule.cutoffDegree < rule.fullDegree)
        rule.cutoffDegree = rule.fullDegree;
    return rule;
}

/// openbf2.sv.ricochet.material <material> <maxChance 0-1> <fullDegree> <cutoffDegree>. A negative
/// maxChance removes the rule.
inline void setServerSurface(int material, float maxChance, float fullDegree, float cutoffDegree)
{
    if (material < 0 || material > kMaxMaterial)
        return;
    if (!(maxChance >= 0.0f))                    // also catches a NaN
        serverSurfaces().erase(material);
    else
        serverSurfaces()[material] = surfaceRule(
            static_cast<int>((maxChance < 1.0f ? maxChance : 1.0f) * 100.0f + 0.5f),
            roundedDegree(fullDegree), roundedDegree(cutoffDegree));
    openbf2_channel::serverRicochetSurfacesChanged();
}

/// The chance of a bounce, 0-1.
inline float chanceAt(const SurfaceRule& rule, float grazingDegree)
{
    const float top = static_cast<float>(rule.maxChance) * 0.01f;
    if (grazingDegree <= static_cast<float>(rule.fullDegree))
        return top;
    if (grazingDegree >= static_cast<float>(rule.cutoffDegree))
        return 0.0f;
    return top * (static_cast<float>(rule.cutoffDegree) - grazingDegree)
           / static_cast<float>(rule.cutoffDegree - rule.fullDegree);
}

/// A number in [0, 1) that server and client compute alike for the same impact. Their world ticks differ by
/// a few ticks, their impact points hardly at all: the number comes from the impact point in 0.25 m cells,
/// the tick in steps of 256 and the two materials.
inline float impactDraw(float x, float y, float z, unsigned int tick, int materialA, int materialB)
{
    const int words[6] = { static_cast<int>(std::floor(x * 4.0f)), static_cast<int>(std::floor(y * 4.0f)),
                           static_cast<int>(std::floor(z * 4.0f)), static_cast<int>(tick >> 8),
                           materialA, materialB };
    unsigned int hash = 2166136261u;
    for (int i = 0; i < 6; ++i)
    {
        hash ^= static_cast<unsigned int>(words[i]);
        hash *= 16777619u;
        hash ^= hash >> 13;
    }
    hash ^= hash >> 16;
    hash *= 0x7FEB352Du;
    hash ^= hash >> 15;
    hash *= 0x846CA68Bu;
    hash ^= hash >> 16;
    return static_cast<float>(hash >> 8) * (1.0f / 16777216.0f);
}

/// The collision type of an impact that retail's angle rule decided (1 ricochet, 0 penetrate or stop).
/// sineOfGrazingAngle is -(unit velocity . unit normal); an impact from behind keeps the retail type.
inline int surfaceCollisionType(const SurfaceTable& table, int retailType, int materialA, int materialB,
                                float sineOfGrazingAngle, float x, float y, float z, unsigned int tick)
{
    if (materialA < kFirstBulletMaterial || materialA > kLastBulletMaterial || !(sineOfGrazingAngle > 0.0f))
        return retailType;
    const SurfaceTable::const_iterator it = table.find(materialB);
    if (it == table.end())
        return retailType;
    const float degree = std::asin(sineOfGrazingAngle < 1.0f ? sineOfGrazingAngle : 1.0f) * 57.29578f;
    return impactDraw(x, y, z, tick, materialA, materialB) < chanceAt(it->second, degree) ? 1 : 0;
}

/// The connection is gone: back to retail.
inline void forgetServerRule()
{
    clientRule() = retailRule();
    clientSurfaces().clear();
}

} // namespace ricochet_settings
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_PROJECTILES_RICOCHETSETTINGS_H
