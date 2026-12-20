// [INFERRED] Shared placement for the dedicated ELF container camera operations.
#pragma once
#include "../ObjectLayoutAccess.h"
#include "../../../Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace container_entry {
// ELF 0817E380, 0818B360 and 081D3140 read the active camera's relative transform.
inline Vec3 cameraRotation(IObject* object)
{
    float z,x,y;
    getRotationZXY(object->getRelativeTransformation(),z,x,y);
    return {-y,-x,-z};
}
// ELF 0817E1B9..0817E2FC, 0818B1A3..0818B2DC and 081D2F80..081D30BD:
// parentage is read again after the getter and rotation calls.
inline void setCameraRotation(IObject* object,const Vec3& rotation)
{
    Mat4 transform=object_detail::LayoutAccess::parent(object)
        ? object->getRelativeTransformation() : object->getAbsoluteTransformation();
    setRotationZXY(transform,-rotation.z,-rotation.y,-rotation.x);
    if (object_detail::LayoutAccess::parent(object)) object->setRelativeTransformation(transform);
    else object->setAbsoluteTransformation(transform);
}
} } } }
#endif
