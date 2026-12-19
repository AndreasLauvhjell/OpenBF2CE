// [CHOSEN, not recovered] Modern menu hooks for the retail menu logic classes.
// Without BF2_MODERN_MENU (dedicated, editor, non-Windows builds) every hook does nothing.
#ifndef MENU_MODERN_BRIDGE_H
#define MENU_MODERN_BRIDGE_H

namespace dice { namespace hfe { namespace modern {

#if defined(BF2_MODERN_MENU)

// MainMenuLogic::init: registers openbf2.menu.* and runs the client settings file (once).
void onMainMenuInit();

// MainMenuLogic::deactivate: releases the menu movie.
void onMainMenuClose();

// MainMenuLogic: true while the modern main menu replaces mainMenu.swf this frame.
bool mainMenuActive();
// Draws the main menu inside the current scene. False: draw the swf instead.
bool drawMainMenu();

// BetweenRoundsLogic: init decides between loading and end of round; display draws that page
// (false: draw the swf). While the page is shown the swf must not get the mouse.
void onBetweenRoundsInit();
bool drawBetweenRounds();
bool betweenRoundsHasMouse();

void mouseMove(int x, int y);
void mouseButton(bool down);
void character(char c);

#else

inline void onMainMenuInit() {}
inline void onMainMenuClose() {}
inline bool mainMenuActive() { return false; }
inline bool drawMainMenu() { return false; }
inline void onBetweenRoundsInit() {}
inline bool drawBetweenRounds() { return false; }
inline bool betweenRoundsHasMouse() { return false; }
inline void mouseMove(int, int) {}
inline void mouseButton(bool) {}
inline void character(char) {}

#endif

} } }

#endif
