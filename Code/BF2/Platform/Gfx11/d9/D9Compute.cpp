// [CHOSEN, not recovered] The body of ../EnhancedCompute.h. One thread compiles the shaders and makes their pipelines, both of which can take long; it ends when nothing waits.
#include "D9Compute.h"
#include "D9Device.h"
#include "D9Internal.h"
#include "../EnhancedCompute.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"
#include "../rhi/RhiSixTwin.h"
#include <condition_variable>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <process.h>
#include <string>

namespace bf2d9 {
namespace {

struct Entry {
    enum State { NoCode, Coded, Ready, Failed };
    std::string text;
    State state = NoCode;
    bool told = false;                      // a call that could not run is in the log
    bool six = false, onlyFive = false;     // `code` is shader model 6 (rhi/RhiSixTwin.h); the card took no pipeline of that kind
    std::shared_ptr<const bf2fx::Bytes> code;
    bf2rhi::PipelineRef pipeline;           // of Works::gpu
};

struct Works {
    std::mutex lock;                        // everything below
    std::condition_variable rested;
    std::map<std::string, std::shared_ptr<Entry>> entries;
    bf2rhi::Device* gpu = nullptr;          // the one that draws
    bool running = false;                   // the thread is there
    bool making = false;                    // it makes a pipeline on `gpu` now
};
// Never freed: the thread may still run when the process ends.
Works& works() { static Works* const one = new Works; return *one; }

// Under the lock. The next thing the thread can do.
std::shared_ptr<Entry> nextJob(Works& w, std::string& name)
{
    for (auto& e : w.entries)
        if (e.second->state == Entry::NoCode || (e.second->state == Entry::Coded && w.gpu)) { name = e.first; return e.second; }
    return nullptr;
}

unsigned __stdcall workMain(void*)
{
    Works& w = works();
    std::unique_lock<std::mutex> hold(w.lock);
    std::string name;
    while (const std::shared_ptr<Entry> job = nextJob(w, name)) {      // an entry that computeGiveText replaces meanwhile is finished for nobody
        std::string error;
        if (job->state == Entry::NoCode) {
            bf2gfx11::ComputeSource source;
            source.text = job->text;
            const auto code = std::make_shared<bf2fx::Bytes>();
            const bool ask = !job->onlyFive;
            hold.unlock();
            const bool six = ask && bf2rhi::sixWanted() && bf2rhi::sixSource().compute && bf2rhi::sixSource().compute(source.text, source.entry, source.strict, *code, error);
            const bool good = six || bf2gfx11::compileComputeStored(source, *code, error);
            hold.lock();
            job->six = six;
            job->code = code;
            job->state = good ? Entry::Coded : Entry::Failed;
        } else {
            bf2rhi::Device* const gpu = w.gpu;
            const std::shared_ptr<const bf2fx::Bytes> code = job->code;
            w.making = true;
            hold.unlock();
            const bf2rhi::PipelineRef made = gpu->createTextureComputePipeline(code->data(), code->size());
            if (!made) error = "no pipeline: " + gpu->lastError();
            hold.lock();
            w.making = false;
            if (w.gpu == gpu) {             // computeForget may wait for this
                job->pipeline = made;
                job->onlyFive = job->six && !made;
                job->state = made ? Entry::Ready : job->onlyFive ? Entry::NoCode : Entry::Failed;      // shader model 5 comes next
                if (job->six) std::fprintf(stderr, "bf2sm6: compute shader %s %s\n", name.c_str(), made ? "runs with shader model 6" : "stays on shader model 5: no pipeline");
            }
            w.rested.notify_all();
        }
        if (job->state == Entry::Failed) tellRenderer(("compute shader " + name + " does not run, its pass is drawn as before: " + error.substr(0, 600)).c_str());
    }
    w.running = false;
    return 0;
}

// Under the lock.
void wakeWorker(Works& w)
{
    std::string name;
    if (w.running || !nextJob(w, name)) return;
    // The compiler goes deep into itself with large shaders, so 8 MB as for the other compile threads. It gives way to the game.
    const uintptr_t handle = _beginthreadex(nullptr, 8u << 20, &workMain, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED, nullptr);
    if (!handle) return;                    // the next call tries again
    w.running = true;
    const HANDLE thread = reinterpret_cast<HANDLE>(handle);
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
    ResumeThread(thread);
    CloseHandle(thread);
}

// The texture for a compute shader. `bad`: there is one, but a compute shader cannot have it.
bf2rhi::TextureRef textureFor(IDirect3DBaseTexture9* texture, bool write, bool& bad)
{
    if (!texture) return nullptr;
    BaseTexture* const base = fromInterface(texture);
    const Image* const image = base ? base->image.get() : nullptr;
    const bf2rhi::TextureRef found = image ? image->texture : nullptr;
    if (!found || found->samples > 1 || found->cube || found->depth > 1 || !(found->usage & (write ? bf2rhi::UsageStorage : bf2rhi::UsageSampled))) { bad = true; return nullptr; }
    return found;
}

} // namespace

void computeForget(bf2rhi::Device* gpu)
{
    Works& w = works();
    std::unique_lock<std::mutex> hold(w.lock);
    if (!gpu || w.gpu != gpu) return;
    w.gpu = nullptr;
    w.rested.wait(hold, [&] { return !w.making; });
    for (auto& e : w.entries) {
        e.second->pipeline.reset();
        if (e.second->state == Entry::Ready) e.second->state = Entry::Coded;
    }
}

} // namespace bf2d9

