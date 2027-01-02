// [CHOSEN, not recovered] Choices for the player that turn the costly effects of the 2026 shaders down, or make them finer, as the graphics menu of other games does:
//   openbf2.gfx.enhanced.quality         one choice for everything
//   openbf2.gfx.enhanced.quality<Group>  one choice for each subject (Shadows, LampShadows, ContactShade, Fog, Reflections, Water, Surfaces, Ground, Smoke, GlobalLight)
//
// 0 = off, 1 = low, 2 = medium, 3 = high: every switch as the settings file has it, 4 = finer than that, for strong cards. A group at -1 (default) follows `quality`.
//
// 0 to 2 are limits. They never turn on or raise an effect that the settings file has off or lower (kCheaperWhenHigher: the other way round). 4 raises only how exactly an effect is worked out; it turns nothing on.
// Going back to 3 brings the values of the settings file back. A single switch that is changed after the level counts, until a level is set again.
// Only switches that work at once stand here. No level changes how much fog there is, how well smoke hides or how much grass stands: nobody sees more than others because of it.
// FSR and the effects of the eye (glare, exposure, depth of field and the like) are choices of their own. qualityGlobalLight changes the light itself, so `quality` never turns it down.
//
// The console thread alone calls this. Every value is an atomic, so a frame that is drawn meanwhile may mix the levels once.
#pragma once
#include "EnhancedSwitches.h"

