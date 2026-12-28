// [CHOSEN, not recovered] See D9Upscale.h.
#include "D9CoarseShading.h"
#include "D9Device.h"
#include "D9Internal.h"
#include "D9Upscale.h"
#include "../Switch.h"
#include "../fx/Sm5Compiler.h"
#include "../upscale/Fsr3.h"
#include "../upscale/Fsr4.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <process.h>
#include <string>

namespace bf2d9 {
namespace {

// The compiled shaders. They stay through a lost device. The thread that makes them holds its own reference.
struct Shaders {
    enum State { Working, Ready, Failed };
    std::atomic<int> state{ Working };
    std::string error;                          // written before Failed
    bf2gfx11::fsr3::Code code;                  // written before Ready
};
std::shared_ptr<Shaders> g_shaders;             // draw thread

// What lives from frame to frame. Draw thread only.
struct Upscaler {
    bf2rhi::Device* gpu = nullptr;              // the one that made the rest; only compared
    bool failed = false;
    bf2gfx11::fsr3::Pipelines pipelines;
    std::unique_ptr<bf2gfx11::fsr3::Upscaler> fsr;
    std::unique_ptr<bf2gfx11::fsr4::Upscaler> library;      // FSR 4.1, when the player has put AMD's library beside the game
};
Upscaler g_up;

void say(const char* text) { bf2gfx11::upscaleTell(text); }

void forget(bool again)
{
    bf2rhi::Device* const gpu = g_up.gpu;
    const bool failed = g_up.failed && !again;
    bf2gfx11::fsr3::Pipelines pipelines;
    if (!again) pipelines = std::move(g_up.pipelines);      // they are small and belong to no size. Without them FSR would not be ready for some frames
    g_up = Upscaler();                          // the backend keeps what the card still uses
    g_up.pipelines = std::move(pipelines);
    g_up.gpu = gpu;
    g_up.failed = failed;
}

Image* imageOf(IDirect3DBaseTexture9* texture)
{
    BaseTexture* const base = texture ? fromInterface(texture) : nullptr;
    Image* const image = base ? base->image.get() : nullptr;
    return image && image->texture && image->texture->samples == 1 && image->faces == 1 ? image : nullptr;
}

bool fail(const char* text)
{
    say((std::string("FSR does not draw: ") + text).c_str());
    g_up.failed = true;
    return false;
}

bool runFsr(IDirect3DDevice9* device, const bf2gfx11::UpscaleInput& input)
{
    Device* const d = static_cast<Device*>(device);
    Image* const color = imageOf(input.color);
    Image* const depth = imageOf(input.depth);
    Image* const motion = imageOf(input.motion);
    Image* const mask = imageOf(input.mask);
    Image* const output = imageOf(input.output);
    if (!color || !depth || !motion || !output || output->texture->format != bf2rhi::Format::RGBA16F) return fail("a picture for FSR has the wrong format");
    bf2gfx11::fsr3::Input in;
    in.width = output->texture->width;
    in.height = output->texture->height;
    in.color = color->texture;
    in.depth = depth->texture;
    in.motion = motion->texture;
    if (mask) in.mask = mask->texture;
    for (int i = 0; i < 2; ++i) in.jitter[i] = input.jitter[i];
    in.nearPlane = input.nearPlane;
    in.farPlane = input.farPlane;
    in.tangentY = input.tangentY;
    in.milliseconds = input.milliseconds;
    in.sharpness = input.sharpness;
    in.reset = input.reset;
    in.hdr = input.hdr;
    D9_DEVICE_LOCK();
    const bf2rhi::Region all;
    // The old pictures of the two are not the same, so the one that takes over starts new: a new Upscaler has none.
    if (input.builtIn) {
        g_up.library.reset();
    } else {
        if (!g_up.library) g_up.library.reset(new bf2gfx11::fsr4::Upscaler());
        // Its first frames run unseen beside FSR 3.1: a frame that the library refuses is known only when the card's list is written, and then its picture would hold nothing.
        if (g_up.library->state(d->gpu(), { in.color->width, in.color->height, in.width, in.height }, in.hdr) == bf2gfx11::fsr4::Upscaler::Ready && g_up.library->run(d->gpu(), d->commands(), in) && g_up.library->proven()) {
            g_up.fsr.reset();                   // hundreds of megabytes in 4K
            d->commands().copyTexture(output->texture, all, g_up.library->output(), all);
            return true;
        }
    }
    if (!g_up.fsr) {
        g_up.fsr.reset(new bf2gfx11::fsr3::Upscaler());
        if (input.builtIn) say("FSR 3.1 of the game draws");
    }
    if (!g_up.fsr->run(d->gpu(), d->commands(), g_up.pipelines, in)) return fail(("FSR: " + g_up.fsr->error()).c_str());
    d->commands().copyTexture(output->texture, all, g_up.fsr->output(), all);
    return true;
}

bool usable(IDirect3DDevice9* device)
{
    if (!device || contextBound()) return false;
    bf2rhi::Device* const gpu = &static_cast<Device*>(device)->gpu();
    if (g_up.gpu != gpu) { forget(true); g_up.gpu = gpu; }
    if (g_up.failed) return false;
    if (gpu->supportsTextureCompute()) return true;
    return fail("this card or this renderer cannot run it: it needs DX12 and a card that reads back every format it writes");
}

// The compiler goes deep into itself with shaders of this size, so it gets the 8 MB that the other compile threads have, and it gives way to the game. The C runtime keeps this library loaded until it ends.
struct CompileJob { std::shared_ptr<Shaders> made; std::map<std::string, std::string> files; };
unsigned __stdcall compileMain(void* given)
{
    const std::unique_ptr<CompileJob> job(static_cast<CompileJob*>(given));
    const bool good = bf2gfx11::fsr3::compile(job->files, job->made->code, job->made->error);
    job->made->state.store(good ? Shaders::Ready : Shaders::Failed, std::memory_order_release);
    return 0;
}

} // namespace
} // namespace bf2d9

