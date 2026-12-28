// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include "RhiEarlyDepth.h"
#include "RhiInstanced.h"
#include "RhiSixTwin.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <unordered_map>

namespace bf2rhi {

class PipelineAhead;

// Safe to call from several recording threads. A pipeline is made outside the lock (on D3D12 the driver compiles the shaders then, up to
// some hundred milliseconds): only a thread that needs the same one waits for it.
class PipelineCache {
public:
    // Asked before a pipeline is made here (RhiPipelineAhead.h); must outlive the cache. Set before the first get().
    void setAhead(PipelineAhead* ahead) { ahead_ = ahead; }
    // Empty if the device refuses the description (Device::lastError says why); that is not cached.
    PipelineRef get(Device& device, const PipelineDesc& desc);
    size_t size() const;
    // Sweeps so far, the size before the last one and the entries dropped in total (the perf line shows them: a map change must make 'dropped' grow).
    void sweepStats(size_t& sweeps, size_t& lastBefore, size_t& dropped) const { std::lock_guard<std::mutex> l(lock_); sweeps = sweeps_; lastBefore = lastBefore_; dropped = dropped_; }
    void clear();
    // Pipelines that a draw had to wait for since the last call. Any thread.
    struct DrawCost { unsigned count, ms, longestMs; };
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
    PipelineRef make(Device& device, const PipelineDesc& desc);          // lock_ not held
    void finish(const std::string& key, const PipelineRef& ref);         // empty: it could not be made, that is not cached
    std::atomic<unsigned> drawCount_{ 0 }, drawUs_{ 0 }, drawLongestUs_{ 0 };
    size_t nextSweep_ = 512, sweeps_ = 0, lastBefore_ = 0, dropped_ = 0;
    std::unordered_map<std::string, Entry> pipelines_;
    EarlyDepthMaker early_;                       // BF2_DX_EARLYDEPTH
    InstanceMaker instances_{ early_ };           // BF2_DX_INSTANCE; ends before early_
    SixMaker six_;                                // shader model 6; ends first
};

} // namespace bf2rhi
