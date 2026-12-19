// [TEMP] [CHOSEN, not recovered] BF2_SRV_AB=<switch>[+<switch>...]: a fair A/B test of openbf2.mt switches on a running
// dedicated server. The named switches change between 1 (or their start value) and 0 every 120 ticks, so both halves see
// the same battle. Once a minute one "[TEMP srvab]" line gives the game thread's time per tick for both halves
// (GameServer::update: tick, masks, AI beside the send stage, wait). Without the variable nothing runs.
// [RETIRE-WHEN: server-thread-work-finished]
#ifndef GAME_GAMESERVER_SERVERAB_H
#define GAME_GAMESERVER_SERVERAB_H

#if DEDICATED

#include "../../Core/Mt/MtSwitches.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace dice {
namespace hfe {
namespace serverab {

struct State
{
    const char*        names;
    int                start[mt::ItemCount];
    bool               named[mt::ItemCount];
    int                tick;
    int                side;        // 1 = as started, 0 = named switches off
    std::vector<float> ms[2];

    State() : names(std::getenv("BF2_SRV_AB")), tick(0), side(1)
    {
        for (int i = 0; i < mt::ItemCount; ++i)
        {
            start[i] = mt::table().value[i];
            named[i] = false;
            const char* p = names;
            const std::size_t n = std::strlen(mt::itemName(i));
            while (p && (p = std::strstr(p, mt::itemName(i))) != 0)
            {
                if ((p == names || p[-1] == '+') && (p[n] == 0 || p[n] == '+'))
                    named[i] = true;
                p += n;
            }
        }
    }
};

inline State& state() { static State s; return s; }

struct Tick
{
    std::chrono::steady_clock::time_point begin;
    bool counts;

    explicit Tick(bool playing) : begin(std::chrono::steady_clock::now()), counts(playing && state().names != 0) {}
    ~Tick()
    {
        if (!counts)
            return;
        State& s = state();
        const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - begin).count();
        if (s.tick % 120 >= 4)          // the first ticks after a change warm the caches of that side
            s.ms[s.side].push_back(ms);
        if (++s.tick % 120 == 0)
        {
            s.side = !s.side;
            for (int i = 0; i < mt::ItemCount; ++i)
                if (s.named[i])
                    mt::table().value[i] = s.side ? s.start[i] : 0;
            ++mt::table().generation;
        }
        if (s.tick % 7200 != 0)
            return;
        double avg[2] = { 0.0, 0.0 };
        float p95[2] = { 0.0f, 0.0f };
        for (int k = 0; k < 2; ++k)
        {
            std::sort(s.ms[k].begin(), s.ms[k].end());
            for (std::size_t i = 0; i < s.ms[k].size(); ++i)
                avg[k] += s.ms[k][i];
            if (!s.ms[k].empty())
            {
                avg[k] /= static_cast<double>(s.ms[k].size());
                p95[k] = s.ms[k][s.ms[k].size() * 95 / 100];
            }
        }
        std::fprintf(stderr, "[TEMP srvab] %s: on avg %.3f p95 %.3f ms | off avg %.3f p95 %.3f ms | gain %.3f ms per tick (%u + %u ticks)\n",
                     s.names, avg[1], p95[1], avg[0], p95[0], avg[0] - avg[1],
                     static_cast<unsigned>(s.ms[1].size()), static_cast<unsigned>(s.ms[0].size()));
        std::fflush(stderr);
        s.ms[0].clear();
        s.ms[1].clear();
    }
};

} // namespace serverab
} // namespace hfe
} // namespace dice

#endif // DEDICATED

#endif // GAME_GAMESERVER_SERVERAB_H
