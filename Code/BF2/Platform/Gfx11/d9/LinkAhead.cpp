// [CHOSEN, not recovered] See LinkAhead.h.
#include "D9Device.h"
#include "LinkAhead.h"
#include "D9Internal.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <process.h>
#include <set>
#include <sstream>
#include <thread>
#include <tuple>

namespace bf2gfx11 {
namespace {

const unsigned kMaxThreads = 6;            // a limit for the power supply, not for the code
const unsigned kMostThreads = 16;          // what BF2_SHADER_THREADS may ask for
const std::size_t kMaxEntries = 8192;
const unsigned kStackBytes = 8u * 1024u * 1024u;   // the HLSL compiler recurses deeply on long expressions

using Post = std::pair<uint32_t, uint32_t>;   // alpha function, fog

// ---- learned combinations

struct Book {
    std::mutex mutex;
    bool read = false;
    std::map<std::string, std::set<Post>> byFunction;

    // One line per entry: "<pixel function> <alpha function> <fog>".
    static std::string path() { return shaderCacheFolder() + "\\links.txt"; }
    void load()
    {
        if (read) return;
        read = true;
        storeLines("links.txt", [this](const std::string& line) {
            std::istringstream words(line);
            std::string function;
            Post post;
            if (words >> function >> post.first >> post.second && post.first <= 8 && post.second <= 4)
                byFunction[function].insert(post);
        });
    }
};
Book& book() { static Book& b = *new Book; return b; }   // never destroyed: threads may still run when the process ends

const std::string& functionName(const PixelSource& source)
{
    static const std::string& asmName = *new std::string("asm");
    return source.job.function.empty() ? asmName : source.job.function;
}

// ---- pairs of an effect

// What a pass says itself about the alpha test and fog of its draws. -1 = not at all, or it comes from a parameter.
struct PassStates {
    int alphaTest = -1, alphaFunc = -1, fog = -1;
    bool operator<(const PassStates& o) const { return std::tie(alphaTest, alphaFunc, fog) < std::tie(o.alphaTest, o.alphaFunc, o.fog); }

