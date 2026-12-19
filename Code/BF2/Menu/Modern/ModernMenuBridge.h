// [CHOSEN, not recovered] Modern menu hooks for the retail menu logic classes.
// Without BF2_MODERN_MENU (dedicated, editor, non-Windows builds) every hook does nothing.
#ifndef MENU_MODERN_BRIDGE_H
#define MENU_MODERN_BRIDGE_H

namespace dice { namespace hfe { namespace modern {

#if defined(BF2_MODERN_MENU)

// MainMenuLogic::init: registers openbf2.menu.* and runs the client settings file (once).
void onMainMenuInit();

// MainMenuLogic: true while the modern main menu replaces mainMenu.swf this frame.
bool mainMenuActive();
// Draws the main menu inside the current scene. False: draw the swf instead.
bool drawMainMenu();

// BetweenRoundsLogic::display: draws the loading page while a level loads. False: draw the swf.
bool drawLoading();

void mouseMove(int x, int y);
void mouseButton(bool down);
void character(char c);

#else

inline void onMainMenuInit() {}
inline bool mainMenuActive() { return false; }
inline bool drawMainMenu() { return false; }
inline bool drawLoading() { return false; }
inline void mouseMove(int, int) {}
inline void mouseButton(bool) {}
inline void character(char) {}

#endif

} } }

#endif
