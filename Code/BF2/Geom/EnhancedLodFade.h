// [CHOSEN, not recovered] A soft change between two levels of detail of a house or a vehicle (openbf2.gfx.enhanced.lodFade). The shader side is OpenBF2_LodFade.hlsli.
//
// The original game changes to the simpler mesh from one frame to the next: shape, shade and light jump. With the switch both meshes are drawn for 0.3 seconds, each on its own part of the pixels.
// Every pixel has one of the two, so they do not fight for the same depth, no sorting is needed, and light, shadow and fog are those of a normal draw. After the change there is one mesh as before:
// the second one costs only during the change, and at most kMostChanges things change softly at a time (a zoom or a jump of the camera can change hundreds in one frame).
#pragma once
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/Ra/RaShader.h"
#include "EnhancedShaderRedirect.h"     // enhancedTierYear
#include "EnhancedLens.h"
#include <atomic>

namespace dice { namespace hfe { namespace geom {

class EnhancedLodFade
{
public:
    /// Not in the lens of a picture in picture scope: it wants other levels than the main view, and the state in this object belongs to the main view, which another thread may be reading.
    static bool on()
    {
        return !enhancedLensThread() && ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().lodFade.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026;
    }

    /// Call it at every draw with the level that was chosen. Returns the level that goes away and must be drawn too, or -1. All draws of one frame get the same answer.
    /// frame = number of the frame, now = seconds of the frame. Writes only this object, so a job may call it.
    int step(int geom, int lod, unsigned int frame, double now)
    {
        if (frame == m_frame)                                               // a second picture of the same frame (a scope). It may want another level: then it gets that one without a change
        {
            m_runs = m_part < 1.0f && lod == m_shown && geom == m_geom;
            return m_runs ? m_gone : -1;
        }
        const bool seen = frame - m_frame <= 1u && geom == m_geom;          // a thing that was not in the picture just now has nothing to change softly from. Another geometry = destroyed
        m_frame = frame;
        m_geom = geom;
        float part = static_cast<float>((now - m_start) / kSeconds);
        if (!(part >= 0.0f && part < 1.0f)) part = 1.0f;
        if (!seen) part = 1.0f;
        else if (lod != m_shown)
        {
            if (part < 1.0f && lod == m_gone)                               // back again: go on from here, with the same pixels
            {
                part = 1.0f - part;
                m_turned = !m_turned;
            }
            else part = 0.0f;
            m_start = now - part * kSeconds;
            m_gone = m_shown;
        }
        if (part < 1.0f && !allowed(frame)) { part = 1.0f; m_start = now - kSeconds; }
        m_shown = lod;
        m_part = part;
        m_runs = part < 1.0f;
        return m_runs ? m_gone : -1;
    }

    /// Hands the state to a draw. going = the draw of the level that goes away. Entries come from a pool, so call it for every entry while a change runs; renderEntryPoolAcquire sets "whole".
    void give(dx9rend::Ra::RaLightingParameters& lighting, bool going) const
    {
        if (!m_runs) return;
        lighting.overGrowthAmbient.value[0] = m_turned ? 1.0f : 0.0f;
        lighting.overGrowthAmbient.value[1] = ::bf2gfx11::enhanced::temporalOn() ? 0.61803399f * static_cast<float>(m_frame & 63u) : 0.0f;
        lighting.overGrowthAmbient.value[2] = m_part;
        lighting.overGrowthAmbient.value[3] = going ? 3.0f : 2.0f;          // 1 = whole. BF2_DX_DEPTHFIRST (Platform/Gfx11/rhi/RhiDepthFirst.h) reads it too: above 1.5 = the draw leaves out pixels
    }

    /// Whether a shader can leave out pixels. Those of the original game and of the expansion cannot: then the level that goes away is not drawn, or the two would fight. Asked only during a change.
    static bool knownBy(const dx9rend::Ra::RaShader* shader)
    {
        if (!shader) return false;
        if (!shader->m_built) return true;                                  // its lists belong to the thread that builds it. One frame at most
        std::atomic_thread_fence(std::memory_order_acquire);
        for (const dx9rend::Ra::RaBoundParameter& parameter : shader->m_instanceParameters[3])
            if (parameter.name == "OverGrowthAmbient") return true;         // the place that RaShader::build gives OBF2LodFade
        return false;
    }

private:
    static constexpr double kSeconds = 0.3;
    static constexpr unsigned int kMostChanges = 48;

    static bool allowed(unsigned int frame)
    {
        // Two numbers in one word: the low bits of the frame, and how many things changed in it.
        static std::atomic<unsigned int> count{0};
        unsigned int old = count.load(std::memory_order_relaxed), next;
        do {
            next = (old >> 16) == (frame & 0xFFFFu) ? old + 1u : (frame & 0xFFFFu) << 16 | 1u;
            if ((next & 0xFFFFu) > kMostChanges) return false;
        } while (!count.compare_exchange_weak(old, next, std::memory_order_relaxed));
        return true;
    }

    double m_start = -1.0e9;
    unsigned int m_frame = 0;
    int m_geom = -1, m_shown = -1, m_gone = -1;
    float m_part = 1.0f;                    // 0..1 of the change, 1 = there is none
    bool m_runs = false;                    // the draw that goes on now is part of a change
    bool m_turned = false;                  // the pixels are given out the other way round
};

} } }
