// [CHOSEN, not recovered] See LinkAhead.h.
#include "D9Device.h"
#include "LinkAhead.h"
#include "D9Internal.h"
#include <algorithm>
#include <atomic>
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
        std::ifstream file(path());
        std::string line, function;
        while (std::getline(file, line)) {
            std::istringstream words(line);
            Post post;
            if (words >> function >> post.first >> post.second && post.first <= 8 && post.second <= 4)
                byFunction[function].insert(post);
        }
    }
    // For a function that was never drawn: what most functions are drawn with.
    std::vector<Post> usual() const
    {
        std::map<Post, unsigned> count;
        for (const auto& f : byFunction) for (const Post& p : f.second) ++count[p];
        std::vector<std::pair<unsigned, Post>> order;
        for (const auto& c : count) order.push_back({ c.second, c.first });
        std::sort(order.rbegin(), order.rend());
        std::vector<Post> out;
        for (std::size_t i = 0; i < order.size() && i < 2; ++i) out.push_back(order[i].second);
        return out;
    }
};
Book& book() { static Book& b = *new Book; return b; }   // never destroyed: threads may still run when the process ends

const std::string& functionName(const PixelSource& source)
{
    static const std::string& asmName = *new std::string("asm");
    return source.job.function.empty() ? asmName : source.job.function;
}

// ---- pairs of an effect

// Calls use(vertex byte code, pixel byte code) once for each pair a pass binds. A pass that picks its shaders at run time is left out.
template<class F> void eachPair(const bf2fx::Description& effect, F use)
{
    const auto find = [&](uint32_t object) -> const bf2fx::Shader* {
        for (const bf2fx::Shader& s : effect.shaders)
            if (s.object == object) return s.selectorKind || s.bytecode.empty() ? nullptr : &s;
        return nullptr;
    };
    std::set<std::pair<const bf2fx::Shader*, const bf2fx::Shader*>> seen;
    for (const auto& technique : effect.techniques)
        for (const auto& pass : technique.passes) {
            const bf2fx::Shader *vertex = nullptr, *pixel = nullptr;
            for (const auto& state : pass.states) {
                if ((state.id != 146 && state.id != 147) || !state.value.expression.empty() || state.value.words.empty()) continue;
                (state.id == 146 ? vertex : pixel) = find(state.value.words[0]);   // VERTEXSHADER, PIXELSHADER
            }
            if (vertex && pixel && vertex->stage == bf2fx::VertexShader && pixel->stage == bf2fx::PixelShader &&
                seen.insert({ vertex, pixel }).second)
                use(vertex->bytecode, pixel->bytecode);
        }
}

// ---- threads

struct Entry {
    std::shared_ptr<const PixelSource> source;   // keeps the address in the key in use
    std::vector<Varying> outputs;
    PostProcess post;
    bool ready = false;
    std::shared_ptr<const bf2fx::Bytes> code;
};
using Key = std::tuple<const PixelSource*, std::string, uint32_t>;

struct Pool {
    std::mutex mutex;                            // guards all below but the counters
    std::condition_variable work;
    std::map<Key, std::shared_ptr<Entry>> entries;
    std::deque<Key> queue;
    std::vector<HANDLE> threads;
    std::shared_ptr<bool> stop;                  // one flag per set of threads, so that a new set cannot revive an old one
    std::atomic<bool> paused{false};
    std::atomic<unsigned> used{0}, late{0}, failed{0};