    bool allows(const Post& p) const
    {
        return (alphaTest < 0 || (alphaTest != 0) == (p.first != 0)) && (alphaFunc < 0 || !p.first || int(p.first) == alphaFunc) &&
               (fog < 0 || (fog != 0) == (p.second != 0));
    }
    // For a function without a learned combination that fits. BF2 tests with GREATER and takes the fog from the vertex shader:
    // the only two that its draws used in the general test of six maps.
    std::vector<Post> likely() const
    {
        const uint32_t test = alphaFunc > 0 && alphaFunc < 8 ? uint32_t(alphaFunc) : uint32_t(D3DCMP_GREATER);
        const uint32_t fogKind = fog > 0 ? 1u : 0u;
        std::vector<Post> out;
        if (alphaTest <= 0) out.push_back({ 0u, fogKind });
        if (alphaTest != 0) out.push_back({ test, fogKind });
        return out;
    }
};

PassStates statesOf(const bf2fx::Pass& pass)
{
    PassStates out;
    int blend = 0;
    for (const bf2fx::State& state : pass.states) {
        int* const to = state.id == 4 ? &out.alphaTest : state.id == 11 ? &out.alphaFunc : state.id == 13 ? &blend : state.id == 14 ? &out.fog : nullptr;
        if (!to) continue;                       // ids of Platform/Gfx/Effect/FxStates.cpp
        const bool literal = state.value.expression.empty() && !state.value.words.empty();
        *to = literal ? static_cast<int>(state.value.words[0]) : -1;
    }
    if (out.alphaFunc == D3DCMP_ALWAYS) { out.alphaTest = 0; out.alphaFunc = -1; }   // as the draw reads it (D9Draw.cpp)
    // the queue of see-through objects turns the alpha test on over the state of the pass (RenderQueues.cpp)
    if (out.alphaTest == 0 && blend != 0) out.alphaTest = -1;
    return out;
}

// Calls use(vertex byte code, pixel byte code, states of the pass) once for each different set of the three. A pass that picks
// its shaders at run time is left out.
template<class F> void eachPair(const bf2fx::Description& effect, F use)
{
    const auto find = [&](uint32_t object) -> const bf2fx::Shader* {
        for (const bf2fx::Shader& s : effect.shaders)
            if (s.object == object) return s.selectorKind || s.bytecode.empty() ? nullptr : &s;
        return nullptr;
    };
    std::set<std::tuple<const bf2fx::Shader*, const bf2fx::Shader*, PassStates>> seen;
    for (const auto& technique : effect.techniques)
        for (const auto& pass : technique.passes) {
            const bf2fx::Shader *vertex = nullptr, *pixel = nullptr;
            for (const auto& state : pass.states) {
                if ((state.id != 146 && state.id != 147) || !state.value.expression.empty() || state.value.words.empty()) continue;
                (state.id == 146 ? vertex : pixel) = find(state.value.words[0]);   // VERTEXSHADER, PIXELSHADER
            }
            if (!vertex || !pixel || vertex->stage != bf2fx::VertexShader || pixel->stage != bf2fx::PixelShader) continue;
            const PassStates states = statesOf(pass);
            if (seen.insert(std::make_tuple(vertex, pixel, states)).second) use(vertex->bytecode, pixel->bytecode, states);
        }
}

// ---- threads

struct Entry {
    std::shared_ptr<const PixelSource> source;   // keeps the address in the key in use
    std::vector<Varying> outputs;
    PostProcess post;
    bool ready = false;
    std::shared_ptr<const bf2fx::Bytes> code;
    std::vector<std::shared_ptr<const bf2fx::Bytes>> vertexes;   // for Pool::prepare: the ones not handed over yet; several shaders can have one layout
};
using Key = std::tuple<const PixelSource*, std::string, uint32_t>;

struct Pool {
    std::mutex mutex;                            // guards all below but the counters
    std::condition_variable work, knownDone;
    bool hurry = false;                          // a frame waits (linkAheadFinish): the second half of the threads works too
    unsigned knownBusy = 0;                      // threads that work on an entry of `known`
    std::map<Key, std::shared_ptr<Entry>> entries;
    std::deque<Key> known, queue;                // `known` first: pairs with a vertex shader of a known pipeline
    std::vector<HANDLE> threads;
    std::shared_ptr<bool> stop;                  // one flag per set of threads, so that a new set cannot revive an old one
    std::atomic<bool> paused{false};
    std::atomic<unsigned> used{0}, late{0}, failed{0}, lateMs{0}, longestMs{0};
    bf2rhi::PipelineAhead* ahead = nullptr;      // BF2_DX12_PIPEAHEAD, as `prepare`
    std::function<void(const bf2fx::Bytes&, const bf2fx::Bytes&)> prepare;

