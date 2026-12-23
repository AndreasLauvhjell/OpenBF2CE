// [CHOSEN, not recovered] Own feature, no part of the original game: light on bullet marks, craters and blood. Only with openbf2.gfx.enhanced.realLight 1 and the zip "2026 realistic".
// The original game lights every mark as if it lay in the open: a bullet hole in a dark room, or on the wall in the shade of a house, shines. A mark lies still, so it is enough to look once how much
// sky and sun reach it. That happens when it is drawn for the first time: rays to the sky and to the sun, for a few marks in each frame, and none for a mark right beside one that is known.
// The result travels in the alpha of the colour of the mark (0xFF in the original game, and no shader of the game reads it), see psDecal in obf2_bf2_Decals.fx:
//   0xFF = not known (also marks on things that move)      else  low four bits = share of the open sky, 0..15
//                                                                high four bits = rays to the sun that no house stops, 0..4, and 5 more when no hill stops them
#pragma once

#include "DecalSystem/DecalObject.h"
#include "EnhancedRoofShade.h"                    // enhancedRoofShadeOn
#include "StaticMesh.h"                         // staticMeshRootParent
#include "XpLightManager.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../RendDX9/RendDX9Math.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include <cmath>

namespace dice { namespace hfe {
extern IBase* objectManager;
namespace geom {
extern LightManager* g_LightManager;            // ModuleGeom.cpp

class EnhancedDecalLight
{
public:
    /// Before a mark is drawn. `frame` = number of the frame. One thread only: the one that collects the marks.
    void look(DecalRecord& record, world::IObject* owner, unsigned int frame)
    {
        if ((record.diffuse >> 24) != 0xFFu || !enhancedRoofShadeOn() || !objectManager || !g_LightManager || moves(owner))
            return;
        Vec3 normal = record.normal;
        if (owner)                              // the normal is in the space of the house
            rendmath::transformVector(owner->getAbsoluteTransformation(), record.normal, normal);
        const float length = std::sqrt(dot(normal, normal));
        if (!(length > 0.001f))
            return;
        normal = scaled(normal, 1.0f / length);

        for (const Known& known : m_known)
        {
            const Vec3 away = { known.place.x - record.position.x, known.place.y - record.position.y, known.place.z - record.position.z };
            if (known.light != 0xFFu && known.owner == owner && frame - known.frame < kFresh && dot(away, away) < 0.09f && dot(known.normal, normal) > 0.98f)
            {
                write(record, known.light);
                return;
            }
        }
        if (frame != m_frame) { m_frame = frame; m_left = kEachFrame; }
        if (m_left == 0)
            return;                             // in the next frame. Until then the shader takes an open place
        --m_left;
        Known& slot = m_known[m_next];
        m_next = (m_next + 1) % kKnown;
        slot.place = record.position;
        slot.normal = normal;
        slot.owner = owner;
        slot.frame = frame;
        slot.light = static_cast<unsigned char>(sky(record.position, normal) | sun(record.position, normal) << 4);
        write(record, slot.light);
    }

private:
    enum { kKnown = 32, kEachFrame = 2, kFresh = 3000, kSkyRays = 12, kSunRays = 4 };

    struct Known
    {
        Vec3                  place = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
        const world::IObject* owner = 0;
        unsigned int          frame = 0;
        unsigned char         light = 0xFFu;
    };

    class Solid : public world::ObjectPredicator
    {
    public:
        explicit Solid(bool things) : m_things(things) {}
        virtual bool         predicate(world::IObject* object) { return m_things && object && (world::object_detail::LayoutAccess::flags(object) & world::IObject::OFHasCollision) != 0; }
        virtual unsigned int getFlags() const { return 0; }
        virtual bool         performCulling(world::IObject*) { return true; }
        virtual bool         predicateSurface(int) { return true; }
    private:
        bool m_things;
    };

    static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static Vec3  scaled(const Vec3& v, float by) { const Vec3 out = { v.x * by, v.y * by, v.z * by }; return out; }
    static void  write(DecalRecord& record, unsigned char light) { record.diffuse = (record.diffuse & 0x00FFFFFFu) | static_cast<unsigned int>(light) << 24; }

