// [CHOSEN, not recovered] OpenBF2 waterfall volumes bound to object templates (side table, no template change).
//
// Console (also usable in <level>/openbf2-water-flow.con, see WaterFlowAutoLoad.h):
//   openbf2.waterFlowTemplate <templateName> <radius> <speed> <sink>
// Every object created from that template (case-insensitive name) gets a plunge-pool volume (water_flow::addFall)
// centred on its x/z position. Nothing is added to a template, an object or a network message: the table lives
// here and is filled from the same .con on the server and on every client, so both sides build the same volumes.
//
// ObjectManager::addObjectToGrid calls noteObject for each root object; the volume is made at the next flow
// query, when the .con has placed the object. The next query can be far away (flow off, nothing in the water), so
// ObjectManager::unregisterObject calls forgetObject and no freed object is ever read. The table is
// cleared by autoLoadForLevel and by openbf2.waterFlowClear. Switch openbf2.water.flow must be on for the
// volumes to push anything. With no template rows noteObject returns at once.

#ifndef PHYSICS_WATERFLOWTEMPLATES_H
#define PHYSICS_WATERFLOWTEMPLATES_H

#include <string>

namespace dice {
namespace hfe {
namespace world {
class IObject;
namespace water_flow {

bool addTemplate(const std::string& templateName, float radius, float speed, float sink);
void clearTemplates();          // also drops objects that wait for their position
int  templateCount();

// Called for each object added to the grid (server and client). Cheap when the table is empty.
void noteObject(const IObject* object);

// Called when an object is unregistered (it is about to be freed): a waiting object is dropped. One count test when idle.
void forgetObject(const IObject* object);

// Turns waiting objects into volumes. Called at the start of every flow query; one count test when idle.
void resolvePendingObjects();

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice

#endif
