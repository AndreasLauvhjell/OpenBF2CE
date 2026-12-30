// [CHOSEN, not recovered] DX12 renderer: every pipeline a second time with shaders of shader model 6 (DXIL), for the shader set that asks for it. Off without a source. No graphics API here.
//
// The shaders of model 5 stay the ones that the rest of the renderer knows: registers, constants, signatures. Their pipeline is there first and draws. Threads of low priority ask the source for the
// same pair in model 6 and give the pipeline a second state. A pipeline cannot hold one shader of each kind, so it is always the pair.
//
// The last bit of a depth can differ between the two kinds, and the engine draws some things again over the same depth. So a frame uses one kind only (Device::useSix): model 6 when no pipeline that
// tests depth waits for its second state. A new one sends the whole picture back to model 5 until it is ready. One that cannot be made keeps it there as long as its shaders live. Smoke, water and
// what does not test depth never holds the picture back.
#pragma once
#include "RhiDepthFirst.h"
#include "RhiBindlessSwitch.h"
#include "RhiEarlyDepth.h"
#include "RhiSteady.h"
#include <functional>
#include <memory>
#include <string>

namespace bf2rhi {

// What a source makes of a pair.
struct SixPair {
    std::vector<uint8_t> vertex, pixel;     // DXIL
    bool byNumber = false;                  // the pixel shader reads its textures as RhiTextureNumbers.h says
};

// Who compiles. Set before the first device is made. All are asked from several threads at once.
struct SixSource {
    std::function<bool()> wanted;       // the shader set that is loaded asks for model 6. Cheap
    // The same two shaders as DXIL, with the same registers, constant offsets and signatures, for a card with shader model `model` (66 = 6.6). `pixel` is empty for a pair without one. May take seconds.
    // `byNumber`: the pixel shader should read its textures by number; one that cannot keeps t0-t15, and SixPair::byNumber says which it is. Not asked for: never by number.
    // False: this pair stays as it is.
    std::function<bool(const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, int model, bool byNumber, SixPair& out)> pair;
    // A compute shader of the engine as DXIL (d9/D9Compute.cpp). Empty or false: it runs with shader model 5.
    std::function<bool(const std::string& text, const std::string& entry, bool strict, std::vector<uint8_t>& code, std::string& error)> compute;
    // Steady shaders (RhiSteady.h). Which constants of block b0 of this pixel shader (model 5) are the same for all draws and usually do not change while a level is played. Empty: it gets no such state.
    std::function<std::vector<SteadyPart>(const std::vector<uint8_t>& pixel)> steadyParts;
    // The same as `pair`, with these values written into the pixel shader. The vertex shader must be the one that `pair` gives, byte for byte. False also when it cannot have the wanted `byNumber`.
    std::function<bool(const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, int model, bool byNumber, const std::vector<SteadyValue>& values, SixPair& out)> steadyPair;
};
inline SixSource& sixSource() { static SixSource& s = *new SixSource; return s; }
inline bool sixWanted() { const SixSource& s = sixSource(); return s.wanted && s.pair && s.wanted(); }

struct SixCounts { std::atomic<unsigned> ready{ 0 }, failed{ 0 }; };
inline SixCounts& sixCounts() { static SixCounts& c = *new SixCounts; return c; }

// For tests: BF2_DX12_SIXALLOW=<n> (0 without it). The picture uses model 6 although up to n pipelines that test depth have no second state; they go on with model 5. Where two passes draw the same
// surface with different models its depth can differ in the last bit, so look for flicker there before you blame a shader.
inline unsigned sixAllowed()
{
    static const unsigned n = [] { const char* const e = std::getenv("BF2_DX12_SIXALLOW"); const int v = e ? std::atoi(e) : 0; return v > 0 ? static_cast<unsigned>(v) : 0u; }();
    return n;
}

// Makes the second states. One per PipelineCache; the device must live longer.
class SixMaker {
public:
    ~SixMaker() { stop(); }

