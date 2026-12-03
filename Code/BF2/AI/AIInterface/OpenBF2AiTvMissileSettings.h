// [CHOSEN, not recovered] Personal mod: bot gunners use TV-guided missiles (AH-1Z Hellfire, Havoc Ataka,
// Z-10 HJ8). No retail image has any of this; retail bots never fire TV-guided launchers.
//
// The block is shared by the dedicated server image (console side, Game/Main/OpenBF2BotTvMissileConsole.cpp,
// and the engine hooks in Game/Objects/Weapons/BotTvMissile.cpp) and the AIDLL (BBPFireInfantery.cpp,
// BBFire.cpp, BAPConTvLineOfFire.cpp). The server publishes one OpenBF2AiTvMissileSettings in the class
// manager under kOpenBF2AiTvMissileSettingsName the first time any openbf2.sv.ai.bot.tvMissile* switch is
// set. Until then nobody finds the block and every path is vanilla. The block is a plain struct without
// virtual functions, written by the console and read in the same process; the two function pointers are
// engine services the AIDLL calls (filled before the block is published).
//
// Why the AI target travels through this block and not through IWeapon::setTarget: the retail
// WeaponObject::setTarget (bf2 ia32 0x8423250) resolves its argument through GameLogic::getTargetObject
// (0x80D6CA0, the laser-designator TargetObject registry, not an AI information handle) and then calls
// GenericFireArm::setTargetObject (0x8254470), which hands the object to the target component as its
// locked target (vtable +0xA4). For an LPTargetComp (0x8274A20) that replaces the owned TargetObject
// marker the missile follows with the enemy vehicle; enableTargetObject then treats the vehicle as a
// TargetObject and updateTargetObject moves it. The guided plan therefore calls setAiTarget below.

#ifndef AI_AIINTERFACE_OPENBF2AITVMISSILESETTINGS_H
#define AI_AIINTERFACE_OPENBF2AITVMISSILESETTINGS_H

namespace dice {
namespace hfe {

namespace world { class IObject; }

/// Class manager simple-singleton name of the bot TV-missile settings block.
static const char* const kOpenBF2AiTvMissileSettingsName = "OpenBF2AiTvMissileSettings";

/// Switch values per scope: index 0 is the global value, 1 and 2 the .t1 / .t2 overrides. A negative
/// team value means "use the global value". kMinRange / kMaxRange have no team scope (the code-made AI
/// weapon template is shared by both teams); their team slots stay -1.
struct OpenBF2AiTvMissileSettings
{
    enum Kind
    {
        kMode = 0,        // tvMissile: 0 = vanilla, 1 = bot gunners use TV-guided launchers
        kAimError,        // tvMissile.aimError: radius (m) of the random aim offset, drawn once per launch
        kAimDelay,        // tvMissile.aimDelay: seconds the steer point lags the target's position
        kAimUp,           // tvMissile.aimUp: metres above the target's root position the steer point sits
        kLineOfFire,      // tvMissile.lineOfFire: 1 = fire only with a clear line launcher -> target, else gun
        kLog,             // tvMissile.log: 1 = [tvbot] lines (also needs openbf2.sv.debug.log where it exists)
        kMinRange,        // tvMissile.minRange: code-made AI weapon template, metres (global only)
        kMaxRange,        // tvMissile.maxRange: code-made AI weapon template, metres (global only)
        kKindCount
    };

    float values[kKindCount][3];

    /// Engine service: the AI target of the bot's current guided fire plan (null = no target object,
    /// the plan looks at a point). The engine keeps a weak reference per player id.
    void (*setAiTarget)(int playerId, world::IObject* target);

    /// Engine service: writes one "[tvbot] <text>" line when logging is on for the side.
    void (*logLine)(int side, const char* text);

    /// Engine: how many code-made AI weapon templates exist (TV launchers without an aiTemplate).
    int codeTemplates;

    /// The value the given side uses (side 1 or 2 reads its team override when that is not negative).
    float effective(int kind, int side) const
    {
        if (side == 1 || side == 2)
        {
            const float team = values[kind][side];
            if (!(team < 0.0f))
                return team;
        }
        return values[kind][0];
    }

    /// True when the feature is on for the side (tvMissile != 0).
    bool on(int side) const { return effective(kMode, side) != 0.0f; }

    /// True when any scope switches the feature on (the shared AI weapon template is needed).
    bool anyOn() const { return on(0) || on(1) || on(2); }
};

/// [EV switches] echo names, in Kind order: the long name after "openbf2.sv.ai." and the short
/// ev=start key (the echo appends 1 / 2 for the team values). The AI test branch (wtas) adds these to
/// its echo when it takes this branch in; kMinRange / kMaxRange are global, echo only the global value.
static const char* const kOpenBF2AiTvMissileEchoLong[OpenBF2AiTvMissileSettings::kKindCount] = {
    "bot.tvMissile", "bot.tvMissile.aimError", "bot.tvMissile.aimDelay", "bot.tvMissile.aimUp",
    "bot.tvMissile.lineOfFire", "bot.tvMissile.log", "bot.tvMissile.minRange", "bot.tvMissile.maxRange"
};
static const char* const kOpenBF2AiTvMissileEchoShort[OpenBF2AiTvMissileSettings::kKindCount] = {
    "tvm", "tvmErr", "tvmDelay", "tvmUp", "tvmLof", "tvmLog", "tvmMinRange", "tvmMaxRange"
};

} // namespace hfe
} // namespace dice

#endif // AI_AIINTERFACE_OPENBF2AITVMISSILESETTINGS_H
