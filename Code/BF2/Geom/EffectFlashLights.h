// [CHOSEN, not recovered] Flash lights for explosions (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md. Client only.
// Switch: openbf2.gfx.enhanced.effectLights (default 0). Design: docs/bf2ce/dx12-enhanced.md
//
// Retail effects have no light (Particle's "<name>_lightSource" path aborts, and no stock template exists). This module keeps a small list of timed
// flash lights with an intensity and colour curve, and hands them to the many-lights feed each frame. It does NOT create LightSource objects and does not touch
// the LightManager, so the stock 6-light path is unchanged; flashes show only through the many-lights path (openbf2.gfx.enhanced.manyLights).
//
// The spawn hook is one call in EffectBundle::startEffects (client build only), after the far-distance check. The Linux twin 0x081FA7E0 was read in Ghidra (same order:
// far check, instances, properties, children, start); the retail PE address is not in the Ghidra function list.
#pragma once
#include <string>
#include <vector>
#include "../Platform/Gfx11/d9/D9LightList.h"

namespace dice { namespace hfe { namespace geom {

// Starts a flash for an effect called `effectName` at a world position. Does nothing while the switch is off or no pattern matches.
void effectFlashLightsStart(const std::string& effectName, float x, float y, float z);

// True while effectLights is on and an effect of this name gives a flash.
bool effectFlashLightsKnow(const std::string& effectName);

// Lights that stay on (fires, burning wrecks): started by name with the bundle's identity key, ended by the matching stop event. Flicker and a fade in/out are applied.
// The position is the one at the start (a moving bundle keeps its start position: [UNVERIFIED] how far wrecks move). Ends by itself after 10 minutes.
void effectFlashLightsStartKeyed(const std::string& effectName, unsigned long long key, float x, float y, float z);
void effectFlashLightsStop(unsigned long long key);
void effectFlashLightsMove(unsigned long long key, float x, float y, float z);   // a fire on a moving object

// Drains the effect start events pushed by the game image (Core/EnhancedFxEvents.h). Call once per frame, also while manyLights is off.
void effectFlashLightsPumpEvents();

// The four pushes on the plants that are nearest to the camera, for OBF2WindPush and OBF2WindPushState (OpenBF2_Wind.hlsli). Unused places are 0. Once per view while the wind is on.
void effectPlantPushes(const float camera[3], float places[16], float state[4]);

// key = the same number in each frame, 0 = its place says which one it is. blastReach above 0 = an explosion: its shadow comes from `blastPlace` as long as it lasts, with one picture of the walls that is
// blastReach metres deep. The ball grows and rises, and from its middle the light went over the roof of a house of one floor.
struct FlashItem { ::bf2gfx11::lights::SceneLight light; float range; float importance; unsigned long long key; float blastPlace[3]; float blastReach; };
// Appends the live flashes (and drops finished ones). Call once per frame from the many-lights feed.
void effectFlashLightsCollect(std::vector<FlashItem>& out);

} } }
