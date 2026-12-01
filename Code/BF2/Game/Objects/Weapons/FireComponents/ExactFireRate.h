// Exact weapon fire-rate scheduling with a carried sub-tick remainder.
//
// [CHOSEN, not recovered] Own-use OpenBF2 feature, not retail behavior and not an upstream design.
// Retail (PE 0x5BF9C0 / ELF 0x82655F0 and every fire() body) completes a round after
// floor(1800 / roundsPerMinute) whole ticks and keeps no remainder, so the effective automatic rate
// is 1800 / floor(1800 / rpm): at 30 Hz, 650-900 rpm all fire at 900, 451-600 at 600, and so on.
// This schedule keeps the interval in Q16 fixed-point ticks (exactFireRateTicksPerMinute() / rpm,
// so it follows the world tick interval) and carries the fractional part from one round to the next
// while the rounds form a continuous stream, so the average rate equals the configured rpm. The
// schedule itself uses only integer math, so server, client, x86, x64 and Linux agree exactly.
//
// Behavior relative to retail:
// - An rpm that divides the ticks per minute gives exactly the retail interval every round.
// - The first round of a stream always uses the whole-tick floor interval; later rounds catch up.
// - A round continues the stream only when it fires on the tick the previous round completed
//   (automatic or burst re-fire). Any gap resets the remainder.
// - An interval below one tick (rpm above the ticks per minute) completes the round on the tick it
//   was fired. GenericFireArm::handleUpdate then fires the next round on the same tick, so the
//   average rate stays exact above the ticks per minute. The rounds of one tick share the muzzle
//   position; a sub-tick projectile offset is a separate step.

#ifndef GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_EXACTFIRERATE_H
#define GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_EXACTFIRERATE_H

#include "../../../../Core/System.h"

namespace dice {
namespace hfe {
namespace world {

// Simulation ticks per minute, rounded from the world tick interval: 1800 at the retail 30 Hz.
// A build that changes the tick interval is followed without a change here.
inline int exactFireRateTicksPerMinute()
{
    return static_cast<int>(60.0 / WorldPref::getTickTime() + 0.5);
}

// Per-component state of the exact schedule. Value-initialized; no ownership.
class ExactFireRateSchedule
{
public:
    ExactFireRateSchedule()
        : m_lastCompleteTick(0)
        , m_remainderQ16(0)
        , m_hasLastRound(false)
    {
    }

    // Returns the completion tick of a round fired at fireTick.
    // roundsPerMinute is the template value; wholeTicksPerRound is the template's cached whole-tick
    // interval (getTimePerRound), used unchanged when roundsPerMinute is not positive.
    unsigned int schedule(unsigned int fireTick, int roundsPerMinute, int wholeTicksPerRound)
    {
        const bool continued = m_hasLastRound && m_lastCompleteTick == fireTick;
        const unsigned int remainderIn = continued ? m_remainderQ16 : 0u;

        unsigned int intervalTicks = 0;
        unsigned int remainderOut = 0;
        if (roundsPerMinute > 0)
        {
            const unsigned long long ticksPerMinuteQ16 =
                static_cast<unsigned long long>(exactFireRateTicksPerMinute()) << 16;
            const unsigned int intervalQ16 = static_cast<unsigned int>(
                ticksPerMinuteQ16 / static_cast<unsigned long long>(roundsPerMinute));
            const unsigned long long sum =
                static_cast<unsigned long long>(remainderIn) + intervalQ16;
            intervalTicks = static_cast<unsigned int>(sum >> 16);
            remainderOut = static_cast<unsigned int>(sum & 0xFFFFu);
        }
        else
        {
            intervalTicks = static_cast<unsigned int>(wholeTicksPerRound);
        }

        const unsigned int completeTick = fireTick + intervalTicks;
        m_lastCompleteTick = completeTick;
        m_remainderQ16 = remainderOut;
        m_hasLastRound = true;
        return completeTick;
    }

    // Forgets the stream, for example when the component is reset.
    void reset()
    {
        m_lastCompleteTick = 0;
        m_remainderQ16 = 0;
        m_hasLastRound = false;
    }

private:
    unsigned int m_lastCompleteTick;
    unsigned int m_remainderQ16;
    bool         m_hasLastRound;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_EXACTFIRERATE_H
