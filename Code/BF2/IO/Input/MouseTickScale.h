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

} // namespace mousetick
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_INPUT_MOUSETICKSCALE_H
