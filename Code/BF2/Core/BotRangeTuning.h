// [CHOSEN, not recovered] Own-use bot tuning (mod/bot-sniper, no upstream issue): multipliers on
// the AI weapon ranges that bots read (ai::WeaponObject::getMaxRange and
// getOptimalRangePercentage), so a test can lengthen every bot weapon's preferred range without
// editing each Weapons.ai. Two groups: hand weapons (the weapon's root parent is a soldier) and
// vehicle weapons (everything else: vehicles and emplacements). All default to 1, which leaves the
// retail values untouched. Set from the dedicated server console or ServerSettings.con through
// openbf2.sv.botWeaponMaxRangeMult, botWeaponOptimalRangeMult, botVehicleMaxRangeMult and
// botVehicleOptimalRangeMult (Game/Main/OpenBF2Console.cpp); they apply immediately.

#ifndef CORE_BOTRANGETUNING_H
#define CORE_BOTRANGETUNING_H

namespace dice {
namespace hfe {
namespace botrange {

struct Multipliers
{
    float weaponMaxRange;
    float weaponOptimalRange;
    float vehicleMaxRange;
    float vehicleOptimalRange;
};

// The single instance, shared by every translation unit of the image.
inline Multipliers& multipliers()
{
    static Multipliers values = { 1.0f, 1.0f, 1.0f, 1.0f };
    return values;
}

inline float weaponMaxRange()            { return multipliers().weaponMaxRange; }
inline float weaponOptimalRange()        { return multipliers().weaponOptimalRange; }
inline float vehicleMaxRange()           { return multipliers().vehicleMaxRange; }
inline float vehicleOptimalRange()       { return multipliers().vehicleOptimalRange; }
inline void setWeaponMaxRange(float v)      { multipliers().weaponMaxRange = v; }
inline void setWeaponOptimalRange(float v)  { multipliers().weaponOptimalRange = v; }
inline void setVehicleMaxRange(float v)     { multipliers().vehicleMaxRange = v; }
inline void setVehicleOptimalRange(float v) { multipliers().vehicleOptimalRange = v; }

} // namespace botrange
} // namespace hfe
} // namespace dice

#endif // CORE_BOTRANGETUNING_H
