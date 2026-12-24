// [CHOSEN, not recovered] Own feature, no part of the original game: where the light of a flame stands (openbf2.gfx.enhanced.flameLight). Only ManyLightsFeed.cpp includes it.
//
// The effect of a fire often sits IN the thing that burns: in the end wall of a cabin, under a bonnet, in the bed of a lorry. On the screen that does not matter, the thing hides the inner half of the
// flames. But a light there shines out through the floor, the windows and every face that the mesh does not have, and throws hard rectangles on the ground.
// So the light goes to the part of the flames that is outside: rays from outside towards the middle of the fire find the wall that hides it and which side of that wall sees the sky. A fire that no wall
// hides stays where it is. One that is deep inside (seats of a car) stays too, and keeps its rule in EnhancedLampShadow.cpp: the thing round it stops no light.
#pragma once
#include "../Core/Ids.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Scene/Object/ObjectManager.h"
#include "../Scene/Object/ObjectPredicator.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace dice { namespace hfe {
extern IBase* objectManager;
namespace geom {

class EnhancedFlamePlace
{
public:
    typedef std::chrono::steady_clock Clock;

    /// Game thread. Moves `place` (the middle of the flames) out of the thing that burns; size = metres from the middle to the edge of the flames. True when the light stands free: then everything round it
    /// throws its shadow, also the thing that burns.
    bool comeOut(std::uintptr_t key, float (&place)[3], float size, Clock::time_point now)
    {
        if (!objectManager) return false;
        Known& known = m_known[key];
        const Vec3 middle = { place[0], place[1], place[2] };
        const Vec3 way = minus(middle, known.middle);
        known.seen = now;
        // A fire sways; the wall beside it does not. Asked again when it stands elsewhere, and now and then: a wreck falls, a wall is blown up. One of the old fires in a frame, for they can be many.
        const bool again = dot(way, way) > 0.16f || std::chrono::duration<float>(now - known.time).count() > kAgain;
        if (!known.asked || (again && !m_busy))
        {
            m_busy = m_busy || known.asked;
            const Vec3 before = known.off;
            const bool moved = !known.asked || dot(way, way) > 4.0f;
            known.middle = middle;
            known.time = now;
            known.asked = true;
            known.free = look(middle, (std::min)((std::max)(size, 0.35f), 1.0f), known.off);
            const Vec3 change = minus(known.off, before);
            if (!moved && dot(change, change) < 0.04f) known.off = before;                 // no new shadow picture for some centimetres
        }
        place[0] += known.off.x; place[1] += known.off.y; place[2] += known.off.z;
        return known.free;
    }

    /// Once per frame: forgets fires that are gone.
    void tidy(Clock::time_point now)
    {
        m_busy = false;
        for (auto it = m_known.begin(); it != m_known.end();)
            if (std::chrono::duration<float>(now - it->second.seen).count() > 5.0f) it = m_known.erase(it); else ++it;
    }

private:
    static constexpr float kAgain = 2.0f;           // seconds
    static constexpr float kFar = 25.0f;            // metres: what is farther away hides no sky
    enum { kSky = 13, kOpen = 5, kBetter = 3 };     // rays to the sky; so many free ones are an open place (a wall takes half of them); so many more must a place have to be worth the way

    struct Known { Vec3 middle = { 0.0f, 0.0f, 0.0f }, off = { 0.0f, 0.0f, 0.0f }; Clock::time_point time, seen; bool asked = false, free = false; };
    std::unordered_map<std::uintptr_t, Known> m_known;
    bool m_busy = false;                            // a fire was asked again in this frame

    class Solid : public world::ObjectPredicator
    {
    public:
        virtual bool         predicate(world::IObject* object) { return object && (world::object_detail::LayoutAccess::flags(object) & world::IObject::OFHasCollision) != 0; }
        virtual unsigned int getFlags() const { return 0; }
        virtual bool         performCulling(world::IObject*) { return true; }
        virtual bool         predicateSurface(int) { return true; }
    };

