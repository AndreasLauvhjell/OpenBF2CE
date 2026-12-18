// Frame telemetry written to the health log. Header placement [INFERRED].
#ifndef GAME_MAIN_HEALTHMONITOR_H
#define GAME_MAIN_HEALTHMONITOR_H

#include <iosfwd>
#include <string>
#include <vector>
#include "../../IO/File/File.h"

namespace dice { namespace hfe {

// Fixed-capacity sample ring; formatting considers the populated prefix.
// Type spelling is attested by ELF operator<< instantiations. Member and inline
// method names are [INFERRED] from HealthMonitor construction, sampling and clearing.
template<class T> struct running_average
{
    running_average(const std::string& name, unsigned int capacity)
        : name(name), capacity(capacity), next(0), count(0), samples(capacity, T()) {}

    void sample(T value)
    {
        samples[next] = value;
        if (++next >= capacity)
            next = 0;
        if (count < capacity)
            ++count;
    }

    void clear()
    {
        samples.resize(0);
        samples.resize(capacity, T());
        next = 0;
        count = 0;
    }

    std::string name;                // ELF +00
    unsigned int capacity;           // ELF +04
    unsigned int next;               // ELF +08
    unsigned int count;              // ELF +0C
    std::vector<T> samples;          // ELF +10
};

// Requires the original nonzero capacity. An empty ring retains the shipped
// zero-count division and extrema reads from its zero-filled backing storage.
template<class T> std::ostream& operator<<(std::ostream&, const running_average<T>&);
template<> std::ostream& operator<<(std::ostream&, const running_average<float>&);
template<> std::ostream& operator<<(std::ostream&, const running_average<int>&);

class HealthMonitor
{
public:
    HealthMonitor();
    ~HealthMonitor();

    // Samples only an open log and a game exposing IGameServer. Every 128 frames
    // writes and flushes the first five rings before sampling the last four.
    void sampleFrame();
    // Writes all nine summaries and resets their rings, preserving the frame counter.
    void flushAndClear();

private:
    friend struct HealthMonitorTestAccess;
    // [INFERRED] member names. Declaration order follows ELF construction/destruction.
    io::File m_log;                  // ELF +00; destroyed after the nine sample rings
    int m_frames;                    // ELF +04
    int m_droppedFrames;             // ELF +08
    int m_overshotFrames;            // ELF +0C
    running_average<float> m_fps;    // ELF +10
    running_average<int> m_players;  // ELF +2C
    running_average<int> m_ghosts;   // ELF +48
    running_average<int> m_soldiers; // ELF +64
    running_average<int> m_alive;    // ELF +80
    running_average<int> m_objects;  // ELF +9C
    running_average<int> m_netwobj;  // ELF +B8
    running_average<int> m_dframe;   // ELF +D4
    running_average<int> m_oframe;   // ELF +F0
};
} }
#endif
