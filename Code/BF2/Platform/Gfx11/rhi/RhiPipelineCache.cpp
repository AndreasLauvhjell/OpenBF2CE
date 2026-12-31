// [CHOSEN, not recovered] DX11 renderer: pipeline cache. No graphics API here.
#include "RhiPipelineCache.h"
#include "RhiPipelineAhead.h"
#include "RhiDepthFirst.h"
#include "SlowStep.h"
#include "SlowFrame.h"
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

PipelineRef PipelineCache::get(Device& device, const PipelineDesc& desc, bool mayLeaveOut, bool& later)
{
    later = false;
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
        if (mayLeaveOut) {
            const int left = waitUs_.load(std::memory_order_relaxed);
            if (left > 0) {
                const auto from = std::chrono::steady_clock::now();
                made_.wait_for(lock, std::chrono::microseconds(left));
                waitUs_.fetch_sub(static_cast<int>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - from).count()) + 1, std::memory_order_relaxed);
                continue;
            }
            later = true;
            leftOut_.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        // this draw cannot do without it: to the front if no thread has started it
        for (auto j = jobs_.begin(); j != jobs_.end(); ++j)
            if (j->key == text) {
                Job job = std::move(*j);
                jobs_.erase(j);
                jobs_.push_front(std::move(job));
                break;
            }
        const slowframe::Zone zone("waits for a pipeline that another thread makes");
        made_.wait(lock);
    }
    const bool behind = mayLeaveOut && !stopLater_ && !refused_.count(text);
    {
        Entry entry;
        if (desc.vertex) { entry.vertex = desc.vertex; entry.hasVertex = true; }
        if (desc.pixel) { entry.pixel = desc.pixel; entry.hasPixel = true; }
        pipelines_.emplace(text, std::move(entry));
    }
    if (behind) {
        queue(device, text, desc);
        lock.unlock();
        return get(device, desc, true, later);       // waits a moment, as a draw that finds it in the making
    }
    lock.unlock();
    PipelineRef out;
    try { out = make(device, desc, true); }
    catch (...) { finish(text, nullptr); throw; }
    finish(text, out);
    if (out) { last.owner = this; last.generation = generation; last.key = text; last.ref = out; }
    return out;
}

PipelineRef PipelineCache::make(Device& device, const PipelineDesc& desc, bool inDraw)
{
    if (ahead_)
        if (PipelineRef ready = ahead_->take(desc)) { addDepthTwin(device, desc, *ready); InstanceMaker::remember(desc, *ready); early_.add(device, desc, ready); six_.add(device, desc, ready); return ready; }
    const auto start = std::chrono::steady_clock::now();
    const SlowStep step(inDraw ? "making a pipeline in a draw" : "making a pipeline behind the game");
    PipelineRef out = device.createPipeline(desc);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const unsigned us = static_cast<unsigned>(ms * 1000);
    std::atomic<unsigned>& most = inDraw ? drawLongestUs_ : laterLongestUs_;
    ++(inDraw ? drawCount_ : laterCount_);
    (inDraw ? drawUs_ : laterUs_) += us;
    for (unsigned longest = most.load(); us > longest && !most.compare_exchange_weak(longest, us);) {}
    if (ahead_ && out) ahead_->made(desc, ms, inDraw);
    if (out) {
        addDepthTwin(device, desc, *out);
        InstanceMaker::remember(desc, *out);
        early_.add(device, desc, out);
        six_.add(device, desc, out);
    }
    return out;
}

void PipelineCache::queue(Device& device, const std::string& key, const PipelineDesc& desc)
{
    Job job{ &device, key, desc };
    for (VertexElement& e : job.desc.elements) e.semantic = semanticName(e.semantic);      // the effect that holds the names may go away first
    jobs_.push_back(std::move(job));
    // some hundred milliseconds of the driver each: several at once, and cores are left for the game
    const size_t cores = std::thread::hardware_concurrency(), threads = std::max<size_t>(1, std::min<size_t>(6, cores / 2));
    if (makers_.size() < threads) makers_.emplace_back([this] { runLater(); });
    work_.notify_one();
}

void PipelineCache::runLater()
{
#if defined(_WIN32)
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
    const slowframe::Behind notInAFrame;
    std::unique_lock<std::mutex> lock(lock_);
    for (;;) {
        work_.wait(lock, [this] { return stopLater_ || !jobs_.empty(); });
        if (stopLater_) return;
        Job job = std::move(jobs_.front());
        jobs_.pop_front();
        lock.unlock();
        PipelineRef out;
        try { out = make(*job.device, job.desc, false); } catch (...) {}     // out of memory: the draw tries again and reports
        lock.lock();
        if (!out) refused_.insert(job.key);
        lock.unlock();
        finish(job.key, out);
        job = Job();
        out.reset();
        lock.lock();
    }
}

void PipelineCache::stopLater()
{
    std::vector<std::thread> threads;
    std::deque<Job> dropped;
    {
        std::lock_guard<std::mutex> lock(lock_);
        stopLater_ = true;
        threads.swap(makers_);
        dropped.swap(jobs_);
        for (const Job& j : dropped) pipelines_.erase(j.key);
    }
    work_.notify_all();
    made_.notify_all();
    for (std::thread& t : threads) t.join();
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
