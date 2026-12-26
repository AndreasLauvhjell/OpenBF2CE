// [CHOSEN, not recovered] See Fsr4.h. The calls follow the public headers and the guide of the FidelityFX SDK v2.4.0 (External/FidelityFX-API, MIT).
#include "Fsr4.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#if defined(_WIN64)
#include <windows.h>
#include <d3d12.h>
#include "../../../External/FidelityFX-API/api/include/ffx_api.h"
#include "../../../External/FidelityFX-API/api/include/dx12/ffx_api_dx12.h"
#include "../../../External/FidelityFX-API/upscalers/include/ffx_upscale.h"
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#endif

namespace bf2gfx11 {
namespace fsr4 {

namespace { void say(const std::string& text) { upscaleTell(text); } }

#if defined(_WIN64)
namespace {

const wchar_t* const kLibrary = L"amd_fidelityfx_upscaler_dx12.dll";

// BF2_DX12_FSRLIBANY=1 [TEMP]: also takes an older FSR out of the library, so that this way can be tested on a card without FSR 4. The library then checks what it is given.
// RETIRE-WHEN: FSR 4 has run in the game.
bool anyVersion() { static const bool v = [] { const char* e = std::getenv("BF2_DX12_FSRLIBANY"); return e && std::atoi(e) != 0; }(); return v; }

// One caller at a time. A context is made on a thread of its own and may end on a thread of the layer while another one records; AMD's guide does not say that this is allowed.
std::mutex& oneCaller() { static std::mutex& m = *new std::mutex; return m; }     // never destroyed: the last context may end late

struct Library {
    PfnFfxCreateContext create = nullptr;
    PfnFfxDestroyContext destroy = nullptr;
    PfnFfxQuery query = nullptr;
    PfnFfxDispatch dispatch = nullptr;
};

// Loads it from the folder of the game program and from nowhere else. It stays loaded: contexts may live until the end.
bool load(Library& library, std::string& why)
{
    wchar_t path[1024];
    const DWORD length = GetModuleFileNameW(nullptr, path, 1024);
    if (!length || length >= 1024) { why = "the folder of the game is not known"; return false; }
    std::wstring file(path, length);
    file = file.substr(0, file.find_last_of(L"\\/") + 1) + kLibrary;
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) { why = "no amd_fidelityfx_upscaler_dx12.dll beside the game"; return false; }
    const HMODULE module = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) { why = "amd_fidelityfx_upscaler_dx12.dll does not load, Windows error " + std::to_string(GetLastError()); return false; }
    library.create = reinterpret_cast<PfnFfxCreateContext>(GetProcAddress(module, "ffxCreateContext"));
    library.destroy = reinterpret_cast<PfnFfxDestroyContext>(GetProcAddress(module, "ffxDestroyContext"));
    library.query = reinterpret_cast<PfnFfxQuery>(GetProcAddress(module, "ffxQuery"));
    library.dispatch = reinterpret_cast<PfnFfxDispatch>(GetProcAddress(module, "ffxDispatch"));
    if (library.create && library.destroy && library.query && library.dispatch) return true;
    why = "amd_fidelityfx_upscaler_dx12.dll is not the library of the FidelityFX SDK 2.x";
    return false;
}

// "FSR 4.1.2 *" and "4.1.2" are both 4.
int majorOf(const char* name)
{
    while (name && *name && (*name < '0' || *name > '9')) ++name;
    return name ? std::atoi(name) : 0;
}

void message(uint32_t type, const wchar_t* text)
{
    static std::atomic<int> lines{ 0 };
    if (!text || lines.fetch_add(1) >= 20) return;
    std::string narrow;
    for (; *text; ++text) narrow += *text < 128 ? static_cast<char>(*text) : '?';
    say((type == FFX_API_MESSAGE_TYPE_ERROR ? "library, error: " : "library: ") + narrow);
}

struct Frame { float jitter[2], nearPlane, farPlane, angleY, milliseconds, sharpness; Upscaler::Size size; uint32_t reset; };

// One context of the library. The layer keeps it until the card is done with the last frame that used it.
struct Work final : bf2rhi::ForeignWork {
    Library library;
    ffxContext context = nullptr;
    ID3D12Device* device = nullptr;
    std::atomic<bool> failed{ false };

    ~Work() override
    {
        if (context) {
            std::lock_guard<std::mutex> lock(oneCaller());
            library.destroy(&context, nullptr);
        }
        if (device) device->Release();
    }

