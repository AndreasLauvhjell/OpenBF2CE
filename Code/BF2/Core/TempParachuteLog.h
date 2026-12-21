// [TEMP] [CHOSEN, not recovered] Log for a dead soldier hanging in a parachute, and for the chutes of
// the commander supply drop (supply-*) and vehicle drop (vdrop-*). Read-only: it changes no game state.
//
// Off unless BF2_LOG_PARACHUTE names a file ("0" is off too). Server and client need different files.
// openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence it when Core/TempLog.h is present. Every line
// is flushed and starts with the wall clock in microseconds. The file stops growing at kMaxBytes.
//
// [RETIRE-WHEN: parachute-dead-body-verified] test tree only.

#ifndef CORE_TEMPPARACHUTELOG_H
#define CORE_TEMPPARACHUTELOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPPARACHUTE_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace tempparachute {

const unsigned long kMaxBytes = 20ul * 1024ul * 1024ul;

inline long long micros()
{
    return static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}

inline std::FILE* openFile()
{
    const char* const named = std::getenv("BF2_LOG_PARACHUTE");
    if (!named || !*named || (named[0] == '0' && !named[1]))
        return 0;
    std::FILE* const file = std::fopen(named, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP parachute] cannot open %s\n", named);
    return file;
}

inline std::FILE* file()
{
    static std::FILE* const opened = openFile();
    return opened;
}

inline bool enabled()
{
#if defined(BF2_TEMPPARACHUTE_HAS_TEMPLOG)
    if (!::dice::hfe::templog::enabled())
        return false;
#endif
    return file() != 0;
}

inline void line(const char* format, ...)
{
    static unsigned long written = 0;
    if (!enabled() || written >= kMaxBytes)
        return;
    std::FILE* const out = file();
    int count = std::fprintf(out, "us=%lld ", micros());
    va_list args;
    va_start(args, format);
    count += std::vfprintf(out, format, args);
    va_end(args);
    count += std::fprintf(out, "\n");
    std::fflush(out);
    if (count > 0)
        written += static_cast<unsigned long>(count);
}

// True at most once per `every` microseconds (default one second) for each key.
inline bool due(const void* key, long long every = 1000000)
{
    static std::map<const void*, long long> next;
    if (!enabled())
        return false;
    const long long now = micros();
    long long& at = next[key];
    if (now < at)
        return false;
    at = now + every;
    return true;
}

} // namespace tempparachute
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPPARACHUTELOG_H
