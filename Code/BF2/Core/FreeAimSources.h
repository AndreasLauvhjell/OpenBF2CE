// Path:     [CHOSEN, not recovered] a header-only pool beside the other client settings headers.
// Contents: tells free aim where this tick's turn of the soldier came from. Free aim sees only that
// the aim camera turned; the mouse part it shares with the view, sway and recoil it can leave on the
// weapon. GameClient notes the mouse look before anything else adds to it, the soldier notes what it
// turned by, and BF2FreeAim takes the pooled angles once per rendered frame. Client only in effect:
// without a local human player nothing is pooled.

#ifndef CORE_FREEAIMSOURCES_H
#define CORE_FREEAIMSOURCES_H

namespace dice {
namespace hfe {
namespace freeaim_sources {

// Degrees turned since the last take(), in the soldier's look axes: yaw positive to the right,
// pitch positive downwards.
struct Turn
{
    float swayYaw;       // look input that did not come from the mouse (weapon sway)
    float swayPitch;
    float recoilYaw;
    float recoilPitch;
};

struct Pool
{
    Turn  turn;
    float mouseX;        // the mouse look of the last sampled input, in input units
    float mouseY;
    int   tick;          // the last tick noted: a host processes one input twice
};

inline Pool& pool()
{
    static Pool values = Pool();
    return values;
}

inline void noteMouse(float x, float y)
{
    pool().mouseX = x;
    pool().mouseY = y;
}

// look is what the soldier turns for the input in degrees, mapped the input it was made from.
inline float notFromMouse(float look, float mapped, float mouse)
{
    return mapped != 0.0f ? look * (mapped - mouse) / mapped : 0.0f;
}

inline void noteLook(int tick, float lookX, float lookY, float mappedX, float mappedY,
                     float recoilYaw, float recoilPitch)
{
    Pool& p = pool();
    if (tick == p.tick)
        return;
    p.tick = tick;
    p.turn.swayYaw += notFromMouse(lookX, mappedX, p.mouseX);
    p.turn.swayPitch += notFromMouse(lookY, mappedY, p.mouseY);
    p.turn.recoilYaw += recoilYaw;
    p.turn.recoilPitch += recoilPitch;
}

inline Turn take()
{
    const Turn taken = pool().turn;
    pool().turn = Turn();
    return taken;
}

} // namespace freeaim_sources
} // namespace hfe
} // namespace dice

#endif // CORE_FREEAIMSOURCES_H