    void record(void*, void* list, void* const* read, void* const* write, const void* values, uint32_t size) override
    {
        if (failed.load(std::memory_order_relaxed) || size != sizeof(Frame) || !read[0] || !read[1] || !read[2] || !write[0]) { failed = true; return; }
        const Frame& frame = *static_cast<const Frame*>(values);
        const auto input = [&](unsigned i) { return ffxApiGetResourceDX12(static_cast<ID3D12Resource*>(read[i]), FFX_API_RESOURCE_STATE_PIXEL_COMPUTE_READ); };
        ffxDispatchDescUpscale d = {};
        d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE;
        d.commandList = list;
        d.color = input(0);
        d.depth = input(1);
        d.motionVectors = input(2);
        d.reactive = input(3);                                  // null for FSR 4, which has no need of it
        d.output = ffxApiGetResourceDX12(static_cast<ID3D12Resource*>(write[0]), FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
        d.jitterOffset.x = frame.jitter[0];
        d.jitterOffset.y = frame.jitter[1];
        d.motionVectorScale.x = static_cast<float>(frame.size.width);      // ours are parts of the picture
        d.motionVectorScale.y = static_cast<float>(frame.size.height);
        d.renderSize.width = frame.size.width;
        d.renderSize.height = frame.size.height;
        d.upscaleSize.width = frame.size.outWidth;
        d.upscaleSize.height = frame.size.outHeight;
        d.enableSharpening = frame.sharpness > 0.0f;
        d.sharpness = frame.sharpness;
        d.frameTimeDelta = frame.milliseconds;
        d.preExposure = 1.0f;
        d.reset = frame.reset != 0;
        d.cameraNear = frame.nearPlane;
        d.cameraFar = frame.farPlane;
        d.cameraFovAngleVertical = frame.angleY;
        d.viewSpaceToMetersFactor = 1.0f;
        d.flags = FFX_UPSCALE_FLAG_NON_LINEAR_COLOR_SRGB;       // the scene of the game holds colours as the screen shows them
        ffxReturnCode_t result;
        {
            std::lock_guard<std::mutex> lock(oneCaller());
            result = library.dispatch(&context, &d.header);
        }
        if (result != FFX_API_RETURN_OK) {
            failed = true;
            say("the library refused a frame, code " + std::to_string(result));
        }
    }
};

// The version that the library takes on this card, for the log and for the choice. 0 = it has none.
int newest(const Library& library, ID3D12Device* device, std::string& names)
{
    uint64_t count = 0;
    ffxQueryDescGetVersions q = {};
    q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS;
    q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    q.device = device;
    q.outputCount = &count;
    if (library.query(nullptr, &q.header) != FFX_API_RETURN_OK || !count) return 0;
    std::vector<uint64_t> ids(static_cast<size_t>(count));
    std::vector<const char*> texts(static_cast<size_t>(count), nullptr);
    q.versionIds = ids.data();
    q.versionNames = texts.data();
    if (library.query(nullptr, &q.header) != FFX_API_RETURN_OK) return 0;
    int best = 0;
    for (size_t i = 0; i < texts.size() && i < count; ++i) {
        if (!texts[i]) continue;
        names += (names.empty() ? "" : ", ") + std::string(texts[i]);
        best = (std::max)(best, majorOf(texts[i]));
    }
    return best;
}

std::shared_ptr<Work> make(ID3D12Device* device, const Upscaler::Size& size, bool hdr, std::string& text)
{
    const std::shared_ptr<Work> work = std::make_shared<Work>();
    device->AddRef();
    work->device = device;
    if (!load(work->library, text)) return nullptr;
    std::lock_guard<std::mutex> lock(oneCaller());      // made after `work`, so it is free again when a failure ends `work`
    std::string names;
    const int best = newest(work->library, device, names);
    if (best < 4 && !(best && anyVersion())) { text = "the library has no FSR 4 for this card (it offers: " + (names.empty() ? std::string("nothing") : names) + ")"; return nullptr; }

    ffxCreateBackendDX12Desc backend = {};
    backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12;
    backend.device = device;
    ffxCreateContextDescUpscaleVersion version = {};
    version.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION;
    version.header.pNext = &backend.header;
    version.version = FFX_UPSCALER_VERSION;
    ffxCreateContextDescUpscale create = {};
    create.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    create.header.pNext = &version.header;
    create.flags = FFX_UPSCALE_ENABLE_AUTO_EXPOSURE | FFX_UPSCALE_ENABLE_NON_LINEAR_COLORSPACE | (hdr ? FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE : 0) | (anyVersion() ? FFX_UPSCALE_ENABLE_DEBUG_CHECKING : 0);
    create.maxRenderSize.width = size.width;
    create.maxRenderSize.height = size.height;
    create.maxUpscaleSize.width = size.outWidth;
    create.maxUpscaleSize.height = size.outHeight;
    create.fpMessage = message;
    const ffxReturnCode_t result = work->library.create(&work->context, &create.header, nullptr);
    if (result != FFX_API_RETURN_OK || !work->context) { work->context = nullptr; text = "the library did not start, code " + std::to_string(result); return nullptr; }

    ffxQueryGetProviderVersion took = {};
    took.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
    const bool known = work->library.query(&work->context, &took.header) == FFX_API_RETURN_OK && took.versionName;
    text = known ? took.versionName : "unknown version";
    if ((!known || majorOf(took.versionName) < 4) && !anyVersion()) { text = "the library took " + text + " and not FSR 4"; return nullptr; }
    return work;
}

} // namespace

struct Upscaler::Making {
    std::atomic<int> state{ Working };
    std::shared_ptr<Work> work;                 // written before Ready
    std::string text;                           // the version, or why not; written before Ready and None
};

Upscaler::State Upscaler::state(bf2rhi::Device& gpu, const Size& size, bool hdr)
{
    if (none_) return None;
    if (!(size_ == size) || hdr_ != hdr) {
        size_ = size;
        hdr_ = hdr;
        steady_ = 0;
        making_ = nullptr;
        output_ = nullptr;
    }
    if (steady_ < kSteady) { ++steady_; return Working; }
    if (!making_) {
        ID3D12Device* const device = gpu.supportsForeignWork() ? static_cast<ID3D12Device*>(gpu.nativeDevice()) : nullptr;
        if (!device) { none_ = true; return None; }
        first_ = true;
        frames_ = 0;
        making_ = std::make_shared<Making>();
        device->AddRef();
        std::thread([making = making_, device, size, hdr] {
            making->work = make(device, size, hdr, making->text);
            device->Release();
            making->state.store(making->work ? Ready : None, std::memory_order_release);
        }).detach();
    }
    const State now = static_cast<State>(making_->state.load(std::memory_order_acquire));
    if (now == Working) return now;
    if (now == None || making_->work->failed.load(std::memory_order_relaxed)) {
        say("FSR 4.1 cannot draw (" + (now == None ? making_->text : "the library failed") + "): FSR 3.1 of the game draws instead");
        none_ = true;
        making_ = nullptr;
        output_ = nullptr;
        return None;
    }
    if (!output_) {
        bf2rhi::TextureDesc d;
        d.width = size.outWidth;
        d.height = size.outHeight;
        d.format = bf2rhi::Format::RGBA16F;
        d.usage = bf2rhi::UsageSampled | bf2rhi::UsageStorage;
        output_ = gpu.createTexture(d);
        if (!output_) { say("FSR 4.1 cannot draw (no memory for the picture): FSR 3.1 of the game draws instead"); none_ = true; making_ = nullptr; return None; }
        say((making_->text.compare(0, 3, "FSR") ? "FSR " : "") + making_->text + " of amd_fidelityfx_upscaler_dx12.dll draws");
    }
    return Ready;
}

bool Upscaler::run(bf2rhi::Device&, bf2rhi::CommandList& list, const fsr3::Input& in)
{
    if (none_ || !output_ || !making_ || !in.color || !in.depth || !in.motion || !(size_ == Size{ in.color->width, in.color->height, in.width, in.height })) return false;
    Frame frame = {};
    frame.jitter[0] = in.jitter[0];
    frame.jitter[1] = in.jitter[1];
    frame.nearPlane = in.nearPlane;
    frame.farPlane = in.farPlane;
    frame.angleY = 2.0f * std::atan(in.tangentY);
    frame.milliseconds = in.milliseconds;
    frame.sharpness = (std::min)((std::max)(in.sharpness, 0.0f), 1.0f);
    frame.size = size_;
    frame.reset = in.reset || first_ ? 1u : 0u;
    bf2rhi::ForeignCall call;
    call.work = making_->work;
    call.read[0] = in.color;
    call.read[1] = in.depth;
    call.read[2] = in.motion;
    call.read[3] = anyVersion() ? in.mask : nullptr;
    call.write[0] = output_;
    call.values = &frame;
    call.size = sizeof frame;
    list.foreign(call);
    first_ = false;
    if (frames_ < kUnseen) ++frames_;
    return true;
}

#else   // AMD's library is 64-bit only

struct Upscaler::Making {};

Upscaler::State Upscaler::state(bf2rhi::Device&, const Size&, bool)
{
    if (!none_) say("FSR 4.1 cannot draw (it needs the 64-bit game): FSR 3.1 of the game draws instead");
    none_ = true;
    return None;
}

bool Upscaler::run(bf2rhi::Device&, bf2rhi::CommandList&, const fsr3::Input&) { return false; }

#endif

} // namespace fsr4
} // namespace bf2gfx11
