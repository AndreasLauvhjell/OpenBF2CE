// Path: [INFERRED]. Dedicated ELF 0x816A9C0..0x816B1E0, PE 0x59BC30..0x59C3AF.
// Both primary vtables add only init/frame-update/destructor overrides to Bundle.
#include "AreaObject.h"
#include "../TemplateLeaves.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../Platform/X87Compat.h"

#include <cmath>
#include "../../../Platform/X87Compat.h"

namespace dice { namespace hfe { namespace world {
AreaObject::AreaObject(const AreaObjectTemplate* objectTemplate)
    : Bundle(objectTemplate), m_areaTransformation(Mat4::getIdentity())
{
    updateFlags(0x2000, 0);
    updateFlags(0x800, 0);
    updateFlags(0x20000, 0);
    updateFlags(0x400, 0);
    updateFlags(2, 0);
    m_areaTemplate = objectTemplate;
    m_areaTransformation = Mat4::getIdentity();
}
AreaObject::~AreaObject() {}
void AreaObject::init() { Bundle::init(); }

// Both images measure from the observer at (0,0,0): the client body BF2.exe 0x5FF790 (table
// 0x8F3838 +0xA8) is the dedicated one, with the bounds test as a call (0x5CD130, inclusive
// min/max) instead of inline compares.
void AreaObject::handleFrameUpdate(float)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Mat4& absolute = getAbsoluteTransformation();
    const float x = absolute.m[12], z = absolute.m[14];
    const int count = static_cast<int>(m_areaTemplate->m_linePoints.size());
    if (count < 3) return;
    const LocalBoundingBox& bounds = m_areaTemplate->m_areaBounds;
    const auto ge = [](Real a, Real b) { return ordered(a,b) && !quietLess(a,b); };
    if (!(ge(wide(-x),wide(bounds.m_min.x)) && ge(wide(0),wide(bounds.m_min.y)) &&
          ge(wide(-z),wide(bounds.m_min.z)) && ge(wide(bounds.m_max.x),wide(-x)) &&
          ge(wide(bounds.m_max.y),wide(0)) && ge(wide(bounds.m_max.z),wide(-z)))) return;
    float nearestDistanceSquared = 6666666500.0f;
    Vec2 nearest{0,0};
    for (int i = 0; i < count; ++i) {
        const Vec2& a = m_areaTemplate->m_linePoints[i];
        const Vec2& b = m_areaTemplate->m_linePoints[(i+1)%count];
        // ELF 0816AE15..0816AE89: the endpoint copies are non-popping stores;
        // their live sums still feed the differences and squared length.
        const Real ax = add(wide(x),wide(a.x)), az = add(wide(z),wide(a.y));
        const Vec2 start{store(ax),store(az)};
        const Real bx = add(wide(x),wide(b.x)), bz = add(wide(z),wide(b.y));
        const Vec2 end{store(bx),store(bz)};
        const Real dx = sub(bx,ax), dz = sub(bz,az);
        const Vec2 direction{store(dx),store(dz)};
        const float backX = store(sub(wide(0),ax));
        const float backZ = store(sub(wide(0),az));
        const Real lengthSquared = add(mul(dx,dx),mul(dz,dz));
        Real length = squareRoot(lengthSquared);
        if (isNaN(length)) length = wide(::sqrtf(store(lengthSquared))); // ELF calls 0816B090
        // ELF 0816AEA5..0816AEF9: reload the float differences, then keep
        // the reciprocal, normalized lanes and projection live.
        const Real inverse = div(wide(1),length);
        const Real ux = mul(wide(direction.x),inverse), uz = mul(wide(direction.y),inverse);
        const Real projection = add(mul(ux,wide(backX)),mul(uz,wide(backZ)));
        Vec2 point;
        Real distanceSquared;
        if (quietGreater(wide(0),projection)) {
            point = start;
            distanceSquared = add(mul(wide(backX),wide(backX)),mul(wide(backZ),wide(backZ)));
        } else if (quietGreater(projection,length)) {
            point = end;
            const Real ex = sub(wide(0),wide(end.x)), ez = sub(wide(0),wide(end.y));
            distanceSquared = add(mul(ex,ex),mul(ez,ez));
        } else {
            // ELF 0816B037..0816B081: publish the point, but square its live lanes.
            const Real px = add(mul(ux,projection),wide(start.x));
            const Real pz = add(mul(uz,projection),wide(start.y));
            point = {store(px),store(pz)};
            distanceSquared = add(mul(sub(px,wide(0)),sub(px,wide(0))),
                                  mul(sub(pz,wide(0)),sub(pz,wide(0))));
        }
        if (quietGreater(wide(nearestDistanceSquared),distanceSquared)) {
            nearestDistanceSquared = store(distanceSquared); // ELF 0816AF3F
            nearest = point;
        }
    }
    if (quietGreater(mul(wide(m_areaTemplate->m_triggerRadius),wide(m_areaTemplate->m_triggerRadius)),
                     wide(nearestDistanceSquared))) {
        m_areaTransformation.m[12] = nearest.x;
        m_areaTransformation.m[13] = absolute.m[13];
        m_areaTransformation.m[14] = nearest.y;
    }
#else
    const Mat4& absolute = getAbsoluteTransformation();
    const float x = absolute.m[12];
    const float z = absolute.m[14];
    const int count = static_cast<int>(m_areaTemplate->m_linePoints.size());
    if (count < 3) return;
    const Vec3 relative = {-x, 0, -z};
    const LocalBoundingBox& bounds = m_areaTemplate->m_areaBounds;
    if (!(relative.x >= bounds.m_min.x && relative.y >= bounds.m_min.y &&
          relative.z >= bounds.m_min.z && relative.x <= bounds.m_max.x &&
          relative.y <= bounds.m_max.y && relative.z <= bounds.m_max.z))
        return;

