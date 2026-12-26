// [CHOSEN, not recovered] See ShaderPrecompile.h.
#if defined(BF2_IMAGE_RENDDX9) && defined(_WIN32) && defined(BF2_GFX_DX11)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ShaderPrecompile.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../Core/Mt/MtThread.h"
#include "../../Platform/Gfx11/Switch.h"
#include "../../Platform/Gfx11/d9/LinkAhead.h"
#include "../../Platform/Gfx11/fx/ShaderLater.h"
#include "../../Platform/Gfx11/fx/ShaderPack.h"
#include "../../Platform/Gfx11/fx/Sm5Compiler.h"

#include <d3dcompiler.h>
#include <process.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

// Sources that wait for a thread. A 32-bit game keeps less.
const std::size_t  kMaxQueuedBytes = sizeof(void*) == 8 ? 256u * 1024u * 1024u : 16u * 1024u * 1024u;
const unsigned int kStackBytes     = 8u * 1024u * 1024u; // the HLSL compiler recurses deeply on long expressions

// The include files, read once through the handler of the engine. They do not change during one warm-up: the handler
// builds the names from the mod, the map and the switches, which are fixed at this point.
class IncludeStore
{
public:
    explicit IncludeStore(ID3DXInclude* engine) : m_engine(engine) {}

    // Any thread. Null when the file was not read yet.
    const std::string* find(const char* name) const
    {
        std::lock_guard<std::mutex> guard(m_lock);
        const std::map<std::string, std::string>::const_iterator found = m_files.find(name);
        return found == m_files.end() ? 0 : &found->second;      // a map entry stays where it is
    }
    // Calling thread only.
    const std::string* read(D3D_INCLUDE_TYPE kind, const char* name, LPCVOID parent)
    {
        LPCVOID data = 0;
        UINT size = 0;
        if (!m_engine || FAILED(m_engine->Open(D3DXINCLUDE_TYPE(kind), name, parent, &data, &size)) || !data)
            return 0;
        std::string text(static_cast<const char*>(data), size);
        m_engine->Close(data);
        std::lock_guard<std::mutex> guard(m_lock);
        return &m_files.insert(std::make_pair(std::string(name), std::move(text))).first->second;
    }

private:
    ID3DXInclude* m_engine;
    mutable std::mutex m_lock;            // guards m_files, not the texts: an entry never changes
    std::map<std::string, std::string> m_files;
};

// The include handler of one preprocessor run. `mayRead` is true on the calling thread only.
class IncludeHandler final : public ID3DInclude
{
public:
    IncludeHandler(IncludeStore& store, bool mayRead) : missing(false), m_store(store), m_mayRead(mayRead) {}

    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE kind, LPCSTR name, LPCVOID parent, LPCVOID* data,
                                   UINT* bytes) override
    {
        const std::string* text = m_store.find(name);
        if (!text && m_mayRead)
            text = m_store.read(kind, name, parent);
        if (!text)
        {
            missing = true;
            return E_FAIL;
        }
        *data  = text->data();
        *bytes = static_cast<UINT>(text->size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID) override { return S_OK; }

    bool missing;                         // a file was asked for that is not in the store

private:
    IncludeStore& m_store;
    const bool m_mayRead;
};

// The include handler of the engine as it is, for addNow.
class EngineInclude final : public ID3DInclude
{
public:
    explicit EngineInclude(ID3DXInclude* engine) : m_engine(engine) {}

    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE kind, LPCSTR name, LPCVOID parent, LPCVOID* data, UINT* bytes) override
    {
        return m_engine ? m_engine->Open(D3DXINCLUDE_TYPE(kind), name, parent, data, bytes) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID data) override { return m_engine ? m_engine->Close(data) : E_FAIL; }

private:
    ID3DXInclude* m_engine;
};

typedef std::vector<std::pair<std::string, std::string> > Macros;

