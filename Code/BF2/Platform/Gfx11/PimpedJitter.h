// [CHOSEN, not recovered] dx12-pimped: the small shift of the scene that temporal anti-aliasing needs (openbf2.gfx.pimped.temporalAA).
// The shift travels in a render state number that Direct3D 9 does not use. So it is recorded with each draw, and the threads that translate the draws need no lock
// and no extra field. 0 (the start value) = no shift.
#pragma once

namespace bf2gfx11 {
namespace pimped {

constexpr unsigned kJitterState = 255;         // the last known D3DRENDERSTATETYPE is 209
constexpr unsigned kZEnableState = 7;          // D3DRS_ZENABLE

/// Shift in pixels, right and down, each from -0.5 to 0.5.
inline unsigned long packJitter(float x, float y)
{
    const unsigned px = static_cast<unsigned short>(static_cast<short>(x * 65534.0f));
    const unsigned py = static_cast<unsigned short>(static_cast<short>(y * 65534.0f));
    return px | (py << 16);
}

/// Adds the shift of a draw to the corner of its viewport. Only draws with a depth test belong to the world: full-screen passes keep their place.
template <class State>
inline void addJitter(const State* renderStates, float& x, float& y)
{
    const unsigned packed = static_cast<unsigned>(renderStates[kJitterState]);
    if (!packed || !renderStates[kZEnableState])
        return;
    x += static_cast<float>(static_cast<short>(packed & 0xFFFFu)) / 65534.0f;
    y += static_cast<float>(static_cast<short>(packed >> 16)) / 65534.0f;
}

} // namespace pimped
} // namespace bf2gfx11
