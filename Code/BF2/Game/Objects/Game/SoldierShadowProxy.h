// [CHOSEN, not recovered] OpenBF2 extension: the local soldier's own shadow in first person.
// Retail draws no caster for the local first-person soldier. This is the narrow service through
// which the renderer asks the game for third-person stand-in geometry for the sun shadow pass.
// It crosses the engine/renderer image boundary as a ClassManager simple singleton.

#ifndef GAME_OBJECTS_GAME_SOLDIERSHADOWPROXY_H
#define GAME_OBJECTS_GAME_SOLDIERSHADOWPROXY_H

namespace openbf2 {

const char* const soldierShadowServiceName = "OpenBF2SoldierShadow";

// Enough for the soldier body and the carried kit.
enum { kSoldierShadowMaxCasters = 4 };

struct SoldierShadowService
{
    // Writes at most `capacity` borrowed geometry instances that stand in for `soldierObject`
    // (a world::IObject*) in this frame's directional shadow pass, and returns the count.
    // Zero when the object is not the local first-person soldier or the pose is not ready yet.
    unsigned int (*collect)(const void* soldierObject, void** out, unsigned int capacity);
    // The same for the picture of soldiers and vehicles of dx12-enhanced (openbf2.gfx.enhanced.ownBodyShadow). It works without the console property and keeps
    // the stand-in alive while it is called. The service exists from the first soldier tick of the client on.
    unsigned int (*collectForced)(const void* soldierObject, void** out, unsigned int capacity);
};

} // namespace openbf2

#endif // GAME_OBJECTS_GAME_SOLDIERSHADOWPROXY_H