    static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static Vec3  minus(const Vec3& a, const Vec3& b) { const Vec3 out = { a.x - b.x, a.y - b.y, a.z - b.z }; return out; }
    static Vec3  along(const Vec3& from, const Vec3& way, float metres) { const Vec3 out = { from.x + way.x * metres, from.y + way.y * metres, from.z + way.z * metres }; return out; }

    // The first face that looks towards `from`. Soldiers do not count: they run past.
    static bool meets(const Vec3& from, const Vec3& to, bool first, Vec3& point, Vec3& normal)
    {
        Solid solid;
        world::IObject* object = 0;
        int part = 0;
        return reinterpret_cast<world::ObjectManager*>(objectManager)->intersectLine(object, point, normal, part, from, minus(to, from), &solid, true, first, false, false, world::CID_SoldierTemplate);
    }

    // Of kSky directions: how many see the sky from here. The rays come from outside, because a collision mesh has no inner faces: from within a wall they would all get out.
    static int sky(const Vec3& place)
    {
        int open = 0;
        for (int i = 0; i < kSky; ++i)
        {
            const float up = i == 0 ? 1.0f : i < 5 ? 0.866f : 0.5f, flat = std::sqrt(1.0f - up * up), turn = 0.7854f * static_cast<float>(i < 5 ? 2 * i : i) + 0.3f;
            const Vec3 way = { flat * std::cos(turn), up, flat * std::sin(turn) };
            Vec3 point, normal;
            if (!meets(along(place, way, kFar), place, true, point, normal)) ++open;
        }
        return open;
    }

    static bool look(const Vec3& middle, float size, Vec3& off)
    {
        off.x = off.y = off.z = 0.0f;
        const float farthest = 1.2f * size, roof = (std::max)(farthest, 1.1f);      // flames rise: those of a burning seat come out over the roof
        int best = sky(middle);
        Vec3 there = middle;
        if (best < kSky - 1)                        // else nothing is near
        {
            const int here = best;
            float score = static_cast<float>(here + kBetter) - 0.5f;
            for (int i = 0; i < 17; ++i)
            {
                const float up = i == 16 ? 1.0f : i < 8 ? 0.0f : 0.7071f, flat = std::sqrt(1.0f - up * up), turn = 0.7854f * static_cast<float>(i) + 0.3f;
                const Vec3 way = { flat * std::cos(turn), up, flat * std::sin(turn) };
                Vec3 point, normal;
                if (!meets(along(middle, way, up > 0.5f ? roof : farthest), middle, false, point, normal) || dot(normal, way) < 0.3f) continue;
                const Vec3 outside = along(point, normal, 0.15f + 0.25f * size), deep = minus(point, middle);
                // A face that looks at the fire from the same wall: the fire burns in a room, not in the thing. Only when it touches the wall do its flames come out on the other side.
                Vec3 inner, innerNormal;
                if (dot(deep, deep) > 0.25f * size * size && meets(middle, point, true, inner, innerNormal)) continue;
                const int open = sky(outside);
                const float value = static_cast<float>(open) - 2.0f * std::sqrt(dot(deep, deep)) / farthest;       // of two equal sides the nearer one
                if (value <= score) continue;
                score = value; best = open; there = outside;
            }
        }
        // Not in the surface of anything: the first texels of the shadow picture would see a wall as wide as the sky.
        const float clear = 0.25f;
        for (int i = 0; i < 6; ++i)
        {
            const float sign = i & 1 ? -1.0f : 1.0f;
            const Vec3 way = { i / 2 == 0 ? sign : 0.0f, i / 2 == 1 ? sign : 0.0f, i / 2 == 2 ? sign : 0.0f };
            Vec3 point, normal;
            if (!meets(there, along(there, way, clear), false, point, normal)) continue;
            const Vec3 rest = minus(point, there);
            there = along(there, way, std::sqrt(dot(rest, rest)) - clear);
        }
        off = minus(there, middle);
        return best >= kOpen;
    }
};

} } }
