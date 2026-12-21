// [CHOSEN, not recovered] Run-time settings of the porthole seats (docs/porthole-seats.md).
// Console: Game/Main/OpenBF2PortholeConsole.cpp.

#ifndef GAME_OBJECTS_GAME_PORTHOLESETTINGS_H
#define GAME_OBJECTS_GAME_PORTHOLESETTINGS_H

namespace dice {
namespace hfe {
namespace porthole_settings {

inline bool& botAimFixStorage()
{
    static bool enabled = true;
    return enabled;
}

/// True while a bot's firing check of a porthole seat skips the AI dof turn.
inline bool botAimFix() { return botAimFixStorage(); }

inline void setBotAimFix(bool enabled) { botAimFixStorage() = enabled; }

inline bool& botSightArcStorage()
{
    static bool enabled = true;
    return enabled;
}

/// True while a bot in a porthole seat sees everything inside the port's look limits.
inline bool botSightArc() { return botSightArcStorage(); }

inline void setBotSightArc(bool enabled) { botSightArcStorage() = enabled; }

} // namespace porthole_settings
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_PORTHOLESETTINGS_H
