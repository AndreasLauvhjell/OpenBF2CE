// Exact weapon fire-rate scheduling with a carried sub-tick remainder.
//
// [CHOSEN, not recovered] Own-use OpenBF2 feature, not retail behavior and not an upstream design.
// Retail (PE 0x5BF9C0 / ELF 0x82655F0 and every fire() body) completes a round after
// floor(1800 / roundsPerMinute) whole ticks and keeps no remainder, so the effective automatic rate
// is 1800 / floor(1800 / rpm): at 30 Hz, 650-900 rpm all fire at 900, 451-600 at 600, and so on.
// This schedule keeps the interval in Q16 fixed-point ticks (exactFireRateTicksPerMinute() / rpm,
// so it follows the world tick interval) and chains the due times of the rounds of a stream, so
// the fractional part is carried from one round to the next and the average rate equals the
// configured rpm. The schedule itself uses only integer math, so server, client, x86, x64 and Linux
// agree exactly.
//
// Behavior relative to retail:
// - An rpm that divides the ticks per minute gives exactly the retail interval every round.
// - The first round of a stream always uses the whole-tick floor interval; later rounds catch up.
// - A round continues the stream when it fires on the tick the previous round was due or up to
//   kCatchUpTicks later (a trigger that arrives a tick late). The next due time is then counted from
//   the time the previous round was due, not from the tick it really fired on, so the lost ticks
//   are made up and the average rate stays exact. A longer gap starts a new stream.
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
    // A round this many ticks after the previous one was due still belongs to the same stream.
    static const unsigned int kCatchUpTicks = 2;

    ExactFireRateSchedule()
        : m_lastCompleteTick(0)
        , m_dueQ16(0)
        , m_hasLastRound(false)
    {
    }

    // Returns the completion tick of a round fired at fireTick.
    // roundsPerMinute is the template value; wholeTicksPerRound is the template's cached whole-tick
    // interval (getTimePerRound), used unchanged when roundsPerMinute is not positive.
    unsigned int schedule(unsigned int fireTick, int roundsPerMinute, int wholeTicksPerRound)
    {
        const unsigned long long fireQ16 = static_cast<unsigned long long>(fireTick) << 16;

        bool continued = m_hasLastRound && fireTick >= m_lastCompleteTick
            && fireTick - m_lastCompleteTick <= kCatchUpTicks;
        // A chain that has fallen further behind than a late trigger can explain starts again.
        const unsigned long long maxLagQ16 =
            (static_cast<unsigned long long>(kCatchUpTicks) + 1ull) << 16;
        if (continued && fireQ16 > m_dueQ16 && (fireQ16 - m_dueQ16) > maxLagQ16)
            continued = false;

        unsigned int completeTick;
        if (roundsPerMinute > 0)
        {
            const unsigned long long ticksPerMinuteQ16 =
                static_cast<unsigned long long>(exactFireRateTicksPerMinute()) << 16;
            const unsigned long long intervalQ16 =
                ticksPerMinuteQ16 / static_cast<unsigned long long>(roundsPerMinute);

            // The time this round was due, then the time the next one is due.
            const unsigned long long dueQ16 =
                (continued ? m_dueQ16 : fireQ16) + intervalQ16;
            unsigned long long dueTick = dueQ16 >> 16;
            if (dueTick < fireTick)
                dueTick = fireTick;    // behind schedule: the next round is due on this tick
            completeTick = static_cast<unsigned int>(dueTick);
            m_dueQ16 = dueQ16;
        }
        else
        {
            completeTick = fireTick + static_cast<unsigned int>(wholeTicksPerRound);
            m_dueQ16 = static_cast<unsigned long long>(completeTick) << 16;
        }

        m_lastCompleteTick = completeTick;
        m_hasLastRound = true;
        return completeTick;
    }

    // Forgets the stream, for example when the component is reset.
    void reset()
    {
        m_lastCompleteTick = 0;
        m_dueQ16 = 0;
        m_hasLastRound = false;
    }

private:
    unsigned int       m_lastCompleteTick;
    unsigned long long m_dueQ16;        // when the next round of the stream is due, in Q16 ticks
    bool               m_hasLastRound;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_FIRECOMPONENTS_EXACTFIRERATE_H
