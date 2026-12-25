#ifndef BF2_GEOM_LODSTEADY_H
#define BF2_GEOM_LODSTEADY_H

// [CHOSEN, not recovered] openbf2.gfx.lodSteady. The game takes the level of detail of a house, a vehicle or a soldier from the
// distance alone. A thing that stands exactly at a limit can change between two models from frame to frame, because the camera or
// the thing itself moves by a millimetre. With the switch the simpler model stays until the thing is 3 % nearer than the limit.
// The change to the simpler model comes at the same distance as before. Off = the choice of the original game.

#include <atomic>

namespace dice { namespace hfe { namespace geom {

inline std::atomic<bool>& lodSteady() { static std::atomic<bool> on{false}; return on; }

/// The level to draw. `selected` = the choice of the game, `shown` = the level of the last frame. limits[i] * scale is the distance
/// where level i ends, `nearness` the value that the game compares with it, `distance` the whole distance to the camera (with zoom).
inline unsigned int steadyLod(unsigned int selected, unsigned int shown, const float* limits, unsigned int count, float scale,
    float nearness, float distance)
{
    if (selected >= shown || !lodSteady().load(std::memory_order_relaxed)) return selected;
    const float later = nearness + 0.03f * distance;
    while (selected < shown && selected < count && limits[selected] * scale < later) ++selected;
    return selected;
}

} } }

#endif
