// [TEMP] [CHOSEN, not recovered] Voice / radio shout log for the case where one voice line repeats
// without a pause. Read-only: it changes no game or sound state.
//
// Off unless BF2_LOG_VOICE names a file ("0" is off too). The executable writes to that file.
// BF2Audio writes to a second file with "-engine" before the ".log" extension.
// openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence the executable side when Core/TempLog.h is
// present; BF2Audio is a separate module that the switch does not reach.
//
// Every line is flushed and starts with the wall clock in microseconds, so the files of one run can
// be merged. A file stops growing at kMaxBytes. Lines tagged [LOOP-SUSPECT], [REPEAT-...] and
// [SOURCE-SHARED] are the automatic detectors.
//
// [RETIRE-WHEN: voice-loop-diagnosed] test tree only.

#ifndef CORE_TEMPVOICELOG_H
#define CORE_TEMPVOICELOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPVOICE_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace tempvoice {

const unsigned long kMaxBytes = 50ul * 1024ul * 1024ul;

// One output file per module: the game executable, and the sound engine.
enum Channel { Game = 0, Engine = 1 };

inline long long micros()
{
    return static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

inline std::string path(Channel channel)
{
    const char* const named = std::getenv("BF2_LOG_VOICE");
    if (!named || !*named || std::string(named) == "0")
        return std::string();
    std::string result(named);
    if (channel == Engine)
    {
        const std::string::size_type n = result.size();
        if (n > 4 && result.compare(n - 4, 4, ".log") == 0)
            result.insert(n - 4, "-engine");
        else
            result += "-engine";
    }
    return result;
}

inline std::FILE* openFile(Channel channel)
{
    const std::string name = path(channel);
    if (name.empty())
        return 0;
    std::FILE* const file = std::fopen(name.c_str(), "a");
    if (!file)
    {
        std::fprintf(stderr, "[TEMP voice] cannot open %s\n", name.c_str());
        return 0;
    }
    std::fprintf(file, "# [TEMP voice] %s log. us = wall clock in microseconds\n",
                 channel == Engine ? "sound engine" : "game");
    std::fflush(file);
    std::fprintf(stderr, "[TEMP voice] logging to %s\n", name.c_str());
    return file;
}

// Opens a channel's file on its first line, so that a module creates only the file it writes.
inline std::FILE* file(Channel channel)
{
    if (channel == Engine)
    {
        static std::FILE* const engine = openFile(Engine);
        return engine;
    }
    static std::FILE* const game = openFile(Game);
    return game;
}

inline bool requested()
{
    static const bool set = !path(Game).empty();
    return set;
}

inline bool on()
{
    if (!requested())
        return false;
#if defined(BF2_TEMPVOICE_HAS_TEMPLOG)
    if (!templog::enabled())
        return false;
#endif
    return true;
}

inline std::string text(const char* format, ...)
{
    char buffer[1024];
    va_list arguments;
    va_start(arguments, format);
    // Unqualified: some translation units of this tree define vsnprintf as _vsnprintf.
    vsnprintf(buffer, sizeof(buffer), format, arguments);
    va_end(arguments);
    buffer[sizeof(buffer) - 1] = '\0';
    return std::string(buffer);
}

// Call only after on() answered true.
inline void write(Channel channel, const std::string& body)
{
    std::FILE* const out = file(channel);
    if (!out)
        return;
    static unsigned long written[2] = { 0, 0 };
    if (written[channel] >= kMaxBytes)
        return;
    const int count = std::fprintf(out, "us=%lld %s\n", micros(), body.c_str());
    if (count > 0)
        written[channel] += static_cast<unsigned long>(count);
    if (written[channel] >= kMaxBytes)
        std::fprintf(out, "# size cap reached, logging stopped\n");
    std::fflush(out);
}

// Records one occurrence of `key` and answers how many there were within the last `seconds`,
// this one included. Main thread only.
inline int occurrences(const std::string& key, int seconds)
{
    static std::map<std::string, std::deque<long long> > history;
    std::deque<long long>& times = history[key];
    const long long now = micros();
    times.push_back(now);
    while (!times.empty() && now - times.front() > static_cast<long long>(seconds) * 1000000ll)
        times.pop_front();
    return static_cast<int>(times.size());
}

} // namespace tempvoice
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPVOICELOG_H
