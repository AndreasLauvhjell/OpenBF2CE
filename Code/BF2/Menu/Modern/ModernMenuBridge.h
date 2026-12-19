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

// Menu open and close timing (openbf2.menu.openDelay, closeDelay).
// BF2Engine: the menu key in game. Returns the delay in seconds before the menu is created.
float menuOpenDelay(float retail);
// MainMenuLogic::onEscape: true when the menu has been open long enough to close it again.
bool menuCloseAllowed(bool retail);
// MainMenuLogic::display: writes the time from the menu key to the first frame in menutiming.log.
void menuFrameShown();

// MainMenuLogic: true while the modern main menu replaces mainMenu.swf this frame.
// After the Flash movie was loaded (it is, also under the modern menu), for menutiming.log.
void menuMovieLoaded();
bool mainMenuActive();
// Once per frame while the modern main menu is up.
void menuUpdate();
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
inline float menuOpenDelay(float retail) { return retail; }
inline bool menuCloseAllowed(bool retail) { return retail; }
inline void menuFrameShown() {}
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