    void run(const std::shared_ptr<bool> stop, const bool helper)
    {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            work.wait(lock, [&] { return *stop || (helper ? hurry && !known.empty() : !known.empty() || !queue.empty()); });
            if (*stop) return;
            std::deque<Key>& from = known.empty() ? queue : known;
            const Key key = from.front();
            const bool wasKnown = &from == &known;
            from.pop_front();
            struct Busy {                        // each way out of this round holds the lock
                Pool* pool;
                explicit Busy(Pool* p) : pool(p) { if (pool) ++pool->knownBusy; }
                ~Busy() { if (pool) { --pool->knownBusy; pool->knownDone.notify_all(); } }
            } const busy(wasKnown ? this : nullptr);
            const auto found = entries.find(key);
            if (found == entries.end()) continue;                          // a draw was faster
            const std::shared_ptr<Entry> entry = found->second;
            if (entry->ready) { preparePipelines(*entry, lock); continue; } // another effect with this link
            lock.unlock();
            const auto code = std::make_shared<bf2fx::Bytes>();
            std::string error;
            bool ok = false;
            try { ok = linkPixelShader(*entry->source, entry->outputs, entry->post, *code, error, false, true); }
            catch (...) {}                       // out of memory: the draw tries again and reports
            lock.lock();
            const auto again = entries.find(key);
            if (again == entries.end() || again->second != entry) continue;
            if (ok) { entry->code = code; entry->ready = true; preparePipelines(*entry, lock); }
            else { entries.erase(again); ++failed; }
        }
    }
    void preparePipelines(Entry& entry, std::unique_lock<std::mutex>& lock)
    {
        if (!prepare || entry.vertexes.empty()) return;
        std::vector<std::shared_ptr<const bf2fx::Bytes>> vertexes;
        vertexes.swap(entry.vertexes);
        const std::shared_ptr<const bf2fx::Bytes> code = entry.code;
        lock.unlock();
        for (const auto& vertex : vertexes) prepare(*vertex, *code);
        lock.lock();
    }
    struct Start { Pool* pool; std::shared_ptr<bool> stop; bool helper; };
    static unsigned __stdcall entry(void* argument)
    {
        const std::unique_ptr<Start> start(static_cast<Start*>(argument));
        start->pool->run(start->stop, start->helper);
        return 0;
    }
    void start()                                 // under mutex
    {
        if (!threads.empty()) return;
        // the code of this library stays loaded as long as a thread can run in it
        HMODULE self = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCSTR>(&linkAheadStop), &self);
        stop = std::make_shared<bool>(false);
        const unsigned always = (std::max)(1u, shaderThreads() / 2);
        const unsigned count = ahead ? (std::max)(always, shaderThreads()) : always;
        threads.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            std::unique_ptr<Start> argument(new Start{ this, stop, i >= always });
            const uintptr_t handle = _beginthreadex(nullptr, kStackBytes, &Pool::entry, argument.get(),
                                                    CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
            if (!handle) break;                  // go on with the threads that did start
            argument.release();
            const HANDLE thread = reinterpret_cast<HANDLE>(handle);
            SetThreadPriority(thread, THREAD_PRIORITY_LOWEST);
            ResumeThread(thread);
            threads.push_back(thread);
        }
    }
};
Pool& pool() { static Pool& p = *new Pool; return p; }

// The combinations to make ready for one pass: the learned ones of the function that the pass can have. BF2 builds hundreds
// of effects around one function name, so without the pass every one of them got all combinations of all.
std::vector<PostProcess> linksOf(const PixelSource& source, PassStates states)
{
    if (source.job.profile.compare(0, 4, "ps_3") == 0) states.fog = 0;   // no fog after ps_3_0 (D9Draw.cpp)
    std::vector<Post> posts;
    {
        Book& b = book();
        std::lock_guard<std::mutex> lock(b.mutex);
        b.load();
        const auto found = b.byFunction.find(functionName(source));
        if (found != b.byFunction.end())
            for (const Post& p : found->second) if (states.allows(p)) posts.push_back(p);
    }
    if (posts.empty()) posts = states.likely();
    std::vector<PostProcess> out;
    for (const Post& p : posts) { PostProcess post; post.alphaFunc = p.first; post.fog = p.second; out.push_back(post); }
    return out;
}

Key keyOf(const PixelSource* source, const std::string& layout, const PostProcess& post)
{
    return Key(source, layout, post.alphaFunc * 16 + post.fog);
}

} // namespace

unsigned shaderThreads()
{
    static const unsigned wanted = [] {
        const char* const value = std::getenv("BF2_SHADER_THREADS");
        if (value && *value) return static_cast<unsigned>((std::min)((std::max)(std::atoi(value), 0), static_cast<int>(kMostThreads)));
        // All processors but one, up to the limit: they have the lowest priority, and a level load waits for them. A quarter of the processors, as it was, is one thread
        // on a computer with six of them (seen 2026-12-25: a first start of far more than ten minutes on an i5-8400).
        const unsigned processors = std::thread::hardware_concurrency();
        return (std::min)(processors > 2 ? processors - 1 : 1u, kMaxThreads);
    }();
    return hasShaderCache() ? wanted : 0u;
}

