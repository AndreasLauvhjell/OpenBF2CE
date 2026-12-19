// [TEMP] [CHOSEN, not recovered] Time log of the program start and of the level load. BF2_LOAD_LOG names the file;
// without it nothing is written and each zone costs one test. One row when a zone ends:
//   [load] <start ms> <end ms> <duration ms> cpu <ms on this thread> <name>
// Times count from the start of the process. Zones can lie inside each other: sort by start to read them.
// BF2.exe and RendDX9.dll each open the file in append mode and flush every row.
// [RETIRE-WHEN: mapload-measured]
#ifndef CORE_LOADLOG_H
#define CORE_LOADLOG_H

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#if defined(_WIN32)
// Declared as <windows.h> declares them (no <windows.h> here: its macros).
struct _FILETIME;
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread(void);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentProcess(void);
extern "C" __declspec(dllimport) int __stdcall GetThreadTimes(void*, _FILETIME*, _FILETIME*, _FILETIME*, _FILETIME*);
extern "C" __declspec(dllimport) int __stdcall GetProcessTimes(void*, _FILETIME*, _FILETIME*, _FILETIME*, _FILETIME*);
extern "C" __declspec(dllimport) void __stdcall GetSystemTimeAsFileTime(_FILETIME*);
#endif

namespace dice {
namespace hfe {
namespace loadlog {

inline std::FILE* file()
{
    static std::FILE* const f = std::getenv("BF2_LOAD_LOG") ? std::fopen(std::getenv("BF2_LOAD_LOG"), "a") : 0;
    return f;
}

// CPU time of the calling thread in ms, in steps of about 16 ms. 0 outside Windows.
inline double threadCpu()
{
#if defined(_WIN32)
    unsigned long long created = 0, ended = 0, kernel = 0, user = 0;
    if (GetThreadTimes(GetCurrentThread(), reinterpret_cast<_FILETIME*>(&created), reinterpret_cast<_FILETIME*>(&ended),
                       reinterpret_cast<_FILETIME*>(&kernel), reinterpret_cast<_FILETIME*>(&user)))
        return static_cast<double>(kernel + user) / 10000.0;
#endif
    return 0.0;
}

// Age of the process when this image asked for the first time.
inline double firstAge()
{
#if defined(_WIN32)
    unsigned long long created = 0, ended = 0, kernel = 0, user = 0, now = 0;
    GetSystemTimeAsFileTime(reinterpret_cast<_FILETIME*>(&now));
    if (GetProcessTimes(GetCurrentProcess(), reinterpret_cast<_FILETIME*>(&created), reinterpret_cast<_FILETIME*>(&ended),
                        reinterpret_cast<_FILETIME*>(&kernel), reinterpret_cast<_FILETIME*>(&user)))
        return static_cast<double>(now - created) / 10000.0;
#endif
    return 0.0;
}

inline double nowMs()
{
    typedef std::chrono::steady_clock Clock;
    static const Clock::time_point first = Clock::now();
    static const double age = firstAge();
    return age + std::chrono::duration<double, std::milli>(Clock::now() - first).count();
}

inline void row(double start, double cpuStart, const char* name)
{
    const double end = nowMs();
    std::fprintf(file(), "[load] %10.1f %10.1f %9.1f cpu %9.1f  %s\n", start, end, end - start, threadCpu() - cpuStart, name);
    std::fflush(file());
}

inline void mark(const char* name)
{
    if (file())
        row(nowMs(), threadCpu(), name);
}

// A part that ends with the scope. next() ends the part and starts the following one in the same scope.
class Zone
{
public:
    explicit Zone(const char* name) : m_on(file() != 0), m_start(0.0), m_cpu(0.0)
    {
        if (m_on)
            begin(name);
    }
    ~Zone()
    {
        if (m_on)
            row(m_start, m_cpu, m_name.c_str());
    }
    void next(const char* name)
    {
        if (!m_on)
            return;
        row(m_start, m_cpu, m_name.c_str());
        begin(name);
    }

private:
    Zone(const Zone&);
    Zone& operator=(const Zone&);
    void begin(const char* name)
    {
        m_name  = name;
        m_start = nowMs();
        m_cpu   = threadCpu();
    }

    bool        m_on;
    double      m_start;
    double      m_cpu;
    std::string m_name;
};

} // namespace loadlog
} // namespace hfe
} // namespace dice

#endif
