// [TEMP] [CHOSEN, not recovered] Match the fixture's supported image and platform.
#if !DEDICATED
// [TEMP] [CHOSEN, not recovered] Content-free checks against the cited PE setters.
#include "../BF2/Animation/BoneAnimation/CameraSpring.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
using dice::anim::CameraSpring;
using dice::hfe::Vec3;
using dice::hfe::Vec2;
namespace {
std::uint32_t bits(const float& value) { std::uint32_t result; std::memcpy(&result, &value, 4); return result; }
}
int main()
{
    CameraSpring spring;
    const std::uint32_t inputBits[] = {0x7f812345, 0xff812345, 0x80000000};
    Vec3 input;
    std::memcpy(&input, inputBits, sizeof(input));
    unsigned checks = 0, failures = 0;
    typedef void (CameraSpring::*Setter)(const Vec3&);
    const Setter setters[] = {&CameraSpring::setZoomDamping, &CameraSpring::setStiffness,
        &CameraSpring::setMove, &CameraSpring::setHit, &CameraSpring::setFire};
    Vec3* fields[] = {&spring.zoomDamping, &spring.stiffness, &spring.move, &spring.hit, &spring.fire};
    // PE 7EED01/7EEE82/7EF164/7EF2E5/7EF472: x is an integer copy,
    // y is loaded/stored through x87 (quieting this sNaN), z keeps negative zero.
    for (unsigned i = 0; i < 5; ++i) {
        (spring.*setters[i])(input);
        checks += 3;
        if (bits(fields[i]->x) != 0x7f812345) ++failures;
        if (bits(fields[i]->y) != 0xffc12345) ++failures;
        if (bits(fields[i]->z) != 0x80000000) ++failures;
    }
    // PE 7EEFE9: the two-word variant uses the same integer-x/x87-y split.
    Vec2 look;
    std::memcpy(&look, inputBits, sizeof(look));
    spring.setLook(look);
    checks += 2;
    if (bits(spring.look.x) != 0x7f812345) ++failures;
    if (bits(spring.look.y) != 0xffc12345) ++failures;
    // Self-aliasing still loads both x87 values before writing the destination.
    std::memcpy(&spring.fire, inputBits, sizeof(input));
    spring.setFire(spring.fire);
    checks += 3;
    if (bits(spring.fire.x) != 0x7f812345) ++failures;
    if (bits(spring.fire.y) != 0xffc12345) ++failures;
    if (bits(spring.fire.z) != 0x80000000) ++failures;
    std::printf("Camera spring setters: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
#endif
