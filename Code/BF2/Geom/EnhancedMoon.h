// [CHOSEN, not recovered] Own feature, no part of the original game: how strong the moon of a night level is, and its colour. For openbf2.gfx.enhanced.moonLight (2026 realistic). Renderer image.
//
// The strength is worked out from the moon that the sky of the level shows: how much of its disc is lit, how high it stands and how many clouds pass before it. The three night levels of the original game
// are in a table (EnhancedMoon.cpp). Any other night level has a full moon in a clear sky at the height of its sun. A level can bring its own values: objects/moon/<level>.moon.txt, in
// Levels/<level>/client_dx12.zip as moon/<level>.moon.txt. A text file, for example:
//   # How much of the disc is lit, per cent. 100 = full moon, 50 = half moon
//   lit 67
//   # How much of its light the clouds hold back, per cent
//   clouds 27
//   # Colour, only the share between the three numbers counts
//   colour 1/1/1.01
//   # Times the calculated light
//   strength 1
// The file is read again at each level load. Each line is optional.
#pragma once
#include "../Math/Vec3.h"

namespace dice { namespace hfe { namespace geom {

/// Light of the moon on a surface that looks at it, as a real camera would show it beside the lamps of the level: the unit of the light of the shaders, before the darkness with distance.
/// lamps = LightManager::getSinglePointColor now, so the moon follows the slow change between dark and light places as the lamps do. toGround = the direction of the sun of the level. Draw thread.
Vec3 enhancedMoonLight(const Vec3& lamps, const Vec3& toGround);

} } }
