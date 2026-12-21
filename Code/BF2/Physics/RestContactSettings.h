// [CHOSEN, not recovered] openbf2.physics.restGravityComp / restGravityCompSize.
//
// Retail PhysicsNode::getShouldGravityCompensateOnContact (ELF ia32 PhysicsNode 0x0835d6c0 caller,
// size cap g_gravityCompSize = 0.5 m on every axis, ds:0x8ABA4CC) lets a body that rests on two or
// more contacts and moves downward feel only 0.1 of gravity. Bodies longer than 0.5 m on any axis
// (every rifle and launcher) are excluded, so they sink at the full-gravity closing speed every
// step and rock on the ground. This setting raises the size cap on the client. 0 = retail.
// Client only: a dedicated server always uses the retail cap.

#ifndef PHYSICS_RESTCONTACTSETTINGS_H
#define PHYSICS_RESTCONTACTSETTINGS_H

namespace dice {
namespace hfe {
namespace rest_contact_settings {

constexpr float kRetailGravityCompSize = 0.5f;
constexpr float kDefaultGravityCompSize = 2.0f;    // [CHOSEN] above every infantry weapon and a standing soldier (1.8 m)
constexpr float kMaxGravityCompSize = 2.5f;        // [CHOSEN]

struct State
{
    bool  enabled;
    float size;
    int   generation;      // grows on every change; keys the per-node cache
};

inline State& state()
{
    static State s = { true, kDefaultGravityCompSize, 1 };
    return s;
}

inline void setEnabled(bool on)
{
    State& s = state();
    if (s.enabled != on)
    {
        s.enabled = on;
        ++s.generation;
    }
}

inline void setSize(float size)
{
    State& s = state();
    if (!(size > 0.0f))
        size = kRetailGravityCompSize;
    if (size > kMaxGravityCompSize)
        size = kMaxGravityCompSize;
    if (s.size != size)
    {
        s.size = size;
        ++s.generation;
    }
}

} // namespace rest_contact_settings
} // namespace hfe
} // namespace dice

#endif
