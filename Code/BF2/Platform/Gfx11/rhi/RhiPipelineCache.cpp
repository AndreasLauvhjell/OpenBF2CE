// [CHOSEN, not recovered] DX11 renderer: pipeline cache. No graphics API here.
#include "RhiPipelineCache.h"
#include "RhiPipelineAhead.h"
#include "RhiDepthFirst.h"
#include "SlowStep.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include <cstdlib>

namespace bf2rhi {
namespace {

// BF2_DX_PIPESWEEP=0 turns the sweep of dead pipelines off
bool sweepOn() { static const bool on = !std::getenv("BF2_DX_PIPESWEEP") || std::atoi(std::getenv("BF2_DX_PIPESWEEP")) != 0; return on; }

// Single values only: whole structs would put their padding into the key.
template<class T> void add(std::string& key, const T& value)
{
    key.append(reinterpret_cast<const char*>(&value), sizeof value);
}

void add(std::string& key, const StencilFace& f)
{
    add(key, f.fail);
    add(key, f.depthFail);
    add(key, f.pass);
    add(key, f.compare);
}

} // namespace

std::string PipelineCache::key(const PipelineDesc& d)
{
    std::string key;
    build(key, d);
    return key;
}

void PipelineCache::build(std::string& key, const PipelineDesc& d)
{
    key.clear();
    key.reserve(256);
    add(key, d.vertex ? d.vertex->id : uint64_t(0));
    add(key, d.pixel ? d.pixel->id : uint64_t(0));
    add(key, d.topology);
    add(key, static_cast<uint32_t>(d.elements.size()));
    for (const VertexElement& e : d.elements) {
        key += e.semantic;
        key += '\0';
        add(key, e.semanticIndex);
        add(key, e.stream);
        add(key, e.offset);
        add(key, e.format);
    }
    add(key, d.raster.cull);
    add(key, d.raster.fill);
    add(key, d.raster.scissor);
    add(key, d.raster.depthBias);
    add(key, d.raster.slopeBias);
    add(key, d.depth.test);
    add(key, d.depth.write);
    add(key, d.depth.compare);
    add(key, d.depth.stencil);
    add(key, d.depth.readMask);
    add(key, d.depth.writeMask);
    add(key, d.depth.front);
    add(key, d.depth.back);
    add(key, d.blend.enable);
    add(key, d.blend.src);
    add(key, d.blend.dst);
    add(key, d.blend.srcAlpha);
    add(key, d.blend.dstAlpha);
    add(key, d.blend.op);
    add(key, d.blend.opAlpha);
    add(key, d.blend.writeMask);
    add(key, d.colorFormats);
    add(key, d.depthFormat);
    add(key, d.samples);
    add(key, d.blend.alphaToCoverage);
}

PipelineRef PipelineCache::get(Device& device, const PipelineDesc& desc)
{
    // [CHOSEN, not recovered] Per thread: the key buffer is reused (no allocation per draw) and the last hit is remembered, so
    // consecutive draws with one description cost a string compare, no lock and no hash. A hit from before clear() is stale
    // (generation), and a hit of another cache object is not reused (owner).
    struct Last { const PipelineCache* owner = nullptr; uint64_t generation = 0; std::string key; PipelineRef ref; };
    static thread_local std::string text;
    static thread_local Last last;
    build(text, desc);
    const uint64_t generation = generation_.load(std::memory_order_acquire);
    if (last.owner == this && last.generation == generation && last.ref && last.key == text) return last.ref;
    std::unique_lock<std::mutex> lock(lock_);
    for (;;) {
        const auto found = pipelines_.find(text);
        if (found == pipelines_.end()) break;
        if (found->second.ref) {
            last.owner = this; last.generation = generation; last.key = text; last.ref = found->second.ref;
            return found->second.ref;
        }
        made_.wait(lock);
    }
    {
        Entry entry;
        if (desc.vertex) { entry.vertex = desc.vertex; entry.hasVertex = true; }
        if (desc.pixel) { entry.pixel = desc.pixel; entry.hasPixel = true; }
        pipelines_.emplace(text, std::move(entry));
    }
    lock.unlock();
    PipelineRef out;
    try { out = make(device, desc); }
    catch (...) { finish(text, nullptr); throw; }
    finish(text, out);
    if (out) { last.owner = this; last.generation = generation; last.key = text; last.ref = out; }
    return out;
}

PipelineRef PipelineCache::make(Device& device, const PipelineDesc& desc)
{
    if (ahead_)
        if (PipelineRef ready = ahead_->take(desc)) { addDepthTwin(device, desc, *ready); InstanceMaker::remember(desc, *ready); early_.add(device, desc, ready); six_.add(device, desc, ready); return ready; }
    const auto start = std::chrono::steady_clock::now();
    const SlowStep step("making a pipeline in a draw");
    PipelineRef out = device.createPipeline(desc);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const unsigned us = static_cast<unsigned>(ms * 1000);
    ++drawCount_;
    drawUs_ += us;
    for (unsigned longest = drawLongestUs_.load(); us > longest && !drawLongestUs_.compare_exchange_weak(longest, us);) {}
    if (ahead_ && out) ahead_->made(desc, ms);
    if (out) {
        addDepthTwin(device, desc, *out);
        InstanceMaker::remember(desc, *out);
        early_.add(device, desc, out);
        six_.add(device, desc, out);
    }
    return out;
}

void PipelineCache::finish(const std::string& key, const PipelineRef& ref)
{
    {
        std::lock_guard<std::mutex> lock(lock_);
        const auto found = pipelines_.find(key);
        if (found != pipelines_.end()) {          // clear() may have removed it
            if (!ref) pipelines_.erase(found);
            else {
                found->second.ref = ref;
                if (sweepOn() && pipelines_.size() >= nextSweep_) sweep();
            }
        }
    }
    made_.notify_all();
}

void PipelineCache::sweep()
{
    const size_t before = pipelines_.size();
    for (auto it = pipelines_.begin(); it != pipelines_.end();) {
        const Entry& e = it->second;
        const bool dead = e.ref && ((e.hasVertex && e.vertex.expired()) || (e.hasPixel && e.pixel.expired()));   // no ref: being made
        if (dead) it = pipelines_.erase(it); else ++it;
    }
    ++sweeps_;
    lastBefore_ = before;
    dropped_ += before - pipelines_.size();
    nextSweep_ = std::max<size_t>(512, pipelines_.size() * 2);
}

size_t PipelineCache::size() const
{
    std::lock_guard<std::mutex> lock(lock_);
    return pipelines_.size();
}

void PipelineCache::clear()
{
    std::lock_guard<std::mutex> lock(lock_);
    generation_.fetch_add(1, std::memory_order_release);
    pipelines_.clear();
}

} // namespace bf2rhi