void noteLink(const PixelSource& source, const PostProcess& post)
{
    if (!shaderThreads()) return;
    Book& b = book();
    std::lock_guard<std::mutex> lock(b.mutex);
    b.load();
    if (!b.byFunction[functionName(source)].insert({ post.alphaFunc, post.fog }).second) return;
    std::ofstream file(Book::path(), std::ios::app);
    file << functionName(source) << ' ' << post.alphaFunc << ' ' << post.fog << '\n';
}

std::string layoutText(const std::vector<Varying>& outputs)
{
    std::string text;
    for (const Varying& o : outputs)
        text += o.semantic + std::to_string(o.index) + ":" + std::to_string(o.components) + ":" + std::to_string(o.reg) +
                "." + std::to_string(o.firstComponent) + (o.alone ? "a;" : ";");
    return text;
}

unsigned linkEffect(const bf2fx::Description& effect, const Sm5Backend& sources)
{
    unsigned count = 0;
    eachPair(effect, [&](const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, const PassStates& states) {
        const std::shared_ptr<const PixelSource> source = sources.source(pixel);
        std::vector<Varying> outputs;
        std::string error;
        if (!source || !vertexOutputs(vertex, outputs, error)) return;
        for (const PostProcess& post : linksOf(*source, states)) {
            bf2fx::Bytes code;
            if (linkPixelShader(*source, outputs, post, code, error)) ++count;
        }
    });
    return count;
}

void linkAhead(const bf2fx::Description& effect)
{
    Pool& p = pool();
    if (p.paused || !shaderThreads()) return;
    eachPair(effect, [&](const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, const PassStates& states) {
        bf2fx::Bytes code;
        std::shared_ptr<const PixelSource> source;
        std::vector<Varying> outputs;
        std::string error;
        // the source the pixel shader object got: the draw asks with that one
        if (!bf2d9::findCompiled(reinterpret_cast<const DWORD*>(pixel.data()), code, source) || !source ||
            !vertexOutputs(vertex, outputs, error)) return;
        const std::vector<PostProcess> posts = linksOf(*source, states);
        const std::string layout = layoutText(outputs);
        std::lock_guard<std::mutex> lock(p.mutex);
        const bool first = p.ahead && p.ahead->knowsVertex(vertex.data(), vertex.size());
        const auto queue = [&](const Key& key) { if (first) p.known.push_back(key); else p.queue.push_back(key); };
        const auto copy = p.prepare ? std::make_shared<const bf2fx::Bytes>(vertex) : std::shared_ptr<const bf2fx::Bytes>();
        for (const PostProcess& post : posts) {
            if (p.entries.size() >= kMaxEntries) return;
            const Key key = keyOf(source.get(), layout, post);
            std::shared_ptr<Entry>& entry = p.entries[key];
            if (entry) {
                if (copy) { entry->vertexes.push_back(copy); queue(key); }
                continue;
            }
            entry = std::make_shared<Entry>();
            if (copy) entry->vertexes.push_back(copy);
            entry->source = source;
            entry->outputs = outputs;
            entry->post = post;
            queue(key);
        }
        p.start();
        p.work.notify_all();
    });
}

bool takeLinked(const std::shared_ptr<const PixelSource>& source, const std::string& layout, const PostProcess& post,
                bf2fx::Bytes& code)
{
    Pool& p = pool();
    std::shared_ptr<const bf2fx::Bytes> ready;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        const auto found = p.entries.find(keyOf(source.get(), layout, post));
        if (found != p.entries.end()) {
            ready = found->second->code;
            if (!ready) p.entries.erase(found);
        }
    }
    if (!ready) { ++p.late; return false; }
    ++p.used;
    code = *ready;
    return true;
}