    // Any thread that draws: for each pipeline that PipelineCache makes, after addDepthTwin.
    void add(Device& device, const PipelineDesc& desc, const PipelineRef& pipeline)
    {
        if (!pipeline || !sixSource().pair || device.shaderModel() == 0) return;
        const bool on = sixWanted();
        if (!able(device, on)) return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_) return;
        auto item = std::make_shared<Item>();
        item->device = &device;
        item->desc = desc;               // without the shaders: a pipeline does not keep those of an old map
        item->desc.vertex.reset();
        item->desc.pixel.reset();
        item->vertex = desc.vertex;
        item->pixel = desc.pixel;
        item->hasPixel = desc.pixel != nullptr;
        item->pipeline = pipeline;
        item->holds = desc.depth.test && desc.depthFormat != Format::Unknown && !(desc.pixel && desc.pixel->soft);
        if (on != on_) follow(device, on);
        if (!on) {                       // kept for the case that model 6 is asked for later: pipelines of the menu live on
            if (later_.size() >= sweep_) { drop(later_); sweep_ = (std::max)(size_t(512), later_.size() * 2); }
            later_.push_back(std::move(item));
            return;
        }
        open_.push_back(item);
        waiting_.push_back(std::move(item));
        decide(device);
        wake();
    }

    // Once a frame: the setting or the shader set can change while no new pipeline is made.
    void step(Device& device)
    {
        if (!sixSource().pair || device.shaderModel() == 0) return;
        if (steadyAsked().load(std::memory_order_acquire) != asked_) takeAsks();
        const bool on = sixWanted();
        if (on == on_.load(std::memory_order_relaxed) || !able(device, on)) return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (!stop_ && on != on_) follow(device, on);
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
            waiting_.clear();
            asks_.clear();
        }
        signal_.notify_all();
        for (std::thread& t : threads_) t.join();
        threads_.clear();
    }

