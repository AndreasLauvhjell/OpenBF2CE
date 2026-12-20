// Camera-spring configuration, merging, and serialization.

#include "CameraSpring.h"
#include "../../Game/Objects/ObjectTickArithmetic.h"
#include "../../Platform/X87Compat.h"
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cfloat>
#include <sstream>
#include "../../IO/Stream/IStream.h"

namespace dice {
namespace anim {

#if !DEDICATED
namespace {
// Shared spelling of the setters' FLD z, FLD y, integer x copy, then y/x/z stores.
void storeSpringVector(hfe::Vec3& destination, const hfe::Vec3& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand z = bf2x87::wideQuiet(value.z);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
    std::uint32_t x;
    std::memcpy(&x, &value.x, sizeof(x));
    destination.y = bf2x87::store(y);
    std::memcpy(&destination.x, &x, sizeof(x));
    destination.z = bf2x87::store(z);
}
}
// BF2.exe 0x007EED01; console cameraSpring.zoomDamping calls with the spring receiver.
void CameraSpring::setZoomDamping(const hfe::Vec3& value) { storeSpringVector(zoomDamping, value); }
// BF2.exe 0x007EEE82.
void CameraSpring::setStiffness(const hfe::Vec3& value) { storeSpringVector(stiffness, value); }
// BF2.exe 0x007EF164.
void CameraSpring::setMove(const hfe::Vec3& value) { storeSpringVector(move, value); }
// BF2.exe 0x007EF2E5.
void CameraSpring::setHit(const hfe::Vec3& value) { storeSpringVector(hit, value); }
// BF2.exe 0x007EF472.
void CameraSpring::setFire(const hfe::Vec3& value) { storeSpringVector(fire, value); }
// BF2.exe 0x007EEFE9.
void CameraSpring::setLook(const hfe::Vec2& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
    std::uint32_t x;
    std::memcpy(&x, &value.x, sizeof(x));
    look.y = bf2x87::store(y);
    std::memcpy(&look.x, &x, sizeof(x));
}
#endif

// Initializes all camera-spring coefficients and state to zero.

CameraSpring::CameraSpring()
{
    amplitude.x   = 0.0f; amplitude.y   = 0.0f; amplitude.z   = 0.0f;   // +0x00 +0x04 +0x08
    zoomDamping.x = 0.0f; zoomDamping.y = 0.0f; zoomDamping.z = 0.0f;   // +0x0C +0x10 +0x14
    stiffness.x   = 0.0f; stiffness.y   = 0.0f; stiffness.z   = 0.0f;   // +0x18 +0x1C +0x20
    move.x        = 0.0f; move.y        = 0.0f; move.z        = 0.0f;   // +0x24 +0x28 +0x2C
    hit.x         = 0.0f; hit.y         = 0.0f; hit.z         = 0.0f;   // +0x30 +0x34 +0x38
    fire.x        = 0.0f; fire.y        = 0.0f; fire.z        = 0.0f;   // +0x3C +0x40 +0x44
    look.x        = 0.0f; look.y        = 0.0f;                         // +0x48 +0x4C
}

namespace {
bool springVectorIsZero(const hfe::Vec3& value)
{
    const hfe::Vec3& zero = hfe::Vec3::getZero();
    return std::fabs(value.x - zero.x) <= FLT_EPSILON
        && std::fabs(value.y - zero.y) <= FLT_EPSILON
        && std::fabs(value.z - zero.z) <= FLT_EPSILON;
}
}

// Nonzero vectors replace whole fields, including zero components; look tests summed absolute components.
// Preserve field order: look precedes hit/fire.
void CameraSpring::merge(const CameraSpring* other)
{
    if (!springVectorIsZero(other->amplitude))   amplitude = other->amplitude;
    if (!springVectorIsZero(other->zoomDamping)) zoomDamping = other->zoomDamping;
    if (!springVectorIsZero(other->stiffness))   stiffness = other->stiffness;
    if (!springVectorIsZero(other->move))        move = other->move;
#if DEDICATED && !defined(_MSC_VER)
    if (hfe::world::object_tick_arithmetic::hasLook(other->look.x,other->look.y))
#else
    if (!(std::fabs(other->look.x) + std::fabs(other->look.y) <= FLT_EPSILON))
#endif
        look = other->look;
    if (!springVectorIsZero(other->hit))         hit = other->hit;
    if (!springVectorIsZero(other->fire))        fire = other->fire;
}

// Writes use unconditionally and other fields when nonzero under their epsilon tests.
// Preserve unordered-value behavior and look-before-hit/fire order.
void CameraSpring::makeScript(hfe::io::IStream* stream)
{
    std::ostringstream output;
    output << "animationSystem.cameraSpring.use 1" << std::endl;
    if (!springVectorIsZero(amplitude))
        output << "animationSystem.cameraSpring.amplitude " << amplitude.x << '/' << amplitude.y << '/' << amplitude.z << std::endl;
    if (!springVectorIsZero(zoomDamping))
        output << "animationSystem.cameraSpring.zoomDamping " << zoomDamping.x << '/' << zoomDamping.y << '/' << zoomDamping.z << std::endl;
    if (!springVectorIsZero(stiffness))
        output << "animationSystem.cameraSpring.stiffness " << stiffness.x << '/' << stiffness.y << '/' << stiffness.z << std::endl;
    if (!springVectorIsZero(move))
        output << "animationSystem.cameraSpring.move " << move.x << '/' << move.y << '/' << move.z << std::endl;
#if DEDICATED && !defined(_MSC_VER)
    if (hfe::world::object_tick_arithmetic::hasLook(look.x,look.y))
#else
    if (!(std::fabs(look.x) + std::fabs(look.y) <= FLT_EPSILON))
#endif
        output << "animationSystem.cameraSpring.look " << look.x << '/' << look.y << std::endl;
    if (!springVectorIsZero(hit))
        output << "animationSystem.cameraSpring.hit " << hit.x << '/' << hit.y << '/' << hit.z << std::endl;
    if (!springVectorIsZero(fire))
        output << "animationSystem.cameraSpring.fire " << fire.x << '/' << fire.y << '/' << fire.z << std::endl;
    const std::string text = output.str();
    stream->write(text.c_str(), static_cast<unsigned int>(text.size()));
}

} // namespace anim
} // namespace dice