Macros copyMacros(const D3DXMACRO* macros)
{
    Macros copy;
    for (const D3DXMACRO* macro = macros; macro && macro->Name; ++macro)
        copy.push_back(std::make_pair(std::string(macro->Name), std::string(macro->Definition ? macro->Definition : "")));
    return copy;
}

// The engine counts the end mark of a text, and nothing behind one is read.
std::size_t textSize(const char* source, std::size_t size)
{
    const void* const end = std::memchr(source, 0, size);
    return end ? static_cast<std::size_t>(static_cast<const char*>(end) - source) : size;
}

// The same steps as preprocess() in Platform/Gfx11/d9/D9EffectCompile.inc. Keep the two alike: the text is the key of the
// shader store, also the source name "effect", which the preprocessor writes into its #line directives.
bool preprocessEffect(const std::string& source, const Macros& macros, ID3DInclude& include, std::string& text)
{
    std::vector<D3D_SHADER_MACRO> list(macros.size() + 1);        // the last one stays empty: the end mark
    for (std::size_t i = 0; i < macros.size(); ++i)
    {
        list[i].Name       = macros[i].first.c_str();
        list[i].Definition = macros[i].second.c_str();
    }
    Microsoft::WRL::ComPtr<ID3DBlob> out, errors;
    const HRESULT hr = D3DPreprocess(source.data(), source.size(), "effect", &list[0], &include, out.GetAddressOf(),
                                     errors.GetAddressOf());
    if (FAILED(hr) || !out)
        return false;
    text.assign(static_cast<const char*>(out->GetBufferPointer()), out->GetBufferSize());
    text.erase(std::remove(text.begin(), text.end(), '\0'), text.end());
    return true;
}

enum BuildAnswer { BuildFailed, BuildDone, BuildBusy };

// Runs on a thread. The backend writes every shader it compiles to the store; the effect itself is not kept.
// BuildBusy: a shader of it is being compiled by another thread (only when `wait` is false). What is ready is in the store.
BuildAnswer buildText(const std::string& text, std::atomic<unsigned int>& linked, bool wait)
{
    bf2gfx11::shaderDoNotWait(!wait);
    try
    {
        bf2gfx11::Sm5Backend backend;
        bf2fx::Description description;
        std::string error;
        if (!bf2fx::build(text, backend, description, error, nullptr) || description.techniques.empty())
            return BuildFailed;
        linked += bf2gfx11::linkEffect(description, backend);
        return BuildDone;
    }
    catch (const bf2gfx11::ShaderBusy&)
    {
        return BuildBusy;
    }
    catch (...)
    {
        return BuildFailed;
    }
}

struct Text
{
    std::string source;                   // until `text` is made from it
    Macros macros;
    std::string text, path;
    unsigned long long rest = 0;          // not 0: only the text is wanted now
    bool again = false;                   // it was put back once: a shader of it was busy

    std::size_t bytes() const { return source.size() + text.size(); }
};

// Reads and extends one list file in the shader store, one entry per line.
void readLines(const char* name, const std::function<void(const std::string&)>& take)
{
    bf2gfx11::storeLines(name, take);
}
void addLine(const char* name, const std::string& line)
{
    std::ofstream file(bf2gfx11::shaderCacheFolder() + "\\" + name, std::ios::app);
    file << line << '\n';
}

unsigned int restThreads()
{
    static const unsigned int count = [] {
        const char* const value = std::getenv("BF2_SHADER_LATER");           // the threads of ShaderLater.h
        return value && *value ? static_cast<unsigned int>((std::min)((std::max)(std::atoi(value), 0), 4)) : 2u;
    }();
    return count;
}

std::string restLine(unsigned long long id)
{
    char text[24];
    std::snprintf(text, sizeof(text), "%016llx", id);
    return text;
}