    static bool moves(world::IObject* owner)
    {
        const unsigned int moving = world::IObject::OFHasMobilePhysics | world::IObject::OFParentHasMobilePhysics;
        if (!owner)
            return false;                       // on the ground
        world::IObject* const root = static_cast<world::IObject*>(staticMeshRootParent(owner));
        return (world::object_detail::LayoutAccess::flags(owner) & moving) != 0 || (root && (world::object_detail::LayoutAccess::flags(root) & moving) != 0);
    }

    // hills = true: only the ground counts, false: only things that stand still, so a jeep that drives by leaves no shade on a mark.
    static bool blocked(const Vec3& from, const Vec3& way, bool hills)
    {
        Solid solid(!hills);
        Vec3 point = { 0.0f, 0.0f, 0.0f }, normal = { 0.0f, 0.0f, 0.0f };
        world::IObject* object = 0;
        int part = 0;
        return reinterpret_cast<world::ObjectManager*>(objectManager)->intersectLine(object, point, normal, part, from, way, &solid, false, true, hills, hills, 0);
    }

    static void across(const Vec3& n, Vec3& a, Vec3& b)      // two directions at right angles to n
    {
        const Vec3 up = { std::fabs(n.y) > 0.9f ? 1.0f : 0.0f, std::fabs(n.y) > 0.9f ? 0.0f : 1.0f, 0.0f };
        a.x = up.y * n.z - up.z * n.y; a.y = up.z * n.x - up.x * n.z; a.z = up.x * n.y - up.y * n.x;
        a = scaled(a, 1.0f / std::sqrt(dot(a, a)));
        b.x = n.y * a.z - n.z * a.y; b.y = n.z * a.x - n.x * a.z; b.z = n.x * a.y - n.y * a.x;
    }

    // Of the rays that would reach the sky from an open place with this direction: how many do. 0..15
    static unsigned int sky(const Vec3& place, const Vec3& n)
    {
        Vec3 a, b;
        across(n, a, b);
        const Vec3 from = { place.x + 0.12f * n.x, place.y + 0.12f * n.y, place.z + 0.12f * n.z };
        unsigned int asked = 0, open = 0;
        for (int i = 0; i < kSkyRays; ++i)
        {
            // Spread like the light that a flat surface takes: many near its normal, few at a flat angle
            const float u = (static_cast<float>(i) + 0.5f) / static_cast<float>(kSkyRays), r = std::sqrt(u), turn = 2.39996f * static_cast<float>(i);
            const float x = r * std::cos(turn), y = r * std::sin(turn), z = std::sqrt(1.0f - u);
            const Vec3 way = { x * a.x + y * b.x + z * n.x, x * a.y + y * b.y + z * n.y, x * a.z + y * b.z + z * n.z };
            if (way.y < 0.05f)
                continue;                       // goes to the ground
            ++asked;
            if (!blocked(from, scaled(way, 60.0f), false))
                ++open;
        }
        return asked ? (open * 15u + asked / 2u) / asked : 0u;
    }

    static unsigned int sun(const Vec3& place, const Vec3& n)
    {
        world::LightSource* const light = g_LightManager->getSkyLight();
        if (!light)
            return 9u;
        const Vec3 toSun = scaled(light->getDirection(), -1.0f);
        if (!(dot(toSun, n) > 0.0f))
            return 9u;                          // looks away from the sun: the shader sees that itself
        Vec3 a, b;
        across(n, a, b);
        unsigned int free = 0;
        for (int i = 0; i < kSunRays; ++i)
        {
            const float x = i & 1 ? 0.05f : -0.05f, y = i & 2 ? 0.05f : -0.05f;
            const Vec3 from = { place.x + 0.06f * n.x + x * a.x + y * b.x, place.y + 0.06f * n.y + x * a.y + y * b.y, place.z + 0.06f * n.z + x * a.z + y * b.z };
            if (!blocked(from, scaled(toSun, 200.0f), false))
                ++free;
        }
        const Vec3 from = { place.x + 0.3f * n.x, place.y + 0.3f * n.y, place.z + 0.3f * n.z };
        return blocked(from, scaled(toSun, 600.0f), true) ? free : free + 5u;
    }

    Known        m_known[kKnown];
    unsigned int m_next = 0, m_frame = 0, m_left = 0;
};

} } }
