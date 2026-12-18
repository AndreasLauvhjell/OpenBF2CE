// Path: [INFERRED]. GameServer allocates this empty sampler object and exposes it through IGame.
#ifndef GAME_MAIN_STATSMONITOR_H
#define GAME_MAIN_STATSMONITOR_H

#include <string>

namespace dice {
namespace hfe {

// Retail allocates exactly one byte and calls no constructor. The type is intentionally empty.
class StatsMonitor
{
};

// Replaces characters other than alphanumerics, underscore, dot and path separators.
void convertToValidFilename(std::string* filename);
// Appends the build number, computer name and timestamp, then sanitizes the path.
// Only makeFilename appends the .bin extension. Prefix must be non-null.
std::string makeFilename(const char* prefix);
std::string makePerfFilename(const char* prefix);

} // namespace hfe
} // namespace dice

#endif
