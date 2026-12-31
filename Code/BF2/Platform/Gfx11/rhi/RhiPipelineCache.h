// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include "RhiDrawLater.h"
#include "RhiEarlyDepth.h"
#include "RhiInstanced.h"
#include "RhiSixTwin.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bf2rhi {

class PipelineAhead;

// Safe to call from several recording threads. A pipeline is made outside the lock (on D3D12 the driver compiles the shaders then, up to
// some hundred milliseconds): only a thread that needs the same one waits for it.
class PipelineCache {
public:
    ~PipelineCache() { stopLater(); }
    // Asked before a pipeline is made here (RhiPipelineAhead.h); must outlive the cache. Set before the first get().
    void setAhead(PipelineAhead* ahead) { ahead_ = ahead; }
    // Empty if the device refuses the description (Device::lastError says why); that is not cached.
    PipelineRef get(Device& device, const PipelineDesc& desc) { bool later = false; return get(device, desc, false, later); }
    // RhiDrawLater.h. mayLeaveOut: the caller can do without this draw for some frames. `later` is set when the pipeline is not ready and other threads make it: leave the draw out, it is no fault.
    PipelineRef get(Device& device, const PipelineDesc& desc, bool mayLeaveOut, bool& later);
    // May a draw into these targets be left out for some frames? Only one of the world picture of this frame: with colour, tested against its depth, no stencil, and in the shape of the screen.
    bool mayLeaveOut(const Device& device, const PipelineDesc& desc, const Texture* color, const Texture* depth) const
    {
        if (!drawLaterOn() || !device.compilesPipelines() || !color || !depth || !desc.pixel || !desc.depth.test || desc.depth.stencil || !desc.blend.writeMask[0]) return false;
        const uint64_t w = screenWidth_.load(std::memory_order_relaxed), h = screenHeight_.load(std::memory_order_relaxed);
        if (!w || !h || color->cube || color->width != depth->width || color->height != depth->height || color->width * 2ull < w) return false;    // a smaller world for an upscaler has the same shape
        const uint64_t a = color->width * h, b = color->height * w;
        return (a > b ? a - b : b - a) <= 2 * std::max(w, h);      // one pixel of rounding on each side
    }
    // Once a frame, the size of the back buffer: also gives the draws of the next frame new time to wait.
    void screen(uint32_t width, uint32_t height) { screenWidth_.store(width, std::memory_order_relaxed); screenHeight_.store(height, std::memory_order_relaxed); waitUs_.store(WaitUs, std::memory_order_relaxed); }
    // Ends the threads that make pipelines; the device must still be there. Later draws wait for their pipelines as before.
    void stopLater();
    size_t size() const;
    // Sweeps so far, the size before the last one and the entries dropped in total (the perf line shows them: a map change must make 'dropped' grow).
    void sweepStats(size_t& sweeps, size_t& lastBefore, size_t& dropped) const { std::lock_guard<std::mutex> l(lock_); sweeps = sweeps_; lastBefore = lastBefore_; dropped = dropped_; }
    void clear();
    // Pipelines that a draw had to wait for since the last call. Any thread.
    struct DrawCost { unsigned count, ms, longestMs; };
    // Draws that were left out, and pipelines that other threads made for them.
    struct LaterCost { unsigned draws, pipelines, ms, longestMs; };
    LaterCost takeLaterCost() { return { leftOut_.exchange(0), laterCount_.exchange(0), laterUs_.exchange(0) / 1000, laterLongestUs_.exchange(0) / 1000 }; }
    DrawCost takeDrawCost() { return { drawCount_.exchange(0), drawUs_.exchange(0) / 1000, drawLongestUs_.exchange(0) / 1000 }; }
    // Once a frame: starts or ends shader model 6 when the setting or the shader set changed.
    void step(Device& device) { six_.step(device); }
    // BF2_DX_INSTANCE: the pipeline for a group of draws whose vertex constants stand `rows` apart. Null until it is ready.
    const PipelineRef* instanced(Device& device, const PipelineRef& pipeline, uint32_t rows) { return sixWanted() ? nullptr : instances_.twin(device, pipeline, rows); }   // the change of the byte code does not work for shader model 6

    // The bytes that identify a description: every field, objects by id.
    static std::string key(const PipelineDesc& desc);

private:
    static uint64_t fresh() { static std::atomic<uint64_t> next{ 1ull << 20 }; return next.fetch_add(1ull << 20); } // distinct per cache object
    static void build(std::string& key, const PipelineDesc& desc);
    mutable std::mutex lock_;
    std::condition_variable made_;                // an entry is ready, or its maker gave up
    PipelineAhead* ahead_ = nullptr;
    std::atomic<uint64_t> generation_{ fresh() }; // bumped by clear(): a per-thread last-hit entry from before it is stale
    // [CHOSEN, not recovered] The key names the shaders by id, an id is never used again: when a shader is gone (an effect of the last map), its pipelines can never be asked for
    // again. Each entry therefore also watches its shaders; sweep() drops the dead ones whenever the cache has doubled since the last sweep (before: nothing was ever dropped, the
    // cache grew with every map change).
    struct Entry { PipelineRef ref; std::weak_ptr<Shader> vertex, pixel; bool hasVertex = false, hasPixel = false; };   // no ref: a thread is making it
    void sweep();   // lock_ held
    PipelineRef make(Device& device, const PipelineDesc& desc, bool inDraw);          // lock_ not held
    void finish(const std::string& key, const PipelineRef& ref);         // empty: it could not be made, that is not cached
    std::atomic<unsigned> drawCount_{ 0 }, drawUs_{ 0 }, drawLongestUs_{ 0 };

    // RhiDrawLater.h
    enum : int { WaitUs = 15000 };                // so long the draws of one frame wait together for pipelines: a small one is then ready in the same frame, and there is no gap
    struct Job { Device* device; std::string key; PipelineDesc desc; };
    void queue(Device& device, const std::string& key, const PipelineDesc& desc);      // lock_ held
    void runLater();
    std::atomic<uint32_t> screenWidth_{ 0 }, screenHeight_{ 0 };
    std::atomic<int> waitUs_{ 0 };
    std::atomic<unsigned> leftOut_{ 0 }, laterCount_{ 0 }, laterUs_{ 0 }, laterLongestUs_{ 0 };
    std::condition_variable work_;                // guarded by lock_, with all below
    std::deque<Job> jobs_;
    std::unordered_set<std::string> refused_;     // the device could not make them: a draw tries again and says why
    std::vector<std::thread> makers_;
    bool stopLater_ = false;

    size_t nextSweep_ = 512, sweeps_ = 0, lastBefore_ = 0, dropped_ = 0;
    std::unordered_map<std::string, Entry> pipelines_;
    EarlyDepthMaker early_;                       // BF2_DX_EARLYDEPTH
    InstanceMaker instances_{ early_ };           // BF2_DX_INSTANCE; ends before early_
    SixMaker six_;                                // shader model 6; ends first
};

} // namespace bf2rhi