// The effects left for later. Never destroyed: a thread may still compile while the process ends.
struct Rest
{
    struct Job
    {
        std::string text;
        unsigned long long id;
    };
    std::mutex lock;                      // guards everything here
    std::deque<Job> jobs;
    std::set<std::string> done;           // rest.txt
    bool doneRead;
    unsigned int generation;              // moves with every stop, so that an old thread takes no new job
    unsigned int running, built, failed, fpuControl;
    unsigned int misses;                  // main thread: effects this level load had to build itself
    bool levelRuns;                       // main thread

    Rest() : doneRead(false), generation(0), running(0), built(0), failed(0), fpuControl(0), misses(0), levelRuns(false) {}
    static Rest& get() { static Rest& rest = *new Rest; return rest; }

    void readDone()
    {
        if (doneRead)
            return;
        doneRead = true;
        readLines("rest.txt", [this](const std::string& line) { done.insert(line); });
    }

    static unsigned int __stdcall run(void* argument);

    // `lock` held. The threads take the jobs that wait now.
    void start(unsigned int count, int priority)
    {
        running = 0;
        HMODULE self = 0;                     // the code of this library stays loaded as long as a thread can run in it
        ::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                             reinterpret_cast<LPCSTR>(&Rest::run), &self);
        for (unsigned int i = 0; i < count; ++i)
        {
            const std::uintptr_t handle = ::_beginthreadex(0, kStackBytes, &Rest::run,
                                                           reinterpret_cast<void*>(static_cast<std::uintptr_t>(generation)),
                                                           CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
            if (handle == 0)
                break;
            const HANDLE thread = reinterpret_cast<HANDLE>(handle);
            ::SetThreadPriority(thread, priority);
            ++running;                        // the thread waits for the lock the caller holds
            ::ResumeThread(thread);
            ::CloseHandle(thread);
        }
    }
};

// The effects of BF2 that are not generated permutations, so that nothing names them at a level load: "shaders/rashader" +
// name + ".fx". Found by a first start on six maps, where each of them stopped the game while it was drawn the first time.
const char* const kPlainEffects[] = {
    "bmadditive", "water2d", "waterdistant2d", "watersurrounding2d", "waterhighend3d", "waterdistant3d",
    "watersurrounding3d", "waterbase", "leafpointlight", "trunkstmdetailshadowed", "trunkstmbaseshadowed",
    "leafshadowed", "leafpointlightshadowed", "trunkstmdetail", "trunkstmbase", "leaf", "road", "roaddetailnoblend",
    "roaddetail", "bmzonly", "leafog", "trunkog", "leafogshadowed", "trunkogshadowed"
};

unsigned int __stdcall Rest::run(void* argument)
{
    const unsigned int generation = static_cast<unsigned int>(reinterpret_cast<std::uintptr_t>(argument));
    Rest& rest = get();
#if defined(_M_IX86)
    mt::applyFpuControl(rest.fpuControl, _MCW_PC | _MCW_RC);
#endif
    mt::setThreadName("bf2 shader rest");
    std::atomic<unsigned int> linked(0);
    for (;;)
    {
        Job job;
        {
            std::lock_guard<std::mutex> guard(rest.lock);
            if (rest.generation != generation)
                return 0;
            if (rest.jobs.empty())
            {
                if (--rest.running != 0)
                    return 0;
                std::fprintf(stderr, "[shader rest] all done: %u effects built, %u failed\n", rest.built, rest.failed);
                std::fflush(stderr);
                break;
            }
            job.text.swap(rest.jobs.front().text);
            job.id = rest.jobs.front().id;
            rest.jobs.pop_front();
        }
        const BuildAnswer answer = buildText(job.text, linked, true);
        if (answer == BuildDone)
            bf2gfx11::noteEffectBuilt(job.text);
        // A failed one is done too: the store knows its bad shaders, and whoever asks for the effect gets the message.
        std::lock_guard<std::mutex> guard(rest.lock);
        ++(answer == BuildDone ? rest.built : rest.failed);
        const std::string line = restLine(job.id);
        if (rest.done.insert(line).second)
            addLine("rest.txt", line);
    }
    bf2gfx11::shaderLaterStart();         // BF2_SHADER_QUICK=3: what the optimiser has not seen yet
    return 0;
}

} // anonymous namespace

