// [CHOSEN, not recovered] dx12-enhanced: the small shift of the scene that temporal anti-aliasing needs (openbf2.gfx.enhanced.temporalAA).
// The shift travels in two render state numbers that Direct3D 9 does not use. So it is recorded with each draw, and the threads that translate the draws need no
// lock and no extra field. 0 (the start value) = no shift.
#pragma once

namespace bf2gfx11 {
namespace enhanced {

constexpr unsigned kJitterState = 255;         // the last known D3DRENDERSTATETYPE is 209
constexpr unsigned kJitterSizeState = 254;     // size of the scene: width in the low half, height in the high half
constexpr unsigned kZEnableState = 7;          // D3DRS_ZENABLE

inline unsigned long packHalves(unsigned low, unsigned high)
{
    return (low & 0xFFFFu) | ((high & 0xFFFFu) << 16);
}

/// Shift in pixels, right and down, each from -0.5 to 0.5.
inline unsigned long packJitter(float x, float y)
{
    return packHalves(static_cast<unsigned short>(static_cast<short>(x * 65534.0f)), static_cast<unsigned short>(static_cast<short>(y * 65534.0f)));
}

/// Adds the shift of a draw to the corner of its viewport. Only draws of the world and the first person weapon get it: they have a depth test and the size of the
/// scene. Full-screen passes have no depth test, shadow maps and environment maps have another size.
template <class State>
inline void addJitter(const State* renderStates, unsigned width, unsigned height, float& x, float& y)
{
    const unsigned packed = static_cast<unsigned>(renderStates[kJitterState]);
    if (!packed || !renderStates[kZEnableState] || static_cast<unsigned>(renderStates[kJitterSizeState]) != packHalves(width, height))
        return;
    x += static_cast<float>(static_cast<short>(packed & 0xFFFFu)) / 65534.0f;
    y += static_cast<float>(static_cast<short>(packed >> 16)) / 65534.0f;
}

} // namespace enhanced
} // namespace bf2gfx11
