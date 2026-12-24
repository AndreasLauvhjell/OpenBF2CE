// [CHOSEN, not recovered] dx12-enhanced: the air that machines move (part of openbf2.gfx.enhanced.wind). Client only, only a picture: nothing is read from or sent to the server.
//
// A turning rotor and a fast jet near the camera push grass, trees and water. They are found by what they do, not by a list of names: a thin wide part of a vehicle that turns quickly round an
// upright axis is a rotor, and a long vehicle without one that is faster than 30 m/s is a jet. So a helicopter whose engine is off moves no leaf, and the air comes as the rotor starts to turn.
// OpenBF2_Wind.hlsli has the shape of the air.
//
// The same machines, and tanks that drive, blow out hot gas: enhancedAirFlowFrame hands it to the heat haze (openbf2.gfx.enhanced.heatHazeExhaust, HeatHazeSources.h). An engine that runs in a machine that
// stands still gives nothing away: a tank has haze only while it drives and some seconds after.
//
// Draw thread only.
#pragma once

namespace dice { namespace hfe { namespace geom {

constexpr unsigned int kAirMachines = 4;
constexpr unsigned int kAirFloats = kAirMachines * 8;

/// Once per frame, while the poses of the objects may still be read (where the shadow maps are drawn).
void enhancedAirFlowFrame();

/// OBF2AirMachines: the nearest ones first, two float4 for each. The first: xyz = middle of the rotor or of the jet, w = radius of the rotor, below 0 = a jet, 0 = not used.
/// The second: rotor: xyz = the air under it in m/s, as a direction. Jet: xyz = its speed in m/s, w = strength 0..1.
void enhancedAirFlow(const float camera[3], float (&out)[kAirFloats]);

/// True when a rotor is known near this place: then the effect bundle under a helicopter is not needed (EffectFlashLights.cpp).
bool enhancedAirRotorNear(const float place[3]);

} } }