struct ShaderPrecompile::Pool
{
    Pool(ID3DXInclude* engine, const Writer& write)
        : include(engine), writer(write), queuedBytes(0), open(0), closing(false), fpuControl(mt::currentFpuControl()), built(0),
          dropped(0), linked(0), putBack(0), known(0), lastPump(::GetTickCount()), started(lastPump), lastReport(lastPump),
          compiledBefore(static_cast<unsigned int>(bf2gfx11::compileCounts().compiled))
    {
    }

    static unsigned int __stdcall run(void* argument)
    {
        Pool& pool = *static_cast<Pool*>(argument);
#if defined(_M_IX86)
        mt::applyFpuControl(pool.fpuControl, _MCW_PC | _MCW_RC);   // the builder folds constants as the main thread does
#endif
        mt::setThreadName("bf2 shader compile");
        for (;;)
        {
            Text job;
            {
                std::unique_lock<std::mutex> guard(pool.lock);
                while (pool.texts.empty() && !pool.closing)
                    pool.work.wait(guard);
                if (pool.texts.empty())
                    return 0;
                job = std::move(pool.texts.front());
                pool.texts.pop_front();
                pool.queuedBytes -= job.bytes();
            }
            pool.room.notify_one();
            if (job.text.empty())
            {
                IncludeHandler handler(pool.include, false);
                if (!preprocessEffect(job.source, job.macros, handler, job.text))
                {
                    if (handler.missing)
                        pool.give(pool.asked, job);
                    else
                    {
                        ++pool.dropped;
                        pool.close();
                    }
                    continue;
                }
                std::string().swap(job.source);
            }
            if (bf2gfx11::effectBuilt(job.text))     // the pack of the mod, or an earlier start with other settings
            {
                ++pool.known;
                if (!job.path.empty())
                    pool.give(pool.finished, job);
                pool.close();
                continue;
            }
            if (job.rest != 0)
            {
                pool.give(pool.later, job);
                pool.close();
                continue;
            }
            // Permutations that stand next to each other share most of their shaders, so the threads kept waiting for one another. An effect with a busy shader goes to the end of the
            // queue once; by then the shader is in the store.
            const BuildAnswer answer = buildText(job.text, pool.linked, job.again);
            if (answer == BuildBusy)
            {
                ++pool.putBack;
                job.again = true;
                pool.queue(job);
                continue;
            }
            if (answer == BuildFailed)
                ++pool.dropped;
            else
            {
                ++pool.built;
                bf2gfx11::noteEffectBuilt(job.text);
                if (!job.path.empty())
                    pool.give(pool.finished, job);
            }
            pool.close();
        }
    }

    // Any thread: `job` waits for a thread.
    void queue(Text& job)
    {
        {
            std::lock_guard<std::mutex> guard(lock);
            queuedBytes += job.bytes();
            texts.push_back(std::move(job));
        }
        work.notify_one();
    }
    // A thread: `job` waits for the calling thread.
    void give(std::deque<Text>& list, Text& job)
    {
        std::lock_guard<std::mutex> guard(lock);
        list.push_back(std::move(job));
        if (&list == &asked)
            answer.notify_one();
    }
    // One effect needs nothing any more.
    void close()
    {
        std::lock_guard<std::mutex> guard(lock);
        if (--open == 0)
            answer.notify_one();
    }

