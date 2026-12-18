// Game-logic stream vocabulary. [INFERRED] Header placement.
#ifndef GAME_GAMELOGIC_MODULEGAMELOGIC_H
#define GAME_GAMELOGIC_MODULEGAMELOGIC_H
#include <iosfwd>

namespace dice { namespace hfe {
namespace world { enum Medal : int; }
enum KitType : int;

// Emits one prefixed medal name; out-of-range values leave the stream unchanged.
std::ostream& operator<<(std::ostream& out, world::Medal medal);
// Accepts prefixed or bare medal names; other tokens store the sentinel 25.
std::istream& operator>>(std::istream& in, world::Medal& medal);
// The game-logic vocabulary includes KTNoKit (13), separately from the world-template operators.
std::ostream& operator<<(std::ostream& out, KitType type);
std::istream& operator>>(std::istream& in, KitType& type);
} }
#endif
