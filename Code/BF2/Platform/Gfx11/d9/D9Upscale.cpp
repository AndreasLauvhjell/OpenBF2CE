// [CHOSEN, not recovered] See D9Upscale.h.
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

int copyMode() { static const int v = [] { const char* e = std::getenv("BF2_DX12_UPSCALECOPY"); return e ? std::atoi(e) : 0; }(); return v; }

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
    bf2rhi::PipelineRef copy;
    bf2rhi::TextureRef target;                  // what the copy shader writes: a D3D9 render target has no storage usage
    bf2gfx11::fsr3::Pipelines pipelines;
    std::unique_ptr<bf2gfx11::fsr3::Upscaler> fsr;
    std::unique_ptr<bf2gfx11::fsr4::Upscaler> library;      // FSR 4.1, when the player has put AMD's library beside the game
};
Upscaler g_up;

void say(const char* text) { std::fprintf(stderr, "[upscale] %s\n", text); std::fflush(stderr); }

void forget(bool again)
{
    bf2rhi::Device* const gpu = g_up.gpu;
    const bool failed = g_up.failed && !again;
    g_up = Upscaler();                          // the backend keeps what the card still uses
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
    say(text);
    g_up.failed = true;
    return false;
}

bool prepareCopy(bf2rhi::Device& gpu, uint32_t width, uint32_t height)
{
    if (!g_up.copy) {
        bf2gfx11::ComputeSource source;
        source.text = "Texture2D<float4> from : register(t0);\nRWTexture2D<float4> to : register(u0);\n"
                      "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) { to[id.xy] = from.Load(int3(id.xy, 0)); }\n";
        bf2fx::Bytes code;
        std::string error;
        if (!bf2gfx11::compileComputeStored(source, code, error)) return fail(("the copy shader did not compile: " + error).c_str());
        g_up.copy = gpu.createTextureComputePipeline(code.data(), code.size());
        if (!g_up.copy) return fail(("no pipeline for the copy shader: " + gpu.lastError()).c_str());
    }
    if (!g_up.target || g_up.target->width != width || g_up.target->height != height) {
        bf2rhi::TextureDesc d;
        d.width = width;
        d.height = height;
        d.format = bf2rhi::Format::RGBA16F;     // as the output, so that a plain copy brings it there
        d.usage = bf2rhi::UsageSampled | bf2rhi::UsageStorage;
        g_up.target = gpu.createTexture(d);
        if (!g_up.target) return fail("no memory for the picture");
    }
    return true;
}

// from -> compute shader -> g_up.target -> to. As in Device::StretchRect the commands go into the list of the thread behind the draws so far; the next draw opens its pass again.
bool copyThrough(IDirect3DDevice9* device, IDirect3DBaseTexture9* from, IDirect3DBaseTexture9* to)
{
    Device* const d = static_cast<Device*>(device);
    Image* const source = imageOf(from);
    Image* const destination = imageOf(to);
    if (!source || !destination || destination->texture->format != bf2rhi::Format::RGBA16F) return fail("a picture has the wrong format");
    const Level& size = destination->at(0, 0);
    const Level& given = source->at(0, 0);
    if (given.width != size.width || given.height != size.height) return fail("the pictures have different sizes");
    if (!prepareCopy(d->gpu(), size.width, size.height)) return false;
    D9_DEVICE_LOCK();
    bf2rhi::ComputeTextureBindings bindings;
    bindings.read[0] = source->texture;
    bindings.write[0] = g_up.target;
    d->commands().dispatchTextures(g_up.copy, bindings, (size.width + 7u) / 8u, (size.height + 7u) / 8u, 1);
    const bf2rhi::Region all;
    d->commands().copyTexture(destination->texture, all, g_up.target, all);
    return true;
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
    if (output->texture->width != color->texture->width || output->texture->height != color->texture->height) return fail("the pictures for FSR have different sizes");
    bf2gfx11::fsr3::Input in;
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
        if (g_up.library->state(d->gpu(), in.color->width, in.color->height, in.hdr) == bf2gfx11::fsr4::Upscaler::Ready && g_up.library->run(d->gpu(), d->commands(), in) && g_up.library->proven()) {
            g_up.fsr.reset();                   // hundreds of megabytes in 4K
            d->commands().copyTexture(output->texture, all, g_up.library->output(), all);
            return true;
        }
    }
    if (!g_up.fsr) g_up.fsr.reset(new bf2gfx11::fsr3::Upscaler());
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

bool upscalerWantsFiles() { return !bf2d9::g_shaders && bf2d9::copyMode() != 2; }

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
    if (bf2d9::copyMode() == 2) return true;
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
    return bf2d9::copyMode() == 2 ? bf2d9::copyThrough(device, input.color, input.output) : bf2d9::runFsr(device, input);
}

void upscaleRelease(bool again)
{
    bf2d9::forget(again);
}

bool upscaleCopyTestOn() { return bf2d9::copyMode() == 1 && active(); }

void upscaleCopyTest(IDirect3DDevice9* device, IDirect3DBaseTexture9* texture)
{
    if (!upscaleCopyTestOn() || !bf2d9::usable(device)) return;
    static bool told = false;
    if (bf2d9::copyThrough(device, texture, texture) && !told) { told = true; bf2d9::say("BF2_DX12_UPSCALECOPY=1: the picture goes through a compute shader"); }
}

} // namespace bf2gfx11
