// [CHOSEN, not recovered] The single place for tick-rate scaling of mouse input.
//
// A mouse axis holds the counts of one input tick (MouseDevice::updateSamples sums the device data of
// one InputManager::update pass, one pass per simulation tick). Retail runs at 30 Hz, so every
// reader that takes a mouse axis as a per-tick level (vehicle controls, turrets, free cameras) is
// tuned to one 30 Hz tick's counts. At a higher rate a tick holds fewer counts, so those readers are
// scaled by rate / 30 (tickrate::retailTickAmountScale, read live, exactly 1.0f at 30 Hz). Readers
// that SUM the counts (the soldier look, the HUD pointer and commander map in GameInput) are
// tick-independent and are not scaled.
//
// The rules, all here so a new tick rate needs no change anywhere else:
// - playerAxisScale: every PlayerInput axis read from the mouse, except PIMouseLookX/Y, at the
//   source (io::getPlayerInput). GameInput is never scaled.
// - mouseLookScale: PIMouseLookX/Y keep raw counts in PlayerInput (the soldier sums them); the
//   readers that take them as a level (RotationalBundle, EngineBase) scale them, for human players
//   only (an AI player writes a held level, not mouse counts).
// - Spreading (below): the X/Y counts of one frame are shared over the frame's ticks.

#ifndef IO_INPUT_MOUSETICKSCALE_H
#define IO_INPUT_MOUSETICKSCALE_H