    void run(const std::shared_ptr<bool> stop)
    {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;) {
            work.wait(lock, [&] { return *stop || !queue.empty(); });
            if (*stop) return;
            const Key key = queue.front();
            queue.pop_front();
            const auto found = entries.find(key);
            if (found == entries.end() || found->second->ready) continue;   // a draw was faster
            const std::shared_ptr<Entry> entry = found->second;
            lock.unlock();
            const auto code = std::make_shared<bf2fx::Bytes>();
            std::string error;
            bool ok = false;
            try { ok = linkPixelShader(*entry->source, entry->outputs, entry->post, *code, error); }
            catch (...) {}                       // out of memory: the draw tries again and reports
            lock.lock();
            const auto again = entries.find(key);
            if (again == entries.end() || again->second != entry) continue;
            if (ok) { entry->code = code; entry->ready = true; }
            else { entries.erase(again); ++failed; }
        }
    }
    struct Start { Pool* pool; std::shared_ptr<bool> stop; };
    static unsigned __stdcall entry(void* argument)
    {
        const std::unique_ptr<Start> start(static_cast<Start*>(argument));
        start->pool->run(start->stop);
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
        const unsigned count = (std::max)(1u, shaderThreads() / 2);
        threads.reserve(count);
        for (unsigned i = 0; i < count; ++i) {
            std::unique_ptr<Start> argument(new Start{ this, stop });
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

Key keyOf(const PixelSource* source, const std::string& layout, const PostProcess& post)
{
    return Key(source, layout, post.alphaFunc * 16 + post.fog);
}

} // namespace

unsigned shaderThreads()
{
    static const unsigned wanted = [] {
        const char* const value = std::getenv("BF2_SHADER_THREADS");
        if (value && *value) return static_cast<unsigned>((std::min)((std::max)(std::atoi(value), 0), static_cast<int>(kMaxThreads)));
        return (std::min)((std::max)(std::thread::hardware_concurrency() / 4, 1u), kMaxThreads);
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

std::vector<PostProcess> learnedLinks(const PixelSource& source)
{
    Book& b = book();
    std::vector<PostProcess> out;
    std::lock_guard<std::mutex> lock(b.mutex);
    b.load();
    const auto found = b.byFunction.find(functionName(source));
    const auto add = [&](const Post& p) { PostProcess post; post.alphaFunc = p.first; post.fog = p.second; out.push_back(post); };
    if (found != b.byFunction.end()) for (const Post& p : found->second) add(p);
    else for (const Post& p : b.usual()) add(p);
    return out;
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
    eachPair(effect, [&](const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel) {
        const std::shared_ptr<const PixelSource> source = sources.source(pixel);
        std::vector<Varying> outputs;
        std::string error;
        if (!source || !vertexOutputs(vertex, outputs, error)) return;
        for (const PostProcess& post : learnedLinks(*source)) {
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
    eachPair(effect, [&](const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel) {
        bf2fx::Bytes code;
        std::shared_ptr<const PixelSource> source;
        std::vector<Varying> outputs;
        std::string error;
        // the source the pixel shader object got: the draw asks with that one
        if (!bf2d9::findCompiled(reinterpret_cast<const DWORD*>(pixel.data()), code, source) || !source ||
            !vertexOutputs(vertex, outputs, error)) return;
        const std::vector<PostProcess> posts = learnedLinks(*source);
        if (posts.empty()) return;
        const std::string layout = layoutText(outputs);
        std::lock_guard<std::mutex> lock(p.mutex);
        for (const PostProcess& post : posts) {
            if (p.entries.size() >= kMaxEntries) return;
            const Key key = keyOf(source.get(), layout, post);
            std::shared_ptr<Entry>& entry = p.entries[key];
            if (entry) continue;
            entry = std::make_shared<Entry>();
            entry->source = source;
            entry->outputs = outputs;
            entry->post = post;
            p.queue.push_back(key);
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

void linkAheadReset()
{
    Pool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.used || p.late)
        bf2d9::log("shader links since the last level: %u ready before the draw, %u made in the draw, %u failed ahead",
                   p.used.load(), p.late.load(), p.failed.load());
    p.used = 0; p.late = 0; p.failed = 0;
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
        p.queue.clear();
        threads.swap(p.threads);
    }
    p.work.notify_all();
    for (const HANDLE t : threads) { WaitForSingleObject(t, INFINITE); CloseHandle(t); }
    linkAheadReset();
}

void linkAheadPause(bool on) { pool().paused = on; }

} // namespace bf2gfx11
