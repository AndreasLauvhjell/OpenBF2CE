// [CHOSEN, not recovered] What a thread of the renderer is busy with while it makes something for a draw: a linked shader or a pipeline. Only the first draw
// with a new combination comes here, so the lock costs nothing. When another thread has waited long, its log line ([queue wait]) names these steps.
#pragma once
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);   // as in windows.h, which would bring its min and max macros

namespace bf2rhi {

class SlowStep {
public:
    explicit SlowStep(std::string what)
    {
        Table& t = table();
        std::lock_guard<std::mutex> lock(t.mutex);
        t.steps.push_back({ this, std::move(what), GetCurrentThreadId(), std::chrono::steady_clock::now() });
    }
    ~SlowStep()
    {
        Table& t = table();
        std::lock_guard<std::mutex> lock(t.mutex);
        for (size_t i = t.steps.size(); i-- > 0;)
            if (t.steps[i].owner == this) { t.steps.erase(t.steps.begin() + static_cast<std::ptrdiff_t>(i)); break; }
    }
    SlowStep(const SlowStep&) = delete;
    SlowStep& operator=(const SlowStep&) = delete;

    /// The steps that run now, with their thread and age: "linking LeafPS (thread 12, 2140 ms)". "nothing slow is being made" when there are none.
    static std::string running()
    {
        Table& t = table();
        std::lock_guard<std::mutex> lock(t.mutex);
        std::string out;
        for (const Step& s : t.steps) {
            char tail[64];
            std::snprintf(tail, sizeof tail, " (thread %lu, %lld ms)", s.thread, static_cast<long long>(
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - s.start).count()));
            if (!out.empty()) out += ", ";
            out += s.what + tail;
        }
        return out.empty() ? std::string("nothing slow is being made") : out;
    }

private:
    struct Step { const void* owner; std::string what; unsigned long thread; std::chrono::steady_clock::time_point start; };
    struct Table { std::mutex mutex; std::vector<Step> steps; };
    static Table& table() { static Table* const t = new Table; return *t; }   // never freed: threads may still end after the statics
};

} // namespace bf2rhi
