// [CHOSEN, not recovered] Hands the game-side water values (wind gust factor, wave constants) to RendDX9.
//
// RendDX9 owns the openbf2.water.* renderer rows (Geom/WaterWind.cpp, Geom/WaterShader.cpp). The game image reaches
// them through the main console, the route it already uses for its renderer settings: the row is looked up by name
// on the "openbf2" console object and executed with one text argument. Only changes are published. All of it is a
// no-op while RendDX9 is not loaded (no row found).

#ifndef GAME_MAIN_WATERRENDERLINK_H
#define GAME_MAIN_WATERRENDERLINK_H

#include "../../Core/ConsoleObject.h"
#include "../../Core/ConsoleObjects.h"

#include <cstdio>
#include <string>

namespace dice {
namespace hfe {
namespace water_link {

// The RendDX9 row `name` on the "openbf2" console object, or null.
inline ConsoleObject* binding(const char* name)
{
    return mainConsoleObjects ? mainConsoleObjects->getConsoleObject("openbf2", name) : 0;
}

// Writes a float to a RendDX9 row.
inline void writeFloat(const char* name, float value)
{
    ConsoleObject* const row = binding(name);
    if (!row)
        return;
    char text[32];
    std::sprintf(text, "%.7g", static_cast<double>(value));
    std::string argument(text);
    row->execute(&argument, 1);
}

// Writes a text line to a RendDX9 row.
inline void writeText(const char* name, const std::string& text)
{
    ConsoleObject* const row = binding(name);
    if (!row)
        return;
    std::string argument(text);
    row->execute(&argument, 1);
}

} // namespace water_link
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_WATERRENDERLINK_H
