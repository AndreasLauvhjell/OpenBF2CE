// [CHOSEN, not recovered] Free aim: a comm rose opens around the aim instead of the screen middle.
// BF2HudManager::enablePointer moves the rose nodes and the pointer start; handleGameInput moves the
// area that holds the pointer by the same amount. Client only. Without free aim the shift is zero.

#ifndef MENU_HUDFREEAIMROSE_H
#define MENU_HUDFREEAIMROSE_H

#include "../Core/BuildConfig.h"

#if !DEDICATED

namespace dice {
namespace hfe {
namespace hud {
namespace freeaimrose {

// Where the open rose sits, from its authored place, in HUD units (x right, y down). Valid from the
// enablePointer call of a rose mode until the next one.
float shiftX();
float shiftY();

} // namespace freeaimrose
} // namespace hud
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // MENU_HUDFREEAIMROSE_H
