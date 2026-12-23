// [CHOSEN, not recovered] DX11 renderer: one immutable pipeline per distinct PipelineDesc (a D3D12 PSO each).
#pragma once
#include "Rhi.h"
#include <atomic>
#include <mutex>
#include <unordered_map>

namespace bf2rhi {

// Safe to call from several recording threads.
class PipelineCache {
public:
    // Empty if the device refuses the description (Device::lastError says why); that is not cached.
    PipelineRef get(Device& device, const PipelineDesc& desc);
    size_t size() const;
    // Sweeps so far, the size before the last one and the entries dropped in total (the perf line shows them: a map change must make 'dropped' grow).
    void sweepStats(size_t& sweeps, size_t& lastBefore, size_t& dropped) const { std::lock_guard<std::mutex> l(lock_); sweeps = sweeps_; lastBefore = lastBefore_; dropped = dropped_; }
    void clear();

    // The bytes that identify a description: every field, objects by id.
    static std::string key(const PipelineDesc& desc);

private:
    static uint64_t fresh() { static std::atomic<uint64_t> next{ 1ull << 20 }; return next.fetch_add(1ull << 20); } // distinct per cache object
    static void build(std::string& key, const PipelineDesc& desc);
    mutable std::mutex lock_;
    std::atomic<uint64_t> generation_{ fresh() }; // bumped by clear(): a per-thread last-hit entry from before it is stale
    // [CHOSEN, not recovered] The key names the shaders by id, an id is never used again: when a shader is gone (an effect of the last map), its pipelines can never be asked for
    // again. Each entry therefore also watches its shaders; sweep() drops the dead ones whenever the cache has doubled since the last sweep (before: nothing was ever dropped, the
    // cache grew with every map change).
    struct Entry { PipelineRef ref; std::weak_ptr<Shader> vertex, pixel; bool hasVertex = false, hasPixel = false; };
    void sweep();   // lock_ held
    size_t nextSweep_ = 512, sweeps_ = 0, lastBefore_ = 0, dropped_ = 0;
    std::unordered_map<std::string, Entry> pipelines_;
};

} // namespace bf2rhi
