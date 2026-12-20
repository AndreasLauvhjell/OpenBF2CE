// Entry-point queries. [INFERRED] Header placement; implementations share PlayerControlObjectHelpers.cpp.
#ifndef GAME_OBJECTS_GAME_PLAYERCONTROLOBJECTUTILS_H
#define GAME_OBJECTS_GAME_PLAYERCONTROLOBJECTUTILS_H

#include "../../../Math/Vec3.h"

namespace dice { namespace hfe { namespace world {
class IObject;
class IPlayer;
class IPlayerControlObject;

// Searches self, sibling subtrees, then children for an EngineTemplate of type 33.
IObject* findHelicopterMainEngineObject(IObject* object);

// Searches descendants of a non-null PCO, excluding nested PCO subtrees.
IObject* getEntryPoint(IPlayerControlObject* pco);
// Requires a free owning PCO, live armor and an EntryPointTemplate within the selected radius.
IPlayerControlObject* validateBFEntryPoint(IObject* object, const Vec3& position,
                                          float radius, bool useEntryPointRadius);
// Selects the nearest empty seat, falling back to a bot-occupied seat; AI queries use 15 metres.
IPlayerControlObject* BFfindPlayerControlObject(const Vec3& position, float radius, IPlayer* player);
} } }
#endif
