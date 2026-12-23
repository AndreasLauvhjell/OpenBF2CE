// [CHOSEN, not recovered] Light from the shots of ordinary weapons and from tracers. Client only, renderer image.
// Switches: openbf2.gfx.enhanced.weaponLights and openbf2.gfx.enhanced.tracerLights = the largest number of these lights at one time, 0 = off. Both need manyLights 1.
//
// One light for each weapon: the next shot renews it. The nearest weapons to the camera come first, so your own weapon is always the first. No light throws a shadow.
// The original game has a light of its own in each muzzle flash (0.75 to 3 m, two frames long). While weaponLights is on, the many-lights feed leaves those out.
// Not thread safe: called only from manyLightsFrame.
#pragma once
#include <string>
#include <vector>

namespace dice { namespace hfe { namespace geom {

struct FlashItem;

bool weaponLightsWanted();      // weaponLights is on, and manyLights too
bool tracerLightsWanted();

// A muzzle flash started. name = effect bundle in small letters, key = the bundle of this weapon. True when it belongs to a weapon of the list.
bool weaponLightsStart(const std::string& name, unsigned long long key, float x, float y, float z);

// Where a tracer is after this step of the simulation. mesh = name of its geometry template. A tracer that is not told again goes out by itself.
void tracerLightsMove(unsigned long long key, const char* mesh, float x, float y, float z);

// True for the light that the original game puts into a muzzle flash.
bool weaponLightsReplace(const std::string& lightName);

// Adds the lights of this frame. camera = 3 floats in the world, 0 = not known (then no light: the order needs it).
void weaponLightsCollect(const float* camera, std::vector<FlashItem>& out);

} } }
