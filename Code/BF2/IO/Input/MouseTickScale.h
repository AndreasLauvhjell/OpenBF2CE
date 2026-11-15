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
// - mouseLookBankScale: the RotationalBundle excess-input bank cap for a mouse-look axis.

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

// Scale for the RotationalBundle excess-input bank cap (retail 40) of an axis mapped to map.
inline float mouseLookBankScale(PlayerInputMap map)
{
    return isMouseLookAxis(map) ? tickrate::retailTickAmountScale() : 1.0f;
}

} // namespace mousetick
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_INPUT_MOUSETICKSCALE_H
