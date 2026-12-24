// [CHOSEN, not recovered] See ShaderPrecompile.h.
#if defined(BF2_IMAGE_RENDDX9) && defined(_WIN32) && defined(BF2_GFX_DX11)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ShaderPrecompile.h"
#include "../../Core/Mt/MtThread.h"
#include "../../Platform/Gfx11/Switch.h"
#include "../../Platform/Gfx11/d9/LinkAhead.h"
#include "../../Platform/Gfx11/fx/Sm5Compiler.h"

#include <d3dcompiler.h>
#include <process.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

// Texts that wait for a thread. A full warm-up has about 110 MB of them; a 32-bit game keeps less.
const std::size_t  kMaxQueuedBytes = sizeof(void*) == 8 ? 256u * 1024u * 1024u : 16u * 1024u * 1024u;
const unsigned int kStackBytes     = 8u * 1024u * 1024u; // the HLSL compiler recurses deeply on long expressions

// The include files, read once through the handler of the engine. They do not change during one warm-up: the handler
// builds the names from the mod, the map and the switches, which are fixed at this point.
class IncludeStore final : public ID3DInclude
{
public:
    explicit IncludeStore(ID3DXInclude* engine) : m_engine(engine) {}

    HRESULT STDMETHODCALLTYPE Open(D3D_INCLUDE_TYPE kind, LPCSTR name, LPCVOID parent, LPCVOID* data,
                                   UINT* bytes) override
    {
        std::map<std::string, std::string>::iterator found = m_files.find(name);
        if (found == m_files.end())
        {
            LPCVOID read = 0;
            UINT size = 0;
            if (!m_engine || FAILED(m_engine->Open(D3DXINCLUDE_TYPE(kind), name, parent, &read, &size)) || !read)
                return E_FAIL;
            found = m_files.insert(std::make_pair(std::string(name),
                                                  std::string(static_cast<const char*>(read), size))).first;
            m_engine->Close(read);
        }
        *data  = found->second.data();                    // a map entry stays where it is
        *bytes = static_cast<UINT>(found->second.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Close(LPCVOID) override { return S_OK; }

private:
    ID3DXInclude* m_engine;
    std::map<std::string, std::string> m_files;
};

// The same steps as preprocess() in Platform/Gfx11/d9/D9EffectCompile.inc. Keep the two alike: the text is the key of the
// shader store, also the source name "effect", which the preprocessor writes into its #line directives.
bool preprocessEffect(const char* source, std::size_t size, const D3DXMACRO* macros, ID3DInclude& include,
                      std::string& text)
{
    static_assert(sizeof(D3DXMACRO) == sizeof(D3D_SHADER_MACRO), "macro layout");
    if (const void* const end = std::memchr(source, 0, size))
        size = static_cast<std::size_t>(static_cast<const char*>(end) - source);
    Microsoft::WRL::ComPtr<ID3DBlob> out, errors;
    const HRESULT hr = D3DPreprocess(source, size, "effect", reinterpret_cast<const D3D_SHADER_MACRO*>(macros),
                                     &include, out.GetAddressOf(), errors.GetAddressOf());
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
    std::string text, path;
    bool again = false;                   // it was put back once: a shader of it was busy
};

// The effects of BF2 that are not generated permutations, so that nothing names them at a level load: "shaders/rashader" +
// name + ".fx". Found by a first start on six maps, where each of them stopped the game while it was drawn the first time.
const char* const kPlainEffects[] = {
    "bmadditive", "water2d", "waterdistant2d", "watersurrounding2d", "waterhighend3d", "waterdistant3d",
    "watersurrounding3d", "waterbase", "leafpointlight", "trunkstmdetailshadowed", "trunkstmbaseshadowed",
    "leafshadowed", "leafpointlightshadowed", "trunkstmdetail", "trunkstmbase", "leaf", "road", "roaddetailnoblend",
    "roaddetail", "bmzonly", "leafog", "trunkog", "leafogshadowed", "trunkogshadowed"
};

} // anonymous namespace

struct ShaderPrecompile::Pool
{
    Pool(ID3DXInclude* engine, const Writer& write)
        : include(engine), writer(write), queuedBytes(0), closing(false), fpuControl(mt::currentFpuControl()), built(0),
          dropped(0), linked(0), putBack(0), lastPump(::GetTickCount())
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
                job.text.swap(pool.texts.front().text);
                job.path.swap(pool.texts.front().path);
                job.again = pool.texts.front().again;
                pool.texts.pop_front();
                pool.queuedBytes -= job.text.size();
            }
            pool.room.notify_one();
            // Permutations that stand next to each other share most of their shaders, so the threads kept waiting for one another. An effect with a busy shader goes to the end of the
            // queue once; by then the shader is in the store.
            const BuildAnswer answer = buildText(job.text, pool.linked, job.again);
            if (answer == BuildBusy)
            {
                ++pool.putBack;
                std::lock_guard<std::mutex> guard(pool.lock);
                pool.texts.push_back(Text());
                pool.queuedBytes += job.text.size();
                pool.texts.back().text.swap(job.text);
                pool.texts.back().path.swap(job.path);
                pool.texts.back().again = true;
                continue;
            }
            if (answer == BuildFailed)
            {
                ++pool.dropped;
                continue;
            }
            ++pool.built;
            if (job.path.empty())
                continue;
            try
            {
                std::lock_guard<std::mutex> guard(pool.lock);
                pool.finished.push_back(Text());
                pool.finished.back().text.swap(job.text);
                pool.finished.back().path.swap(job.path);
            }
            catch (...) {}                // no memory for the entry: the loop of the warm-up writes the file
        }
    }

    // Calling thread: writes the effects that are finished, and marks the thread as alive as the warm-up loop does (no
    // message is removed or dispatched).
    void serve()
    {
        std::deque<Text> ready;
        {
            std::lock_guard<std::mutex> guard(lock);
            ready.swap(finished);
        }
        for (std::size_t i = 0; i < ready.size(); ++i)
        {
            std::string effect(bf2gfx11::kEffectEnvelope, sizeof(bf2gfx11::kEffectEnvelope));
            effect += ready[i].text;
            writer(ready[i].path, effect);
        }
        const DWORD now = ::GetTickCount();
        if (now - lastPump < 500u)
            return;
        MSG message;
        ::PeekMessageA(&message, 0, 0, 0, PM_NOREMOVE);
        lastPump = now;
    }

    IncludeStore include;                 // calling thread only
    Writer writer;                        // calling thread only
    std::mutex lock;                      // guards texts, queuedBytes, finished and closing
    std::condition_variable work, room;
    std::deque<Text> texts, finished;
    std::size_t queuedBytes;
    bool closing;
    unsigned int fpuControl;
    std::atomic<unsigned int> built, dropped, linked, putBack;
    std::vector<HANDLE> threads;          // calling thread only
    DWORD lastPump;
};

