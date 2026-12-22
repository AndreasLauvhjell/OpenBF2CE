// [CHOSEN, not recovered] DX11 renderer: factory, resource creation and fixed state of the D3D9 shaped layer.
#include "D9Device.h"
#include "D9.h"
#include "../../Gfx/Effect/FxBuild.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <map>
#include <thread>
#include <chrono>
#include <string>
#include <atomic>
#include <mutex>
#include <vector>
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>

namespace bf2d9 {

DeviceLock::DeviceLock() : legacy_(std::getenv("BF2_DX_OLDLOCK") != nullptr) {}
DeviceLock& deviceMutex() { static DeviceLock m; return m; }

#include "D9CapsData.inc"

using bf2rhi::Format;

// ------------------------------------------------------------------------------------------------ logging

static unsigned g_stubCalls = 0;

void log(const char* format, ...)
{
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    std::fprintf(stderr, "bf2dx11: %s\n", text);
    OutputDebugStringA(("bf2dx11: " + std::string(text) + "\n").c_str());
}

void stub(const char* method)
{
    static std::set<std::string> seen;
    ++g_stubCalls;
    if (seen.insert(method).second) log("[FRONTIER] %s is not implemented", method);
}

unsigned stubCount() { return g_stubCalls; }

// ------------------------------------------------------------------------------------------------ factory

IDirect3D9* createDirect3D9(bool debugLayer, bool d3d12, bool gpuValidation)
{
    Direct3D* d3d = new Direct3D;
    d3d->debugLayer = debugLayer;
    d3d->d3d12 = d3d12;
    d3d->gpuValidation = gpuValidation;
    return d3d;
}

std::vector<std::string> debugMessages(IDirect3DDevice9* device)
{
    Device* d = static_cast<Device*>(device);
    d->flush();
    d->syncGpu();
    return d->gpu().debugMessages();
}

HRESULT Direct3D::GetAdapterIdentifier(UINT adapter, DWORD, D3DADAPTER_IDENTIFIER9* out)
{
    if (adapter || !out) return D3DERR_INVALIDCALL;
    std::memset(out, 0, sizeof *out);
    DISPLAY_DEVICEA device = {};
    device.cb = sizeof device;
    EnumDisplayDevicesA(nullptr, 0, &device, 0);
    std::snprintf(out->Driver, sizeof out->Driver, "d3d11.dll");
    std::snprintf(out->Description, sizeof out->Description, "%s", device.DeviceString);
    std::snprintf(out->DeviceName, sizeof out->DeviceName, "%s", device.DeviceName);
    const char* id = std::strstr(device.DeviceID, "VEN_");
    if (id) out->VendorId = std::strtoul(id + 4, nullptr, 16);
    id = std::strstr(device.DeviceID, "DEV_");
    if (id) out->DeviceId = std::strtoul(id + 4, nullptr, 16);
    out->DriverVersion.QuadPart = 0x7FFF000000000000LL;
    return D3D_OK;
}

namespace {

std::vector<D3DDISPLAYMODE> displayModes(D3DFORMAT format)
{
    std::vector<D3DDISPLAYMODE> out;
    if (format != D3DFMT_X8R8G8B8) return out;
    DEVMODEA mode = {};
    mode.dmSize = sizeof mode;
    for (DWORD i = 0; EnumDisplaySettingsA(nullptr, i, &mode); ++i) {
        if (mode.dmBitsPerPel != 32) continue;
        const D3DDISPLAYMODE d = { mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, format };
        const bool known = std::any_of(out.begin(), out.end(), [&](const D3DDISPLAYMODE& o) {
            return o.Width == d.Width && o.Height == d.Height && o.RefreshRate == d.RefreshRate;
        });
        if (!known) out.push_back(d);
    }
    std::sort(out.begin(), out.end(), [](const D3DDISPLAYMODE& a, const D3DDISPLAYMODE& b) {
        if (a.Width != b.Width) return a.Width < b.Width;
        return a.Height != b.Height ? a.Height < b.Height : a.RefreshRate < b.RefreshRate;
    });
    return out;
}

} // namespace

UINT Direct3D::GetAdapterModeCount(UINT, D3DFORMAT format) { return static_cast<UINT>(displayModes(format).size()); }

HRESULT Direct3D::EnumAdapterModes(UINT, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* out)
{
    const auto modes = displayModes(format);
    if (mode >= modes.size() || !out) return D3DERR_INVALIDCALL;
    *out = modes[mode];
    return D3D_OK;
}

HRESULT Direct3D::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* out)
{
    DEVMODEA mode = {};
    mode.dmSize = sizeof mode;
    if (!out || !EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &mode)) return D3DERR_INVALIDCALL;
    *out = { mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency, D3DFMT_X8R8G8B8 };
    return D3D_OK;
}

HRESULT Direct3D::CheckDeviceType(UINT, D3DDEVTYPE type, D3DFORMAT, D3DFORMAT back, BOOL)
{
    if (type != D3DDEVTYPE_HAL) return D3DERR_NOTAVAILABLE;
    return back == D3DFMT_X8R8G8B8 || back == D3DFMT_A8R8G8B8 || back == D3DFMT_UNKNOWN ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type, D3DFORMAT format)
{
    // The answers of this PC's D3D9 runtime, so the engine takes the same paths as with D3D9.
    int use = -1;
    if (usage & D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING) use = 7;
    else if (usage & D3DUSAGE_QUERY_FILTER) use = 8;
    else if (usage & D3DUSAGE_QUERY_VERTEXTEXTURE) use = 11;
    else if (usage & D3DUSAGE_DEPTHSTENCIL) use = type == D3DRTYPE_SURFACE ? 4 : 2;
    else if (usage & D3DUSAGE_RENDERTARGET) use = type == D3DRTYPE_SURFACE ? 3 : 1;
    else if (usage & D3DUSAGE_AUTOGENMIPMAP) use = 9;
    else if (usage & D3DUSAGE_DYNAMIC) use = 10;
    else if (type == D3DRTYPE_CUBETEXTURE) use = 5;
    else if (type == D3DRTYPE_VOLUMETEXTURE) use = 6;
    else use = 0;
    for (const FormatAnswer& f : kFormats) {
        if (f.format != static_cast<unsigned long>(format)) continue;
        return (f.mask >> use) & 1 ? D3D_OK : D3DERR_NOTAVAILABLE;
    }
    return D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE type, DWORD* quality)
{
    if (quality) *quality = 1;
    // Multisampling applies to the back buffer and its auto depth buffer only (the device clamps the count to what the GPU
    // supports; a backend without it renders without AA and logs that). BF2_DX_MSAA=0 offers "none" only.
    static const bool off = [] { const char* v = std::getenv("BF2_DX_MSAA"); return v && v[0] == '0' && !v[1]; }();
    if (type == D3DMULTISAMPLE_NONE) return D3D_OK;
    return !off && type >= D3DMULTISAMPLE_2_SAMPLES && type <= D3DMULTISAMPLE_8_SAMPLES ? D3D_OK : D3DERR_NOTAVAILABLE;
}

HRESULT Direct3D::CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) { return D3D_OK; }
HRESULT Direct3D::CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) { return D3D_OK; }

HRESULT Direct3D::GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9* out)
{
    if (!out) return D3DERR_INVALIDCALL;
    static_assert(sizeof kCaps == sizeof(D3DCAPS9), "caps data does not match the SDK");
    std::memcpy(out, kCaps, sizeof *out);
    return D3D_OK;
}

HMONITOR Direct3D::GetAdapterMonitor(UINT)
{
    const POINT origin = { 0, 0 };
    return MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
}

HRESULT Direct3D::CreateDevice(UINT adapter, D3DDEVTYPE, HWND window, DWORD, D3DPRESENT_PARAMETERS* parameters,
                               IDirect3DDevice9** out)
{
    if (adapter || !parameters || !out) return D3DERR_INVALIDCALL;
    // D3D11 does not touch the x87 control word. D3D9 without FPU_PRESERVE left the calling thread in single
    // precision and the game's simulation was built for that.
#if defined(_M_IX86)
    unsigned int control = 0;
    _controlfp_s(&control, _PC_24, _MCW_PC);
#endif
    bf2rhi::DeviceDesc desc;
    desc.debugLayer = debugLayer;
    std::string error;
    desc.gpuValidation = gpuValidation;
    std::unique_ptr<bf2rhi::Device> gpu;
    if (d3d12) {
        gpu = bf2rhi::createD3D12Device(desc, error);
        if (gpu) log("CreateDevice: Direct3D 12 on %s", gpu->adapterName().c_str());
        else log("CreateDevice: Direct3D 12 failed (%s), using Direct3D 11", error.c_str());
    }
    if (!gpu) gpu = bf2rhi::createD3D11Device(desc, error);
    if (!gpu) {
        log("CreateDevice: %s", error.c_str());
        return D3DERR_NOTAVAILABLE;
    }
    Device* device = new Device(this, std::move(gpu));
    if (!device->init(window ? window : parameters->hDeviceWindow, *parameters)) {
        device->Release();
        return D3DERR_INVALIDCALL;
    }
    *out = device;
    return D3D_OK;
}

namespace {

void holdAll(State& s, bool hold)
{
    auto one = [hold](auto* object) {
        if (Held* h = dynamic_cast<Held*>(object)) {
            if (hold) h->hold();
            else h->drop();
        }
    };
    for (auto* t : s.textures) one(t);
    for (auto* b : s.streams) one(b);
    one(s.indices);
    one(s.declaration);
    one(s.vertexShader);
    one(s.pixelShader);
}

} // namespace

// ------------------------------------------------------------------------------------------------ device

class SwapChain final : public Com<Stub_IDirect3DSwapChain9, IDirect3DSwapChain9> {
public:
    Device* device = nullptr;
    HRESULT STDMETHODCALLTYPE Present(const RECT* a, const RECT* b, HWND w, const RGNDATA* r, DWORD) override
    { return device->Present(a, b, w, r); }
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9** out) override
    { return device->GetBackBuffer(0, i, t, out); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE* out) override { return device->GetDisplayMode(0, out); }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override
    { device->AddRef(); *out = device; return D3D_OK; }
};

