// [TEMP] [CHOSEN, not recovered] Content-free check of the original position transform.
// Production source: Scene/Object/Object.cpp
#include "../BF2/Game/Objects/Object.h"
#include <cstdio>

using namespace dice::hfe;
using namespace dice::hfe::world;

namespace {
struct PositionObject : Object {
    PositionObject() : Object(nullptr) {}
    Mat4 inverse = {}, relative = {};
    mutable unsigned reads = 0;
    void attach(PositionObject* parent) { m_parent = parent; m_relativeTransformation = &relative; }
    const Mat4& getInvAbsoluteTransformation() const override { ++reads; return inverse; }
};
}

extern "C" int bf2ClientCheckMain()
{
    // The same original components must feed every product: client PE 0x71E576,
    // dedicated PE 0x6DCB56 and ELF 0x830AFFB..0x830B073. ELF loads x/y/z
    // before its first store; each PE calls the alias-safe Mat4 member.
    // Fixture objects retain their embedded relative matrix until process exit.
    auto* parent = new PositionObject;
    auto* child = new PositionObject;
    parent->inverse = {{2,3,5,0,7,11,13,0,17,19,23,0,29,31,37,1}};
    child->attach(parent);
    child->relative.m[12] = 2;
    child->relative.m[13] = 3;
    child->relative.m[14] = 5;
    child->Object::setAbsolutePosition(*reinterpret_cast<const Vec3*>(&child->relative.m[12]));
    if (child->relative.m[12] != 139 || child->relative.m[13] != 165 ||
        child->relative.m[14] != 201 || parent->reads != 1) {
        std::fprintf(stderr, "position alias: %g/%g/%g, inverse reads %u\n",
            child->relative.m[12], child->relative.m[13], child->relative.m[14], parent->reads);
        return 1;
    }
    std::puts("position alias: all original inputs consumed; one inverse query");
    return 0;
}
