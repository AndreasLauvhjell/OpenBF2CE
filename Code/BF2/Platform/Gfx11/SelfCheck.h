#pragma once
// [TEMP] Self checks (the "=2" modes of BF2_DX_CAPFAST, BF2_DX_CHANGELOG, BF2_DX_RADIRECT, BF2_DX_PIPELAST, BF2_DX_CONSTREF): a check that never speaks proves nothing, so each one
// registers here when its mode is read. get() prints "[<name> check] on" at once; a side thread prints "[<name> check] <n> comparisons, <m> differences" about every 10 seconds
// (total since start, and the count in this period), also when n is 0. note() is called for each comparison. Differences keep their own detail lines at the check site.
// RETIRE-WHEN the fast paths are default or removed.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

namespace bf2selfcheck {

struct Counter {
    const char* name;
    std::atomic<std::uint64_t> compared{ 0 }, differed{ 0 };
    std::uint64_t reportedCompared = 0, reportedDiffered = 0;   // the side thread only
    explicit Counter(const char* n) : name(n) {}
    void note(bool different)
    {
        compared.fetch_add(1, std::memory_order_relaxed);
        if (different) differed.fetch_add(1, std::memory_order_relaxed);
    }
};

inline std::mutex& registryLock() { static std::mutex m; return m; }
inline std::vector<Counter*>& registry() { static std::vector<Counter*> r; return r; }

inline void reportLoop()
{
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        std::lock_guard<std::mutex> lock(registryLock());
        for (Counter* c : registry()) {
            const std::uint64_t n = c->compared.load(), d = c->differed.load();
            std::fprintf(stderr, "[%s check] %llu comparisons, %llu differences (last 10 s: %llu, %llu)\n", c->name, static_cast<unsigned long long>(n), static_cast<unsigned long long>(d),
                         static_cast<unsigned long long>(n - c->reportedCompared), static_cast<unsigned long long>(d - c->reportedDiffered));
            c->reportedCompared = n;
            c->reportedDiffered = d;
        }
    }
}

// The counter of a check (created and announced on the first call, the same one afterwards). Keep the result in a function-local static at the check site.
inline Counter& get(const char* name)
{
    std::lock_guard<std::mutex> lock(registryLock());
    for (Counter* c : registry())
        if (std::string(c->name) == name) return *c;
    Counter* c = new Counter(name);   // lives to the end of the process
    registry().push_back(c);
    std::fprintf(stderr, "[%s check] on\n", name);
    static const bool started = [] { std::thread(reportLoop).detach(); return true; }();
    (void)started;
    return *c;
}

}   // namespace bf2selfcheck
