// [CHOSEN, not recovered] See EnhancedSmokeShade.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedSmokeShade.h"
#include "EnhancedShaderRedirect.h"            // enhancedTierRealism
#include "../Platform/Gfx11/EnhancedSwitches.h"

#include <algorithm>
#include <cstring>
#include <mutex>

namespace dice { namespace hfe { namespace geom {

namespace {

const float kPi = 3.14159265f;
const float kThin = 0.03f;                  // a cloud that takes less than this part of the sun is not worth its cost

std::mutex              g_mutex;            // guards the list
std::vector<SmokeCloud> g_clouds;

struct Choice { SmokeCloud cloud; float through, weight; };      // through = thickness through the middle, weight = how much it matters at the camera

} // namespace

bool enhancedSmokeShadeWanted()
{
    const auto& on = ::bf2gfx11::enhanced::get();
    const bool ground = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeShade) > 0.0f && on.bounceLight.load(std::memory_order_relaxed) != 0;
    const bool air = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeAir) > 0.0f && on.volumetricFog.load(std::memory_order_relaxed) != 0;
    return (ground || air) && enhancedTierRealism() != 0;
}

void enhancedSmokeShadeUpdate(const std::vector<SmokeCloud>& clouds)
{
    const std::lock_guard<std::mutex> lock(g_mutex);
    g_clouds = clouds;
}

unsigned int enhancedSmokeShades(const float (&camera)[3], float (&balls)[kSmokeShades * 4], float (&thick)[kSmokeShades], unsigned int most)
{
    std::memset(balls, 0, sizeof(balls));
    std::memset(thick, 0, sizeof(thick));
    if (!enhancedSmokeShadeWanted()) return 0;
    static std::vector<SmokeCloud> clouds;  // draw thread only, used again: no memory for each frame
    static std::vector<Choice> best;
    {
        const std::lock_guard<std::mutex> lock(g_mutex);
        clouds = g_clouds;
    }
    best.clear();
    for (const SmokeCloud& c : clouds)
    {
        if (!(c.wide > 0.0f) || !(c.thick > 0.0f)) continue;
        Choice o;
        o.cloud = c;
        for (int i = 0; i < 3; ++i) o.cloud.middle[i] -= camera[i];
        o.through = c.thick / (2.0f * kPi * c.wide);
        if (!(o.through > kThin)) continue;
        const float* const m = o.cloud.middle;
        o.weight = (std::min)(o.through, 1.0f) * c.wide / (m[0] * m[0] + m[1] * m[1] + m[2] * m[2] + 900.0f);
        best.push_back(o);
    }
    float limit = 0.0f;
    most = (std::min)(most, kSmokeShades);
    if (best.size() > most)
    {
        std::partial_sort(best.begin(), best.begin() + most + 1, best.end(), [](const Choice& a, const Choice& b) { return a.weight > b.weight; });
        limit = best[most].weight;  // the first one that has no place
        best.resize(most);
    }
    for (std::size_t i = 0; i < best.size(); ++i)
    {
        const Choice& c = best[i];
        for (int k = 0; k < 3; ++k) balls[i * 4 + k] = c.cloud.middle[k];
        balls[i * 4 + 3] = 0.5f / c.cloud.wide;
        const float seen = (std::min)((c.through - kThin) / kThin, 1.0f);                           // no jump when a cloud passes one of the two limits
        const float kept = limit > 0.0f ? (std::min)((c.weight / limit - 1.0f) * 4.0f, 1.0f) : 1.0f;
        thick[i] = c.through * seen * kept;
    }
    return static_cast<unsigned int>(best.size());
}

} } }
#endif