    // Calling thread: writes the effects that are finished, and marks the thread as alive as the warm-up loop does (no
    // message is removed or dispatched).
    void serve()
    {
        std::deque<Text> ready, reads;
        {
            std::lock_guard<std::mutex> guard(lock);
            ready.swap(finished);
            reads.swap(asked);
        }
        for (std::size_t i = 0; i < reads.size(); ++i)
        {
            IncludeHandler handler(include, true);
            if (preprocessEffect(reads[i].source, reads[i].macros, handler, reads[i].text))
            {
                std::string().swap(reads[i].source);
                queue(reads[i]);
                continue;
            }
            ++dropped;
            close();
        }
        for (std::size_t i = 0; i < ready.size(); ++i)
        {
            std::string effect(bf2gfx11::kEffectEnvelope, sizeof(bf2gfx11::kEffectEnvelope));
            effect += ready[i].text;
            writer(ready[i].path, effect);
        }
        const DWORD now = ::GetTickCount();
        if (progress && now - lastProgress >= 100u)
        {
            unsigned int left;
            {
                std::lock_guard<std::mutex> guard(lock);
                left = open;
            }
            progress(left);
            lastProgress = ::GetTickCount();
        }
        if (now - lastPump < 500u)
            return;
        MSG message;
        ::PeekMessageA(&message, 0, 0, 0, PM_NOREMOVE);
        lastPump = now;
        // The first start with new shader files takes minutes and shows nothing. Without this line it cannot be told from a game that hangs.
        if (now - lastReport < 10000u)
            return;
        lastReport = now;
        unsigned int waiting;
        {
            std::lock_guard<std::mutex> guard(lock);
            waiting = open;
        }
        ::renddx9abi::logf("[WARMUP] compiling: %u effect(s) ready, %u waiting, %u shaders compiled, %lu s", built + known, waiting,
                           bf2gfx11::compileCounts().compiled - compiledBefore, (now - started) / 1000u);
    }

    IncludeStore include;
    Writer writer;                        // calling thread only
    Progress progress;                    // calling thread only
    DWORD lastProgress = 0;
    std::mutex lock;                      // guards the lists, queuedBytes, open and closing
    std::condition_variable work, room, answer;
    std::deque<Text> texts;               // for the threads
    std::deque<Text> asked, finished;     // for the calling thread: to preprocess; to write
    std::deque<Text> later;               // for restStart
    std::size_t queuedBytes;
    unsigned int open;                    // effects that a thread or the calling thread still has work with
    bool closing;
    unsigned int fpuControl;
    std::atomic<unsigned int> built, dropped, linked, putBack, known;
    std::vector<HANDLE> threads;          // calling thread only
    DWORD lastPump, started, lastReport;
    unsigned int compiledBefore;
};

unsigned int ShaderPrecompile::threadCount()
{
    return bf2gfx11::active() ? bf2gfx11::shaderThreads() : 0u;
}

