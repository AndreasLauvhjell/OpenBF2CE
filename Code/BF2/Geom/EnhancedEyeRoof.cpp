// [CHOSEN, not recovered] Own feature, no part of the original game (EnhancedEyeRoof.h).
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedEyeRoof.h"

#include "XpLightManager.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include <algorithm>
#include <cmath>

namespace dice { namespace hfe {
extern IBase* objectManager;
namespace geom {
extern LightManager* g_LightManager;            // ModuleGeom.cpp

namespace {

enum { kUp = 5, kSides = 8, kSun = kUp + kSides, kRays = kSun + 1, kEachCall = 2 };

// Houses, bridges and other things that stand still. Not the vehicle the player sits in, and not one that drives by.
class Still : public world::ObjectPredicator
{
public:
    virtual bool predicate(world::IObject* object)
    {
        if (!object) return false;
        const unsigned int flags = world::object_detail::LayoutAccess::flags(object);
        return (flags & world::IObject::OFHasCollision) != 0 && (flags & (world::IObject::OFHasMobilePhysics | world::IObject::OFParentHasMobilePhysics)) == 0;
    }
    virtual unsigned int getFlags() const { return 0; }
    virtual bool         performCulling(world::IObject*) { return true; }
    virtual bool         predicateSurface(int) { return true; }
};

bool blocked(const Vec3& from, const Vec3& way)
{
    Still still;
    Vec3 point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
    world::IObject* object = 0;
    int part = 0;
    return reinterpret_cast<world::ObjectManager*>(objectManager)->intersectLine(object, point, normal, part, from, way, &still, false, true, false, false, 0);      // as EnhancedDecalLight.h
}

// 0 to 4: straight up and 25 degrees beside it, 60 m. 5 to 12: all sides, 35 degrees over the horizon, 40 m (as EnhancedRoofShade.h). 13: to the sun. False = there is no such way.
bool wayOf(int ray, Vec3& way)
{
    static const float side[kSides][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 0.7071f, 0.7071f }, { -0.7071f, -0.7071f }, { -0.7071f, 0.7071f }, { 0.7071f, -0.7071f } };
    if (ray == 0) { way.x = way.z = 0.0f; way.y = 60.0f; return true; }
    if (ray < kUp) { way.x = side[ray - 1][0] * 25.4f; way.y = 54.4f; way.z = side[ray - 1][1] * 25.4f; return true; }
    if (ray < kSun) { way.x = side[ray - kUp][0] * 32.8f; way.y = 22.9f; way.z = side[ray - kUp][1] * 32.8f; return true; }
    world::LightSource* const light = g_LightManager ? g_LightManager->getSkyLight() : 0;
    if (!light) return false;
    const Vec3 down = light->getDirection();
    const float size = std::sqrt(down.x * down.x + down.y * down.y + down.z * down.z);
    if (!(size > 0.001f)) return false;
    way.x = down.x * (-200.0f / size); way.y = down.y * (-200.0f / size); way.z = down.z * (-200.0f / size);
    return true;
}

} // namespace

float enhancedEyeIndoors(const Vec3& eye, float seconds)
{
    static bool hit[kRays] = {};
    static Vec3 place = { 0.0f, 0.0f, 0.0f };
    static float age = 1000.0f, wanted = 0.0f, shown = 0.0f;
    static int next = 0;
    static bool known = false;
    if (!objectManager) { known = false; next = 0; age = 1000.0f; return shown = wanted = 0.0f; }
    age += seconds;
    const float dx = eye.x - place.x, dy = eye.y - place.y, dz = eye.z - place.z;
    if (next != 0 || age > 1.0f || dx * dx + dy * dy + dz * dz > 0.0625f)
    {
        if (next == 0) { place = eye; age = 0.0f; }
        for (int i = 0; i < kEachCall && next < kRays; ++i, ++next)
        {
            Vec3 way = { 0.0f, 0.0f, 0.0f };
            hit[next] = wayOf(next, way) && blocked(place, way);
        }
        if (next == kRays)
        {
            next = 0;
            int above = 0, round = 0;
            for (int i = 0; i < kUp; ++i) above += hit[i];
            for (int i = kUp; i < kSun; ++i) round += hit[i];
            // A wire or the arm of a lamp is no roof. With the sun on the eye it needs walls too: a hall whose door faces a low sun is inside, an awning is not.
            const float roof = (std::min)((std::max)((static_cast<float>(above) - 1.0f) / 3.0f, 0.0f), 1.0f);
            const float walls = (std::min)((std::max)((static_cast<float>(round) - 4.0f) / 2.0f, 0.0f), 1.0f);
            wanted = roof * (hit[kSun] ? 1.0f : walls);
            if (!known) shown = wanted;                                                   // first round in this level
            known = true;
        }
    }
    shown += (wanted - shown) * (1.0f - std::exp(-(std::min)((std::max)(seconds, 0.0f), 1.0f) / 0.6f));
    return shown;
}

} } }

#endif