// [TEMP dx sample] BF2_DX_SAMPLE=1: a poor man's profiler. Every millisecond it stops each other thread of the process, reads its
// instruction pointer and counts (module, rva) per thread; every 30 s the top entries go to the log. Resolve them offline with
// sym.exe <module> <rva...>. RETIRE-WHEN the DX frame rate work is done.
namespace {
void samplerMain()
{
    std::map<std::pair<std::string, unsigned long long>, unsigned long long> counts; // (thread:module, rva)
    std::map<unsigned long, unsigned long long> perThread;
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    unsigned long long total = 0;
    ULONGLONG nextDump = GetTickCount64() + 30000;
    std::vector<DWORD> threads;
    ULONGLONG nextScan = 0;
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        if (now >= nextScan) {
            threads.clear();
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            THREADENTRY32 e = { sizeof e };
            if (snap != INVALID_HANDLE_VALUE) {
                for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e))
                    if (e.th32OwnerProcessID == pid && e.th32ThreadID != self) threads.push_back(e.th32ThreadID);
                CloseHandle(snap);
            }
            nextScan = now + 2000;
        }
        for (DWORD id : threads) {
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
            if (!h) continue;
            if (SuspendThread(h) != static_cast<DWORD>(-1)) {
                CONTEXT c = {};
                c.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(h, &c)) {
#if defined(_WIN64)
                    const void* ip = reinterpret_cast<void*>(c.Rip);
#else
                    const void* ip = reinterpret_cast<void*>(c.Eip);
#endif
                    HMODULE module = nullptr;
                    char name[MAX_PATH] = "?";
                    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                           static_cast<LPCSTR>(ip), &module)) {
                        GetModuleFileNameA(module, name, sizeof name);
                        const char* base = std::strrchr(name, '\\');
                        std::string key = std::to_string(id) + ":" + (base ? base + 1 : name);
                        ++counts[{ key, (reinterpret_cast<unsigned long long>(ip) - reinterpret_cast<unsigned long long>(module)) & ~15ull }];
                    }
                    {   // inclusive profile: every stack word that points into RendDX9.dll is a return address candidate
                        static MODULEINFO info = [] { MODULEINFO m = {}; if (HMODULE h = GetModuleHandleA("RendDX9.dll")) GetModuleInformation(GetCurrentProcess(), h, &m, sizeof m); return m; }();
                        unsigned long long stack[192];
                        SIZE_T got = 0;
#if defined(_WIN64)
                        const void* sp = reinterpret_cast<void*>(c.Rsp);
#else
                        const void* sp = reinterpret_cast<void*>(c.Esp);
#endif
                        if (info.lpBaseOfDll && ReadProcessMemory(GetCurrentProcess(), sp, stack, sizeof stack, &got)) {
                            const unsigned long long lo = reinterpret_cast<unsigned long long>(info.lpBaseOfDll), hi = lo + info.SizeOfImage;
                            std::set<unsigned long long> seen;
                            for (SIZE_T k = 0; k < got / 8; ++k)
                                if (stack[k] >= lo && stack[k] < hi && seen.insert((stack[k] - lo) & ~15ull).second)
                                    ++counts[{ "0:RendDX9I", (stack[k] - lo) & ~15ull }];
                        }
                    }
                    ++perThread[id];
                    ++total;
                }
                ResumeThread(h);
            }
            CloseHandle(h);
        }
        Sleep(1);
        if (GetTickCount64() >= nextDump) {
            nextDump += 30000;
            std::fprintf(stderr, "[TEMP dx sample] %llu samples; per thread:", total);
            for (const auto& t : perThread) std::fprintf(stderr, " %lu=%llu", t.first, t.second);
            std::fprintf(stderr, "\n");
            std::vector<std::pair<unsigned long long, std::pair<std::string, unsigned long long>>> top;
            for (const auto& c : counts) {
                const std::string& k = c.first.first;   // waits in system DLLs hide the real work: leave them out
                if (k.find(":ntdll") != std::string::npos || k.find(":win32u") != std::string::npos ||
                    k.find(":KERNELBASE") != std::string::npos || k.find(":kernel32") != std::string::npos) continue;
                top.push_back({ c.second, c.first });
            }
            std::sort(top.begin(), top.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
            for (size_t i = 0; i < top.size() && i < 400; ++i)
                std::fprintf(stderr, "[TEMP dx sample] %llu %s 0x%llx\n", top[i].first, top[i].second.first.c_str(), top[i].second.second);
            std::fflush(stderr);
        }
    }
}
void startSampler() { static std::once_flag once; std::call_once(once, [] { if (std::getenv("BF2_DX_SAMPLE")) std::thread(samplerMain).detach(); }); }
} // namespace

Device::Device(Direct3D* parent, std::unique_ptr<bf2rhi::Device> gpu) : parent_(parent), gpu_(std::move(gpu))
{
    startSampler();
    parent_->AddRef();
    // [CHOSEN, not recovered] BF2_DX_VSCOLORCLAMP=1: vs_1_x/vs_2_x colour outputs are clamped before interpolation, as Direct3D 9 does
    // (see FxBuild.cpp shaderJob). Off by default: the default look must stay as measured against D3D9 until this is compared.
    // Default ON since 2026-12-22 (D3D9 rule: oD0/oD1 of vs_1_x/vs_2_x are saturated before interpolation; an unclamped sum of sun and ambient above 1 makes
    // leaves too bright). BF2_DX_NOCOLORCLAMP=1 turns it off; the old BF2_DX_VSCOLORCLAMP=1 still forces it on.
    bf2fx::setVertexColorClamp(std::getenv("BF2_DX_NOCOLORCLAMP") == nullptr || std::getenv("BF2_DX_VSCOLORCLAMP") != nullptr);
    bf2fx::setVertexFogClamp(std::getenv("BF2_DX_NOFOGCLAMP") == nullptr);   // D3D9 clamps oFog to 0..1 before interpolation
    elide_ = std::getenv("BF2_DX_NOELIDE") == nullptr;
    if (const char* ahead = std::getenv("BF2_DX_FRAMEAHEAD")) frameAhead_ = static_cast<uint32_t>(std::min(3, std::max(1, std::atoi(ahead))));
    if (const char* chunk = std::getenv("BF2_DX_CHUNK")) chunkDraws_ = static_cast<uint32_t>(std::max(0, std::atoi(chunk)));
    // [CHOSEN, not recovered] BF2_DX_DEFER=1: the draw thread records draw packets and the submit thread translates them (DrawPacket). Needs the submit thread.
    split_ = std::getenv("BF2_DX_SPLIT") != nullptr;
    deferred_ = split_ || std::getenv("BF2_DX_DEFER") != nullptr;
    async_ = deferred_ || chunkDraws_ || std::getenv("BF2_DX_ASYNCSUBMIT") != nullptr;   // measured slower than the draw thread submitting itself (DX11 230 vs 380 fps), so opt-in
    // [CHOSEN, not recovered] BF2_DX_PARALLELX=<2..4> (needs BF2_DX_DEFER or SPLIT): long runs of draws are translated by several workers (see translateRun).
    if (!deferred_ && std::getenv("BF2_DX_PARALLELX")) log("BF2_DX_PARALLELX refused: it needs BF2_DX_DEFER=1 or BF2_DX_SPLIT=1");
    if (deferred_) {
        if (const char* workers = std::getenv("BF2_DX_PARALLELX")) xWorkers_ = static_cast<uint32_t>(std::min(4, std::max(0, std::atoi(workers))));
        if (const char* minimum = std::getenv("BF2_DX_PARALLELX_MIN")) xMinDraws_ = static_cast<uint32_t>(std::max(8, std::atoi(minimum)));
    }
    if (async_) submitThread_ = std::thread([this] { submitMain(); });
    if (split_) translateThread_ = std::thread([this] { translateMain(); });
}

Device::~Device()
{
    if (submitThread_.joinable()) {
        syncGpu();
        { std::lock_guard<std::mutex> lock(queueMutex_); submitStop_ = true; }
        queueCv_.notify_all();
        if (translateThread_.joinable()) translateThread_.join();
        submitThread_.join();
    }
    for (Held* h : held_) h->drop();
    held_.clear();
    for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
    holdAll(state, false);
    state = State();
    list_.reset();
    resetEmitted();
    for (auto& v : fixedVertex_) v.second->Release();
    for (auto& v : fixedPixel_) v.second->Release();
    if (swapChain_) swapChain_->Release();
    if (backBuffer_) backBuffer_->Release();
    if (autoDepth_) autoDepth_->Release();
    for (Target& t : targets_) if (t.surface) t.surface->Release();
    if (depth_.surface) depth_.surface->Release();
    parent_->Release();
}

// Queue wait with a watchdog: after 2 s one log line says who waits for what, then the wait goes on unchanged.
// [CHOSEN, not recovered] diagnostic only; it never gives up and never changes the result of the wait.
namespace {
template <class Pred, class State>
void watchedWait(std::condition_variable& cv, std::unique_lock<std::mutex>& lock, const char* stage, const char* waitsFor,
                 Pred pred, State state)
{
    if (cv.wait_for(lock, std::chrono::seconds(2), pred)) return;
    static std::atomic<int> reported{0};
    if (reported.fetch_add(1) < 16)
        log("[queue wait] %s has waited more than 2 s for %s; %s; thread %lu", stage, waitsFor, state().c_str(),
            static_cast<unsigned long>(GetCurrentThreadId()));
    cv.wait(lock, pred);
}
} // namespace

// Called with queueMutex_ held.
std::string Device::queueState() const
{
    char text[256];
    std::snprintf(text, sizeof text, "queue_ %zu, ready_ %zu, framesQueued_ %u of %u, submitBusy_ %d, translateBusy_ %d, split %d",
                  queue_.size(), ready_.size(), framesQueued_, static_cast<unsigned>(frameAhead_),
                  submitBusy_ ? 1 : 0, translateBusy_ ? 1 : 0, split_ ? 1 : 0);
    return text;
}

void Device::submitMain()
{
    // A backend that records lists in parallel (D3D12 with BF2_DX12_PARALLEL) takes every list that is waiting as one batch.
    const uint32_t batchMax = std::min<uint32_t>(gpu_->parallelWorkers() ? 8u : 1u, 8u);
    for (;;) {
        std::vector<std::unique_ptr<Job>> batch;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            std::deque<std::unique_ptr<Job>>& source = split_ ? ready_ : queue_;
            watchedWait(queueCv_, lock, "submit thread", "a job from the draw thread",
                        [this, &source] { return !source.empty() || (submitStop_ && (!split_ || translateDone_)); }, [this] { return queueState(); });
            if (source.empty()) return;
            // a job with a present ends the batch: the present runs after the lists before it and itself
            do {
                batch.push_back(std::move(source.front()));
                source.pop_front();
            } while (batch.size() < batchMax && !batch.back()->present && !source.empty());
            submitBusy_ = true;
        }
        queueCv_.notify_all();   // room in ready_ for the translate thread
        if (deferred_ && !split_) {   // the translation of the draw packets runs here, before the context is used
            const unsigned long long expandStart = perfNow();
            for (auto& j : batch) expand(*j);
            consumerTicks_ += perfNow() - expandStart;
        }
        {
            std::lock_guard<std::mutex> gpu(gpuMutex_);
            const unsigned long long busyStart = perfNow();
            std::vector<const bf2rhi::CommandList*> lists;   // in replay order: a job's expanded list, then its parts (BF2_DX_PARALLELX)
            for (auto& j : batch) {
                if (!deferred_) { if (!j->list.empty()) lists.push_back(&j->list); continue; }
                if (!j->expanded.empty()) lists.push_back(&j->expanded);
                for (auto& part : j->parts) if (!part->empty()) lists.push_back(part.get());
            }
            if (lists.size() == 1) gpu_->submit(*lists[0]);
            else if (!lists.empty()) gpu_->submitBatch(lists.data(), lists.size());
            Job& last = *batch.back();
            if (last.present) lastPresentOk_ = gpu_->present(last.interval);
            consumerTicks_ += perfNow() - busyStart;
        }
        unsigned presents = 0;
        for (auto& j : batch) {
            j->list.reset();
            j->expanded.reset();
            j->parts.clear();
            if (j->present) ++presents;
            j->present = false;
        }
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            for (unsigned i = 0; i < presents && framesQueued_; ++i) --framesQueued_;
            for (auto& j : batch) free_.push_back(std::move(j));
            submitBusy_ = false;
        }
        queueCv_.notify_all();
    }
}

// Stage 1 of BF2_DX_SPLIT: expands the draw thread's lists (see expand) and hands them to the submit thread.
void Device::translateMain()
{
    for (;;) {
        std::unique_ptr<Job> job;
        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            watchedWait(queueCv_, lock, "translate thread", "a job or room in ready_",
                        [this] { return (submitStop_ && queue_.empty()) || (!queue_.empty() && ready_.size() < 2); }, [this] { return queueState(); });
            if (queue_.empty()) { translateDone_ = true; queueCv_.notify_all(); return; }
            job = std::move(queue_.front());
            queue_.pop_front();
            translateBusy_ = true;
        }
        queueCv_.notify_all();   // room in queue_ for the draw thread
        const unsigned long long started = perfNow();
        expand(*job);
        translateTicks_ += perfNow() - started;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            ready_.push_back(std::move(job));
            translateBusy_ = false;
        }
        queueCv_.notify_all();
    }
}

