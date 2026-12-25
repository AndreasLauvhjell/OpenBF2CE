// [CHOSEN, not recovered] Own feature, no part of the original game: where the light of a flame stands (openbf2.gfx.enhanced.flameLight). Only ManyLightsFeed.cpp includes it.
//
// The effect of a fire often sits IN the thing that burns: in the end wall of a cabin, under a bonnet, in the bed of a lorry. On the screen that does not matter, the thing hides the inner half of the
// flames. But a light there shines out through the floor, the windows and every face that the mesh does not have, and throws hard rectangles on the ground.
// So the light goes to the part of the flames that is outside: rays from outside towards the middle of the fire find the wall that hides it and which side of that wall sees the sky. A fire that no wall
// hides stays where it is. One in a car stays too: its flames come out of all windows. It keeps its rule in EnhancedLampShadow.cpp, the doors and the roof round it stop no light, and the shader leaves the
// ground under the car dark (OBF2_BesideThing in OpenBF2_ManyLightsTex.hlsli). A light over the roof had all the ground round the car in the shadow of the roof (the red pickup on Jalalabad).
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

    /// What the light of a fire stands in. kFree: everything round it throws its shadow, also the thing that burns. kInCar: in something as small as a car, with walls and a roof.
    enum Stand { kHidden, kFree, kInCar };

    /// Game thread. Moves `place` (the middle of the flames) out of the thing that burns; size = metres from the middle to the edge of the flames.
    Stand comeOut(std::uintptr_t key, float (&place)[3], float size, Clock::time_point now)
    {
        if (!objectManager) return kHidden;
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
            known.car = staysInCar(known, inCar(middle), moved);
            known.off.x = known.off.y = known.off.z = 0.0f;
            known.stand = known.car ? kInCar : look(middle, (std::min)((std::max)(size, 0.35f), 1.0f), known.off);
            const Vec3 change = minus(known.off, before);
            if (!moved && dot(change, change) < 0.04f) known.off = before;                 // no new shadow picture for some centimetres
        }
        place[0] += known.off.x; place[1] += known.off.y; place[2] += known.off.z;
        return known.stand;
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
    static constexpr float kCarRadius = 3.6f;       // metres: a ball round the largest thing that counts as a car
    static constexpr float kCarHalf = 2.6f;         // metres from a fire in a car to a place outside

    struct Known { Vec3 middle = { 0.0f, 0.0f, 0.0f }, off = { 0.0f, 0.0f, 0.0f }; Clock::time_point time, seen; bool asked = false, car = false; float carShare = 0.0f; int carAsks = 0; Stand stand = kHidden; };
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
    static bool meets(const Vec3& from, const Vec3& to, bool first, Vec3& point, Vec3& normal, world::IObject** what = 0)
    {
        Solid solid;
        world::IObject* object = 0;
        int part = 0;
        const bool met = reinterpret_cast<world::ObjectManager*>(objectManager)->intersectLine(object, point, normal, part, from, minus(to, from), &solid, true, first, false, false, world::CID_SoldierTemplate);
        if (what) *what = met ? object : 0;
        return met;
    }

    // Something as small as a car stands between the fire and a place `metres` from it.
    static bool carBetween(const Vec3& middle, const Vec3& way, float metres)
    {
        Vec3 point, normal;
        world::IObject* object = 0;
        return meets(along(middle, way, metres), middle, false, point, normal, &object) && object && object->getVisualBoundingRadius() <= kCarRadius;
    }

    // The fire sits in a car: a roof over it, and walls on both sides along two or more of four lines. A fire on the bed of a lorry, beside a car or in a room does not.
    static bool inCar(const Vec3& middle)
    {
        const Vec3 up = { 0.0f, 1.0f, 0.0f };
        if (!carBetween(middle, up, kCarHalf)) return false;
        int closed = 0;
        for (int i = 0; i < 4; ++i)
        {
            const float turn = 0.7854f * static_cast<float>(i) + 0.3f;
            const Vec3 one = { std::cos(turn), 0.0f, std::sin(turn) }, other = { -one.x, 0.0f, -one.z };
            if (carBetween(middle, one, kCarHalf) && carBetween(middle, other, kCarHalf)) ++closed;
        }
        return closed >= 2;
    }

    // The middle of the flames sways in and out of the windows, so one answer of inCar() is not enough: the light would jump every kAgain seconds. The share of the last answers (about ten) says it, and it must
    // be clearly on the other side before the light goes there.
    static bool staysInCar(Known& known, bool now, bool moved)
    {
        if (moved) { known.carAsks = 0; known.car = now; }
        ++known.carAsks;
        known.carShare += ((now ? 1.0f : 0.0f) - known.carShare) * (std::max)(0.1f, 1.0f / static_cast<float>(known.carAsks));
        return known.carShare > (known.car ? 0.3f : 0.6f);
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

    static Stand look(const Vec3& middle, float size, Vec3& off)
    {
        const float farthest = 1.2f * size, roof = (std::max)(farthest, 1.1f);      // flames rise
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
        return best >= kOpen ? kFree : kHidden;
    }
};

} } }
