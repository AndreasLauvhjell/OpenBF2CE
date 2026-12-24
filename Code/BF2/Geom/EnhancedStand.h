// [CHOSEN, not recovered] Own feature, no part of the original game: the shade of a house or a tree falls on a soldier, a vehicle or a weapon where it really falls. Only with a zip
// of 2026 and openbf2.gfx.enhanced.groundShadows or sunMap; in "2026 realistic" also with realLight.
// The original game has one value for the whole thing: the colour of the sun gets darker. So a soldier in the shade still has a sunny side, and a tank is all dark or all bright.
// The shader now gets the place where the thing stands and looks up the sun for each pixel (OpenBF2_ThingShade.hlsli).
// It travels in two values of the light of the sun that a sun has no use for: the position and the range (Lights[0].pos and Lights[0].attenuation).
#pragma once

#include "../Math/Vec3.h"
#include "../RendDX9/Ra/RaShader.h"     // RaLightRecord
#include "EnhancedHillShade.h"

namespace dice { namespace hfe { namespace geom {

bool enhancedThingShadeOn();         // EnhancedRealLight.cpp

struct EnhancedStand
{
    /// Right after the ray down. `object` = the ray hit an object first (a roof, a bridge, a floor). Then the map of the shadows on the ground says nothing about this place.
    void probe(bool hit, const void* object, const Vec3& point, const Vec3& normal)
    {
        m_slopeX = m_slopeZ = 0.0f;
        m_height = hit ? kOnObject : kHigh;
        if (!hit || object || !(normal.y > 0.2f))
            return;
        m_slopeX = -normal.x / normal.y;
        m_slopeZ = -normal.z / normal.y;
        m_height = point.y - m_slopeX * point.x - m_slopeZ * point.z;
    }

    /// The sun of one draw. `share` = what its colour was multiplied with, `outside` = false for the fixed light in a cockpit.
    void toSun(dx9rend::Ra::RaLightRecord& sun, float share, bool outside, const Vec3& place) const
    {
        const bool on = enhancedThingShadeOn();
        sun.position[0] = on ? m_slopeX : 0.0f;
        sun.position[1] = on && outside ? m_height : kOnObject;
        sun.position[2] = on ? m_slopeZ : 0.0f;
        sun.invRangeSq = on ? share : 1.0f;
        if (on) sun.unread28[3] = outside ? enhancedHillAt(place) : -1.0e9f;       // = Lights[0].specularColor.w. Without a map of the hills this is -1e9 too
    }

    /// The colour of the sun must not become 0, or the shader cannot take the shade out of it.
    static float keep(float share) { return share < 0.001f && enhancedThingShadeOn() ? 0.001f : share; }

private:
    static constexpr float kOnObject = -1.0e6f;     // stands on an object
    static constexpr float kHigh = -1.0e4f;         // nothing below it for a long way: it flies
    // Height of the ground under the thing = m_height + m_slopeX * x + m_slopeZ * z
    float m_slopeX = 0.0f, m_slopeZ = 0.0f, m_height = kOnObject;
};

} } }