private:
    struct Item {
        Device* device = nullptr;
        PipelineDesc desc;
        std::weak_ptr<Shader> vertex, pixel;
        std::weak_ptr<Pipeline> pipeline;
        bool hasPixel = false, holds = false, failed = false;
        bool byNumber = false;                       // its second state reads the textures by number
        std::shared_ptr<SteadyWatch> watch;          // of the pipeline, null = it has no such constants
        bool gone() const { return vertex.expired() || (hasPixel && pixel.expired()); }
    };

    using Items = std::vector<std::shared_ptr<Item>>;
    static void drop(Items& items) { items.erase(std::remove_if(items.begin(), items.end(), [](const std::shared_ptr<Item>& i) { return i->gone(); }), items.end()); }

    static bool able(Device& device, bool say)
    {
        const int model = device.shaderModel();
        static std::atomic<bool> told{ false };
        if (say && !told.exchange(true)) std::fprintf(stderr, "bf2rhi: shader model 6: the card and Windows give %d.%d%s\n", model / 10, model % 10, model >= 60 ? "" : ", so the shaders of model 5 draw");
        return model >= 60;
    }

    // mutex_ held.
    void follow(Device& device, bool on)
    {
        on_ = on;
        if (sixCounts().ready.load()) std::fprintf(stderr, "bf2rhi: shader model 6: switched %s\n", on ? "on" : "off, the shaders of model 5 draw");
        if (on) {
            drop(later_);
            for (const auto& i : later_) { open_.push_back(i); waiting_.push_back(i); }
            later_.clear();
        }
        decide(device);
        if (on) wake();
    }

    // The wishes of the pipelines (RhiSteady.h) become work for the threads. It waits until no second state does.
    void takeAsks()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        asked_ = steadyAsked().load(std::memory_order_acquire);
        if (stop_) return;
        drop(steady_);
        for (const auto& i : steady_) {
            Ask ask;
            if (!i->watch->take(ask.values)) continue;
            ask.item = i;
            asks_.push_back(std::move(ask));
        }
        if (!asks_.empty()) wake();
    }

    // mutex_ held.
    void wake()
    {
        const unsigned most = (std::max)(1u, (std::min)(4u, std::thread::hardware_concurrency() / 4));
        while (threads_.size() < most && waiting_.size() + asks_.size() > idle_ + started_) { ++started_; threads_.emplace_back([this] { run(); }); }
        signal_.notify_all();
    }

    // mutex_ held.
    void decide(Device& device)
    {
        drop(open_);
        unsigned waits = 0, stuck = 0;
        for (const auto& i : open_) if (i->holds) ++(i->failed ? stuck : waits);
        const bool held = stuck > sixAllowed();
        device.useSix(on_ && sixCounts().ready.load() && !waits && !held);
        if (!on_ || waits || !waiting_.empty()) return;
        const unsigned ready = sixCounts().ready.load(), failed = sixCounts().failed.load();
        if (ready + failed < told_ + (told_ ? 25 : 1) && stuck == stuck_) return;
        told_ = ready + failed;
        stuck_ = stuck;
        std::fprintf(stderr, "bf2rhi: shader model 6: %u pipelines ready, %u failed (%u of them test depth); %s\n", ready, failed, stuck,
                     held ? "the picture stays on model 5, because some that failed test depth" : stuck ? "the picture uses them, those that test depth stay on model 5 (BF2_DX12_SIXALLOW)" : "the picture uses them");
    }

    // Which pipeline has no second state, and what it is for. The compiler says apart from this what is wrong with a shader. Formats are the numbers of bf2rhi::Format.
    static void sayFailed(const Item& item, const char* why)
    {
        static std::atomic<unsigned> said{ 0 };
        if (said.fetch_add(1) >= 24) return;
        static const char* const compares[] = { "never", "less", "equal", "less or equal", "greater", "not equal", "greater or equal", "always" };
        const PipelineDesc& d = item.desc;
        std::fprintf(stderr, "bf2rhi: shader model 6: no second state: %s. Vertex shader %u bytes, pixel shader %u bytes, %u vertex elements, colour formats %u %u %u %u, depth format %u, %u samples, depth test %s (%s), depth write %s, blend %s%s\n",
                     why, codeBytes(item.vertex), codeBytes(item.pixel), static_cast<unsigned>(d.elements.size()), static_cast<unsigned>(d.colorFormats[0]), static_cast<unsigned>(d.colorFormats[1]),
                     static_cast<unsigned>(d.colorFormats[2]), static_cast<unsigned>(d.colorFormats[3]), static_cast<unsigned>(d.depthFormat), d.samples, d.depth.test ? "on" : "off",
                     compares[static_cast<unsigned>(d.depth.compare) & 7], d.depth.write ? "on" : "off", d.blend.enable ? "on" : "off", item.holds ? "; it tests depth, so it holds the picture back" : "");
    }
    static unsigned codeBytes(const std::weak_ptr<Shader>& shader)
    {
        const ShaderRef s = shader.lock();
        const std::vector<uint8_t>* const code = s ? s->byteCode() : nullptr;
        return code ? static_cast<unsigned>(code->size()) : 0;
    }

    bool make(Item& item, const Pipeline& normal, const char*& why)
    {
        PipelineDesc desc = item.desc;
        desc.vertex = item.vertex.lock();
        desc.pixel = item.pixel.lock();
        if (!desc.vertex || (item.hasPixel && !desc.pixel)) return false;
        const std::vector<uint8_t>* const vertex = desc.vertex->byteCode();
        const std::vector<uint8_t>* const pixel = desc.pixel ? desc.pixel->byteCode() : nullptr;
        if (!vertex || (desc.pixel && !pixel)) return false;
        static const std::vector<uint8_t> none;
        SixPair six;
        why = "the compiler has no pair of model 6";
        if (!sixSource().pair(*vertex, pixel ? *pixel : none, item.device->shaderModel(), pixel && bindlessMode() > 0 && item.device->takesNumbers(), six) || six.vertex.empty() || (pixel && six.pixel.empty())) return false;
        const PipelineRef keep = item.pipeline.lock();
        why = nullptr;                   // nothing draws with it any more
        if (!keep) return false;
        if (pixel && sixSource().steadyParts && sixSource().steadyPair) {
            const std::vector<SteadyPart> parts = sixSource().steadyParts(*pixel);
            if (!parts.empty()) item.watch = item.device->watchSteady(*keep, parts);      // first: shareSix hands it on
            item.byNumber = six.byNumber;
        }
        why = "the card or Windows refuses the pipeline";
        if (normal.depthOnly) {          // first: once the pipeline has its second state a frame may use both
            const PipelineDesc front = depthTwinOf(desc);
            if (!item.device->addSix(*normal.depthOnly, front, six.vertex, front.pixel ? six.pixel : none, front.pixel && six.byNumber)) return false;
        }
        if (!item.device->addSix(*keep, desc, six.vertex, six.pixel, six.byNumber)) return false;
        if (keep->earlyReady.load(std::memory_order_acquire)) item.device->shareSix(*keep, *keep->early);
        return true;
    }

    // One more state for the values that a pipeline had for a while.
    static bool makeSteady(Item& item, const std::vector<SteadyValue>& values)
    {
        PipelineDesc desc = item.desc;
        desc.vertex = item.vertex.lock();
        desc.pixel = item.pixel.lock();
        const std::vector<uint8_t>* const vertex = desc.vertex ? desc.vertex->byteCode() : nullptr;
        const std::vector<uint8_t>* const pixel = desc.pixel ? desc.pixel->byteCode() : nullptr;
        SixPair six;
        if (!vertex || !pixel || !sixSource().steadyPair(*vertex, *pixel, item.device->shaderModel(), item.byNumber, values, six) || six.vertex.empty() || six.pixel.empty() || six.byNumber != item.byNumber) return false;
        const PipelineRef keep = item.pipeline.lock();
        return keep && item.device->addSteady(*keep, desc, six.vertex, six.pixel);
    }

    void run()
    {
#if defined(_WIN32)
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
        std::unique_lock<std::mutex> lock(mutex_);
        --started_;
        for (;;) {
            ++idle_;
            signal_.wait(lock, [this] { return stop_ || !waiting_.empty() || !asks_.empty(); });
            --idle_;
            if (stop_) return;
            if (waiting_.empty()) {
                const Ask ask = std::move(asks_.front());
                asks_.pop_front();
                ++making_;
                lock.unlock();
                bool good = false;
                try { good = makeSteady(*ask.item, ask.values); } catch (...) {}
                if (good) ask.item->watch->accept(); else ask.item->watch->refuse();
                lock.lock();
                --making_;
                ++(good ? steadyReady_ : steadyFailed_);
                if (asks_.empty() && !making_) std::fprintf(stderr, "bf2rhi: steady shaders: %u states made, %u failed\n", steadyReady_, steadyFailed_);
                continue;
            }
            const std::shared_ptr<Item> item = waiting_.front();
            waiting_.pop_front();
            const PipelineRef normal = item->pipeline.lock();
            bool good = false;
            const char* why = nullptr;
            if (normal && !item->gone()) {
                lock.unlock();
                try { good = make(*item, *normal, why); } catch (...) { why = "an exception"; }
                if (!good && why) sayFailed(*item, why);
                lock.lock();
                (good ? sixCounts().ready : sixCounts().failed).fetch_add(1);
            } else good = true;          // nothing draws with it any more
            if (good && item->watch) steady_.push_back(item);
            if (good) open_.erase(std::remove(open_.begin(), open_.end(), item), open_.end());
            else item->failed = true;
            if (!stop_) decide(*item->device);
        }
    }

    std::mutex mutex_;                   // guards all below
    std::condition_variable signal_;
    std::deque<std::shared_ptr<Item>> waiting_;
    Items open_;                         // waiting, being made, or failed
    Items later_;                        // made while model 6 was not asked for
    size_t sweep_ = 512;
    struct Ask { std::shared_ptr<Item> item; std::vector<SteadyValue> values; };
    Items steady_;                       // have a second state and a watch
    std::deque<Ask> asks_;               // done when nothing waits for a second state
    unsigned asked_ = 0;                 // steadyAsked() of the last takeAsks(): the thread of step() only
    unsigned making_ = 0, steadyReady_ = 0, steadyFailed_ = 0;
    std::vector<std::thread> threads_;
    size_t idle_ = 0, started_ = 0;      // threads that wait for work, and threads that do not run yet
    std::atomic<bool> on_{ false };      // written with mutex_ held
    bool stop_ = false;
    unsigned told_ = 0, stuck_ = 0;
};

} // namespace bf2rhi
