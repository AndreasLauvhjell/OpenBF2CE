// [TEMP] [CHOSEN, not recovered] Performance test counters of the server (004 builds).
//
// What the bots and the server do, counted per report window and written by the [TEMP tick] report as
// "[TEMP botstats]" (counts) and "[TEMP srvtime]" (milliseconds). openbf2.sv.botlog 1 also writes one
// line per counted bot event; it is off by default because the writing itself costs time.
//
// The server executable and the AI library are separate images. The first one that asks allocates the
// table and publishes its address in the process environment, as Core/FrameTiming.h does. The server
// simulation is one thread, so plain counters are enough. Not Windows: every call does nothing.
// [RETIRE-WHEN: server-tick-health-measured]

#ifndef CORE_SERVERSTATS_H
#define CORE_SERVERSTATS_H

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <string>
#include "Mt/MtSwitches.h"     // [TEMP] the job trace

// No <windows.h> on purpose: its macros would change names in the engine files that include this.
#if defined(_WIN32)
#  include <chrono>
#  include <cstdio>
#  include <cstdlib>
#  include <cstring>
// The two environment calls, declared as <windows.h> declares them. The CRT's own environment copy is not
// enough: the AI library has its own static CRT and would not see a variable set after it was loaded.
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
#endif

namespace dice {
namespace hfe {
namespace serverstats {

enum Count
{
    FireModeSwitch = 0,     // GenericFireArm "switch fire mode" message, every player
    WeaponSwitch,           // a soldier takes another item in his hand
    SeatChange,             // a bot enters, changes or leaves a seat
    PlanChange,             // a bot gets another plan script
    PathSearchNew,          // a new local (nav mesh) path search starts
    ClusterSearchNew,       // a new long distance (cluster graph) path search starts
    PathSearchFailed,       // a poll of a search that failed or was invalid
    RadioMessage,           // a bot radio message
    LineTest,               // a line-of-sight / line test of the AI against the world or objects
    AiGuardHit,             // an AI crash guard fired (see plsfix.log)
    CountCount
};

enum Time
{
    TimeNetReceive = 0,     // received packets
    TimeNetSend,            // connections, game state packets (on bf2-send with openbf2.mt.aiThread)
    TimePython,             // the Python host update
    TimeStateMasks,         // before the send stage
    TimeAiAhead,            // openbf2.mt.aiThread: the AI pass that ran beside the send stage
    TimeSendWait,           // openbf2.mt.aiThread: the game thread waited for the send stage after it
    TimeGameManagers,       // parts of ServerGameLogic::update: artillery, commander tools, UAV, supply drops
    TimeGamePlayers,        // PlayerManager::updatePlayers
    TimeGameSpawning,
    TimeGameExplosions,
    TimeGameArea,
    TimeGameTickets,
    TimeAbility,            // inside TimeGamePlayers: Player::updateAbility
    TimeMines,              // inside TimeGamePlayers: Player::updateIsCloseToMine
    TimeCount
};

inline const char* countName(int i)
{
    static const char* const names[CountCount] = {
        "fireModeSwitch", "weaponSwitch", "seatChange", "planChange", "pathSearchNew",
        "clusterSearchNew", "pathSearchFailed", "radio", "lineTest", "aiGuardHit" };
    return names[i];
}

#if defined(_WIN32)

const int kBots = 256;

struct Table
{
    unsigned           botCount[kBots][CountCount];   // events that name their bot
    double             botMs[kBots];                  // sensing, decisions and plan execution
    unsigned long long count[CountCount];
    double             ms[TimeCount];
    double             maxMs[TimeCount];
    bool               detail;              // openbf2.sv.botlog
};

inline Table* table()
{
    static Table* cached = 0;
    if (cached)
        return cached;
    char published[32] = "";
    const unsigned long n = GetEnvironmentVariableA("BF2_SERVERSTATS_TABLE", published, sizeof(published));
    if (n > 0 && n < sizeof(published))
    {
        void* address = 0;
        if (std::sscanf(published, "%p", &address) == 1 && address)
            return cached = static_cast<Table*>(address);
    }
    Table* const created = static_cast<Table*>(std::calloc(1, sizeof(Table)));
    if (!created)
        return 0;
    std::sprintf(published, "%p", static_cast<void*>(created));
    SetEnvironmentVariableA("BF2_SERVERSTATS_TABLE", published);
    return cached = created;
}

inline long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// Makes the table before the AI library is loaded.
inline void publish() { table(); }

/// Counts one event. `who` is a bot or player id, or -1; only the detail log uses it.
inline void note(Count what, int who = -1)
{
    Table* const t = table();
    if (!t)
        return;
    ++t->count[what];
    if (who >= 0 && who < kBots)
        ++t->botCount[who][what];
    if (t->detail && what != LineTest)
        std::fprintf(stderr, "[TEMP botlog] %lld ms %s id %d\n", nowMs(), countName(what), who);
}

inline void setDetail(bool on)
{
    if (Table* const t = table())
        t->detail = on;
}
inline bool detail()
{
    Table* const t = table();
    return t && t->detail;
}

/// Adds the time of its scope to one bucket.
class ScopedTime
{
public:
    explicit ScopedTime(Time what) : m_what(what), m_start(std::chrono::steady_clock::now()) {}
    ~ScopedTime()
    {
        Table* const t = table();
        if (!t)
            return;
        const double ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - m_start).count();
        if (m_what <= TimeSendWait)         // [TEMP] Core/Mt/JobTrace.h
        {
            static const char* const names[] = { "net receive", "net send", "python", "state masks", "ai", "wait for send" };
            ::dice::hfe::mt::traceEnding(names[m_what], static_cast<long long>(ms * 1.0e6));
        }
        t->ms[m_what] += ms;
        if (ms > t->maxMs[m_what])
            t->maxMs[m_what] = ms;
    }

private:
    Time                                  m_what;
    std::chrono::steady_clock::time_point m_start;
};

/// Adds the time of its scope to one bot (AI thinking).
class ScopedBot
{
public:
    explicit ScopedBot(int bot) : m_bot(bot), m_start(std::chrono::steady_clock::now()) {}
    ~ScopedBot()
    {
        Table* const t = table();
        if (t && m_bot >= 0 && m_bot < kBots)
            t->botMs[m_bot] += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - m_start).count();
    }

private:
    int                                   m_bot;
    std::chrono::steady_clock::time_point m_start;
};

/// printf to the end of a string. Every fprintf to stderr is a write of its own (stderr has no buffer): the 80 of one report held the
/// server for 70 ms once a minute.
inline void append(std::string& out, const char* format, ...)
{
    char text[2048];
    va_list arguments;
    va_start(arguments, format);
    const int length = std::vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    if (length > 0)
        out.append(text, (std::min)(static_cast<std::size_t>(length), sizeof(text) - 1));
}

/// "[TEMP botper]": AI time of all bots and one line for each of the eight most expensive ones.
inline void reportBots(std::string& out, const char* at, Table* t)
{
    int    bots = 0;
    double total = 0.0;
    for (int i = 0; i < kBots; ++i)
        if (t->botMs[i] > 0.0)
        {
            ++bots;
            total += t->botMs[i];
        }
    append(out, "[TEMP botper] at %s | bots %d aiMs %.0f\n", at, bots, total);
    bool shown[kBots] = {};
    for (int n = 0; n < 8; ++n)
    {
        int best = -1;
        for (int i = 0; i < kBots; ++i)
            if (!shown[i] && t->botMs[i] > 0.0 && (best < 0 || t->botMs[i] > t->botMs[best]))
                best = i;
        if (best < 0)
            break;
        shown[best] = true;
        append(out, "[TEMP botper] at %s | id %d aiMs %.0f planChange %u seatChange %u radio %u\n", at,
                     best, t->botMs[best], t->botCount[best][PlanChange], t->botCount[best][SeatChange],
                     t->botCount[best][RadioMessage]);
    }
}

/// Adds the summary lines of the window to `out` (null: no text) and starts a new window.
inline void report(const char* at, double windowSeconds, std::string* out)
{
    Table* const t = table();
    if (!t)
        return;
    if (out)
    {
        append(*out, "[TEMP botstats] at %s window %.1f s |", at, windowSeconds);
        for (int i = 0; i < CountCount; ++i)
            append(*out, " %s %llu", countName(i), t->count[i]);
        append(*out, "\n[TEMP srvtime] at %s window %.1f s | total ms (worst single) | net receive %.0f (%.1f), "
                             "net send %.0f (%.1f), python %.0f (%.1f), ai beside send %.0f (%.1f), wait for send %.0f (%.1f), state masks %.0f (%.1f)\n",
                     at, windowSeconds, t->ms[TimeNetReceive], t->maxMs[TimeNetReceive], t->ms[TimeNetSend],
                     t->maxMs[TimeNetSend], t->ms[TimePython], t->maxMs[TimePython],
                     t->ms[TimeAiAhead], t->maxMs[TimeAiAhead], t->ms[TimeSendWait], t->maxMs[TimeSendWait],
                     t->ms[TimeStateMasks], t->maxMs[TimeStateMasks]);
        append(*out, "[TEMP gametime] at %s window %.1f s | total ms (worst single) | managers %.0f (%.2f), players %.0f (%.2f), "
                             "spawning %.0f (%.2f), explosions %.0f (%.2f), combat area %.0f (%.2f), tickets %.0f (%.2f), ability %.0f (%.2f), mines %.0f (%.2f)\n",
                     at, windowSeconds, t->ms[TimeGameManagers], t->maxMs[TimeGameManagers], t->ms[TimeGamePlayers],
                     t->maxMs[TimeGamePlayers], t->ms[TimeGameSpawning], t->maxMs[TimeGameSpawning],
                     t->ms[TimeGameExplosions], t->maxMs[TimeGameExplosions], t->ms[TimeGameArea], t->maxMs[TimeGameArea],
                     t->ms[TimeGameTickets], t->maxMs[TimeGameTickets], t->ms[TimeAbility], t->maxMs[TimeAbility],
                     t->ms[TimeMines], t->maxMs[TimeMines]);
        reportBots(*out, at, t);
    }
    std::memset(t->botCount, 0, sizeof(t->botCount));
    std::memset(t->botMs, 0, sizeof(t->botMs));
    std::memset(t->count, 0, sizeof(t->count));
    std::memset(t->ms, 0, sizeof(t->ms));
    std::memset(t->maxMs, 0, sizeof(t->maxMs));
}

#else

inline void publish() {}
inline void note(Count, int = -1) {}
inline void setDetail(bool) {}
inline bool detail() { return false; }
class ScopedBot
{
public:
    explicit ScopedBot(int) {}
};
class ScopedTime
{
public:
    explicit ScopedTime(Time) {}
};
inline void report(const char*, double, std::string*) {}

#endif

} // namespace serverstats
} // namespace hfe
} // namespace dice

#endif // CORE_SERVERSTATS_H