namespace bf2gfx11 {

bool computeAvailable(IDirect3DDevice9* device)
{
    return device && active() && static_cast<bf2d9::Device*>(device)->gpu().supportsTextureCompute();
}

void computeGiveText(const char* name, std::string&& text)
{
    if (!name || !*name || !active()) return;
    bf2d9::Works& w = bf2d9::works();
    std::lock_guard<std::mutex> hold(w.lock);
    std::shared_ptr<bf2d9::Entry>& entry = w.entries[name];
    if (entry && entry->text == text) return;
    entry = std::make_shared<bf2d9::Entry>();
    entry->text = std::move(text);
    bf2d9::wakeWorker(w);
}

bool computeReady(IDirect3DDevice9* device, const char* name)
{
    if (!name || !computeAvailable(device)) return false;
    bf2d9::Works& w = bf2d9::works();
    std::lock_guard<std::mutex> hold(w.lock);
    bf2rhi::Device* const gpu = &static_cast<bf2d9::Device*>(device)->gpu();
    if (!w.gpu) w.gpu = gpu;
    if (w.gpu != gpu) return false;         // a second device beside the one that draws
    bf2d9::wakeWorker(w);
    const auto at = w.entries.find(name);
    return at != w.entries.end() && at->second->state == bf2d9::Entry::Ready;
}

bool compute(IDirect3DDevice9* device, const ComputeCall& call)
{
    if (!computeReady(device, call.name) || bf2d9::contextBound()) return false;
    bf2rhi::PipelineRef pipeline;
    std::shared_ptr<bf2d9::Entry> entry;
    {
        bf2d9::Works& w = bf2d9::works();
        std::lock_guard<std::mutex> hold(w.lock);
        entry = w.entries[call.name];
        pipeline = entry->pipeline;
    }
    if (!pipeline) return false;
    bf2rhi::ComputeTextureBindings b;
    const char* wrong = nullptr;
    bool bad = false, any = false;
    for (uint32_t i = 0; i < bf2rhi::MaxComputeTextures; ++i) b.read[i] = bf2d9::textureFor(call.read[i], false, bad);
    if (bad) wrong = "a texture to read is a cube, a volume, multisampled, or not on the card";
    bad = false;
    for (uint32_t i = 0; i < bf2rhi::MaxComputeImages; ++i) {
        b.write[i] = bf2d9::textureFor(call.write[i], true, bad);
        if (!b.write[i]) continue;
        any = true;
        for (const bf2rhi::TextureRef& read : b.read) if (read == b.write[i]) wrong = "a texture is read and written";
        for (uint32_t j = 0; j < i; ++j) if (b.write[j] == b.write[i]) wrong = "a texture is written in two places";
    }
    if (bad) wrong = "a texture to write was not made with kUsageComputeWrite";
    else if (!any) wrong = "nothing to write";
    for (uint32_t i = 0; i < 2; ++i) {
        b.constants[i] = call.constantSize[i] ? call.constants[i] : nullptr;
        b.constantSize[i] = b.constants[i] ? call.constantSize[i] : 0;
        if (b.constantSize[i] > bf2rhi::MaxComputeBlock) wrong = "more than 2048 bytes of constants";
    }
    for (const uint32_t n : call.groups) if (!n || n > 65535) wrong = "groups outside 1 to 65535";
    if (wrong) {
        if (!entry->told) bf2d9::tellRenderer((std::string("compute shader ") + call.name + ": " + wrong).c_str());
        entry->told = true;
        return false;
    }
    bf2d9::Device* const d = static_cast<bf2d9::Device*>(device);
    D9_DEVICE_LOCK();
    d->commands().dispatchTextures(pipeline, b, call.groups[0], call.groups[1], call.groups[2]);
    return true;
}

} // namespace bf2gfx11
