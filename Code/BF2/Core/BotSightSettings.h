// [CHOSEN, not recovered] Personal mod: bot sight tuning (multi-point visibility, smoke and foliage
// occlusion). No retail image has any of this.
//
// The engine owns the values (dedicated server console openbf2.sv.ai.sight.*, registered in
// Game/Main/OpenBF2BotSightConsole.cpp). The AI DLL never reads this storage directly: it asks the
// engine through the appended IAIObjectEnvironment::getBotSightSettings slot, so both images always
// see the same values. The struct is a plain value type copied across that boundary.
//
// Readers: AI/AIDLL/AI/AIBot/BotSenses.cpp (sight), AI/AIDLL/AI/AIBotActionPlan/BAPWrapperAiming.cpp
// (aim on the visible part), AI/AIInterface/BFKnowledge/BFObjectEnvironment.cpp (occlusion query),
// Game/Objects/Projectiles/GenericProjectile.cpp (smoke cloud registration).

#ifndef CORE_BOTSIGHTSETTINGS_H
#define CORE_BOTSIGHTSETTINGS_H

namespace dice {
namespace hfe {
namespace botsight {

struct Settings
{
    bool  multiPoint;          // sv.ai.sight.multiPoint: soldiers are seen at head, chest or thigh (0 = retail single point)
    bool  smoke;               // sv.ai.sight.smoke: smoke grenade / vehicle smoke clouds block bot sight
    bool  foliage;             // sv.ai.sight.foliage: see-through leaf materials block bot sight
    float smokeRadius;         // sv.ai.sight.smokeRadius: full cloud radius, metres
    float smokeGrowTime;       // sv.ai.sight.smokeGrowTime: seconds from release to full radius
    float smokeGrenadeTime;    // sv.ai.sight.smokeGrenadeTime: life of a hand smoke cloud after it pops, seconds
    float smokeVehicleTime;    // sv.ai.sight.smokeVehicleTime: life of a vehicle smoke cloud where its round lands or ends, seconds
    float smokeBlockLength;    // sv.ai.sight.smokeBlockLength: metres of smoke on the line that block sight
    float smokeInsideRange;    // sv.ai.sight.smokeInsideRange: a bot inside a cloud sees no farther than this
    float foliageDepth;        // sv.ai.sight.foliageDepth: a target this far behind the first leaf surface is hidden
    float foliageRevealRange;  // sv.ai.sight.foliageRevealRange: closer than this, leaves never hide a target
    float foliageRevealTime;   // sv.ai.sight.foliageRevealTime: a target that attacked the bot this recently is not hidden by leaves
};

// The occlusion answer for one sight line (IAIObjectEnvironment::testBotSightOcclusion).
struct Occlusion
{
    bool  smokeBlocked;        // the line runs through more smoke than smokeBlockLength, or the eye is inside a cloud and the target is beyond smokeInsideRange
    bool  eyeInSmoke;          // the line starts inside a cloud
    float smokeLength;         // metres of smoke on the line
    int   smokeClouds;         // live clouds when tested
    bool  foliageHit;          // a leaf surface lies on the line
    float foliageDepth;        // how far the target point lies behind the first leaf surface, metres (0 without a hit)
};

// Body part a multi-point sight line found visible. The vanilla aim point is tried first; head,
// chest and thigh (in that order) only when it is hidden. PartVanilla is never stored in
// SensedObject::m_sightPart (the record then keeps 0 = retail sense point and retail aim).
enum Part
{
    PartNone    = 0,
    PartHead    = 1,
    PartChest   = 2,
    PartThigh   = 3,
    PartVanilla = 4
};

inline const char* partName(int part)
{
    switch (part)
    {
    case PartHead:    return "head";
    case PartChest:   return "chest";
    case PartThigh:   return "thigh";
    case PartVanilla: return "vanilla";
    default:          return "none";
    }
}

inline Settings defaults()
{
    Settings s;
    s.multiPoint         = true;
    s.smoke              = true;
    s.foliage            = true;
    s.smokeRadius        = 6.0f;
    s.smokeGrowTime      = 3.0f;
    s.smokeGrenadeTime   = 35.0f;
    s.smokeVehicleTime   = 25.0f;
    s.smokeBlockLength   = 2.0f;
    s.smokeInsideRange   = 3.0f;
    s.foliageDepth       = 1.5f;
    s.foliageRevealRange = 8.0f;
    s.foliageRevealTime  = 5.0f;
    return s;
}

// Engine-side storage. Each image that includes this header gets its own copy; only the engine's
// copy is ever written by the console, and the AI DLL reads the engine's through the environment.
inline Settings& hostSettings()
{
    static Settings settings = defaults();
    return settings;
}

inline float clampMin(float v, float lo) { return v < lo ? lo : v; }

} // namespace botsight
} // namespace hfe
} // namespace dice

#endif // CORE_BOTSIGHTSETTINGS_H
