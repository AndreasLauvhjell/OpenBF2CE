// [CHOSEN, not recovered] Own feature, no part of the original game: the trail that a bullet leaves in the air (openbf2.gfx.enhanced.bulletWake, off by default). Client only, renderer image.
// Only for the bullets of the player that looks: a trail of others would show where they shoot from, and the original game does not tell that.
// The bullets come from GenericProjectile::handleUpdate through Core/EnhancedFxEvents.h, the picture is made by openbf2_air.fx.
#pragma once

namespace dice { namespace hfe { namespace geom {

const int kWakeBullets = 6, kWakePoints = 10;       // OBF2_AIR_BULLETS and OBF2_AIR_POINTS in openbf2_air.fx
struct BulletWakeGpu
{
    float points[kWakeBullets * kWakePoints][4];    // as the camera sees it (metres: right, up, forward), radius
    float air[kWakeBullets * kWakePoints][4];       // refraction in the middle, share of light that fine drops stop per metre, metres on the path, 0
    float boxes[kWakeBullets][4];                   // part of the picture
};

/// Takes the bullets that moved since the last frame. Once per frame, draw thread. wanted = the switch is on and can be drawn.
void bulletWakesPump(bool wanted);
/// The newest trails that are in the picture; returns how many. cameraToWorld = rows right, up, forward, place. tangents = of half the field of view (right, up). damp = 0..1, how damp the air is.
int bulletWakesConstants(const float* cameraToWorld, const float tangents[2], float damp, BulletWakeGpu& out);

} } }
