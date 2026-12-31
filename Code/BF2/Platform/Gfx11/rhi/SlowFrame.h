// [CHOSEN, not recovered] BF2_DX_SLOWFRAME=1 (off by default): says what the renderer did in the single frames that took far longer than their neighbours. A mean per second hides them.
//
// Every place that can hold a frame back is a zone with a name, a start and an end. A zone shorter than a limit (0.25 ms, or BF2_DX_SLOWFRAME_US=<microseconds>) is thrown away at once, so a
// normal frame writes almost nothing. The times of the graphics card come from its own time stamps, moved to the clock of the processor. They arrive some frames late, and for that reason a
// frame is judged eight presents after its own. A frame is slow when it took 1.8 times the median of the last frames and at least 1.5 ms more than it.
//
// One line per slow frame: how long it took, how many frames since the last slow one (an even distance means work that is done every so many frames), and the zones that lie in it, longest
// first. Every 1200 frames comes the sum, and the same line for one normal frame to compare with. Many threads wait in a slow frame because ONE of them works: that one has no waiting zone.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace bf2rhi {
namespace slowframe {

/// True when the log is asked for.
inline bool on() { static const bool value = [] { const char* v = std::getenv("BF2_DX_SLOWFRAME"); return v && std::atoi(v) > 0; }(); return value; }

/// Nanoseconds of the steady clock. On Windows this is QueryPerformanceCounter, the clock that the graphics card is compared with.
inline int64_t now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

class Log {
public:
    static Log& get() { static Log log; return log; }

    /// A zone that has ended. The name must stay valid (a literal). Any thread.
    void zone(const char* name, int64_t start, int64_t end)
    {
        if (end - start < limit_) return;
        std::lock_guard<std::mutex> lock(mutex_);
        zones_[next_++ % Zones] = { name, start, end };
    }

    /// The end of a frame: call it when the present has returned. One thread at a time.
    void presented()
    {
        const int64_t at = now();
        std::string line, sum;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            presents_[count_ % Frames] = at;
            ++count_;
            if (count_ < Median + Late + 2) return;
            line = judge(count_ - 1 - Late);
            if (++sinceSum_ >= 1200) sum = summary();
        }
        // printed outside the lock, and its own time is a zone, so that the log never blames another part for itself
        if (line.empty() && sum.empty()) return;
        std::fputs((line + sum).c_str(), stderr);
        std::fflush(stderr);
        zone("log: writing these lines", at, now());
    }

private:
    enum : size_t { Zones = 4096, Frames = 256, Median = 120, Late = 8, Lines = 200 };
    struct Zone { const char* name; int64_t start, end; };

    Log()
    {
        const char* us = std::getenv("BF2_DX_SLOWFRAME_US");
        const int value = us ? std::atoi(us) : 0;
        limit_ = (value > 0 ? value : 250) * 1000ll;
        zones_.resize(Zones);
    }
    static double ms(int64_t ns) { return double(ns) / 1e6; }
    int64_t length(size_t frame) const { return presents_[frame % Frames] - presents_[(frame - 1) % Frames]; }

