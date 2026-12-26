#pragma once
// [CHOSEN, not recovered] openbf2.gfx.lowLatency: reports when the graphics card has finished a frame (Core/Mt/LateStart.h decides from it when
// the next frame starts). One small thread waits for the ticket of each presented frame. DX12 only: the other backends have no tickets.
// Started with the first frame while the switch is on. While the frames are short (light shaders) the thread sleeps and costs nothing.
#include "../../../Core/Mt/LateStart.h"
#include "../../../Core/Mt/MtThread.h"
#include "../rhi/Rhi.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace bf2d9 {

class FrameFinishWatch
{
public:
    explicit FrameFinishWatch(bf2rhi::Device& gpu) : gpu_(gpu) {}
    ~FrameFinishWatch() { stop(); }

    /// Submit thread, after the present of frame `number` went out. `ticket`: done when the card has finished all of it.
    void sent(unsigned number, uint64_t ticket)
    {
        namespace late = ::dice::hfe::latestart;
        const late::Time now = late::now();
        const late::Time span = now - lastSent_;
        lastSent_ = now;
        if (!late::enabled() || !number || number == lastNumber_) return;
        lastNumber_ = number;
        // Mean of about 16 frames; between the two limits the answer stays as it is.
        span_ += ((span < 100 * late::Millisecond ? span : 100 * late::Millisecond) - span_) / 16;
        if (span_ < late::Shortest) busy_ = false;
        else if (span_ > late::Shortest + late::Shortest / 4) busy_ = true;
        if (!busy_ && !asked_) return;
        asked_ = busy_;                       // the last frame before a rest tells the thread that nothing waits any more
        const late::Shared& shared = late::shared();
        const Frame frame = { number, shared.startedAt[number % late::Starts].load(std::memory_order_relaxed), now, ticket, busy_ };
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stop_) return;
            if (frames_.size() >= 8) frames_.clear();       // the thread did not run for a long time: the frames do not follow each other then, and it starts again
            frames_.push_back(frame);
            if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        }
        signal_.notify_one();
    }

    void stop()
    {
        { std::lock_guard<std::mutex> lock(mutex_); stop_ = true; }
        signal_.notify_one();
        if (thread_.joinable()) thread_.join();
    }

private:
    struct Frame { unsigned number; ::dice::hfe::latestart::Time startedAt, sentAt; uint64_t ticket; bool busy; };

    void run()
    {
        ::dice::hfe::mt::setThreadName("bf2-dx-finish");
        ::dice::hfe::latestart::Pilot pilot;
        for (;;) {
            Frame frame;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                signal_.wait(lock, [this] { return stop_ || !frames_.empty(); });
                if (stop_) { pilot.silent(); return; }
                frame = frames_.front();
                frames_.pop_front();
            }
            if (!frame.busy) { pilot.silent(); continue; }
            bool real = true;
            for (int i = 0; i < 20 && real && !gpu_.ticketDone(frame.ticket); ++i) real = gpu_.ticketWait(frame.ticket, 50);
            if (!real || !gpu_.ticketDone(frame.ticket)) { pilot.silent(); continue; }   // no real tickets, or no answer for a second
            pilot.finished(frame.number, frame.startedAt, frame.sentAt, ::dice::hfe::latestart::now());
        }
    }

    bf2rhi::Device& gpu_;
    std::mutex mutex_;
    std::condition_variable signal_;
    std::deque<Frame> frames_;
    std::thread thread_;
    bool stop_ = false;
    // submit thread only
    ::dice::hfe::latestart::Time lastSent_ = 0, span_ = 0;
    unsigned lastNumber_ = 0;
    bool busy_ = false, asked_ = false;
};

} // namespace bf2d9
