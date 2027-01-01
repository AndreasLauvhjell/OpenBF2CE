// [CHOSEN, not recovered] One choice for the player that turns the costly effects of the 2026 shaders down together: openbf2.gfx.enhanced.quality.
//
// 3 = high (default): every switch as the settings file has it. Nothing is changed.
// 2 = medium, 1 = low: the switches of the table below get at most the value that stands there.
//
// A level is a limit. It never turns on or raises an effect that the settings file has off or lower (kCheaperWhenHigher: the other way round).
// Going back to a higher level brings the values of the settings file back. A single switch that is changed after the level counts, until the level is set again.
// Only switches that work at once stand here. The level changes how exactly light, shadow and mirrors are worked out, not what light it is, how much fog there is, how well smoke hides or how much grass stands:
// nobody sees more than others because of it. FSR is a choice of its own, and so is globalLight (the light worked out beforehand).
//
// The console thread alone calls this. Every value is an atomic, so a frame that is drawn meanwhile may mix the levels once.
#pragma once
#include "EnhancedSwitches.h"

namespace bf2gfx11 {
namespace enhanced {
namespace quality {

enum Level { Low = 1, Medium = 2, High = 3 };

enum Kind {
    kCheaperWhenLower,          // -1 means "no limit" here (lampShadow and the like), so it counts as the highest value
    kCheaperWhenHigher          // 0 = off is the dearest
};

template <class T> struct Row {
    std::atomic<T> Switches::* which;
    Kind kind;
    T low, medium;              // the limits
    bool inMedium;              // false: medium leaves this switch alone
    T file;                     // the value before the level, and the one that the level wrote
    T written;
    bool changed;
};

// The value that counts with this limit.
template <class T> inline T limited(T value, T limit, Kind kind)
{
    if (kind == kCheaperWhenHigher) return value > limit ? value : limit;
    if (value < T(0)) return limit;
    return value < limit ? value : limit;
}

// Returns true when the switch has another value than in the settings file.
template <class T> inline bool apply(Row<T>& row, int level)
{
    std::atomic<T>& value = settings().*row.which;
    const T now = value.load(std::memory_order_relaxed);
    // Somebody wrote the switch since the last level: that is the value to come back to.
    if (!row.changed || now != row.written) row.file = now;
    const bool limits = level == Low || (level == Medium && row.inMedium);
    row.written = limits ? limited(row.file, level == Low ? row.low : row.medium, row.kind) : row.file;
    row.changed = row.written != row.file;
    value.store(row.written, std::memory_order_relaxed);
    return row.changed;
}

inline int& current()
{
    static int level = High;
    return level;
}

// Sets the level and returns how many switches now differ from the settings file. Numbers outside 1 to 3 count as the nearest one.
// night = a night level with the shaders of the day is loaded: medium keeps volumetricFog there, because the glow of the lamps (lampFog, lampSeen) is drawn with it.
inline int set(int level, bool night)
{
    level = level < Low ? Low : level > High ? High : level;
    typedef Switches S;
    // The numbers of the graphics card behind each line: docs/bf2ce/dx12-enhanced.md, "Quality levels".
    static Row<int> numbers[] = {
        // switch                kind                low medium  in medium
        { &S::sunMap,            kCheaperWhenLower,  0,  0,      false, 0, 0, false },      // the shadows in the light maps, in .sunground and those of the original game stay
        { &S::thingShadows,      kCheaperWhenLower,  0,  0,      true,  0, 0, false },      // soldiers and vehicles keep the moving shadows of the original game
        { &S::bounceLight,       kCheaperWhenLower,  0,  0,      false, 0, 0, false },      // ssao takes over where the settings file has it on
        { &S::volumetricFog,     kCheaperWhenLower,  0,  0,      true,  0, 0, false },      // the same amount of fog, in one colour. Medium: by day only
        { &S::godRays,           kCheaperWhenLower,  0,  0,      true,  0, 0, false },
        { &S::localMirror,       kCheaperWhenLower,  0,  0,      false, 0, 0, false },      // things mirror the sky and no rooms
        { &S::waterMirror,       kCheaperWhenLower,  0,  0,      false, 0, 0, false },
        { &S::softShadows,       kCheaperWhenLower,  0,  0,      false, 0, 0, false },
        { &S::lampShadow,        kCheaperWhenLower,  0,  16,     true,  0, 0, false },
        { &S::lampShadowQuick,   kCheaperWhenLower,  0,  2,      true,  0, 0, false },
        { &S::lampShadowMoving,  kCheaperWhenLower,  0,  4,      true,  0, 0, false },
        { &S::smokeLightFast,    kCheaperWhenHigher, 2,  2,      true,  0, 0, false },
    };
    static Row<float> parts[] = {
        { &S::streetMirror,      kCheaperWhenLower,  0.0f, 0.0f, false, 0.0f, 0.0f, false },
        { &S::lampContact,       kCheaperWhenLower,  0.0f, 0.0f, true,  0.0f, 0.0f, false },
        { &S::handShade,         kCheaperWhenLower,  0.0f, 0.0f, true,  0.0f, 0.0f, false },
        { &S::parallaxShadow,    kCheaperWhenLower,  0.0f, 0.0f, true,  0.0f, 0.0f, false },
        { &S::parallaxStrength,  kCheaperWhenLower,  0.0f, 0.0f, false, 0.0f, 0.0f, false },    // not `parallax`: the height maps are loaded with a level, and high must work again at once
        { &S::closeDetail,       kCheaperWhenLower,  0.0f, 0.0f, false, 0.0f, 0.0f, false },
        { &S::wheelDust,         kCheaperWhenLower,  0.0f, 0.0f, false, 0.0f, 0.0f, false },
    };
    int changed = 0;
    for (Row<int>& row : numbers) changed += apply(row, night && level == Medium && row.which == &S::volumetricFog ? int(High) : level) ? 1 : 0;
    for (Row<float>& row : parts) changed += apply(row, level) ? 1 : 0;
    current() = level;
    return changed;
}

} // namespace quality
} // namespace enhanced
} // namespace bf2gfx11