static std::atomic<unsigned> g_lateCount{ 0 }, g_lateMs{ 0 }, g_lateLongestMs{ 0 };
LateLinks takeLateLinks() { return { g_lateCount.exchange(0), g_lateMs.exchange(0), g_lateLongestMs.exchange(0) }; }

void noteLateLink(const PixelSource& source, const PostProcess& post, unsigned ms)
{
    ++g_lateCount;
    g_lateMs += ms;
    for (unsigned most = g_lateLongestMs.load(); ms > most && !g_lateLongestMs.compare_exchange_weak(most, ms);) {}
    Pool& p = pool();
    p.lateMs += ms;
    unsigned longest = p.longestMs.load();
    while (ms > longest && !p.longestMs.compare_exchange_weak(longest, ms)) {}
    static std::atomic<unsigned> noted{0};
    if (ms >= 250 && noted.fetch_add(1) < 60)
        bf2d9::log("shader link in the draw: %s %s, alpha test %u, fog %u: %u ms", source.job.profile.c_str(), source.job.function.c_str(), static_cast<unsigned>(post.alphaFunc),
                   static_cast<unsigned>(post.fog), ms);
}

void linkAheadReset()
{
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.used || p.late)
        bf2d9::log("shader links since the last level: %u ready before the draw, %u made in the draw (%u ms together, the longest %u ms), %u failed ahead",
                   p.used.load(), p.late.load(), p.lateMs.load(), p.longestMs.load(), p.failed.load());
    p.used = 0; p.late = 0; p.failed = 0; p.lateMs = 0; p.longestMs = 0;
    if (p.ahead) {
        const bf2rhi::PipelineAhead::Counts c = p.ahead->counts();
        if (c.used || c.inDraw)
            bf2d9::log("pipelines since the last level: %u made ahead, %u of them used (%u a draw had to wait for), %u made in a draw: %.0f ms together, the longest %.0f ms; %u known",
                       c.ready, c.used, c.waited, c.inDraw, c.inDrawMs, c.longestMs, c.known);
        p.ahead->reset();
    }
    p.known.clear();
    p.queue.clear();
    p.entries.clear();
}

void linkAheadStop()
{
    Pool& p = pool();
    std::vector<HANDLE> threads;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        if (p.stop) *p.stop = true;
        p.known.clear();
        p.queue.clear();
        threads.swap(p.threads);
    }
    p.work.notify_all();
    for (const HANDLE t : threads) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
    linkAheadReset();
}

void setPipelineAhead(bf2rhi::PipelineAhead* ahead, std::function<void(const bf2fx::Bytes&, const bf2fx::Bytes&)> prepare)
{
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    p.ahead = ahead;
    p.prepare = std::move(prepare);
}

unsigned linkAheadFinish(unsigned mostMs)
{
    Pool& p = pool();
    std::unique_lock<std::mutex> lock(p.mutex);
    const auto done = [&p] { return p.known.empty() && p.knownBusy == 0; };
    if (!p.ahead || p.threads.empty() || !mostMs || done()) return 0;
    const auto from = std::chrono::steady_clock::now();
    const std::size_t pairs = p.known.size() + p.knownBusy;
    p.hurry = true;
    p.work.notify_all();
    for (const HANDLE t : p.threads) SetThreadPriority(t, THREAD_PRIORITY_NORMAL);      // the frame waits for them
    const bool all = p.knownDone.wait_for(lock, std::chrono::milliseconds(mostMs), done);
    p.hurry = false;
    for (const HANDLE t : p.threads) SetThreadPriority(t, THREAD_PRIORITY_LOWEST);
    const unsigned ms = static_cast<unsigned>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count());
    lock.unlock();
    bf2d9::log("pipelines ahead: the first frame waited %u ms for %u shader pairs that this computer knows%s", ms, static_cast<unsigned>(pairs), all ? "" : " (not all were ready)");
    return ms;
}

unsigned linkAheadWaiting()
{
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    return static_cast<unsigned>(p.known.size() + p.queue.size());
}

void linkAheadPause(bool on) { pool().paused = on; }

} // namespace bf2gfx11