namespace bf2gfx11 {

bool upscalerWantsFiles() { return !bf2d9::g_shaders; }

const char* const* upscalerFiles(unsigned& count)
{
    count = fsr3::kFileCount;
    return fsr3::kFiles;
}

void upscalerGiveFiles(std::map<std::string, std::string>&& files)
{
    if (!upscalerWantsFiles()) return;
    const std::shared_ptr<bf2d9::Shaders> made = std::make_shared<bf2d9::Shaders>();
    bf2d9::g_shaders = made;
    std::unique_ptr<bf2d9::CompileJob> job(new bf2d9::CompileJob{ made, std::move(files) });
    const uintptr_t handle = _beginthreadex(nullptr, 8u << 20, &bf2d9::compileMain, job.get(), STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED, nullptr);
    if (!handle) {
        made->error = "no thread to compile them";
        made->state.store(bf2d9::Shaders::Failed, std::memory_order_release);
        return;
    }
    job.release();                              // compileMain owns it now
    const HANDLE thread = reinterpret_cast<HANDLE>(handle);
    SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
    ResumeThread(thread);
    CloseHandle(thread);
}

bool upscalerAvailable(IDirect3DDevice9* device)
{
    if (!active() || !bf2d9::usable(device)) return false;
    if (!bf2d9::g_shaders) return false;
    const int state = bf2d9::g_shaders->state.load(std::memory_order_acquire);
    if (state == bf2d9::Shaders::Failed) return bf2d9::fail(("the FSR shaders did not compile: " + bf2d9::g_shaders->error).c_str());
    if (state != bf2d9::Shaders::Ready) return false;
    if (!bf2d9::g_up.pipelines.step(*bf2d9::g_up.gpu, bf2d9::g_shaders->code))
        return bf2d9::g_up.pipelines.error.empty() ? false : bf2d9::fail(("FSR: " + bf2d9::g_up.pipelines.error).c_str());
    static bool told = false;
    if (!told) bf2d9::say("the FSR shaders are ready");
    told = true;
    return true;
}

bool upscale(IDirect3DDevice9* device, const UpscaleInput& input)
{
    if (!upscalerAvailable(device)) return false;
    if (!bf2d9::runFsr(device, input)) return false;
    // openbf2.gfx.coarseShading and its two sisters: the world is as large as this, not as the screen
    const bf2d9::BaseTexture* const world = bf2d9::fromInterface(input.color);
    if (world && world->image && world->image->texture) bf2d9::coarseWorldUpscaled(world->image->texture->width, world->image->texture->height);
    return true;
}

bool upscalerNews(std::string& line) { return upscaleTold(line); }

void upscaleRelease(bool again)
{
    bf2d9::forget(again);
}

} // namespace bf2gfx11
