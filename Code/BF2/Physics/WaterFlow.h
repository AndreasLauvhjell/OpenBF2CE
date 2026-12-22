// [CHOSEN, not recovered] OpenBF2 water currents and waterfall push for physics (step 5 of the real-water work).
//
// Retail water has no current. This module keeps a small table of flow volumes and answers "what is the water
// velocity at (x, z)". Consumers then push a body toward that velocity with a drag on the RELATIVE velocity,
// a = relax * scale * submerged * (flow - body velocity), bounded (relaxation form: the body approaches the
// current speed and stops accelerating when it reaches it). Retail has no horizontal water drag on floating
// bodies to reuse (PhysicsFloatingBundle only damps vertically), so the relative-velocity term is added here.
//
// Volumes come from console commands only (nothing in a level or template changes):
//   openbf2.waterFlowAdd     cx cz halfLength halfWidth yawDegrees [speed]   river segment (oriented box)
//   openbf2.waterFlowAddFall cx cz radius speed [sink]                       waterfall plunge pool
//   openbf2.waterFlowClear
// A level or server can keep the lines in a .con file (for example openbf2-water-flow.con) and run it on the
// server AND on every client. Server and client must hold the same volumes in the same order.
//
// River: velocity = direction (yaw) * speed * (1 - (across/halfWidth)^2), fading over the last 10 % of the length.
// Fall: horizontal outflow from the centre, speed * (1 - d/R)^2, plus a downward acceleration `sink` (m/s^2)
// inside 0.4 R (the falling column pulls floating bodies under). The visible waterfall effect is untouched.
//
// Time: the flow breathes by flowPulse around its mean with a 15 s period, phase from water_time (shared tick).
// Which consumers use it: PhysicsFloatingBundle (boats, floaters; also wakes them), SoldierResponse (wading
// soldiers). Retail drag paths and ResponsePhysics bodies resting on the bed are not pushed.

#ifndef PHYSICS_WATERFLOW_H
#define PHYSICS_WATERFLOW_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {
namespace water_flow {

enum Consumer
{
    ConsumerVehicle = 0,   // floating bodies (boats, hovercraft floaters)
    ConsumerSoldier = 1,   // wading soldiers
    ConsumerOther   = 2,   // reserved
    ConsumerCount   = 3
};

const int kMaxVolumes = 32;

// Settings (console rows in Game/Main/OpenBF2WindConsole.cpp). Setters clamp.
bool  enabled();           void setEnabled(bool on);               // default off
float flowMax();           void setFlowMax(float metersPerSecond); // 0..10, default 3: cap of the flow speed
float scale(Consumer c);   void setScale(Consumer c, float v);     // 0..4; vehicle 1, soldier 0.3, other 1
float relax();             void setRelax(float perSecond);         // 0..4, default 0.8: strength of the relative-velocity pull
float maxAcceleration();   void setMaxAcceleration(float v);       // 0..10, default 3 m/s^2: bound of the push
bool  sinkCap();           void setSinkCap(bool on);               // default off: 1 bounds the summed vertical push by maxAcceleration
float wakeSpeed();         void setWakeSpeed(float v);             // 0..5, default 0.3: flow speed that wakes a sleeping floater
float pulse();             void setPulse(float v);                 // 0..0.5, default 0.1: relative breathing of the flow

// Table. All return false when the table is full or an argument is not finite.
bool addRiver(float cx, float cz, float halfLength, float halfWidth, float yawDegrees, float speed);
bool addFall(float cx, float cz, float radius, float speed, float sink);
void clear();
int  count();

// Water velocity at (x, z): vx, vz in m/s (limited to flowMax), ay in m/s^2 (negative = pulls down).
struct Sample { float vx, vz, ay; };
bool sampleAt(float x, float z, Sample& out);                      // false = no flow here; no heightmap access

// Push on a body: relative-velocity form, bounded. `submerged` 0..1 scales it. Returns false (and a zero vector)
// when the switch is off, nothing flows here, or the scale is 0. out.x, out.z horizontal; out.y the fall's pull.
bool acceleration(Consumer c, float x, float z, float bodyVx, float bodyVz, float submerged, Vec3& out);

// True when a body at (x, z) with this submerged fraction should be kept awake by the flow.
bool wakes(float x, float z, float submerged);

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_WATERFLOW_H