    float nearestDistanceSquared = 6666666500.0f; // retail bits 0x4FC6AEA1
    Vec2 nearest = {0, 0};
    for (int i = 0; i < count; ++i)
    {
        const Vec2& a = m_areaTemplate->m_linePoints[i];
        const Vec2& b = m_areaTemplate->m_linePoints[(i + 1) % count];
        const Vec2 start = {x + a.x, z + a.y};
        const Vec2 end = {x + b.x, z + b.y};
        Vec2 direction = {end.x - start.x, end.y - start.y};
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
        const float inverseLength = 1.0f / length; // retail does not guard degenerate segments
        direction.x *= inverseLength;
        direction.y *= inverseLength;
        const float projection = -start.x * direction.x - start.y * direction.y;
        Vec2 point;
        if (projection < 0.0f) point = start;
        else if (projection > length) point = end;
        else
        {
            point.x = start.x + direction.x * projection;
            point.y = start.y + direction.y * projection;
        }
        const float distanceSquared = point.x * point.x + point.y * point.y;
        if (distanceSquared < nearestDistanceSquared)
        {
            nearestDistanceSquared = distanceSquared;
            nearest = point;
        }
    }
    if (m_areaTemplate->m_triggerRadius * m_areaTemplate->m_triggerRadius > nearestDistanceSquared)
    {
        m_areaTransformation.m[12] = nearest.x;
        m_areaTransformation.m[13] = absolute.m[13];
        m_areaTransformation.m[14] = nearest.y;
    }
#endif
}

// BF2.exe 0x5FFE10, dedicated PE 0x59C2A0 / ELF 0x816B0C0.
void AreaObject::addAbsolutePoint()
{
    const Vec3& position = getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    // ELF subtracts from positive zero; the PE images use FCHS.
    const Vec2 point = {bf2x87::store(bf2x87::sub(bf2x87::wide(0.0f), bf2x87::wide(position.x))),
                        bf2x87::store(bf2x87::sub(bf2x87::wide(0.0f), bf2x87::wide(position.z)))};
    (void)bf2x87::store(bf2x87::sub(bf2x87::wide(0.0f), bf2x87::wide(position.y)));
#else
    const Vec2 point = {bf2x87::store(-bf2x87::wideQuiet(position.x)),
                        bf2x87::store(-bf2x87::wideQuiet(position.z))};
#endif
    const_cast<AreaObjectTemplate*>(m_areaTemplate)->addLinePoint(point);
    IObjectTemplate* arrowTemplate = objectTemplateManager->getTemplate("DirectionArrow");
    if (arrowTemplate)
    {
        IObject* arrow = arrowTemplate->createObject(); // no object-null check in either port
        arrow->init();
        const Vec3& updatedPosition = getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 arrowPosition = {
            bf2x87::store(bf2x87::add(bf2x87::wide(point.x), bf2x87::wide(updatedPosition.x))),
            bf2x87::store(bf2x87::add(bf2x87::wide(0.0f), bf2x87::wide(updatedPosition.y))),
            bf2x87::store(bf2x87::add(bf2x87::wide(point.y), bf2x87::wide(updatedPosition.z)))};
#else
        const Vec3 arrowPosition = {point.x + updatedPosition.x,
                                    bf2x87::store(bf2x87::wideQuiet(updatedPosition.y)),
                                    point.y + updatedPosition.z};
#endif
        arrow->setAbsolutePosition(arrowPosition);
    }
}
// ELF 0x0816B1F0: no rendering in the dedicated image.
void AreaObject::renderLines() {}

} } }