#include "Input.h"
#include "../../Core/SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace io {
namespace mousetick {

// True for the two mouse-look ids, whose raw counts the soldier look sums.
inline bool isMouseLookAxis(PlayerInputMap map)
{
    return map == PIMouseLookX || map == PIMouseLookY;
}

// Scale for a PlayerInput axis whose current value came from the mouse (fromMouse). 1.0f at 30 Hz,
// for non-mouse values and for the mouse-look ids.
inline float playerAxisScale(PlayerInputMap id, bool fromMouse)
{
    if (tickrate::isRetailRate() || !fromMouse || isMouseLookAxis(id))
        return 1.0f;
    return tickrate::retailTickAmountScale();
}

// Scale for a mapped input read as a per-tick level by a vehicle part (RotationalBundle, EngineBase).
// Only a human player's mouse-look ids are scaled. aiPlayer is evaluated by the caller only off
// retail rate, so 30 Hz makes no extra call.
inline float mouseLookScale(PlayerInputMap map, bool aiPlayer)
{
    if (tickrate::isRetailRate() || aiPlayer || !isMouseLookAxis(map))
        return 1.0f;
    return tickrate::retailTickAmountScale();
}

// [CHOSEN, not recovered] A LEVEL (a regulation, an auto input) that code writes into a PlayerInput axis. A
// mouse-look axis holds one tick's counts and the readers multiply it by mouseLookScale, so the level is
// written divided by that scale and the reader sees exactly the level. The two helpers are the pair to
// use for every non-mouse value that goes into a mouse axis (RotationalBundle::preHandlePlayerInput,
// PlayerControlObject::regulateInput); 1.0f at 30 Hz and for every other input.
inline float axisToLevel(PlayerInputMap map, float axisValue)  { return axisValue * mouseLookScale(map, false); }
inline float levelToAxis(PlayerInputMap map, float level)      { return level / mouseLookScale(map, false); }


// [CHOSEN, not recovered] Spreading one frame's mouse movement over its ticks.
//
// InputManager::update runs one input pass per simulation tick of the frame. The mouse device gives
// each earlier pass the reports older than that pass's time window and the last pass all the rest.
// Raw input reports are stamped when the frame pumps them, so a frame with two ticks gave the first
// tick nothing and the second tick everything. A level reader such as a turret then saw 0, 2x, 0, 2x,
// and its acceleration limit did not let the turn speed build up. Off 30 Hz the X/Y counts of the
// frame are therefore shared evenly over its passes, in whole counts, so the frame's total is
// unchanged. Buttons and the wheel keep their time stamps. openbf2.input.spreadMouseTicks 0 turns
// it off. At 30 Hz nothing changes.

// The openbf2.input.spreadMouseTicks switch (default on; one instance per image).
inline bool& spreadSwitch()
{
    static bool on = true;
    return on;
}
inline bool spreadMouseTicks()              { return spreadSwitch(); }
inline void setSpreadMouseTicks(bool on)    { spreadSwitch() = on; }

// Input passes of the current frame still to run, the coming one included; 0 outside
// InputManager::update.
inline int& passesLeftSlot()
{
    static int passes = 0;
    return passes;
}
inline void setPassesLeft(int passes)       { passesLeftSlot() = passes; }

// The number of passes the mouse device shares its X/Y counts over in this pass, or 0 when it must
// not share: switch off, retail rate, or a pass outside InputManager::update.
inline int spreadPasses()
{
    return (spreadSwitch() && !tickrate::isRetailRate()) ? passesLeftSlot() : 0;
}

// This pass's share of the counts still waiting; the rest stays in waiting. The last pass takes all.
inline long takeShare(long& waiting, int passes)
{
    const long share = passes > 1 ? waiting / passes : waiting;
    waiting -= share;
    return share;
}

// [CHOSEN, not recovered] Mouse level smoothing above 120 Hz (openbf2.input.smoothMouseTicks, default on).
//
// A level reader (RotationalBundle, EngineBase, turrets) takes the counts of ONE tick times rate / 30
// as the stick level. A mouse reports whole counts, so at 480 Hz a slow movement is 0, 1, 0, 0, 2 counts a
// tick, which the readers see as 0, 16, 0, 0, 32: spikes that the per-tick acceleration and speed limits
// clip, so the turn comes out too slow and uneven ("sluggish" jet and APC turret above 120 Hz). Above
// 120 Hz the X/Y counts of each tick are therefore averaged over the last rate / 120 ticks (one 120 Hz
// tick, 8.3 ms: 2 ticks at 240 Hz, 4 at 480 Hz): the readers then see what they see at 120 Hz, which is
// confirmed in play, and the +-16 fine-axis clamp bites as rarely as there. The sum over time is
// unchanged (the soldier look sums the counts), the added delay is half a 120 Hz tick (about 4 ms).
// 30, 60 and 120 Hz stay as they are.
inline bool& smoothSwitch()
{
    static bool on = true;
    return on;
}
inline bool smoothMouseTicks()              { return smoothSwitch(); }
inline void setSmoothMouseTicks(bool on)    { smoothSwitch() = on; }

// Averaging window in ticks for the current rate: 1 (no smoothing) up to 120 Hz or with the switch off.
inline int smoothWindowTicks()
{
    if (!smoothSwitch() || tickrate::ticksPerSecond() <= 120)
        return 1;
    const int n = tickrate::ticksPerSecond() / 120;
    return n < 1 ? 1 : (n > 16 ? 16 : n);
}

// Moving average of one axis: pushes this tick's counts, returns the mean of the last window ticks.
// state holds the ring (up to 16 values), the write position and the window used last time; a change of
// window clears the ring.
struct SmoothState
{
    float ring[16];
    int   head;
    int   window;
};

inline float smoothCounts(SmoothState& state, float counts, int window)
{
    if (window <= 1)
    {
        state.window = 1;
        return counts;
    }
    if (state.window != window)
    {
        for (int i = 0; i < 16; ++i)
            state.ring[i] = 0.0f;
        state.head = 0;
        state.window = window;
    }
    state.ring[state.head] = counts;
    state.head = (state.head + 1) % window;
    float sum = 0.0f;
    for (int i = 0; i < window; ++i)
        sum += state.ring[i];
    return sum / static_cast<float>(window);
}

} // namespace mousetick
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_INPUT_MOUSETICKSCALE_H
