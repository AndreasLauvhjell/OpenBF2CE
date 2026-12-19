// [TEMP] [CHOSEN, not recovered] Server row of the 003 performance data log, once a minute while the game is played:
// average, p50, p95, p99 and max of the whole server update, of the simulation tick, of the two collision parts and of
// the network receive and send. Included by GameServer.cpp only.
// File: BF2_LOG_PERFDATA, else the BF2_LOG_NAV name with "nav-" replaced by "perfdata-".
// Switch: openbf2.sv.debug.perfData 0|1, default 1. [RETIRE-WHEN: 003-perf-baseline-collected]
#ifndef CORE_PERFDATA003SERVER_H
#define CORE_PERFDATA003SERVER_H

#include "PerfData003Switch.h"
#include "PerfData003Writer.h"

#include <algorithm>
#include <vector>

namespace dice {
namespace hfe {
namespace perfdata003 {

class ServerMinute
{
public:
    enum Part { Update, Tick, WorldCollision, PlayerCollision, Receive, Send, PartCount };

    ServerMinute() : m_writer(0), m_started(false) {}

    void add(Part part, double ms)
    {
        if (get())
            m_ms[part].push_back(static_cast<float>(ms));
    }

    // After every server update; `playing` false drops what was measured (map load, end of round).
    void endUpdate(bool playing, const std::string& map, unsigned int players)
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if (!playing || !get() || !m_started)
        {
            for (int i = 0; i < PartCount; ++i)
                m_ms[i].clear();
            m_started = playing && get();
            m_start = now;
            return;
        }
        const double seconds = std::chrono::duration<double>(now - m_start).count();
        if (seconds < 60.0)
            return;
        static const char* const names[PartCount] = { "update", "tick", "worldcollision", "playercollision", "receive", "send" };
        if (!m_writer)
            m_writer = new Writer("BF2_LOG_NAV", "nav", "perfdata-server.log");
        char piece[256];
        snprintf(piece, sizeof(piece), "[server] wall=%s map=%s players %u | %.1f s, %.1f ticks/s | ms avg/p50/p95/p99/max",
                      clockText().c_str(), map.c_str(), players, seconds, m_ms[Tick].size() / seconds);
        std::string text = piece;
        for (int i = 0; i < PartCount; ++i)
        {
            std::vector<float>& v = m_ms[i];
            double sum = 0.0;
            for (size_t k = 0; k < v.size(); ++k)
                sum += v[k];
            snprintf(piece, sizeof(piece), " | %s %.3f/%.3f/%.3f/%.3f/%.3f", names[i], v.empty() ? 0.0 : sum / v.size(),
                          at(v, 0.50), at(v, 0.95), at(v, 0.99), at(v, 1.0));
            text += piece;
            v.clear();
        }
        text += "\n";
        m_writer->write(text);
        m_start = now;
    }

private:
    static double at(std::vector<float>& v, double fraction)
    {
        if (v.empty())
            return 0.0;
        size_t index = static_cast<size_t>(fraction * static_cast<double>(v.size()));
        if (index >= v.size())
            index = v.size() - 1;
        std::nth_element(v.begin(), v.begin() + index, v.end());
        return v[index];
    }

    Writer*            m_writer;
    bool               m_started;
    std::chrono::steady_clock::time_point m_start;
    std::vector<float> m_ms[PartCount];
};

inline ServerMinute& serverMinute()
{
    static ServerMinute value;
    return value;
}

// Adds the time from its creation to its end to one part.
class ServerScope
{
public:
    explicit ServerScope(ServerMinute::Part part) : m_part(part), m_start(std::chrono::steady_clock::now()) {}
    ~ServerScope()
    {
        serverMinute().add(m_part,
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count());
    }

private:
    ServerScope(const ServerScope&);
    ServerScope& operator=(const ServerScope&);

    const ServerMinute::Part m_part;
    const std::chrono::steady_clock::time_point m_start;
};

} } }

#endif