unsigned int ShaderPrecompile::threadCount()
{
    return bf2gfx11::active() ? bf2gfx11::shaderThreads() : 0u;
}

ShaderPrecompile::ShaderPrecompile(unsigned int threads, ID3DXInclude* include, const Writer& writer)
    : m_pool(new Pool(include, writer))
{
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

void ShaderPrecompile::add(const char* source, std::size_t size, const D3DXMACRO* macros, const std::string& path)
{
    Pool& pool = *m_pool;
    if (pool.threads.empty())
        return;
    Text job;
    job.path = path;
    if (!preprocessEffect(source, size, macros, pool.include, job.text))
    {
        ++pool.dropped;
        return;
    }
    {
        std::unique_lock<std::mutex> guard(pool.lock);
        while (!pool.texts.empty() && pool.queuedBytes + job.text.size() > kMaxQueuedBytes)
        {
            pool.room.wait_for(guard, std::chrono::milliseconds(100));
            guard.unlock();
            pool.serve();
            guard.lock();
        }
        const std::size_t bytes = job.text.size();
        pool.texts.push_back(Text());
        pool.texts.back().text.swap(job.text);
        pool.texts.back().path.swap(job.path);
        pool.queuedBytes += bytes;
    }
    pool.work.notify_one();
    pool.serve();
}

void ShaderPrecompile::finish()
{
    Pool& pool = *m_pool;
    {
        std::lock_guard<std::mutex> guard(pool.lock);
        pool.closing = true;
    }
    pool.work.notify_all();
    for (std::size_t i = 0; i < pool.threads.size(); ++i)
    {
        while (::WaitForSingleObject(pool.threads[i], 100) == WAIT_TIMEOUT)
            pool.serve();
        ::CloseHandle(pool.threads[i]);
    }
    pool.threads.clear();
    pool.serve();
}

unsigned int ShaderPrecompile::built() const { return m_pool->built; }
unsigned int ShaderPrecompile::dropped() const { return m_pool->dropped; }
unsigned int ShaderPrecompile::linked() const { return m_pool->linked; }
unsigned int ShaderPrecompile::putBack() const { return m_pool->putBack; }

std::vector<std::string> ShaderPrecompile::remembered()
{
    std::vector<std::string> names;
    if (threadCount() == 0)
        return names;
    std::ifstream file(bf2gfx11::shaderCacheFolder() + "\\effects.txt");
    std::string line;
    while (std::getline(file, line))
    {
        if (!line.empty() && line[line.size() - 1] == '\r')
            line.erase(line.size() - 1);
        if (!line.empty())
            names.push_back(line);
    }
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
    std::ofstream file(bf2gfx11::shaderCacheFolder() + "\\effects.txt", std::ios::app);
    file << name << '\n';
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