ShaderPrecompile::ShaderPrecompile(unsigned int threads, ID3DXInclude* include, const Writer& writer, const Progress& progress)
    : m_pool(new Pool(include, writer))
{
    m_pool->progress = progress;
    m_pool->threads.reserve(threads);     // so that no thread is started that finish() does not know
    for (unsigned int i = 0; i < threads; ++i)
    {
        const std::uintptr_t handle = ::_beginthreadex(0, kStackBytes, &Pool::run, m_pool,
                                                       CREATE_SUSPENDED | STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
        if (handle == 0)
            break;                        // go on with the threads that did start
        const HANDLE thread = reinterpret_cast<HANDLE>(handle);
        ::SetThreadPriority(thread, THREAD_PRIORITY_LOWEST);
        ::ResumeThread(thread);
        m_pool->threads.push_back(thread);
    }
}

ShaderPrecompile::~ShaderPrecompile()
{
    finish();
    delete m_pool;
}

void ShaderPrecompile::add(const char* source, std::size_t size, const D3DXMACRO* macros, const std::string& path,
                           unsigned long long rest)
{
    Pool& pool = *m_pool;
    if (pool.threads.empty())
        return;
    size = textSize(source, size);
    Text job;
    job.source.assign(source, size);
    job.macros = copyMacros(macros);
    job.path = path;
    job.rest = rest;
    {
        std::unique_lock<std::mutex> guard(pool.lock);
        ++pool.open;
        while (!pool.texts.empty() && pool.queuedBytes + size > kMaxQueuedBytes)
        {
            pool.room.wait_for(guard, std::chrono::milliseconds(100));
            guard.unlock();
            pool.serve();
            guard.lock();
        }
    }
    pool.queue(job);
    pool.serve();
}

bool ShaderPrecompile::addNow(const char* source, std::size_t size, const D3DXMACRO* macros, ID3DXInclude* include)
{
    Pool& pool = *m_pool;
    if (pool.threads.empty())
        return false;
    EngineInclude handler(include);
    Text job;
    if (!preprocessEffect(std::string(source, textSize(source, size)), copyMacros(macros), handler, job.text) || job.text.empty())
        return false;
    {
        std::unique_lock<std::mutex> guard(pool.lock);
        ++pool.open;
        while (!pool.texts.empty() && pool.queuedBytes + job.bytes() > kMaxQueuedBytes)
        {
            pool.room.wait_for(guard, std::chrono::milliseconds(100));
            guard.unlock();
            pool.serve();
            guard.lock();
        }
    }
    pool.queue(job);
    pool.serve();
    return true;
}

void ShaderPrecompile::finish()
{
    Pool& pool = *m_pool;
    while (!pool.threads.empty())
    {
        pool.serve();
        std::unique_lock<std::mutex> guard(pool.lock);
        if (pool.open == 0)
            break;
        if (pool.asked.empty())
            pool.answer.wait_for(guard, std::chrono::milliseconds(100));
    }
    {
        std::lock_guard<std::mutex> guard(pool.lock);
        pool.closing = true;
    }
    pool.work.notify_all();
    for (std::size_t i = 0; i < pool.threads.size(); ++i)
    {
        ::WaitForSingleObject(pool.threads[i], INFINITE);      // it has no work any more
        ::CloseHandle(pool.threads[i]);
    }
    pool.threads.clear();
    pool.serve();
}

bool ShaderPrecompile::firstOnly()
{
    static const bool wanted = [] {
        const char* const value = std::getenv("BF2_SHADER_FIRST");
        return sizeof(void*) == 8 && value && std::atoi(value) == 2;      // the texts that wait need up to 100 MB
    }();
    return wanted && restThreads() != 0 && threadCount() != 0 && !bf2gfx11::makesShaderPack();
}

namespace {
std::mutex g_usedLock;
}

std::set<std::string> ShaderPrecompile::used()
{
    std::set<std::string> names;
    if (threadCount() == 0)
        return names;
    std::lock_guard<std::mutex> guard(g_usedLock);
    readLines("used.txt", [&names](const std::string& line) { names.insert(line); });
    return names;
}

void ShaderPrecompile::noteUsed(const std::string& name)
{
    static std::set<std::string> known;       // under g_usedLock
    static bool read = false;
    if (threadCount() == 0)
        return;
    std::lock_guard<std::mutex> guard(g_usedLock);
    if (!read)
    {
        read = true;
        readLines("used.txt", [](const std::string& line) { known.insert(line); });
    }
    if (known.insert(name).second)
        addLine("used.txt", name);
}

unsigned long long ShaderPrecompile::restId(const std::string& path, unsigned long long content)
{
    // The two switches that decide which shaders an effect gets in the store.
    const char* const quick = std::getenv("BF2_SHADER_QUICK");
    const char* const share = std::getenv("BF2_SHADER_SHARE");
    const std::string text = path + "|" + restLine(content) + "|" + (quick ? quick : "3") + "|" + (share ? share : "");
    unsigned long long hash = 14695981039346656037ull;
    for (std::size_t i = 0; i < text.size(); ++i)
        hash = (hash ^ static_cast<unsigned char>(text[i])) * 1099511628211ull;
    return hash != 0 ? hash : 1;
}

bool ShaderPrecompile::restDone(unsigned long long id)
{
    Rest& rest = Rest::get();
    std::lock_guard<std::mutex> guard(rest.lock);
    rest.readDone();
    return rest.done.count(restLine(id)) != 0;
}

unsigned int ShaderPrecompile::restStart()
{
    Pool& pool = *m_pool;                     // its threads have ended
    if (pool.later.empty())
        return 0;
    Rest& rest = Rest::get();
    std::lock_guard<std::mutex> guard(rest.lock);
    ++rest.generation;
    rest.jobs.clear();
    rest.readDone();
    for (std::size_t i = 0; i < pool.later.size(); ++i)
    {
        rest.jobs.push_back(Rest::Job());
        rest.jobs.back().text.swap(pool.later[i].text);
        rest.jobs.back().id = pool.later[i].rest;
    }
    pool.later.clear();
    rest.built = rest.failed = 0;
    rest.fpuControl = pool.fpuControl;
    rest.misses = 0;
    rest.levelRuns = false;
    rest.start(restThreads(), THREAD_PRIORITY_IDLE);
    return static_cast<unsigned int>(rest.jobs.size());
}

void ShaderPrecompile::restLevelRuns()
{
    Rest::get().levelRuns = true;
}

unsigned int ShaderPrecompile::restMiss()
{
    static const unsigned int kEnough = 8;    // a level that used.txt knows has none; each costs the loading screen up to a second or two
    Rest& rest = Rest::get();
    if (rest.levelRuns || ++rest.misses != kEnough)
        return 0;
    std::size_t left = 0;
    {
        std::lock_guard<std::mutex> guard(rest.lock);
        left = rest.jobs.size();
        if (left == 0)
            return 0;
        ++rest.generation;                    // the idle threads end after the effect they work on
        rest.start(threadCount(), THREAD_PRIORITY_LOWEST);
    }
    DWORD lastPump = ::GetTickCount();
    for (;;)
    {
        {
            std::lock_guard<std::mutex> guard(rest.lock);
            if (rest.running == 0)
                break;
        }
        ::Sleep(20);
        const DWORD now = ::GetTickCount();
        if (now - lastPump < 500u)
            continue;
        MSG message;                          // the window keeps answering, as in Pool::serve
        ::PeekMessageA(&message, 0, 0, 0, PM_NOREMOVE);
        lastPump = now;
    }
    return static_cast<unsigned int>(left);
}

void ShaderPrecompile::restStop()
{
    Rest& rest = Rest::get();
    std::lock_guard<std::mutex> guard(rest.lock);
    ++rest.generation;
    rest.jobs.clear();
    rest.running = 0;
}

unsigned int ShaderPrecompile::built() const { return m_pool->built; }
unsigned int ShaderPrecompile::dropped() const { return m_pool->dropped; }
unsigned int ShaderPrecompile::linked() const { return m_pool->linked; }
unsigned int ShaderPrecompile::putBack() const { return m_pool->putBack; }
unsigned int ShaderPrecompile::known() const { return m_pool->known; }

std::vector<std::string> ShaderPrecompile::remembered()
{
    std::vector<std::string> names;
    if (threadCount() == 0)
        return names;
    readLines("effects.txt", [&names](const std::string& line) { names.push_back(line); });
    for (const char* const plain : kPlainEffects)
    {
        const std::string name = std::string("shaders/rashader") + plain + ".fx";
        if (std::find(names.begin(), names.end(), name) == names.end())
            names.push_back(name);
    }
    return names;
}

void ShaderPrecompile::remember(const std::string& name)
{
    if (threadCount() == 0)
        return;
    const std::vector<std::string> names = remembered();
    if (std::find(names.begin(), names.end(), name) != names.end())
        return;
    addLine("effects.txt", name);
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
