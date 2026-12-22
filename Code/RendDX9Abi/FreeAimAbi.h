// [CHOSEN, not recovered] Boxed free aim: what BF2.exe and RendDX9 share.
//
// The soldier camera is the aim. BF2.exe renders the world with a view that is turned away from the
// aim by an offset kept inside a box, and publishes that offset in the two settings below. RendDX9
// draws the first-person weapon with its own field of view, so it turns its second view by another
// angle; otherwise the weapon would not point where the shot goes.

#ifndef RENDDX9ABI_FREEAIMABI_H
#define RENDDX9ABI_FREEAIMABI_H

#include <cmath>

namespace renddx9abi {
namespace freeaim {

// Tangents of the angle from the rendered view to the aim: sideways (right positive) and up.
const char* const kSettingTanX = "OpenBf2FreeAimTanX";
const char* const kSettingTanY = "OpenBf2FreeAimTanY";

// Turns a camera matrix (rows right, up, forward, position) in its own frame, so that its forward
// axis moves toward right by atan(tanX) and toward up by atan(tanY). The position is kept.
inline void turnCamera(float* m, float tanX, float tanY)
{
    float f[3];
    for (int i = 0; i < 3; ++i)
        f[i] = m[8 + i] + tanX * m[i] + tanY * m[4 + i];
    const float fLength = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (!(fLength > 0.0001f))
        return;
    for (int i = 0; i < 3; ++i)
        f[i] /= fLength;

    const float along = m[0] * f[0] + m[1] * f[1] + m[2] * f[2];
    float r[3];
    for (int i = 0; i < 3; ++i)
        r[i] = m[i] - along * f[i];
    const float rLength = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    if (!(rLength > 0.0001f))
        return;
    for (int i = 0; i < 3; ++i)
        r[i] /= rLength;

    // up = forward x right
    const float u[3] = { f[1] * r[2] - f[2] * r[1],
                         f[2] * r[0] - f[0] * r[2],
                         f[0] * r[1] - f[1] * r[0] };
    for (int i = 0; i < 3; ++i)
    {
        m[i] = r[i];
        m[4 + i] = u[i];
        m[8 + i] = f[i];
    }
}

} // namespace freeaim
} // namespace renddx9abi

#endif // RENDDX9ABI_FREEAIMABI_H