    std::string judge(size_t frame)
    {
        int64_t around[Median];
        for (size_t i = 0; i < Median; ++i) around[i] = length(frame - i);
        std::nth_element(around, around + Median / 2, around + Median);
        const int64_t median = around[Median / 2], took = length(frame);
        median_ = median;
        const bool slow = took * 10 >= median * 18 && took - median >= 1500000;
        if (!slow && (!wantNormal_ || took > median)) return {};
        const size_t distance = last_ ? frame - last_ : 0;
        if (slow) { last_ = frame; ++slow_; }
        else wantNormal_ = false;
        const int64_t to = presents_[frame % Frames], from = to - took;
        std::vector<Zone> in;   // same name: one entry with the sum
        std::vector<unsigned> times;
        for (const Zone& z : zones_) {
            if (!z.name || z.end <= from || z.start >= to) continue;
            size_t k = 0;
            while (k < in.size() && in[k].name != z.name) ++k;
            const int64_t part = (std::min)(z.end, to) - (std::max)(z.start, from);
            if (k == in.size()) { in.push_back({ z.name, 0, 0 }); times.push_back(0); }
            in[k].end += part;
            ++times[k];
        }
        std::vector<size_t> order(in.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort(order.begin(), order.end(), [&in](size_t a, size_t b) { return in[a].end > in[b].end; });
        if (slow) {
            for (size_t i : order) blame(in[i].name, in[i].end);
            if (++lines_ > Lines) return {};
        }
        char text[256];
        if (slow) std::snprintf(text, sizeof text, "[slow frame] frame %llu took %.2f ms (median %.2f), %llu frames after the last slow one:", static_cast<unsigned long long>(frame), ms(took), ms(median),
                                static_cast<unsigned long long>(distance));
        else std::snprintf(text, sizeof text, "[slow frame] to compare, a normal frame, %.2f ms:", ms(took));
        std::string out = text;
        for (size_t i = 0; i < order.size() && i < 14; ++i) {
            const size_t k = order[i];
            std::snprintf(text, sizeof text, "%s %s %.2f", i ? ";" : "", in[k].name, ms(in[k].end));
            out += text;
            if (times[k] > 1) { std::snprintf(text, sizeof text, " (%u times)", times[k]); out += text; }
        }
        if (in.empty()) out += " no zone of the renderer: the time went in the game or in a program outside";
        out += "\n";
        if (slow && lines_ == Lines) out += "[slow frame] no more single lines, only the sums\n";
        return out;
    }

    void blame(const char* name, int64_t time)
    {
        for (Zone& z : blamed_) if (z.name == name) { z.end += time; ++z.start; return; }
        blamed_.push_back({ name, 1, time });
    }

    std::string summary()
    {
        char text[256];
        std::snprintf(text, sizeof text, "[slow frame] sum of the last %u frames: %u slow, median %.2f ms.", sinceSum_, slow_, ms(median_));
        std::string out = text;
        std::sort(blamed_.begin(), blamed_.end(), [](const Zone& a, const Zone& b) { return a.end > b.end; });
        for (size_t i = 0; i < blamed_.size() && i < 14; ++i) {
            std::snprintf(text, sizeof text, "%s %s %.2f ms in %lld", i ? ";" : " In them, mean:", blamed_[i].name, ms(blamed_[i].end / blamed_[i].start), static_cast<long long>(blamed_[i].start));
            out += text;
        }
        out += "\n";
        blamed_.clear();
        sinceSum_ = slow_ = 0;
        wantNormal_ = true;
        return out;
    }

    std::mutex mutex_;
    std::vector<Zone> zones_;
    size_t next_ = 0;
    int64_t presents_[Frames] = {};
    size_t count_ = 0, last_ = 0;
    int64_t limit_ = 0, median_ = 0;
    unsigned lines_ = 0, slow_ = 0, sinceSum_ = 0;
    bool wantNormal_ = true;
    std::vector<Zone> blamed_;   // start: in how many slow frames, end: the sum of the time
};

/// While one lives, the zones of this thread do not count: no frame waits for its work.
class Behind {
public:
    Behind() : before_(flag()) { flag() = true; }
    ~Behind() { flag() = before_; }
    Behind(const Behind&) = delete;
    Behind& operator=(const Behind&) = delete;
    static bool& flag() { static thread_local bool behind = false; return behind; }

private:
    const bool before_;
};

/// The time of a block. Nothing but one test when the log is off.
class Zone {
public:
    explicit Zone(const char* name) : name_(on() && !Behind::flag() ? name : nullptr), start_(name_ ? now() : 0) {}
    ~Zone() { if (name_) Log::get().zone(name_, start_, now()); }
    Zone(const Zone&) = delete;
    Zone& operator=(const Zone&) = delete;

private:
    const char* name_;
    int64_t start_;
};

/// The calling thread begins this section, and the one before it ends. The name must stay valid.
inline void section(const char* name)
{
    if (!on()) return;
    static thread_local const char* current = nullptr;
    static thread_local int64_t start = 0;
    const int64_t at = now();
    if (current) Log::get().zone(current, start, at);
    current = name;
    start = at;
}

inline void presented() { if (on()) Log::get().presented(); }

} // namespace slowframe
} // namespace bf2rhi
