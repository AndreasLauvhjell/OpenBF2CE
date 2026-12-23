// [CHOSEN, not recovered] Own feature, no part of the original game: how much of the sky a soldier, a vehicle or a weapon sees when it stands under a roof. Only with openbf2.gfx.enhanced.realLight 1 and
// the zip "2026 realistic". The original game gives every upward face the whole light of the sky, in a house too: with the real light such a thing is much brighter than the room.
// The engine already looks for a roof over each of them (updateHeightOverTerrain). Under a roof eight more rays go out to the sides, one per call, so an awning is not as dark as a cellar.
// The shaders get the result in the fourth value of HemiMapSkyColor, which no shader of the game reads (OBF2_UnderRoof in OpenBF2_RealLight.hlsli).
#pragma once

#include "../Core/Mt/MtSwitches.h"
#include "../Math/Vec3.h"

namespace dice { namespace hfe { namespace geom {

bool enhancedRoofShadeOn();          // EnhancedRealLight.cpp

struct EnhancedRoofShade
{
    /// Right after the roof ray. `blocked(direction)` sends a ray from the thing, true = it hits an object.
    template<class Blocked> void probe(bool underRoof, const Vec3& place, Blocked blocked)
    {
        if (!underRoof || !enhancedRoofShadeOn())
        {
            m_open = 0xFF;
            m_known = m_next = 0;
            m_roof = false;
            return;
        }
        m_roof = true;
        // The rays take the lock of the object trees. A thing that stands still needs one more round only now and then (doors, wrecks).
        const long long now = ::dice::hfe::mt::nowNs();
        const float dx = place.x - m_place.x, dy = place.y - m_place.y, dz = place.z - m_place.z;
        if (m_next == 0)
        {
            if (m_known == kSides && now - m_round < 1000000000ll && dx * dx + dy * dy + dz * dz < 0.0625f)
                return;
            m_round = now;
            m_place = place;
        }
        // 35 degrees over the horizon, 40 m long. Opposite sides follow each other, so half a round is a fair guess already.
        static const float side[kSides][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 0.7071f, 0.7071f }, { -0.7071f, -0.7071f }, { -0.7071f, 0.7071f }, { 0.7071f, -0.7071f } };
        const Vec3 direction = { side[m_next][0] * 32.8f, 22.9f, side[m_next][1] * 32.8f };
        const unsigned char bit = static_cast<unsigned char>(1u << m_next);
        m_open = static_cast<unsigned char>(blocked(direction) ? m_open & ~bit : m_open | bit);
        m_next = static_cast<unsigned char>((m_next + 1) % kSides);
        if (m_known < kSides)
            ++m_known;
    }

    /// 1 = open sky, never 0. Once per draw. A change takes about a third of a second, so nothing jumps in a doorway.
    float share()
    {
        if (!enhancedRoofShadeOn())
            return m_share = 1.0f;
        const long long now = ::dice::hfe::mt::nowNs();
        const float seconds = static_cast<float>(now - m_time) * 1.0e-9f;
        m_time = now;
        float wanted = 1.0f;
        if (m_roof)
        {
            if (m_known < kSides / 2)                              // just got under it: too early to say
                return m_share;
            // Light on a face that looks up: 0.35 from the part of the sky that the roof hides, 0.65 from the sides.
            int open = 0;
            for (int i = 0; i < m_known; ++i)
                open += (m_open >> i) & 1;
            wanted = 0.02f + 0.65f * static_cast<float>(open) / static_cast<float>(m_known);
        }
        if (seconds > 1.0f)                                        // first draw, or out of sight for a while
            m_share = wanted;
        else
            m_share += (wanted - m_share) * (seconds / (seconds + 0.12f));
        if (m_share > 0.995f && wanted == 1.0f)
            m_share = 1.0f;
        return m_share;
    }

private:
    enum { kSides = 8 };
    long long     m_time = 0;            // nowNs() of the last draw
    long long     m_round = 0;           // ... of the start of the last round of side rays
    Vec3          m_place = { 0.0f, 0.0f, 0.0f };
    float         m_share = 1.0f;
    unsigned char m_open = 0xFF;         // one bit per side, 1 = sees the sky
    unsigned char m_known = 0;           // sides asked since the thing got under the roof
    unsigned char m_next = 0;
    bool          m_roof = false;
};

} } }