namespace bf2gfx11 {
namespace enhanced {
namespace quality {

enum Level { Follow = -1, Off = 0, Low = 1, Medium = 2, High = 3, Finer = 4 };

enum Group { Shadows, LampShadows, ContactShade, Fog, Reflections, Water, Surfaces, Ground, Smoke, GlobalLight, GroupCount };

// What each group gets from `quality` 1 and 2. 3 and 4 count for every group.
inline int preset(int level, Group group)
{
    //                                       Shadows LampShadows ContactShade Fog Reflections Water   Surfaces Ground Smoke   GlobalLight
    static const int low[GroupCount]    = {  Off,    Off,        Low,         Off, Low,       Medium, Off,     High,  Low,    High };
    static const int medium[GroupCount] = {  Medium, Medium,     High,        Low, High,      High,   Medium,  High,  Medium, High };
    return level == Low ? low[group] : level == Medium ? medium[group] : level;
}

enum Kind {
    kCheaperWhenLower,          // a value below 0 means "no limit" here (lampShadow and the like), so it counts as the highest value
    kCheaperWhenHigher          // the lowest value is the dearest
};

enum { kKeep = -1000 };         // this level leaves the switch alone

template <class T> struct Row {
    Group group;
    std::atomic<T> Switches::* which;
    Kind kind;
    T level[3];                 // the limits of off, low and medium
    T finer;                    // at least as fine as this
    T file;                     // the value before the level, and the one that the level wrote
    T written;
    bool changed;
};

// The cheaper one (finer = false) or the dearer one of two values.
template <class T> inline T choose(T value, T other, Kind kind, bool finer)
{
    if (kind == kCheaperWhenHigher) return (value > other) != finer ? value : other;
    if (value < T(0)) return finer ? value : other;
    return (value < other) != finer ? value : other;
}

// Returns true when the switch has another value than in the settings file.
template <class T> inline bool apply(Row<T>& row, int level)
{
    std::atomic<T>& value = settings().*row.which;
    const T now = value.load(std::memory_order_relaxed);
    // Somebody wrote the switch since the last level: that is the value to come back to.
    if (!row.changed || now != row.written) row.file = now;
    const T bound = level == High ? T(kKeep) : level == Finer ? row.finer : row.level[level];
    row.written = bound == T(kKeep) ? row.file : choose(row.file, bound, row.kind, level == Finer);
    row.changed = row.written != row.file;
    value.store(row.written, std::memory_order_relaxed);
    return row.changed;
}

struct Choice {
    int level = High;
    int group[GroupCount] = { Follow, Follow, Follow, Follow, Follow, Follow, Follow, Follow, Follow, Follow };
};
inline Choice& current()
{
    static Choice choice;
    return choice;
}

// The level that counts for a group.
inline int levelOf(Group group)
{
    const Choice& c = current();
    return c.group[group] == Follow ? preset(c.level, group) : c.group[group];
}

// Writes the switches of all groups and returns how many now differ from the settings file.
// night = a night level with the shaders of the day is loaded: Fog 1 keeps volumetricFog there, because the glow of the lamps (lampFog, lampSeen) is drawn with it.
inline int applyAll(bool night)
{
    typedef Switches S;
    enum { K = kKeep };
    const Kind L = kCheaperWhenLower, H = kCheaperWhenHigher;
    // The numbers of the graphics card behind the lines: docs/bf2ce/dx12-enhanced.md, "Quality levels". A switch stands in one group only.
    static Row<int> numbers[] = {
        // group         switch                 kind  off   low   medium  finer
        { Shadows,       &S::thingShadows,      L,  { 0,    0,    0 },    K,    0, 0, false },      // soldiers and vehicles keep the moving shadows of the original game
        { Shadows,       &S::sunMapSize,        L,  { K,    2048, K },    8192, 0, 0, false },
        { Shadows,       &S::softShadows,       L,  { 0,    0,    K },    K,    0, 0, false },
        { Shadows,       &S::sunMap,            L,  { 0,    K,    K },    K,    0, 0, false },      // the shadows in the light maps, in .sunground and those of the original game stay
        { LampShadows,   &S::lampShadow,        L,  { 0,    8,    16 },   K,    0, 0, false },
        { LampShadows,   &S::lampShadowQuick,   L,  { 0,    0,    2 },    K,    0, 0, false },
        { LampShadows,   &S::lampShadowMoving,  L,  { 0,    0,    4 },    K,    0, 0, false },
        { LampShadows,   &S::lampShadowSoft,    H,  { K,    K,    K },    1,    0, 0, false },      // 2 is the cheaper soft edge. 0 = sharp stays sharp
        { LampShadows,   &S::lampShadowSize,    L,  { K,    K,    K },    512,  0, 0, false },
        { ContactShade,  &S::bounceDetail,      L,  { K,    K,    0 },    2,    0, 0, false },
        { ContactShade,  &S::bounceLight,       L,  { 0,    0,    K },    K,    0, 0, false },      // ssao takes over where the settings file has it on
        { ContactShade,  &S::ssao,              L,  { 0,    K,    K },    K,    0, 0, false },
        { Fog,           &S::godRays,           L,  { 0,    0,    0 },    K,    0, 0, false },
        { Fog,           &S::volumetricFog,     L,  { 0,    0,    K },    K,    0, 0, false },      // the same amount of fog, in one colour. Low: by day only
        { Fog,           &S::fogDetail,         L,  { K,    K,    K },    2,    0, 0, false },
        { Reflections,   &S::localMirror,       L,  { 0,    0,    K },    K,    0, 0, false },      // things mirror the sky and no rooms
        { Reflections,   &S::skyMirror,         L,  { 0,    K,    K },    K,    0, 0, false },      // the reflection maps of the original game
        { Reflections,   &S::mirrorDetail,      L,  { K,    K,    K },    2,    0, 0, false },
        { Water,         &S::waterMirror,       L,  { 0,    0,    0 },    K,    0, 0, false },
        { Ground,        &S::groundTiling,      L,  { 0,    K,    K },    K,    0, 0, false },
        { Smoke,         &S::smokeLightFast,    H,  { 2,    2,    2 },    0,    0, 0, false },
        { Smoke,         &S::smokeEffects,      L,  { 0,    K,    K },    K,    0, 0, false },      // smoke as in the original game. It hides the same
        { GlobalLight,   &S::bounceDirections,  L,  { 0,    0,    0 },    K,    0, 0, false },
        { GlobalLight,   &S::bounceFine,        L,  { 0,    0,    K },    K,    0, 0, false },
        { GlobalLight,   &S::globalLight,       L,  { 0,    K,    K },    K,    0, 0, false },
    };
    constexpr float F = float(kKeep);
    static Row<float> parts[] = {
        { Shadows,       &S::handShade,         L,  { 0,    0,    0 },    F,    0, 0, false },
        { LampShadows,   &S::lampContact,       L,  { 0,    0,    0 },    F,    0, 0, false },
        { Reflections,   &S::streetMirror,      L,  { 0,    0,    0 },    F,    0, 0, false },
        { Water,         &S::waterWake,         L,  { 0,    0,    F },    F,    0, 0, false },
        { Water,         &S::waterFoam,         L,  { 0,    F,    F },    F,    0, 0, false },
        { Surfaces,      &S::parallaxShadow,    L,  { 0,    0,    0 },    F,    0, 0, false },
        { Surfaces,      &S::closeDetail,       L,  { 0,    0,    F },    F,    0, 0, false },
        { Surfaces,      &S::parallaxStrength,  L,  { 0,    F,    F },    F,    0, 0, false },      // not `parallax`: the height maps are loaded with a level, and high must work again at once
        { Ground,        &S::wetGround,         L,  { 0,    0,    0 },    F,    0, 0, false },
        { Ground,        &S::rockRelief,        L,  { 0,    0,    F },    F,    0, 0, false },
        { Ground,        &S::farRelief,         L,  { 0,    0,    F },    F,    0, 0, false },
        { Smoke,         &S::smokeShade,        L,  { 0,    0,    F },    F,    0, 0, false },
        { Smoke,         &S::smokeAir,          L,  { 0,    0,    F },    F,    0, 0, false },
        { Smoke,         &S::wheelDust,         L,  { 0,    0,    F },    F,    0, 0, false },
    };
    int changed = 0;
    for (Row<int>& row : numbers) {
        const int level = levelOf(row.group);
        changed += apply(row, night && level == Low && row.which == &S::volumetricFog ? int(High) : level) ? 1 : 0;
    }
    for (Row<float>& row : parts) changed += apply(row, levelOf(row.group)) ? 1 : 0;
    return changed;
}

// openbf2.gfx.enhanced.quality: numbers outside 1 to 4 count as the nearest one.
inline int set(int level, bool night)
{
    current().level = level < Low ? int(Low) : level > Finer ? int(Finer) : level;
    return applyAll(night);
}

// openbf2.gfx.enhanced.quality<Group>: -1 to 4.
inline int setGroup(Group group, int level, bool night)
{
    current().group[group] = level < Follow ? int(Follow) : level > Finer ? int(Finer) : level;
    return applyAll(night);
}

} // namespace quality
} // namespace enhanced
} // namespace bf2gfx11