void Device::syncGpu()
{
    if (!async_) return;
    std::unique_lock<std::mutex> lock(queueMutex_);
    const unsigned long long syncStart = perfNow();
    watchedWait(queueCv_, lock, "syncGpu", "the queues to drain",
                [this] { return queue_.empty() && ready_.empty() && !submitBusy_ && !translateBusy_; }, [this] { return queueState(); });
    syncTicks_ += perfNow() - syncStart;
    ++syncCount_;
}

// Moves the recorded list to the submit thread; at most two frames wait there.
void Device::enqueue(bool present, uint32_t interval)
{
    std::unique_ptr<Job> job;
    {
        const unsigned long long waitStart = perfNow();
        std::unique_lock<std::mutex> lock(queueMutex_);
        if (present) {
            queuedSum_ += framesQueued_;
            ++queuedSamples_;
            queuedMax_ = std::max(queuedMax_, framesQueued_);
            watchedWait(queueCv_, lock, "draw thread (present)", "a frame slot",
                        [this] { return framesQueued_ < frameAhead_; }, [this] { return queueState(); });
            ++framesQueued_;
        }
        watchedWait(queueCv_, lock, "draw thread (enqueue)", "room in queue_",
                    [this] { return queue_.size() < (chunkDraws_ ? 8u : 2u); }, [this] { return queueState(); });
        stallTicks_ += perfNow() - waitStart;
        if (!free_.empty()) { job = std::move(free_.back()); free_.pop_back(); }
    }
    if (!job) job.reset(new Job);
    if (deferred_) {
        // The shaders of the finished job are not needed any more: only this thread may drop them (the reference counts are plain integers).
        for (Held* h : job->held) h->drop();
        job->held.clear();
        job->items.swap(items_);
        job->passes.swap(passes_);
        job->packets.swap(packets_);
        std::swap(job->packetCount, packetCount_);
        job->held.swap(held_);
    }
    job->list.swap(list_);
    list_.reset();
    if (!deferred_) resetEmitted();
    chunkCount_ = 0;
    job->present = present;
    job->interval = interval;
    { std::lock_guard<std::mutex> lock(queueMutex_); queue_.push_back(std::move(job)); }
    queueCv_.notify_all();
}

void Device::flush()
{
    D9_DEVICE_LOCK();
    if (list_.empty()) return;
    const unsigned long long started = perfNow();
    if (async_) {
        enqueue(false, 0);
    } else {
        gpu_->submit(list_);
        list_.reset();
        resetEmitted();
    }
    perfStats().flush += perfNow() - started;
}

ImageRef Device::createImage(UINT width, UINT height, UINT depth, UINT faces, UINT levels, DWORD usage,
                             D3DFORMAT format, D3DPOOL pool)
{
    D9_DEVICE_LOCK();
    const FormatMap* f = findFormat(format);
    if (!f || !width || !height) {
        log("unsupported texture %ux%u format %lu", width, height, static_cast<unsigned long>(format));
        return nullptr;
    }
    uint32_t full = 1;
    while ((std::max({ width, height, depth }) >> full) != 0) ++full;
    if (!levels || levels > full) levels = full;
    if ((usage & D3DUSAGE_AUTOGENMIPMAP) && levels > 1)
        log("[FRONTIER] D3DUSAGE_AUTOGENMIPMAP with %u levels: the levels below 0 are not regenerated (retail uses it only with 1 level)", unsigned(levels));
    ImageRef image = std::make_shared<Image>();
    image->device = this;
    image->format = f;
    image->d3dFormat = format;
    image->pool = pool;
    image->usage = usage;
    image->faces = faces;
    image->levels = levels;
    image->data.resize(static_cast<size_t>(faces) * levels);
    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < levels; ++level) {
            Level& l = image->at(face, level);
            l.width = std::max(1u, width >> level);
            l.height = std::max(1u, height >> level);
            l.depth = std::max(1u, depth >> level);
            l.pitch = (rowBytes(*f, l.width) + 3) & ~3u;
            l.slice = l.pitch * rowCount(*f, l.height);
        }
    }
    if (pool != D3DPOOL_SYSTEMMEM && pool != D3DPOOL_SCRATCH) {
        bf2rhi::TextureDesc d;
        d.width = width;
        d.height = height;
        d.depth = depth;
        d.levels = levels;
        d.format = f->rhi;
        d.cube = faces == 6;
        if (creatingSamples_ > 1 && (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL))) d.samples = creatingSamples_;
        if (usage & D3DUSAGE_RENDERTARGET) d.usage |= bf2rhi::UsageRenderTarget;
        if (usage & D3DUSAGE_DEPTHSTENCIL) d.usage |= bf2rhi::UsageDepthStencil;
        // StretchRect may need to draw into an image that was not created as a target (none so far).
        if ((d.usage & bf2rhi::UsageRenderTarget) && d.format == Format::BGRX8) d.format = Format::BGRA8; // copy compatible with the back buffer
        image->texture = gpu_->createTexture(d);
        if (!image->texture) {
            log("texture creation failed: %s", gpu_->lastError().c_str());
            return nullptr;
        }
    }
    return image;
}

