// [CHOSEN, not recovered] Live switches for the expanded dedicated-server status window, set from the
// server console (Game/Main/OpenBF2Console.cpp): openbf2.sv.statusWindow.expanded,
// openbf2.sv.statusWindow.fitBuffer and openbf2.sv.statusWindow.changedRowsOnly. Each takes 1 or 0 and
// reads back with no argument. A change bumps generation(), which the Windows console backend
// compares to know that it must clear the console and paint every row again.

#ifndef GAME_MAIN_STATUSWINDOWSETTINGS_H
#define GAME_MAIN_STATUSWINDOWSETTINGS_H

namespace dice {
namespace hfe {
namespace status_window {

struct Settings
{
    int expanded;          // 1: team/flag/record/server lines and the panels; 0: the retail layout
    int fitBuffer;         // 1: console buffer as large as its window (no scrollback); 0: leave it
    int changedRowsOnly;   // 1: write only the rows that changed; 0: write every row on every refresh
    unsigned generation;
};

inline Settings& settings()
{
    static Settings s = { 1, 1, 1, 0 };
    return s;
}

inline int  getExpanded()        { return settings().expanded; }
inline int  getFitBuffer()       { return settings().fitBuffer; }
inline int  getChangedRowsOnly() { return settings().changedRowsOnly; }
inline void setExpanded(int v)        { settings().expanded = v != 0;        ++settings().generation; }
inline void setFitBuffer(int v)       { settings().fitBuffer = v != 0;       ++settings().generation; }
inline void setChangedRowsOnly(int v) { settings().changedRowsOnly = v != 0; ++settings().generation; }
inline unsigned generation()     { return settings().generation; }

} // namespace status_window
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_STATUSWINDOWSETTINGS_H