HRESULT Device::CreateTexture(UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                              IDirect3DTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(w, h, 1, 1, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    Texture* t = new Texture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                  IDirect3DCubeTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(edge, edge, 1, 6, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    CubeTexture* t = new CubeTexture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateVolumeTexture(UINT w, UINT h, UINT d, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                    IDirect3DVolumeTexture9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    ImageRef image = createImage(w, h, std::max(1u, d), 1, levels, usage, format, pool);
    if (!image) return D3DERR_INVALIDCALL;
    VolumeTexture* t = new VolumeTexture;
    t->base.image = image;
    *out = t;
    return D3D_OK;
}

HRESULT Device::CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9** out,
                                   HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out || !length) return D3DERR_INVALIDCALL;
    VertexBuffer* b = new VertexBuffer;
    b->data.device = this;
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.memory.resize(length);
    b->data.buffer = gpu_->createBuffer(bf2rhi::BufferKind::Vertex, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    b->fvf = fvf;
    if (!b->data.buffer) {
        b->Release();
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    *out = b;
    return D3D_OK;
}

HRESULT Device::CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9** out,
                                  HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out || !length) return D3DERR_INVALIDCALL;
    IndexBuffer* b = new IndexBuffer;
    b->data.device = this;
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.memory.resize(length);
    b->data.buffer = gpu_->createBuffer(bf2rhi::BufferKind::Index, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    b->format = format;
    if (!b->data.buffer) {
        b->Release();
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    *out = b;
    return D3D_OK;
}

// A surface that is not part of a texture owns its image and counts its own references.
Surface* Device::standaloneSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool)
{
    D9_DEVICE_LOCK();
    ImageRef image = createImage(width, height, 1, 1, 1, usage, format, pool);
    return image ? new Surface(image, 0, 0, nullptr) : nullptr;
}

HRESULT Device::CreateRenderTarget(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                   IDirect3DSurface9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = standaloneSurface(w, h, format, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT format, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                          IDirect3DSurface9** out, HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = standaloneSurface(w, h, format, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreateOffscreenPlainSurface(UINT w, UINT h, D3DFORMAT format, D3DPOOL pool, IDirect3DSurface9** out,
                                            HANDLE*)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = standaloneSurface(w, h, format, 0, pool);
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

// ------------------------------------------------------------------------------------------------ copies

HRESULT Device::UpdateSurface(IDirect3DSurface9* source, const RECT* rect, IDirect3DSurface9* destination,
                              const POINT* point)
{
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || from->image->format != to->image->format) return D3DERR_INVALIDCALL;
    const uint32_t fromSub = from->face * from->image->levels + from->level;
    const uint32_t toSub = to->face * to->image->levels + to->level;
    from->image->memoryFor(fromSub);
    to->image->memoryFor(toSub);
    const Level& a = from->image->data[fromSub];
    Level& b = to->image->data[toSub];
    RECT r = { 0, 0, static_cast<LONG>(a.width), static_cast<LONG>(a.height) };
    if (rect) r = *rect;
    const POINT p = point ? *point : POINT{ 0, 0 };
    if (r.right <= r.left || r.bottom <= r.top || p.x < 0 || p.y < 0) return D3DERR_INVALIDCALL;
    const FormatMap& f = *from->image->format;
    const uint32_t width = std::min<uint32_t>(r.right - r.left, b.width - p.x);
    const uint32_t height = std::min<uint32_t>(r.bottom - r.top, b.height - p.y);
    const uint32_t columns = rowBytes(f, width), rows = rowCount(f, height);
    for (uint32_t y = 0; y < rows; ++y) {
        const size_t src = (static_cast<size_t>(f.block ? r.top / 4 : r.top) + y) * a.pitch +
                           static_cast<size_t>(f.block ? r.left / 4 : r.left) * f.bytes;
        const size_t dst = (static_cast<size_t>(f.block ? p.y / 4 : p.y) + y) * b.pitch +
                           static_cast<size_t>(f.block ? p.x / 4 : p.x) * f.bytes;
        std::memcpy(b.memory.data() + dst, a.memory.data() + src, columns);
    }
    const RECT written = { p.x, p.y, static_cast<LONG>(p.x + width), static_cast<LONG>(p.y + height) };
    to->image->upload(toSub, &written);
    return D3D_OK;
}

HRESULT Device::UpdateTexture(IDirect3DBaseTexture9* source, IDirect3DBaseTexture9* destination)
{
    D9_DEVICE_LOCK();
    BaseTexture* a = fromInterface(source);
    BaseTexture* b = fromInterface(destination);
    if (!a || !b || a->image->format != b->image->format || a->image->faces != b->image->faces)
        return D3DERR_INVALIDCALL;
    const uint32_t skip = a->image->levels - std::min(a->image->levels, b->image->levels);
    for (uint32_t face = 0; face < a->image->faces; ++face) {
        for (uint32_t level = 0; level < b->image->levels && level + skip < a->image->levels; ++level) {
            const Level& from = a->image->at(face, level + skip);
            if (from.memory.empty()) continue;
            const uint32_t sub = face * b->image->levels + level;
            b->image->memoryFor(sub);
            Level& to = b->image->data[sub];
            std::memcpy(to.memory.data(), from.memory.data(), std::min(to.memory.size(), from.memory.size()));
            b->image->upload(sub, nullptr);
        }
    }
    return D3D_OK;
}

HRESULT Device::GetRenderTargetData(IDirect3DSurface9* source, IDirect3DSurface9* destination)
{
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || !from->image->texture) return D3DERR_INVALIDCALL;
    const uint32_t fromSub = from->face * from->image->levels + from->level;
    const uint32_t toSub = to->face * to->image->levels + to->level;
    if (from->image->data[fromSub].width != to->image->data[toSub].width ||
        from->image->data[fromSub].height != to->image->data[toSub].height ||
        from->image->format->bytes != to->image->format->bytes) return D3DERR_INVALIDCALL;
    if (!from->image->download(fromSub)) return D3DERR_INVALIDCALL;
    to->image->memoryFor(toSub);
    const Level& a = from->image->data[fromSub];
    Level& b = to->image->data[toSub];
    std::memcpy(b.memory.data(), a.memory.data(), std::min(a.memory.size(), b.memory.size()));
    return D3D_OK;
}

HRESULT Device::GetFrontBufferData(UINT, IDirect3DSurface9* destination)
{
    D9_DEVICE_LOCK();
    // the back buffer of the last frame stands in for the front buffer (screenshots)
    return destination && backBuffer_ ? GetRenderTargetData(backBuffer_, destination) : D3DERR_INVALIDCALL;
}

HRESULT Device::StretchRect(IDirect3DSurface9* source, const RECT* fromRect, IDirect3DSurface9* destination,
                            const RECT* toRect, D3DTEXTUREFILTERTYPE filter)
{
    D9_DEVICE_LOCK();
    Surface* from = static_cast<Surface*>(source);
    Surface* to = static_cast<Surface*>(destination);
    if (!from || !to || !from->image->texture || !to->image->texture) return D3DERR_INVALIDCALL;
    // A multisampled source is resolved first: whole and same-size copies go straight to the resolve in copyTexture,
    // anything else (sub-rectangle, scaling) resolves to a temporary single-sample image that then acts as the source.
    ImageRef sourceImage = from->image;
    uint32_t sourceFace = from->face, sourceLevel = from->level;
    {
        const Level& m = from->image->at(from->face, from->level);
        if (from->image->texture->samples > 1) {
            const bool whole = (!fromRect || (fromRect->left == 0 && fromRect->top == 0 &&
                                              fromRect->right == static_cast<LONG>(m.width) && fromRect->bottom == static_cast<LONG>(m.height))) &&
                               (!toRect || (toRect->left == 0 && toRect->top == 0 &&
                                            toRect->right == static_cast<LONG>(to->image->at(to->face, to->level).width) &&
                                            toRect->bottom == static_cast<LONG>(to->image->at(to->face, to->level).height)));
            const bool direct = whole && m.width == to->image->at(to->face, to->level).width &&
                                m.height == to->image->at(to->face, to->level).height &&
                                from->image->texture->format == to->image->texture->format && to->image->texture->samples == 1 &&
                                !(from->image->usage & D3DUSAGE_DEPTHSTENCIL);
            if (!direct) {
                if (from->image->usage & D3DUSAGE_DEPTHSTENCIL) { log("StretchRect: partial copy from a multisampled depth surface is not supported"); return D3DERR_INVALIDCALL; }
                ImageRef temp = createImage(m.width, m.height, 1, 1, 1, D3DUSAGE_RENDERTARGET, from->image->d3dFormat, D3DPOOL_DEFAULT);
                if (!temp || !temp->texture) return D3DERR_INVALIDCALL;
                bf2rhi::Region all;
                list_.copyTexture(temp->texture, all, from->image->texture, all);
                sourceImage = temp;
                sourceFace = 0;
                sourceLevel = 0;
            }
        }
    }
    const Level& a = sourceImage->at(sourceFace, sourceLevel);
    const Level& b = to->image->at(to->face, to->level);
    RECT r = { 0, 0, static_cast<LONG>(a.width), static_cast<LONG>(a.height) };
    RECT w = { 0, 0, static_cast<LONG>(b.width), static_cast<LONG>(b.height) };
    if (fromRect) r = *fromRect;
    if (toRect) w = *toRect;
    const bool sameSize = r.right - r.left == w.right - w.left && r.bottom - r.top == w.bottom - w.top;
    const bool depth = (sourceImage->usage & D3DUSAGE_DEPTHSTENCIL) != 0;
    if (sameSize && sourceImage->texture->format == to->image->texture->format && to->image->texture->samples == 1) {
        bf2rhi::Region src, dst;
        src.face = sourceFace;
        src.level = sourceLevel;
        dst.face = to->face;
        dst.level = to->level;
        if (!depth) { // a depth image can only be copied whole
            src.x = r.left;
            src.y = r.top;
            src.width = r.right - r.left;
            src.height = r.bottom - r.top;
            dst.x = w.left;
            dst.y = w.top;
        }
        list_.copyTexture(to->image->texture, dst, sourceImage->texture, src);
        return D3D_OK;
    }
    Target target;
    target.image = to->image;
    target.face = to->face;
    target.level = to->level;
    return blit(sourceImage, sourceFace * sourceImage->levels + sourceLevel, r, target, w, filter == D3DTEXF_LINEAR)
               ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::ColorFill(IDirect3DSurface9* surface, const RECT* rect, D3DCOLOR color)
{
    D9_DEVICE_LOCK();
    Surface* s = static_cast<Surface*>(surface);
    if (!s || rect || !s->image->texture ||
        !(s->image->texture->usage & bf2rhi::UsageRenderTarget)) return D3DERR_INVALIDCALL;
    const float rgba[4] = { ((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f,
                            (color >> 24) / 255.0f };
    bf2rhi::PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = s->image->texture;
    pass.color[0].face = s->face;
    pass.color[0].level = s->level;
    usePass(pass);
    list_.clear(bf2rhi::ClearColor, rgba, 1.0f, 0);
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ targets and clear

void Device::setTarget(Target& target, IDirect3DSurface9* surface)
{
    D9_DEVICE_LOCK();
    Surface* s = static_cast<Surface*>(surface);
    if (s) s->AddRef();
    if (target.surface) target.surface->Release();
    target.surface = s;
    target.image = s ? s->image : nullptr;
    target.face = s ? s->face : 0;
    target.level = s ? s->level : 0;
}

HRESULT Device::SetRenderTarget(DWORD index, IDirect3DSurface9* surface)
{
    D9_DEVICE_LOCK();
    if (index >= 4 || (index == 0 && !surface)) return D3DERR_INVALIDCALL;
    {   // D3D9 refuses a surface that has no image behind it (a released or foreign surface) instead of dereferencing it
        const Surface* const s = static_cast<const Surface*>(surface);
        if (s && (!s->image || s->face >= s->image->faces || s->level >= s->image->levels)) {
            log("[UAF?] SetRenderTarget(%lu): surface %p without a usable image refused (a released or destroyed surface; set BF2_DX_UAFMARK=1 to name the use after free)",
                static_cast<unsigned long>(index), static_cast<const void*>(s));
            return D3DERR_INVALIDCALL;
        }
    }
    setTarget(targets_[index], surface);
    if (index == 0) {
        const Level& l = targets_[0].image->at(targets_[0].face, targets_[0].level);
        {   // [TEMP] BF2_DX_TARGETLOG=1: each distinct render target (format, size) the first time it is set
            static const bool targetLog = std::getenv("BF2_DX_TARGETLOG") != nullptr;
            static std::set<unsigned long long> seen;
            const unsigned long long key = (unsigned long long(targets_[0].image->d3dFormat) << 48) ^ (unsigned long long(l.width) << 24) ^ l.height;
            if (targetLog && seen.insert(key).second)
                log("target set: D3DFORMAT %u %ux%u depth=%u", unsigned(targets_[0].image->d3dFormat), unsigned(l.width), unsigned(l.height),
                    unsigned(depth_.image ? depth_.image->d3dFormat : 0));
        }
        touch(state.viewport);
        touch(state.scissor);
        state.viewport = { 0, 0, l.width, l.height, 0.0f, 1.0f };
        state.scissor = { 0, 0, static_cast<LONG>(l.width), static_cast<LONG>(l.height) };
    }
    return D3D_OK;
}

HRESULT Device::GetRenderTarget(DWORD index, IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (index >= 4 || !out) return D3DERR_INVALIDCALL;
    *out = targets_[index].surface;
    if (!*out) return D3DERR_NOTFOUND;
    (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetDepthStencilSurface(IDirect3DSurface9* surface)
{
    D9_DEVICE_LOCK();
    setTarget(depth_, surface);
    return D3D_OK;
}

HRESULT Device::GetDepthStencilSurface(IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = depth_.surface;
    if (!*out) return D3DERR_NOTFOUND;
    (*out)->AddRef();
    return D3D_OK;
}

bf2rhi::PassDesc Device::drawPass() const
{
    bf2rhi::PassDesc pass = targetPass();
    static const bool off = std::getenv("BF2_DX_NOREADONLYDEPTH") != nullptr;
    if (off || !pass.depth || pass.depth->samples > 1 || !(pass.depth->usage & bf2rhi::UsageSampled)) return pass;
    const DWORD(&rs)[256] = state.render;
    const bool stencilWrites = rs[D3DRS_STENCILENABLE] && rs[D3DRS_STENCILWRITEMASK] != 0;
    if (rs[D3DRS_ZWRITEENABLE] || stencilWrites) return pass;
    bool reads = list_.inPass() && pass_.depthReadOnly && pass_.depth == pass.depth;   // stay read-only: no pass break for a draw that writes nothing
    for (uint32_t i = 0; i < kStages && !reads; ++i) {
        const BaseTexture* t = fromInterface(state.textures[i]);
        reads = t && t->image && t->image->texture == pass.depth;
    }
    pass.depthReadOnly = reads;
    return pass;
}

bf2rhi::PassDesc Device::targetPass() const
{
    D9_DEVICE_LOCK();
    bf2rhi::PassDesc pass;
    for (uint32_t i = 0; i < 4; ++i) {
        if (!targets_[i].image) continue;
        pass.color[i].texture = targets_[i].image->texture;
        pass.color[i].face = targets_[i].face;
        pass.color[i].level = targets_[i].level;
        pass.colorCount = i + 1;
    }
    if (depth_.image) pass.depth = depth_.image->texture;
    return pass;
}

void Device::usePass(const bf2rhi::PassDesc& pass)
{
    D9_DEVICE_LOCK();
    bool same = list_.inPass() && pass.colorCount == pass_.colorCount && pass.depth == pass_.depth && pass.depthReadOnly == pass_.depthReadOnly;
    for (uint32_t i = 0; same && i < pass.colorCount; ++i)
        same = pass.color[i].texture == pass_.color[i].texture && pass.color[i].face == pass_.color[i].face &&
               pass.color[i].level == pass_.color[i].level;
    if (same) return;
    pass_ = pass;
    if (deferred_) {   // the submit thread opens the pass (Device::expand); this list only notes that one is open
        DeferredItem item;
        item.kind = DeferredItem::Pass;
        item.passOpenBefore = list_.inPass();
        item.offset = static_cast<uint32_t>(list_.data().size());
        item.index = static_cast<uint32_t>(passes_.size());
        passes_.push_back(pass);
        items_.push_back(item);
        list_.setInPass(true);
        return;
    }
    list_.beginPass(pass);
    resetEmittedTextures();   // a pass clears the texture bindings
}

// [CHOSEN, not recovered] Direct3D 9 requires the colour targets and the depth-stencil surface to have the same multisample type; a draw or clear with a
// mismatch is refused (D3DERR_INVALIDCALL, nothing is drawn). The layer used to pass the mismatch on to the backend (a 1-sample full-screen pass such as the
// gas mask with a multisampled depth buffer still bound). BF2_DX_MSAAMISMATCH=pass restores that. Logged: first 8, then a count per perf line.
bool Device::msaaMismatch(const char* what)
{
    if (!depth_.image || !depth_.image->texture) return false;
    const uint32_t depthSamples = depth_.image->texture->samples;
    bool mismatch = false;
    uint32_t colour = 1;
    for (const Target& t : targets_) {
        if (!t.image || !t.image->texture) continue;
        if (t.image->texture->samples != depthSamples) { mismatch = true; colour = t.image->texture->samples; break; }
    }
    if (!mismatch) return false;
    static const bool pass = [] { const char* v = std::getenv("BF2_DX_MSAAMISMATCH"); return v && !std::strcmp(v, "pass"); }();
    if (pass) return false;
    static std::atomic<unsigned> logged{ 0 };
    if (logged.fetch_add(1) < 8)
        log("MSAA mismatch: %s refused, colour target %u samples, depth buffer %u samples (as Direct3D 9; BF2_DX_MSAAMISMATCH=pass keeps it)", what, colour, depthSamples);
    return true;
}

HRESULT Device::Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
    D9_DEVICE_LOCK();
    if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && msaaMismatch("Clear")) return D3DERR_INVALIDCALL;   // a colour-only clear does not touch the depth buffer
    const float rgba[4] = { ((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f,
                            (color >> 24) / 255.0f };
    // D3D9 rejects the whole clear when it names a buffer that is not there
    if ((flags & (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL)) && !depth_.image) return D3DERR_INVALIDCALL;
    uint32_t what = 0;
    if (flags & D3DCLEAR_TARGET) what |= bf2rhi::ClearColor;
    if (flags & D3DCLEAR_ZBUFFER) what |= bf2rhi::ClearDepth;
    if (flags & D3DCLEAR_STENCIL) what |= bf2rhi::ClearStencil;
    const bf2rhi::PassDesc pass = targetPass();
    const bf2rhi::TextureRef& depth = pass.depth;
    usePass(pass);
    // D3D9 clears only the viewport, D3D11 the whole image. A partial clear is drawn.
    const Level* l = targets_[0].image ? &targets_[0].image->at(targets_[0].face, targets_[0].level) : nullptr;
    const D3DVIEWPORT9& v = state.viewport;
    const bool whole = !count && l && !v.X && !v.Y && v.Width >= l->width && v.Height >= l->height &&
                       !(state.render[D3DRS_SCISSORTESTENABLE]);
    if (whole || !l) {
        list_.clear(what, rgba, z, static_cast<uint8_t>(stencil));
        return D3D_OK;
    }
    std::vector<D3DRECT> areas;
    RECT bounds = { static_cast<LONG>(v.X), static_cast<LONG>(v.Y), static_cast<LONG>(v.X + v.Width),
                    static_cast<LONG>(v.Y + v.Height) };
    if (state.render[D3DRS_SCISSORTESTENABLE]) IntersectRect(&bounds, &bounds, &state.scissor);
    for (DWORD i = 0; i < std::max<DWORD>(count, 1); ++i) {
        RECT r = bounds;
        if (count && rects) {
            const RECT a = { rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2 };
            IntersectRect(&r, &a, &bounds);
        }
        if (r.right > r.left && r.bottom > r.top) areas.push_back({ r.left, r.top, r.right, r.bottom });
    }
    // draw a quad per area with the clear values; the device state is restored afterwards
    State saved = state;
    holdAll(saved, true);
    struct Vertex { float x, y, z, rhw; DWORD color; };
    DWORD (&rs)[256] = state.render;
    rs[D3DRS_ALPHABLENDENABLE] = rs[D3DRS_ALPHATESTENABLE] = rs[D3DRS_SCISSORTESTENABLE] = 0;
    rs[D3DRS_FOGENABLE] = 0;
    rs[D3DRS_CULLMODE] = D3DCULL_NONE;
    rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    rs[D3DRS_ZENABLE] = depth ? TRUE : FALSE;
    rs[D3DRS_ZFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_ZWRITEENABLE] = (flags & D3DCLEAR_ZBUFFER) != 0;
    rs[D3DRS_STENCILENABLE] = (flags & D3DCLEAR_STENCIL) != 0;
    rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_STENCILPASS] = D3DSTENCILOP_REPLACE;
    rs[D3DRS_STENCILREF] = stencil;
    rs[D3DRS_STENCILWRITEMASK] = 0xFF;
    rs[D3DRS_TWOSIDEDSTENCILMODE] = 0;
    for (int i = 0; i < 4; ++i) {
        const D3DRENDERSTATETYPE id = i == 0 ? D3DRS_COLORWRITEENABLE : i == 1 ? D3DRS_COLORWRITEENABLE1
                                    : i == 2 ? D3DRS_COLORWRITEENABLE2 : D3DRS_COLORWRITEENABLE3;
        rs[id] = (flags & D3DCLEAR_TARGET) ? 0xF : 0;
    }
    bindHeld(state.vertexShader, static_cast<VertexShader*>(nullptr));
    bindHeld(state.pixelShader, static_cast<PixelShader*>(nullptr));
    state.stage[0][D3DTSS_COLOROP] = state.stage[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG1;
    state.stage[0][D3DTSS_COLORARG1] = state.stage[0][D3DTSS_ALPHAARG1] = D3DTA_DIFFUSE;
    state.stage[1][D3DTSS_COLOROP] = D3DTOP_DISABLE;
    state.viewport.MinZ = 0.0f;
    state.viewport.MaxZ = 1.0f;
    for (const D3DRECT& a : areas) {
        const float x0 = a.x1 - 0.5f, y0 = a.y1 - 0.5f, x1 = a.x2 - 0.5f, y1 = a.y2 - 0.5f;
        const Vertex quad[4] = { { x0, y0, z, 1, color }, { x1, y0, z, 1, color }, { x0, y1, z, 1, color },
                                 { x1, y1, z, 1, color } };
        if (prepareDraw(D3DPT_TRIANGLESTRIP, declarationForFvf(D3DFVF_XYZRHW | D3DFVF_DIFFUSE),
                        D3DFVF_XYZRHW | D3DFVF_DIFFUSE)) {
            uint32_t offset;
            const bf2rhi::BufferRef buffer = scratch(bf2rhi::BufferKind::Vertex, quad, sizeof quad, offset);
            bindStreamBuffer(0, buffer, offset, sizeof(Vertex));
            drawArrays(4, 0);
            finishDraw();
        }
    }
    holdAll(state, false);
    state = saved; // takes over the holds
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ presentation

void Device::defaults()
{
    D9_DEVICE_LOCK();
    holdAll(state, false);
    state = State();
    DWORD (&rs)[256] = state.render;
    auto f = [](float v) { DWORD d; std::memcpy(&d, &v, 4); return d; };
    rs[D3DRS_ZENABLE] = parameters_.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
    rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
    rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
    rs[D3DRS_ZWRITEENABLE] = TRUE;
    rs[D3DRS_LASTPIXEL] = TRUE;
    rs[D3DRS_SRCBLEND] = rs[D3DRS_SRCBLENDALPHA] = D3DBLEND_ONE;
    rs[D3DRS_DESTBLEND] = rs[D3DRS_DESTBLENDALPHA] = D3DBLEND_ZERO;
    rs[D3DRS_CULLMODE] = D3DCULL_CCW;
    rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
    rs[D3DRS_ALPHAFUNC] = rs[D3DRS_STENCILFUNC] = rs[D3DRS_CCW_STENCILFUNC] = D3DCMP_ALWAYS;
    rs[D3DRS_BLENDOP] = rs[D3DRS_BLENDOPALPHA] = D3DBLENDOP_ADD;
    rs[D3DRS_STENCILFAIL] = rs[D3DRS_STENCILZFAIL] = rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
    rs[D3DRS_CCW_STENCILFAIL] = rs[D3DRS_CCW_STENCILZFAIL] = rs[D3DRS_CCW_STENCILPASS] = D3DSTENCILOP_KEEP;
    rs[D3DRS_STENCILMASK] = rs[D3DRS_STENCILWRITEMASK] = rs[D3DRS_TEXTUREFACTOR] = rs[D3DRS_BLENDFACTOR] = 0xFFFFFFFF;
    rs[D3DRS_COLORWRITEENABLE] = rs[D3DRS_COLORWRITEENABLE1] = rs[D3DRS_COLORWRITEENABLE2] =
        rs[D3DRS_COLORWRITEENABLE3] = 0xF;
    rs[D3DRS_FOGEND] = f(1.0f);
    rs[D3DRS_FOGDENSITY] = f(1.0f);
    rs[D3DRS_POINTSIZE] = f(1.0f);
    rs[D3DRS_LIGHTING] = TRUE;
    rs[D3DRS_CLIPPING] = TRUE;
    rs[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
    rs[D3DRS_MULTISAMPLEMASK] = 0xFFFFFFFF;
    for (auto& s : state.sampler) {
        s[D3DSAMP_ADDRESSU] = s[D3DSAMP_ADDRESSV] = s[D3DSAMP_ADDRESSW] = D3DTADDRESS_WRAP;
        s[D3DSAMP_MAGFILTER] = s[D3DSAMP_MINFILTER] = D3DTEXF_POINT;
        s[D3DSAMP_MIPFILTER] = D3DTEXF_NONE;
        s[D3DSAMP_MAXANISOTROPY] = 1;
    }
    for (uint32_t i = 0; i < 8; ++i) {
        DWORD (&s)[33] = state.stage[i];
        s[D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
        s[D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        s[D3DTSS_COLORARG1] = s[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        s[D3DTSS_COLORARG2] = s[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        s[D3DTSS_TEXCOORDINDEX] = i;
    }
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    if (backBuffer_) SetRenderTarget(0, backBuffer_);
    if (autoDepth_) SetDepthStencilSurface(autoDepth_);
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* p)
{
    D9_DEVICE_LOCK();
    if (!p) return D3DERR_INVALIDCALL;
    flush();
    syncGpu();
    resetEmitted();
    if (deferred_) {   // nothing recorded may keep the old back buffer alive through the resize
        items_.clear();
        passes_.clear();
        for (size_t i = 0; i < packetCount_; ++i) {
            for (bf2rhi::TextureRef& t : packets_[i].texture) t.reset();
            for (DrawPacket::Stream& s : packets_[i].stream) s.buffer.reset();
            packets_[i].indexBuffer.reset();
        }
        packetCount_ = 0;
        pending_ = nullptr;
        for (Held* h : held_) h->drop();
        held_.clear();
        for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
        list_.reset();
    }
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    if (backBuffer_) backBuffer_->Release();
    if (autoDepth_) autoDepth_->Release();
    backBuffer_ = autoDepth_ = nullptr;
    swapTexture_.reset();

    RECT client = {};
    if (window_) GetClientRect(window_, &client);
    if (!p->BackBufferWidth) p->BackBufferWidth = std::max<LONG>(1, client.right);
    if (!p->BackBufferHeight) p->BackBufferHeight = std::max<LONG>(1, client.bottom);
    if (p->BackBufferFormat == D3DFMT_UNKNOWN) p->BackBufferFormat = D3DFMT_X8R8G8B8;
    p->BackBufferCount = std::max<UINT>(1, p->BackBufferCount);
    parameters_ = *p;

    // The back buffer is an image of ours; Present copies it to the window. That keeps GetRenderTargetData and
    // StretchRect from the back buffer working as on D3D9.
    // MSAA (D3D9 profile "setAntialiasing" -> PresentParameters.MultiSampleType): the back buffer and auto depth buffer are
    // multisampled; Present and StretchRect resolve. BF2_DX_MSAA=<2..8> forces a count, =0 disables. [CHOSEN, not recovered]
    {
        uint32_t want = p->MultiSampleType >= D3DMULTISAMPLE_2_SAMPLES ? static_cast<uint32_t>(p->MultiSampleType) : 1u;
        if (const char* v = std::getenv("BF2_DX_MSAA")) want = static_cast<uint32_t>(std::atoi(v));
        creatingSamples_ = want > 1 ? gpu_->supportedSamples(bf2rhi::Format::BGRA8, want) : 1u;
        if (want > 1 && creatingSamples_ < 2) log("MSAA %ux requested but the backend offers none: rendering without AA", want);
        else if (creatingSamples_ > 1) log("MSAA: back buffer and auto depth use %u samples (requested %u)", creatingSamples_, want);
    }
    backBuffer_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat,
                                    D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
    if (!backBuffer_) { creatingSamples_ = 1; return D3DERR_INVALIDCALL; }
    if (p->EnableAutoDepthStencil) {
        autoDepth_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->AutoDepthStencilFormat,
                                       D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
        if (!autoDepth_) { creatingSamples_ = 1; return D3DERR_INVALIDCALL; }
    }
    creatingSamples_ = 1;
    if (window_) {
        swapTexture_ = gpu_->createSwapChain(window_, p->BackBufferWidth, p->BackBufferHeight, !p->Windowed);
        if (!swapTexture_) {
            log("swap chain: %s", gpu_->lastError().c_str());
            return D3DERR_INVALIDCALL;
        }
    }
    defaults();
    return D3D_OK;
}

bool Device::init(HWND window, D3DPRESENT_PARAMETERS& parameters)
{
    D9_DEVICE_LOCK();
    window_ = window;
    std::vector<uint8_t> zeros(256);
    {   // [CHOSEN, not recovered] BF2_DX_MISSING=w|one|zero: what a vertex shader input reads when the declaration has no such element.
        // zero (default, as before) = 0,0,0,0; w = 0,0,0,1 (what a D3D9 vertex shader reads from an unbound input register);
        // one = 1,1,1,1 (the fixed function colour default). Tests the far black tree trunks (a far LOD without vertex colour or normal).
        // Every missing element reads offset 0 of this buffer with stride 0.
        const char* mode = std::getenv("BF2_DX_MISSING");
        const float one = 1.0f;
        if (mode && !_stricmp(mode, "w")) std::memcpy(zeros.data() + 12, &one, 4);
        else if (mode && !_stricmp(mode, "one")) for (int i = 0; i < 4; ++i) std::memcpy(zeros.data() + i * 4, &one, 4);
    }
    zeros_ =gpu_->createBuffer(bf2rhi::BufferKind::Vertex, 256, false, zeros.data());
    bf2rhi::TextureDesc black;
    black.format = bf2rhi::Format::RGBA8;
    black_ = gpu_->createTexture(black);
    if (!zeros_ || !black_) return false;
    const uint8_t pixel[4] = { 0, 0, 0, 255 };
    list_.updateTexture(black_, bf2rhi::Region{ 0, 0, 0, 0, 0, 1, 1, 1 }, pixel, 4, 4, 4);
    return SUCCEEDED(Reset(&parameters));
}

// [TEMP] BF2_DX_SHOTAT=<n>[,<n>...] (frames) and BF2_DX_SHOTDIR=<folder>: writes the back buffer of those frames as shot-<n>.bmp, read back from the
// GPU, so a picture can be taken without the desktop (a window capture of the legacy swap chain was black on this PC).
namespace {
std::atomic<unsigned long long> g_lastPresentTick{ 0 };
}

// [TEMP] BF2_DX_PIXEL=x,y,frame: in that frame (counted in Presents) every draw that changes the pixel (x,y) of the first colour target
// logs one line: the draw index, the old and new colour, and the draw's diagnostic line (technique, vertex declaration, textures,
// constants: needs BF2_DX_BLACKWATCH=1 for the line). Immediate mode only (not with DEFER/SPLIT). Slow on purpose: it reads the
// target back after every draw of that one frame. RETIRE-WHEN: the black far trunks and the shade brightness are found.
std::atomic<unsigned long long> g_presentCount{ 0 };

void Device::pixelProbe()
{
    struct Config { bool on = false; uint32_t x = 0, y = 0; unsigned long long frame = 0; };
    static const Config cfg = [] {
        Config c;
        if (const char* v = std::getenv("BF2_DX_PIXEL")) {
            unsigned x = 0, y = 0; unsigned long long f = 0;
            if (std::sscanf(v, "%u,%u,%llu", &x, &y, &f) == 3) { c.on = true; c.x = x; c.y = y; c.frame = f; }
        }
        return c;
    }();
    if (!cfg.on || g_presentCount.load() != cfg.frame) return;
    if (deferred_) {
        static bool said = false;
        if (!said) { said = true; log("[pixel] BF2_DX_PIXEL needs immediate mode (no DEFER/SPLIT): off"); }
        return;
    }
    const Target& t = targets_[0];
    if (!t.image || !t.image->texture || t.image->data.empty()) return;
    flush();
    syncGpu();
    std::vector<uint8_t> px;
    if (!gpu_->readTexture(t.image->texture, t.level, t.face, px)) return;
    const uint32_t w = t.image->data[0].width, h = t.image->data[0].height;
    if (!w || !h || px.size() < size_t(w) * h * 4) return;
    const uint32_t x = std::min(cfg.x, w - 1), y = std::min(cfg.y, h - 1);
    const uint8_t* q = &px[(size_t(y) * w + x) * 4];
    static uint32_t last = 0xFFFFFFFFu;
    static unsigned shown = 0;
    const uint32_t now = uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24;
    if (now == last) return;
    const size_t index = diagDraws(0).empty() ? 0 : diagDraws(0).size() - 1;
    std::fprintf(stderr, "[pixel] frame %llu draw #%zu target %ux%u (%u,%u): %02x%02x%02x%02x -> %02x%02x%02x%02x | %s\n", g_presentCount.load(), index, w, h, x, y,
                 last & 255, (last >> 8) & 255, (last >> 16) & 255, last >> 24, q[0], q[1], q[2], q[3],
                 diagDraws(0).empty() ? "(no BF2_DX_BLACKWATCH: no draw line)" : diagDraws(0).back().c_str());
    last = now;
    ++shown;
}

void Device::dumpFrameIfAsked()
{
    diagDrawIndex() = 0;
    g_presentCount.fetch_add(1);
    {   // Watchdog: a Present is missing for more than 5 s -> one log line per 5 s (no device access, so it cannot deadlock)
        g_lastPresentTick.store(GetTickCount64());
        static const bool started = [] {
            std::thread([] {
                for (;;) {
                    Sleep(5000);
                    const unsigned long long last = g_lastPresentTick.load();
                    const unsigned long long now = GetTickCount64();
                    if (last && now - last > 5000)
                        std::fprintf(stderr, "[watchdog] no Present for %llu s (game thread or draw thread stuck; see dump hints in dx-mt-design.md)\n", (now - last) / 1000);
                }
            }).detach();
            return true;
        }();
        (void)started;
    }
    {   // BF2_RUN_LABEL=<text>: renderer and run label in the window title, so runs can be told apart (self tests)
        static const char* const label = std::getenv("BF2_RUN_LABEL");
        static unsigned frames = 0;
        if (label && window_ && (frames++ % 120) == 0) {
            // Never SetWindowText here: it sends WM_SETTEXT to the window's thread and waits, and the game thread waits for this
            // (draw) thread -> deadlock (2026-12-22 freeze). SendNotifyMessage returns at once; the text lives in a static buffer.
            static char title[256];
            std::snprintf(title, sizeof title, "[%s] %s", parent_->d3d12 ? "DX12" : "DX11", label);
            SendNotifyMessageA(window_, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(title));
        }
    }
    static const char* const watch = std::getenv("BF2_DX_BLACKWATCH");
    if (watch && backBuffer_ && backBuffer_->image && backBuffer_->image->texture) {
        // [TEMP] BF2_DX_BLACKWATCH=1: reads every frame back, counts near black pixels in the lower 60 % of the picture and writes
        // the frame as black-<frame>.bmp when the count jumps (black flashing ground squares hunt). Slow on purpose.
        // A one frame flash: blocks (8x8) that are black in frame n-1 but bright in frames n-2 and n. Frame n-1 is written.
        static unsigned long long n = 0;
        static std::vector<uint8_t> prevFull, small2, small1;
        ++n;
        flush();
        syncGpu();
        std::vector<uint8_t> px;
        const uint32_t w = parameters_.BackBufferWidth, h = parameters_.BackBufferHeight;
        if (n > 600 && gpu_->readTexture(backBuffer_->image->texture, 0, 0, px) && px.size() >= size_t(w) * h * 4) {
            const uint32_t bw = w / 8, bh = h / 8;
            std::vector<uint8_t> now(size_t(bw) * bh);
            for (uint32_t by = 0; by < bh; ++by)
                for (uint32_t bx = 0; bx < bw; ++bx) {
                    const uint8_t* q = &px[(size_t(by * 8 + 4) * w + bx * 8 + 4) * 4];
                    now[size_t(by) * bw + bx] = uint8_t(std::max(q[0], std::max(q[1], q[2])));
                }
            if (small2.size() == now.size() && small1.size() == now.size()) {
                size_t flash = 0;
                for (uint32_t by = bh * 2 / 5; by < bh; ++by)
                    for (uint32_t bx = 0; bx < bw; ++bx) {
                        const size_t k = size_t(by) * bw + bx;
                        if (small1[k] < 10 && small2[k] > 40 && now[k] > 40) ++flash;
                    }
                static unsigned saved = 0;
                if (flash >= 40 && saved < 40) {
                    ++saved;
                    const char* dir = std::getenv("BF2_DX_SHOTDIR");
                    char name[512];
                    std::snprintf(name, sizeof name, "%s\\\\black-%llu.bmp", dir ? dir : ".", n - 1);
                    if (FILE* f = std::fopen(name, "wb")) {
                        const uint32_t bytes = w * h * 4;
                        uint8_t head[54] = { 'B', 'M' };
                        auto put = [&](int at2, uint32_t v) { std::memcpy(head + at2, &v, 4); };
                        put(2, 54 + bytes); put(10, 54); put(14, 40); put(18, w); put(22, uint32_t(-int32_t(h))); head[26] = 1; head[28] = 32; put(34, bytes);
                        std::fwrite(head, 1, 54, f); std::fwrite(prevFull.data(), 1, bytes, f); std::fclose(f);
                    }
                    log("blackwatch: one frame black flash in frame %llu, %zu blocks of 8x8 (%zu draws, lines follow)", n - 1, flash, diagDraws(1).size());
                    if (flash >= 150) for (const std::string& line : diagDraws(1)) std::fprintf(stderr, "[blackwatch draw %llu] %s\n", n - 1, line.c_str());
                }
            }
            {   // [TEMP] BF2_DX_DRAWFRAME=<n>: every draw line of frame n-1 (needs BF2_DX_BLACKWATCH=1), to find which draws a picture fault comes from
                static const unsigned long long want = [] { const char* t = std::getenv("BF2_DX_DRAWFRAME"); return t ? std::strtoull(t, nullptr, 10) : 0ull; }();
                if (want && n == want)
                    for (size_t i = 0; i < diagDraws(1).size(); ++i) std::fprintf(stderr, "[drawframe %llu #%zu] %s\n", n - 1, i, diagDraws(1)[i].c_str());
            }
            diagDraws(1).swap(diagDraws(0));
            diagDraws(0).clear();
            small2.swap(small1);
            small1 = now;
            prevFull.swap(px);
        }
    }
    static const char* const at = std::getenv("BF2_DX_SHOTAT");
    if (!at || !backBuffer_ || !backBuffer_->image || !backBuffer_->image->texture) return;
    static unsigned long long frame = 0;
    ++frame;
    const char* dir = std::getenv("BF2_DX_SHOTDIR");
    for (const char* p = at; *p;) {
        char* end = nullptr;
        const unsigned long long want = std::strtoull(p, &end, 10);
        if (end == p) break;
        p = *end == ',' ? end + 1 : end;
        if (want != frame) continue;
        flush();
        syncGpu();
        std::vector<uint8_t> pixels;
        if (!gpu_->readTexture(backBuffer_->image->texture, 0, 0, pixels)) { log("shot %llu: readback failed", frame); return; }
        const uint32_t w = parameters_.BackBufferWidth, h = parameters_.BackBufferHeight;
        if (pixels.size() < size_t(w) * h * 4) { log("shot %llu: unexpected size %zu", frame, pixels.size()); return; }
        char name[512];
        std::snprintf(name, sizeof name, "%s\\shot-%llu.bmp", dir ? dir : ".", frame);
        if (FILE* f = std::fopen(name, "wb")) {
            const uint32_t bytes = w * h * 4;
            uint8_t head[54] = { 'B', 'M' };
            auto put = [&](int at2, uint32_t v) { std::memcpy(head + at2, &v, 4); };
            put(2, 54 + bytes); put(10, 54); put(14, 40); put(18, w); put(22, uint32_t(-int32_t(h))); head[26] = 1; head[28] = 32; put(34, bytes);
            std::fwrite(head, 1, 54, f);
            std::fwrite(pixels.data(), 1, bytes, f);
            std::fclose(f);
            log("shot %llu written: %s", frame, name);
        }
    }
}

HRESULT Device::Present(const RECT*, const RECT*, HWND, const RGNDATA*)
{
    D9_DEVICE_LOCK();
    if (swapTexture_) {
        bf2rhi::Region all;
        list_.copyTexture(swapTexture_, all, backBuffer_->image->texture, all);
    }
    dumpFrameIfAsked();
    const UINT interval = parameters_.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : 1;
    const unsigned long long started = perfNow();
    bool presented = true;
    if (async_ && swapTexture_) {
        enqueue(true, interval);   // submit and present run on the submit thread
        presented = lastPresentOk_.load();   // the result of the frame before: device loss is reported one frame late
        scratchUsed_[0] = scratchUsed_[1] = 0;
    } else {
        flush();
        scratchUsed_[0] = scratchUsed_[1] = 0;
        if (!swapTexture_) return D3D_OK;
        presented = gpu_->present(interval);
    }
    PerfStats& perf = perfStats();
    const unsigned long long now = perfNow();
    perf.present += now - started;
    if (++perf.frames >= PerfStats::PerfFrames) {
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / perf.frames;
        if (perf.lastWall)
            log("perf: %u frames, %.1f ms/frame (%.1f fps): draw setup %.2f (shader link %.2f, pipeline %.2f), "
                "submit %.2f, present %.2f, effect begin/apply/end %.2f (save %.2f, apply %.2f, restore %.2f, commit %.2f x%llu); %llu draws/frame, %llu effect begins/frame, "
                "%zu pipelines, interval %u; %llu draws/frame inside DrawList lists",
                perf.frames, (now - perf.lastWall) * ms, 1000.0 / ((now - perf.lastWall) * ms), perf.prepare * ms,
                perf.link * ms, perf.pipeline * ms, perf.flush * ms, perf.present * ms, perf.effect * ms, perf.effectSave * ms, perf.effectApply * ms, perf.effectRestore * ms, perf.effectCommit * ms, perf.effectCommits / perf.frames,
                perf.draws / perf.frames, perf.effectBegins / perf.frames, pipelines_.size(), interval, perf.listDraws / perf.frames);
        if (perf.lastWall)
            log("perf: constant packing %.2f ms/frame in the effect apply (%llu packs, %llu KB per frame, %llu blocks kept unchanged; the rest of apply is parameter evaluation and state setters)",
                perf.effectPack * ms, perf.effectPacks / perf.frames, perf.effectPackBytes / 1024 / perf.frames, perf.effectPackSkips / perf.frames);
        if (perf.lastWall && (perf.effectPlanApplies || perf.effectOldApplies))
            log("perf: pass plan %llu applies/frame (%llu constant blocks written, %llu skipped by the effect version, %llu dynamic states), old walk %llu applies/frame",
                perf.effectPlanApplies / perf.frames, perf.effectPlanPacks / perf.frames, perf.effectPlanFast / perf.frames, perf.effectPlanDynamic / perf.frames, perf.effectOldApplies / perf.frames);
        perf.effectPlanApplies = perf.effectOldApplies = perf.effectPlanPacks = perf.effectPlanFast = perf.effectPlanDynamic = 0;
        perf.effectPack = perf.effectPacks = perf.effectPackBytes = perf.effectPackSkips = 0;
        if (perf.lastWall && (perf.dropTarget || perf.dropShader || perf.dropLink || perf.dropPipeline || perf.dropIndices ||
                              perf.effectFailed))
            log("perf: dropped draws per frame: no target/declaration %llu, no shader %llu, link failed %llu, "
                "pipeline failed %llu, no index buffer %llu; effect calls refused %llu",
                perf.dropTarget / perf.frames, perf.dropShader / perf.frames, perf.dropLink / perf.frames,
                perf.dropPipeline / perf.frames, perf.dropIndices / perf.frames, perf.effectFailed / perf.frames);
        if (perf.lastWall && !perf.techniques.empty()) {
            std::string line = "perf: effect begins per frame by technique:";
            for (const auto& t : perf.techniques) {
                char count[32];
                std::snprintf(count, sizeof count, "=%.2f", double(t.second) / perf.frames);
                line += " " + t.first + count;
            }
            log("%s", line.c_str());
        }
        perf.techniques.clear();
        perf.dropTarget = perf.dropShader = perf.dropLink = perf.dropPipeline = perf.dropIndices = perf.effectFailed = 0;
        perf.lastWall = now;
        perf.frames = 0;
        if (async_) {
            log("perf: run-ahead: frames queued at Present avg %.2f max %u (limit %u frames)",
                queuedSamples_ ? double(queuedSum_) / double(queuedSamples_) : 0.0, queuedMax_, frameAhead_);
            log("perf: draw thread waited %.2f ms/frame for the submit thread", stallTicks_ * ms);
            log("perf: syncGpu (read-backs, Reset): %.2f ms/frame waiting, %llu calls in this period", syncTicks_.load() * ms, syncCount_.load());
            syncTicks_ = 0;
            syncCount_ = 0;
            stallTicks_ = 0;
            queuedSum_ = queuedSamples_ = 0;
            queuedMax_ = 0;
        }
        if (async_) log("perf: submit thread busy %.2f ms/frame (chunk %u draws, %u parallel recorders; the draw thread's own submit above is then only the hand-off)",
                        consumerTicks_.exchange(0) * ms, chunkDraws_, gpu_->parallelWorkers());
        if (split_) log("perf: translate thread busy %.2f ms/frame (stage 1 of BF2_DX_SPLIT)", translateTicks_.exchange(0) * ms);
        perf.listDraws = perf.listEffectBegins = 0;
        perf.effectCommit = perf.effectCommits = perf.effectSave = perf.effectApply = perf.effectRestore = perf.effect = perf.effectBegins = perf.draws = perf.prepare = perf.link = perf.pipeline = perf.flush = perf.present = 0;
    }
    return presented ? D3D_OK : D3DERR_DEVICELOST;
}

HRESULT Device::GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out)
{
    D9_DEVICE_LOCK();
    if (!out || !backBuffer_) return D3DERR_INVALIDCALL;
    backBuffer_->AddRef();
    *out = backBuffer_;
    return D3D_OK;
}

HRESULT Device::GetSwapChain(UINT index, IDirect3DSwapChain9** out)
{
    D9_DEVICE_LOCK();
    if (index || !out) return D3DERR_INVALIDCALL;
    if (!swapChain_) {
        swapChain_ = new SwapChain;
        swapChain_->device = this;
    }
    swapChain_->AddRef();
    *out = swapChain_;
    return D3D_OK;
}

HRESULT Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**)
{
    D9_DEVICE_LOCK();
    stub("IDirect3DDevice9::CreateAdditionalSwapChain");
    return D3DERR_NOTAVAILABLE;
}

HRESULT Device::GetDirect3D(IDirect3D9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    parent_->AddRef();
    *out = parent_;
    return D3D_OK;
}

HRESULT Device::GetDisplayMode(UINT, D3DDISPLAYMODE* out) { return parent_->GetAdapterDisplayMode(0, out); }

HRESULT Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = { 0, D3DDEVTYPE_HAL, window_, D3DCREATE_HARDWARE_VERTEXPROCESSING };
    return D3D_OK;
}

BOOL Device::ShowCursor(BOOL) { return FALSE; }

HRESULT Device::GetRasterStatus(UINT, D3DRASTER_STATUS* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = { FALSE, 0 };
    return D3D_OK;
}

// [CHOSEN, not recovered] Gamma ramps are kept but not applied yet (D3D9 applied them in full screen only).
void Device::SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP* ramp) { if (ramp) gamma_ = *ramp; }
void Device::GetGammaRamp(UINT, D3DGAMMARAMP* out) { if (out) *out = gamma_; }

// ------------------------------------------------------------------------------------------------ simple state

HRESULT Device::SetTransform(D3DTRANSFORMSTATETYPE type, const D3DMATRIX* m)
{
    D9_DEVICE_LOCK();
    if (!m) return D3DERR_INVALIDCALL;
    touch(state.transforms);
    state.transforms[type] = *m;
    return D3D_OK;
}

HRESULT Device::GetTransform(D3DTRANSFORMSTATETYPE type, D3DMATRIX* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    const auto found = state.transforms.find(type);
    if (found != state.transforms.end()) *out = found->second;
    else {
        std::memset(out, 0, sizeof *out);
        out->_11 = out->_22 = out->_33 = out->_44 = 1.0f;
    }
    return D3D_OK;
}

HRESULT Device::SetViewport(const D3DVIEWPORT9* v)
{
    D9_DEVICE_LOCK();
    if (!v) return D3DERR_INVALIDCALL;
    touch(state.viewport);
    state.viewport = *v;
    return D3D_OK;
}

HRESULT Device::GetViewport(D3DVIEWPORT9* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.viewport;
    return D3D_OK;
}

HRESULT Device::SetScissorRect(const RECT* r)
{
    D9_DEVICE_LOCK();
    if (!r) return D3DERR_INVALIDCALL;
    touch(state.scissor);
    state.scissor = *r;
    return D3D_OK;
}

HRESULT Device::GetScissorRect(RECT* out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.scissor;
    return D3D_OK;
}

HRESULT Device::SetClipPlane(DWORD i, const float* plane)
{
    D9_DEVICE_LOCK();
    if (i >= 6 || !plane) return D3DERR_INVALIDCALL;
    touch(state.clipPlane[i]);
    std::memcpy(state.clipPlane[i], plane, sizeof state.clipPlane[i]);
    return D3D_OK;
}

HRESULT Device::GetClipPlane(DWORD i, float* out)
{
    D9_DEVICE_LOCK();
    if (i >= 6 || !out) return D3DERR_INVALIDCALL;
    std::memcpy(out, state.clipPlane[i], sizeof state.clipPlane[i]);
    return D3D_OK;
}

HRESULT Device::SetRenderState(D3DRENDERSTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (static_cast<unsigned>(id) >= 256) return D3DERR_INVALIDCALL;
    touch(state.render[id]);
    state.render[id] = value;
    // [TEMP] first few vendor alpha-to-coverage codes seen (D3DRS_ADAPTIVETESS_Y 'ATOC', D3DRS_POINTSIZE 'A2M0'/'A2M1')
    if ((id == D3DRS_ADAPTIVETESS_Y || id == D3DRS_POINTSIZE) && value > 0x1000000u) {
        static int shown = 0;
        if (shown++ < 6) log("[TEMP a2c] SetRenderState(%d) = 0x%08X", static_cast<int>(id), static_cast<unsigned>(value));
    }
    return D3D_OK;
}

HRESULT Device::GetRenderState(D3DRENDERSTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (static_cast<unsigned>(id) >= 256 || !out) return D3DERR_INVALIDCALL;
    *out = state.render[id];
    return D3D_OK;
}

namespace {

// D3D9 sampler numbers: 0..15 for pixel shaders, D3DVERTEXTEXTURESAMPLER0.. for vertex shaders.
int stageIndex(DWORD stage)
{
    if (stage < 16) return static_cast<int>(stage);
    if (stage >= D3DVERTEXTEXTURESAMPLER0 && stage <= D3DVERTEXTEXTURESAMPLER3)
        return static_cast<int>(kVertexStage0 + stage - D3DVERTEXTEXTURESAMPLER0);
    return -1;
}

} // namespace

HRESULT Device::SetTexture(DWORD stage, IDirect3DBaseTexture9* texture)
{
    D9_DEVICE_LOCK();
    const int i = stageIndex(stage);
    if (i < 0) return D3DERR_INVALIDCALL;
    touch(state.textures[i]);
    bindHeld(state.textures[i], texture);
    return D3D_OK;
}

HRESULT Device::GetTexture(DWORD stage, IDirect3DBaseTexture9** out)
{
    D9_DEVICE_LOCK();
    const int i = stageIndex(stage);
    if (i < 0 || !out) return D3DERR_INVALIDCALL;
    *out = state.textures[i];
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (stage >= 8 || static_cast<unsigned>(id) >= 33) return D3DERR_INVALIDCALL;
    touch(state.stage[stage][id]);
    state.stage[stage][id] = value;
    return D3D_OK;
}

HRESULT Device::GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (stage >= 8 || static_cast<unsigned>(id) >= 33 || !out) return D3DERR_INVALIDCALL;
    *out = state.stage[stage][id];
    return D3D_OK;
}

HRESULT Device::SetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE id, DWORD value)
{
    D9_DEVICE_LOCK();
    if (stage == D3DDMAPSAMPLER) return D3D_OK; // displacement mapping: no such stage in D3D11
    const int i = stageIndex(stage);
    if (i < 0 || static_cast<unsigned>(id) >= 14) return D3DERR_INVALIDCALL;
    touch(state.sampler[i][id]);
    state.sampler[i][id] = value;
    return D3D_OK;
}

HRESULT Device::GetSamplerState(DWORD stage, D3DSAMPLERSTATETYPE id, DWORD* out)
{
    D9_DEVICE_LOCK();
    if (stage == D3DDMAPSAMPLER && out) {
        *out = 0;
        return D3D_OK;
    }
    const int i = stageIndex(stage);
    if (i < 0 || static_cast<unsigned>(id) >= 14 || !out) return D3DERR_INVALIDCALL;
    *out = state.sampler[i][id];
    return D3D_OK;
}

HRESULT Device::SetStreamSource(UINT stream, IDirect3DVertexBuffer9* buffer, UINT offset, UINT stride)
{
    D9_DEVICE_LOCK();
    if (stream >= kStreams) return D3DERR_INVALIDCALL;
    touch(state.streams[stream]);
    touch(state.streamOffset[stream]);
    touch(state.streamStride[stream]);
    bindHeld(state.streams[stream], static_cast<VertexBuffer*>(buffer));
    state.streamOffset[stream] = offset;
    state.streamStride[stream] = stride;
    return D3D_OK;
}

HRESULT Device::GetStreamSource(UINT stream, IDirect3DVertexBuffer9** out, UINT* offset, UINT* stride)
{
    D9_DEVICE_LOCK();
    if (stream >= kStreams || !out) return D3DERR_INVALIDCALL;
    *out = state.streams[stream];
    if (*out) (*out)->AddRef();
    if (offset) *offset = state.streamOffset[stream];
    if (stride) *stride = state.streamStride[stream];
    return D3D_OK;
}

HRESULT Device::SetStreamSourceFreq(UINT, UINT setting)
{
    D9_DEVICE_LOCK();
    if (setting == 1) return D3D_OK;
    stub("IDirect3DDevice9::SetStreamSourceFreq (instancing)");
    return D3DERR_INVALIDCALL;
}

HRESULT Device::GetStreamSourceFreq(UINT stream, UINT* setting)
{
    D9_DEVICE_LOCK();
    if (stream >= 16 || !setting) return D3DERR_INVALIDCALL; // the D3D9 limit; we bind fewer
    *setting = 1; // instancing is not implemented
    return D3D_OK;
}

HRESULT Device::SetIndices(IDirect3DIndexBuffer9* indices)
{
    D9_DEVICE_LOCK();
    touch(state.indices);
    bindHeld(state.indices, static_cast<IndexBuffer*>(indices));
    return D3D_OK;
}

HRESULT Device::GetIndices(IDirect3DIndexBuffer9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.indices;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

#define BF2_D9_CONSTANTS(Name, member, count, type, per)                                              \
    HRESULT Device::Set##Name(UINT start, const type* data, UINT n)                                   \
    {                                                                                                 \
        if (!data || start + n > count) return D3DERR_INVALIDCALL;                                    \
        for (UINT r = start * per; r < (start + n) * per; ++r) touch(reinterpret_cast<type*>(state.member)[r]); \
        std::memcpy(reinterpret_cast<type*>(state.member) + start * per, data, n * per * sizeof(type)); \
        return D3D_OK;                                                                                \
    }                                                                                                 \
    HRESULT Device::Get##Name(UINT start, type* out, UINT n)                                          \
    {                                                                                                 \
        if (!out || start + n > count) return D3DERR_INVALIDCALL;                                     \
        std::memcpy(out, reinterpret_cast<const type*>(state.member) + start * per, n * per * sizeof(type)); \
        return D3D_OK;                                                                                \
    }

BF2_D9_CONSTANTS(VertexShaderConstantF, vertexF, 256, float, 4)
BF2_D9_CONSTANTS(VertexShaderConstantI, vertexI, 16, int, 4)
BF2_D9_CONSTANTS(VertexShaderConstantB, vertexB, 16, BOOL, 1)
BF2_D9_CONSTANTS(PixelShaderConstantF, pixelF, 224, float, 4)
BF2_D9_CONSTANTS(PixelShaderConstantI, pixelI, 16, int, 4)
BF2_D9_CONSTANTS(PixelShaderConstantB, pixelB, 16, BOOL, 1)

// ------------------------------------------------------------------------------------------------ state blocks

StateBlock::StateBlock(Device* device) : device_(device) {}
StateBlock::~StateBlock() { holdAll(state_, false); }

void StateBlock::take(State& to, const State& from) const
{
    if (mask_.empty()) {
        to = from;
        return;
    }
    const uint8_t* source = reinterpret_cast<const uint8_t*>(&from);
    uint8_t* target = reinterpret_cast<uint8_t*>(&to);
    const auto offset = [&](const void* field) { return static_cast<size_t>(static_cast<const uint8_t*>(field) - source); };
    const size_t maps = offset(&from.transforms);
    for (size_t i = 0; i < maps; ++i)
        if (mask_[i]) target[i] = source[i];
    if (mask_[maps]) to.transforms = from.transforms;
    if (mask_[offset(&from.lights)]) to.lights = from.lights;
    if (mask_[offset(&from.lightEnabled)]) to.lightEnabled = from.lightEnabled;
}

void StateBlock::record(State values, std::vector<uint8_t> mask)
{
    holdAll(values, true);
    holdAll(state_, false);
    state_ = values;
    mask_ = std::move(mask);
}

HRESULT StateBlock::Capture()
{
    State next = state_;
    take(next, device_->state);
    holdAll(next, true);
    holdAll(state_, false);
    state_ = next;
    return D3D_OK;
}

HRESULT StateBlock::Apply()
{
    State next = device_->state;
    take(next, state_);
    holdAll(next, true);
    holdAll(device_->state, false);
    device_->state = next;
    return D3D_OK;
}

HRESULT Device::BeginStateBlock()
{
    D9_DEVICE_LOCK();
    if (!recording_.empty()) return D3DERR_INVALIDCALL;
    beforeRecording_.reset(new State(state));
    holdAll(*beforeRecording_, true);
    recording_.assign(sizeof(State), 0);
    return D3D_OK;
}

HRESULT Device::EndStateBlock(IDirect3DStateBlock9** out)
{
    D9_DEVICE_LOCK();
    if (recording_.empty() || !out) return D3DERR_INVALIDCALL;
    StateBlock* block = new StateBlock(this);
    block->record(state, std::move(recording_));
    recording_.clear();
    // recording does not change the device
    holdAll(state, false);
    state = *beforeRecording_; // takes over the holds
    beforeRecording_.reset();
    *out = block;
    return D3D_OK;
}

HRESULT Device::CreateStateBlock(D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9** out)
{
    D9_DEVICE_LOCK();
    if (!out || type != D3DSBT_ALL) return D3DERR_INVALIDCALL;
    StateBlock* block = new StateBlock(this);
    block->Capture();
    *out = block;
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ queries

HRESULT Query::GetDevice(IDirect3DDevice9** out)
{
    device->AddRef();
    *out = device;
    return D3D_OK;
}

DWORD Query::GetDataSize()
{
    switch (type) {
    case D3DQUERYTYPE_EVENT: return sizeof(BOOL);
    case D3DQUERYTYPE_OCCLUSION: return sizeof(DWORD);
    case D3DQUERYTYPE_TIMESTAMP:
    case D3DQUERYTYPE_TIMESTAMPFREQ: return sizeof(UINT64);
    case D3DQUERYTYPE_TIMESTAMPDISJOINT: return sizeof(BOOL);
    default: return 0;
    }
}

HRESULT Query::Issue(DWORD flags)
{
    if (!query) return D3D_OK; // TIMESTAMPFREQ
    if (flags & D3DISSUE_BEGIN) { device->commands().beginQuery(query); device->noteQuery(true); }
    if (flags & D3DISSUE_END) { device->commands().endQuery(query); device->noteQuery(false); }
    flushed = false;
    return D3D_OK;
}

HRESULT Query::GetData(void* out, DWORD size, DWORD flags)
{
    const bool flush = (flags & D3DGETDATA_FLUSH) != 0;
    if (!flushed) device->flush(); // the query must have reached the GPU before it can be answered
    flushed = true;
    if (type == D3DQUERYTYPE_TIMESTAMPFREQ) {
        // D3D11 reports the frequency together with the disjoint flag of a finished frame.
        const UINT64 frequency = 1000000000ULL;
        if (out) std::memcpy(out, &frequency, std::min<DWORD>(size, sizeof frequency));
        return S_OK;
    }
    uint64_t data[2] = {};
    {
        // The submit thread may be replaying a list; the draw thread does not wait for it (it can be a whole chunk): the answer is
        // "not ready" and the engine asks again. Without the submit thread the lock is never taken by anyone else.
        std::unique_lock<std::mutex> gpu(device->gpuMutex(), std::try_to_lock);
        if (!gpu.owns_lock()) return S_FALSE;
        if (!device->gpu().queryData(query, data, sizeof data, flush)) return S_FALSE;
    }
    if (out && size) {
        if (type == D3DQUERYTYPE_TIMESTAMPDISJOINT) {
            const BOOL disjoint = static_cast<BOOL>(data[1] & 0xFFFFFFFF);
            std::memcpy(out, &disjoint, std::min<DWORD>(size, sizeof disjoint));
        } else {
            std::memcpy(out, data, std::min<DWORD>(size, GetDataSize()));
        }
    }
    return S_OK;
}

HRESULT Device::CreateQuery(D3DQUERYTYPE type, IDirect3DQuery9** out)
{
    D9_DEVICE_LOCK();
    bf2rhi::QueryKind kind;
    switch (type) {
    case D3DQUERYTYPE_EVENT: kind = bf2rhi::QueryKind::Event; break;
    case D3DQUERYTYPE_OCCLUSION: kind = bf2rhi::QueryKind::Occlusion; break;
    case D3DQUERYTYPE_TIMESTAMP: kind = bf2rhi::QueryKind::Timestamp; break;
    case D3DQUERYTYPE_TIMESTAMPDISJOINT: kind = bf2rhi::QueryKind::TimestampDisjoint; break;
    case D3DQUERYTYPE_TIMESTAMPFREQ: kind = bf2rhi::QueryKind::Event; break;
    default: return D3DERR_NOTAVAILABLE;
    }
    if (!out) return D3D_OK; // the caller only asks whether the type is supported
    Query* q = new Query;
    q->type = type;
    q->device = this;
    if (type != D3DQUERYTYPE_TIMESTAMPFREQ) q->query = gpu_->createQuery(kind);
    *out = q;
    return D3D_OK;
}

} // namespace bf2d9
