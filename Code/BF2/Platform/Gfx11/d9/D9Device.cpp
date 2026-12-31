// [CHOSEN, not recovered] DX11 renderer: factory, resource creation and fixed state of the D3D9 shaped layer.
#include "D9Device.h"
#include "../InputLatency.h"   // [TEMP] BF2_DX_INPUTLAT
#include "../SelfCheck.h"   // [TEMP] the =2 self checks announce themselves and count
#include <intrin.h>   // _mm_pause (BF2_DX_FASTQUERY)
#include "D9.h"
#include "../Switch.h"
#include "../../../Core/Mt/CoreGroup.h"   // openbf2.mt.domain 2 to 4: where the threads of the layer run
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/BlockFormats.h"
#include "../DepthPicture.h"
#include "../EnhancedCompute.h"
#include "D9Compute.h"
#include "../HdrOutput.h"
#include "../fx/Sm5Compiler.h"   // BF2_DX12_COMPUTE self check
#include "../fx/ShaderPack.h"
#include "../fx/Sm6Twin.h"
#include "../rhi/RhiSixTwin.h"
#include "LinkAhead.h"
#include "../rhi/SlowFrame.h"   // BF2_DX_SLOWFRAME
#include "../rhi/SlowStep.h"
#include "../fx/ShaderLater.h"
#include <algorithm>
#include <chrono>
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
#include <dbghelp.h>   // [TEMP] BF2_DX_SAMPLE: function names in the sampler report (the pdb next to the dll)
#pragma comment(lib, "dbghelp.lib")

namespace bf2d9 {

DeviceLock::DeviceLock() : legacy_(std::getenv("BF2_DX_OLDLOCK") != nullptr) {}
namespace { thread_local DeviceLock* t_contextLock = nullptr; }
namespace {
thread_local bool t_drawThread = false;
}
LockStats& lockStats() { static LockStats s = {}; return s; }
bool lockStatsOn() { static const bool on = std::getenv("BF2_DX_LOCKSTATS") != nullptr; return on; }
bool fastQueryOn() { static const bool on = [] { const char* const e = std::getenv("BF2_DX_FASTQUERY"); return !e || e[0] != '0'; }(); return on; }   // on by default; 0 = off
void markDrawThread() { t_drawThread = true; }
bool stateLockSkipped(bool isContext)
{
    static const bool on = std::getenv("BF2_DX_NOSTATELOCK") != nullptr;
    return on && t_drawThread && !isContext;
}
unsigned lockStatsClass() { return t_drawThread ? 1u : 0u; }
unsigned long long lockStatsNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return static_cast<unsigned long long>(t.QuadPart); }
namespace {
struct CallStat { unsigned long long calls = 0, ticks = 0; };
std::mutex g_callLock;
std::map<std::string, CallStat>& callMap() { static std::map<std::string, CallStat> m; return m; }
}
void CallTimer::callNote(const char* name, unsigned long long ticks)
{
    std::lock_guard<std::mutex> l(g_callLock);
    CallStat& c = callMap()[name];
    ++c.calls;
    c.ticks += ticks;
}
void lockStatsReport(unsigned frames)
{
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / (frames ? frames : 1);
    static const char* const name[2] = { "other threads (game, extract, workers)", "presenting thread" };
    LockStats& s = lockStats();
    for (unsigned c = 0; c < 2; ++c)
        log("perf: device lock, %s: waited %.3f ms/frame (%llu contended of %llu takes per period), held %.3f ms/frame", name[c],
            s.waitTicks[c].exchange(0) * ms, s.waits[c].exchange(0), s.takes[c].exchange(0), s.holdTicks[c].exchange(0) * ms);
    {   // the calls of the other threads, the slowest first
        std::vector<std::pair<std::string, CallStat>> all;
        { std::lock_guard<std::mutex> l(g_callLock); all.assign(callMap().begin(), callMap().end()); callMap().clear(); }
        std::sort(all.begin(), all.end(), [](const std::pair<std::string, CallStat>& a, const std::pair<std::string, CallStat>& b) { return a.second.ticks > b.second.ticks; });
        double total = 0; unsigned long long calls = 0;
        for (const auto& e : all) { total += e.second.ticks * ms; calls += e.second.calls; }
        const double f = frames ? static_cast<double>(frames) : 1.0;
        log("perf: layer calls of the other threads: %.3f ms/frame in %.1f calls/frame (time includes the lock wait)", total, calls / f);
        for (size_t i = 0; i < all.size() && i < 12; ++i)
            log("perf:   %-34s %7.3f ms/frame  %7.1f calls/frame", all[i].first.c_str(), all[i].second.ticks * ms, all[i].second.calls / f);
    }
}
DeviceLock& sharedMutex() { static DeviceLock m; return m; }
DeviceLock& deviceMutex() { return t_contextLock ? *t_contextLock : sharedMutex(); }
void setContextLock(DeviceLock* lock) { t_contextLock = lock; }
namespace { thread_local std::vector<std::timed_mutex*> t_checkedOut; }
BF2_TLS_POD ThreadOpen t_threadOpen = { 0, false };
static std::atomic<int> g_recordingContexts{ 0 };
bool contextsRecording() { return g_recordingContexts.load(std::memory_order_acquire) > 0; }
ContextConstants* contextConstants(const void* shaderObject)
{
    Device* const c = Device::boundContext();
    return c ? c->constantSlot(shaderObject) : nullptr;
}
// Arena headers: allocated once, never freed (a block may ask after an arena that is long gone), reused by later arenas with a higher generation.
namespace {
std::mutex g_headerLock;
std::vector<ArenaHeader*>& headerPool() { static std::vector<ArenaHeader*>* pool = new std::vector<ArenaHeader*>; return *pool; }
}
ArenaHeader* acquireArenaHeader()
{
    std::lock_guard<std::mutex> lock(g_headerLock);
    std::vector<ArenaHeader*>& pool = headerPool();
    if (pool.empty()) return new ArenaHeader;
    ArenaHeader* h = pool.back();
    pool.pop_back();
    return h;
}
void releaseArenaHeader(ArenaHeader* header)
{
    if (!header) return;
    header->generation.fetch_add(1, std::memory_order_acq_rel);   // every block of the dead arena stops being readable
    std::lock_guard<std::mutex> lock(g_headerLock);
    headerPool().push_back(header);
}
static std::atomic<uint64_t> g_epochCounter{ 0 };
uint64_t contextEpoch() { Device* const c = Device::boundContext(); return c ? c->epoch() : 0; }
uint64_t currentContextEpoch() { return g_epochCounter.load(std::memory_order_acquire); }
// The epoch of the recording that each context slot has open, 0 when its thread has finished (that may be long before the owner joins it).
static std::atomic<uint64_t> g_openEpochs[kContextSlots];
void openContextEpochs(uint64_t& oldest, uint64_t& newest)
{
    oldest = newest = 0;
    for (const std::atomic<uint64_t>& slot : g_openEpochs) {
        const uint64_t e = slot.load(std::memory_order_acquire);
        if (!e) continue;
        if (!oldest || e < oldest) oldest = e;
        if (e > newest) newest = e;
    }
}
static std::atomic<uint64_t> g_openGeneration{ 0 };
uint64_t contextOpenGeneration() { return g_openGeneration.load(std::memory_order_acquire); }
bool contextReturnsOn()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXRETURN"); return !e || e[0] != '0'; }();
    return on;
}
namespace {
std::mutex g_returnLock;
std::vector<ContextReturn*> g_returns;
std::atomic<bool> g_anyReturn{ false };
}
void contextReturn(ContextReturn* finished)
{
    std::lock_guard<std::mutex> lock(g_returnLock);
    g_returns.push_back(finished);
    g_anyReturn.store(true, std::memory_order_release);
}
void applyContextReturns()
{
    if (!g_anyReturn.load(std::memory_order_acquire)) return;
    static std::vector<ContextReturn*> now;   // owner thread only
    {
        std::lock_guard<std::mutex> lock(g_returnLock);
        now.swap(g_returns);
        g_anyReturn.store(false, std::memory_order_release);
    }
    std::stable_sort(now.begin(), now.end(), [](const ContextReturn* a, const ContextReturn* b) { return a->epoch > b->epoch; });
    for (ContextReturn* r : now) { r->apply(); r->recycle(); }
    now.clear();
}
ContextLocal* contextLocal(const void* key)
{
    Device* const c = Device::boundContext();
    return c ? c->localSlot(key) : nullptr;
}
void contextCheckout(std::timed_mutex& use)
{
    if (!Device::boundContext()) return;
    if (std::find(t_checkedOut.begin(), t_checkedOut.end(), &use) != t_checkedOut.end()) return;
    // Never go on without the lock: two threads writing one effect is a race. After 2 s one log line says so, then the wait goes on.
    if (!use.try_lock_for(std::chrono::seconds(2))) {
        static std::atomic<unsigned> logged{ 0 };
        if (logged.fetch_add(1) < 8) log("[ctx] an effect is in use by another recording context for more than 2 s; thread %lu waits for it", static_cast<unsigned long>(GetCurrentThreadId()));
        use.lock();
    }
    t_checkedOut.push_back(&use);
}
void contextCheckin(std::timed_mutex& use)
{
    auto at = std::find(t_checkedOut.begin(), t_checkedOut.end(), &use);
    if (at == t_checkedOut.end()) return;
    t_checkedOut.erase(at);
    use.unlock();
}
void contextCheckinAll() { for (std::timed_mutex* m : t_checkedOut) m->unlock(); t_checkedOut.clear(); }
Device* frameMemDevice(IDirect3DDevice9* device)
{
    Device* const d = static_cast<Device*>(device);
    // [CHOSEN, not recovered] FrameArena::alloc has no lock: only the thread that presents the device may pack into its arena. A draw-list recording thread without a bound context (RaShader::build, raDirectBindings)
    // gets null and packs into the vector, as it always did when frame memory is off.
    return (d && d->frameMemOn() && !contextBound() && !contextsRecording() && d->onDrawThread()) ? d : nullptr;
}
Device* frameMemContext()
{
    Device* const c = Device::boundContext();
    return (c && c->ownerDevice() && c->frameMemOn() && c->hasFrameArena()) ? c : nullptr;
}
IDirect3DDevice9* threadDevice(IDirect3DDevice9* owner)
{
    Device* const c = Device::boundContext();
    return (c && static_cast<IDirect3DDevice9*>(c->ownerDevice()) == owner) ? static_cast<IDirect3DDevice9*>(c) : owner;
}

#include "D9CapsData.inc"

using bf2rhi::Format;

// ------------------------------------------------------------------------------------------------ logging

static std::atomic<unsigned> g_stubCalls{ 0 };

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
    static std::mutex seenLock;   // two threads can reach an unimplemented method at the same time
    ++g_stubCalls;
    bool first;
    { std::lock_guard<std::mutex> guard(seenLock); first = seen.insert(method).second; }
    if (first) log("[FRONTIER] %s is not implemented", method);
}

unsigned stubCount() { return g_stubCalls.load(); }

// ------------------------------------------------------------------------------------------------ factory

// [CHOSEN, not recovered] BF2_DX_FAST=1: one switch for the set of frame-chain and per-call switches that were measured together
// (dx12 SPLIT, dragon_valley: about 430 fps default, about 620-650 fps with this set). Every single switch still wins: a variable that is
// already set is left alone, so BF2_DX_FAST=1 plus BF2_DX_FRAMEAHEAD=2 keeps frames-ahead at 2. The set trades input delay for speed:
// up to 3 frames wait in the chain (about 5 ms at 600 fps). Must run before the device reads any of the switches.
// [CHOSEN, not recovered] BF2_DX_FRAMES=1..4: ONE switch for the number of frames in flight. It sets, for every variable still unset: the engine's fence
// ring (BF2_DX_FENCERING = N: after the frame's work the engine waits for the GPU fence of the frame N ago; N = 1: the CPU waits for the same frame (serial); N = 2: the frame before, the engine and D3D9 default), the run-ahead limit of the submit thread (BF2_DX_FRAMEAHEAD = N), the DX12
// swap chain latency (BF2_DX12_LATENCY = N) and its buffers (BF2_DX12_BUFFERS = max(2, N + 1), at most 4: a swap chain keeps two buffers at least and
// that is not a frame in flight). A variable that is already set wins. BF2_DX_FAST=1 does NOT set these frame numbers any more. Default (no variable) = 2.
// ring 2 is the engine default, so FRAMES=2 only raises run-ahead to 2 and the swap chain to 3 buffers.
static void applyFrames()
{
    // Default 2 = the engine's own ring (D3D9 uses 2). BF2_DX_FRAMES=0 leaves every old default (ring 2, run-ahead 1, latency FramesInFlight, 2 buffers) untouched.
    const char* frames = std::getenv("BF2_DX_FRAMES");
    const int requested = (frames && frames[0]) ? std::atoi(frames) : 2;
    if (requested < 1) return;
    const int n = std::min(4, requested);
    char text[8];
    const char* const names[3] = { "BF2_DX_FENCERING", "BF2_DX_FRAMEAHEAD", "BF2_DX12_LATENCY" };
    std::snprintf(text, sizeof text, "%d", n);
    for (const char* name : names)
        if (!std::getenv(name)) _putenv_s(name, text);
    std::snprintf(text, sizeof text, "%d", std::min(4, std::max(2, n + 1)));
    if (!std::getenv("BF2_DX12_BUFFERS")) _putenv_s("BF2_DX12_BUFFERS", text);
}

static void applyFastSet()
{
    const char* fast = std::getenv("BF2_DX_FAST");
    if (!fast || fast[0] == '0') return;
    static const char* const set[][2] = {
        { "BF2_DX_SPLIT", "1" }, { "BF2_DX_PASSPLAN", "1" }, { "BF2_DX_FASTQUERY", "1" }, { "BF2_DX_FRAMEMEM", "1" },
        // the frame numbers come from BF2_DX_FRAMES (applyFrames), not from here
    };
    for (const auto& e : set)
        if (!std::getenv(e[0])) _putenv_s(e[0], e[1]);
}

IDirect3D9* createDirect3D9(bool debugLayer, bool d3d12, bool gpuValidation)
{
    applyFastSet();
    applyFrames();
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
    // [CHOSEN, not recovered] The engine picks shaders and the shadow map format by the vendor. The caps and format answers of this layer (kCaps, kFormats) are those of a Radeon, so the vendor has to be the same, whatever
    // card is in the PC. "NVIDIA" gives a D24X8 shadow map that D3D9 compares in the sampler; this layer samples the plain depth and the sun shadows would be wrong. One answer also gives the same compiled shaders, and
    // so the same shader pack, on every PC. The real card is in the [CARD] line of the log. BF2_DX_REALVENDOR=1 gives the ids of the monitor's card, for comparison only.
    static const bool real = [] { const char* v = std::getenv("BF2_DX_REALVENDOR"); return v && v[0] == '1'; }();
    out->VendorId = 0x1002;
    out->DeviceId = 0x744C;
    if (real) {
        const char* id = std::strstr(device.DeviceID, "VEN_");
        out->VendorId = id ? std::strtoul(id + 4, nullptr, 16) : 0;
        id = std::strstr(device.DeviceID, "DEV_");
        out->DeviceId = id ? std::strtoul(id + 4, nullptr, 16) : 0;
    }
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
    if (bf2blocks::isNew(format)) format = D3DFMT_DXT5;   // the card can do the same with them; not in the table of a D3D9 runtime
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

static std::string& card() { static std::string name; return name; }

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
    desc.queueThreadStart = [] { ::dice::hfe::mt::followCorePlan(::dice::hfe::mt::RoleRecord); };   // BF2_DX12_QUEUETHREAD
    std::unique_ptr<bf2rhi::Device> gpu;
    bf2rhi::sixSource().wanted = bf2gfx11::sm6Wanted;       // the shaders of the zip realistic_sm6
    bf2rhi::sixSource().pair = [](const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, int model, bool byNumber, bf2rhi::SixPair& out) {
        return bf2gfx11::sm6Pair(vertex, pixel, model, byNumber, out.vertex, out.pixel, out.byNumber);
    };
    bf2rhi::sixSource().compute = bf2gfx11::sm6Compute;
    bf2rhi::sixSource().steadyParts = [](const std::vector<uint8_t>& pixel) {
        std::vector<bf2rhi::SteadyPart> parts;
        for (const bf2gfx11::Sm6Stretch& s : bf2gfx11::sm6SteadyParts(pixel)) parts.push_back({ s.offset, s.size });
        return parts;
    };
    bf2rhi::sixSource().steadyPair = [](const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, int model, bool byNumber, const std::vector<bf2rhi::SteadyValue>& values, bf2rhi::SixPair& out) {
        std::vector<std::pair<uint32_t, uint32_t>> floats;
        for (const bf2rhi::SteadyValue& v : values) floats.emplace_back(v.offset, v.bits);
        out.byNumber = byNumber;
        return bf2gfx11::sm6SteadyPair(vertex, pixel, model, byNumber, floats, out.vertex, out.pixel);
    };
    if (d3d12) {
        gpu = bf2rhi::createD3D12Device(desc, error);
        if (!gpu) log("CreateDevice: Direct3D 12 failed (%s), using Direct3D 11", error.c_str());
    }
    if (!gpu) gpu = bf2rhi::createD3D11Device(desc, error);
    if (!gpu) {
        log("CreateDevice: %s", error.c_str());
        return D3DERR_NOTAVAILABLE;
    }
    bf2gfx11::sm6SetCard(gpu->shaderModel());
    card() = gpu->adapterName();
    log("CreateDevice: Direct3D on %s", card().c_str());
    Device* device = new Device(this, std::move(gpu));
    if (!device->init(window ? window : parameters->hDeviceWindow, *parameters)) {
        device->Release();
        return D3DERR_INVALIDCALL;
    }
    *out = device;
    return D3D_OK;
}

// The Held part of a bound texture, found by the object's own type (no dynamic_cast: from IDirect3DBaseTexture9 to Held is a cross cast that walks the class table).
Held* heldOfTexture(IDirect3DBaseTexture9* texture)
{
    if (!texture) return nullptr;
    switch (texture->GetType()) {
    case D3DRTYPE_TEXTURE: return static_cast<Held*>(static_cast<Texture*>(static_cast<IDirect3DTexture9*>(texture)));
    case D3DRTYPE_CUBETEXTURE: return static_cast<Held*>(static_cast<CubeTexture*>(static_cast<IDirect3DCubeTexture9*>(texture)));
    case D3DRTYPE_VOLUMETEXTURE: return static_cast<Held*>(static_cast<VolumeTexture*>(static_cast<IDirect3DVolumeTexture9*>(texture)));
    default: return nullptr;
    }
}

void Device::bindHold(Held* now, Held* before)
{
    static const bool kept = [] { const char* const e = std::getenv("BF2_DX_CTXHOLD"); return !(e && e[0] == '0'); }();
    if (!owner_ || !kept) {
        if (now) now->hold();
        if (before) before->drop();
        return;
    }
    auto place = [this](Held* h) -> SpareHold& { return spareHolds_[(reinterpret_cast<uintptr_t>(h) >> 4 ^ reinterpret_cast<uintptr_t>(h) >> 12) % kSpareHolds]; };
    if (now) {
        SpareHold& s = place(now);
        if (s.object == now && s.count) --s.count;
        else now->hold();
    }
    if (before) {
        SpareHold& s = place(before);
        if (s.object == before) { ++s.count; return; }
        for (; s.count; --s.count) s.object->drop();   // another object of the same place in the table
        s.object = before;
        s.count = 1;
    }
}

// The last hold of an object goes to the owner thread (dropLate): it destroys the object, not this worker.
void Device::dropSpareHolds()
{
    std::vector<Held*> late;
    for (SpareHold& s : spareHolds_) {
        for (; s.count; --s.count) if (!s.object->dropUnlessLast()) late.push_back(s.object);
        s.object = nullptr;
    }
    if (late.empty()) return;
    Device& o = owner_ ? *owner_ : *this;
    std::lock_guard<std::mutex> lock(o.lateMutex_);
    o.late_.insert(o.late_.end(), late.begin(), late.end());
    o.lateDrops_.store(true, std::memory_order_release);
}

namespace {

void holdAll(State& s, bool hold)
{
    auto one = [hold](Held* h) {
        if (!h) return;
        if (hold) h->hold();
        else h->drop();
    };
    for (auto* t : s.textures) one(heldOfTexture(t));
    for (auto* b : s.streams) one(static_cast<Held*>(b));   // the stream, index, declaration and shader classes derive from Held directly: a static cast, no search
    one(static_cast<Held*>(s.indices));
    one(static_cast<Held*>(s.declaration));
    one(static_cast<Held*>(s.vertexShader));
    one(static_cast<Held*>(s.pixelShader));
}

// [CHOSEN, not recovered] BF2_DX_CTXOPENFAST=1 (off by default): a context open takes over the owner's state with less work on the owner thread. Same result as the plain copy:
// (1) objects that the context and the owner both have bound in the same slot are neither held nor dropped (net zero); (2) the three maps are copied only when they differ;
// (3) the stamps are stored only when the value changes (the shared cache lines are not dirtied again by every open of one set).
bool openFast()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXOPENFAST"); return e && (e[0] == '1' || e[0] == '2'); }();
    return on;
}

// [CHOSEN, not recovered] BF2_DX_CTXOPENFAST=2: the owner thread only takes a picture of its state (Device::OpenSnap; the contexts that open while nothing changed share one) and fixes the place in the
// order. The worker copies the state from it, when it binds the context, and cleans what the last recording left (Device::startRecording).
bool openOnWorker()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXOPENFAST"); return e && e[0] == '2'; }();
    return on;
}

// Moves the holds of the context's state `from` to the owner's state `to` slot by slot: the new object is held before the old one is dropped. The pointers themselves are copied afterwards by the caller.
// `late`: takes the last holds instead of destroying the object here.
void holdMove(const State& from, const State& to, std::vector<Held*>* late = nullptr)
{
    auto swap1 = [late](Held* oldOne, Held* newOne) {
        if (oldOne == newOne) return;
        if (newOne) newOne->hold();
        if (!oldOne) return;
        if (!late) oldOne->drop();
        else if (!oldOne->dropUnlessLast()) late->push_back(oldOne);
    };
    for (size_t i = 0; i < kStages; ++i)
        if (from.textures[i] != to.textures[i]) swap1(heldOfTexture(from.textures[i]), heldOfTexture(to.textures[i]));
    for (size_t i = 0; i < kStreams; ++i) swap1(static_cast<Held*>(from.streams[i]), static_cast<Held*>(to.streams[i]));
    swap1(static_cast<Held*>(from.indices), static_cast<Held*>(to.indices));
    swap1(static_cast<Held*>(from.declaration), static_cast<Held*>(to.declaration));
    swap1(static_cast<Held*>(from.vertexShader), static_cast<Held*>(to.vertexShader));
    swap1(static_cast<Held*>(from.pixelShader), static_cast<Held*>(to.pixelShader));
}

template <class Map>
bool sameMap(const Map& a, const Map& b)
{
    if (a.size() != b.size()) return false;
    auto i = a.begin();
    auto j = b.begin();
    for (; i != a.end(); ++i, ++j)
        if (i->first != j->first || std::memcmp(&i->second, &j->second, sizeof i->second) != 0) return false;
    return true;
}

// state = owner. (1) An equal map is kept. (2) The constant registers are nearly all of the bytes and an effect does not use them, so they are only copied when `registers` says that one of the two
// sides changed since the last copy: the context's own copy was last touched by a worker on another core, and fetching those lines is what a whole copy costs.
void copyStateFast(State& state, const State& owner, bool registers)
{
    char* const to = reinterpret_cast<char*>(&state);
    const char* const from = reinterpret_cast<const char*>(&owner);
    const size_t first = offsetof(State, vertexF), last = offsetof(State, viewport), maps = offsetof(State, transforms);
    std::memcpy(static_cast<void*>(to), from, first);                       // plain values and pointers up to the registers
    if (registers) std::memcpy(static_cast<void*>(to + first), from + first, last - first);
    std::memcpy(static_cast<void*>(to + last), from + last, maps - last);
    if (!sameMap(state.transforms, owner.transforms)) state.transforms = owner.transforms;
    if (!sameMap(state.lights, owner.lights)) state.lights = owner.lights;
    if (!sameMap(state.lightEnabled, owner.lightEnabled)) state.lightEnabled = owner.lightEnabled;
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
            // [TEMP] While the thread is suspended this code uses ONLY kernel calls and fixed memory: the thread can hold the heap lock, the loader lock or the stdio lock, and
            // any allocation, GetModuleHandleEx, GetModuleFileName or fprintf here would wait for a lock that nobody can release (the loading hang of 2026-12-23: no Present for 230 s).
            // The raw words are copied out first; they are looked up after ResumeThread.
            unsigned long long rawIp = 0, rawStack[192];
            SIZE_T rawGot = 0;
            bool have = false;
            if (SuspendThread(h) != static_cast<DWORD>(-1)) {
                CONTEXT c = {};
                c.ContextFlags = CONTEXT_CONTROL;
                if (GetThreadContext(h, &c)) {
#if defined(_WIN64)
                    rawIp = c.Rip;
                    const void* sp = reinterpret_cast<void*>(c.Rsp);
#else
                    rawIp = c.Eip;
                    const void* sp = reinterpret_cast<void*>(c.Esp);
#endif
                    if (!ReadProcessMemory(GetCurrentProcess(), sp, rawStack, sizeof rawStack, &rawGot)) rawGot = 0;
                    have = true;
                }
                ResumeThread(h);
            }
            CloseHandle(h);
            if (have) {
                const void* ip = reinterpret_cast<void*>(static_cast<std::uintptr_t>(rawIp));   // via uintptr_t: a 64-bit value to a 32-bit pointer on x86
                HMODULE module = nullptr;
                char name[MAX_PATH] = "?";
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       static_cast<LPCSTR>(ip), &module)) {
                    GetModuleFileNameA(module, name, sizeof name);
                    const char* base = std::strrchr(name, '\\');
                    std::string key = std::to_string(id) + ":" + (base ? base + 1 : name);
                    ++counts[{ key, (rawIp - reinterpret_cast<unsigned long long>(module)) & ~15ull }];
                }
                {   // inclusive profile: every stack word that points into RendDX9.dll is a return address candidate
                    static MODULEINFO info = [] { MODULEINFO m = {}; if (HMODULE hm = GetModuleHandleA("RendDX9.dll")) GetModuleInformation(GetCurrentProcess(), hm, &m, sizeof m); return m; }();
                    if (info.lpBaseOfDll && rawGot) {
                        const unsigned long long lo = reinterpret_cast<unsigned long long>(info.lpBaseOfDll), hi = lo + info.SizeOfImage;
                        std::set<unsigned long long> seen;
                        for (SIZE_T k = 0; k < rawGot / 8; ++k)
                            if (rawStack[k] >= lo && rawStack[k] < hi && seen.insert((rawStack[k] - lo) & ~15ull).second)
                                ++counts[{ "0:RendDX9I", (rawStack[k] - lo) & ~15ull }];
                    }
                }
                ++perThread[id];
                ++total;
            }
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
            {   // [TEMP] the same samples by function name (self time), per thread, including the waits in system DLLs: "where does the thread's time go" with the share of its own samples
                static const bool symbols = [] { SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES); return SymInitialize(GetCurrentProcess(), nullptr, TRUE) != FALSE; }();
                if (symbols) {
                    std::map<unsigned long, std::map<std::string, unsigned long long>> byFunction;   // thread -> "module!function" -> samples
                    for (const auto& c : counts) {
                        const std::string& k = c.first.first;
                        const size_t colon = k.find(':');
                        if (colon == std::string::npos || k.compare(colon + 1, std::string::npos, "RendDX9I") == 0) continue;   // the inclusive list has its own report
                        const unsigned long thread = std::strtoul(k.c_str(), nullptr, 10);
                        const std::string module = k.substr(colon + 1);
                        HMODULE base = GetModuleHandleA(module.c_str());
                        std::string name = module + "+0x" + [&] { char b[24]; std::snprintf(b, sizeof b, "%llx", c.first.second); return std::string(b); }();
                        if (base) {
                            alignas(SYMBOL_INFO) char storage[sizeof(SYMBOL_INFO) + 256] = {};
                            SYMBOL_INFO* sym = reinterpret_cast<SYMBOL_INFO*>(storage);
                            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
                            sym->MaxNameLen = 255;
                            DWORD64 displacement = 0;
                            if (SymFromAddr(GetCurrentProcess(), reinterpret_cast<DWORD64>(base) + c.first.second + 8, &displacement, sym)) name = module + "!" + sym->Name;
                        }
                        byFunction[thread][name] += c.second;
                    }
                    for (const auto& t : byFunction) {
                        std::vector<std::pair<unsigned long long, std::string>> list;
                        for (const auto& f : t.second) list.push_back({ f.second, f.first });
                        std::sort(list.begin(), list.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
                        const unsigned long long own = perThread[t.first];
                        if (own < 2000) continue;   // a thread that hardly ran
                        for (size_t i = 0; i < list.size() && i < 40; ++i)
                            std::fprintf(stderr, "[TEMP dx sample fn] thread %lu %5.2f %% (%llu of %llu) %s\n", t.first, 100.0 * list[i].first / own, list[i].first, own, list[i].second.c_str());
                    }
                }
            }
            std::fflush(stderr);
        }
    }
}
void startSampler() { static std::once_flag once; std::call_once(once, [] { if (std::getenv("BF2_DX_SAMPLE")) std::thread(samplerMain).detach(); }); }
} // namespace

// [CHOSEN, not recovered] BF2_DX12_COMPUTE=1|2 (off by default, D3D12 only): the compute path of the RHI (Storage buffers, dispatch, indirect draw). 1: a backend without compute (D3D11) says so once and the
// features that need compute stay off (they check Device::supportsCompute). 2: also a self check at start-up: two chained dispatches on raw buffers (the second reads the first one's result, which
// tests the UAV -> SRV barrier) are read back and compared with the CPU; "[COMPUTE check] n comparisons, m differences" must show 0 differences, and "[TEXCOMPUTE check]" the same for textures. Nothing else changes with this switch.
namespace {
int computeLevel() { static const int v = [] { const char* e = std::getenv("BF2_DX12_COMPUTE"); return e ? std::atoi(e) : 0; }(); return v; }
void computeSelfCheck(bf2rhi::Device& gpu)
{
    static bf2selfcheck::Counter& check = bf2selfcheck::get("COMPUTE");
    const char* const source =
        "ByteAddressBuffer src : register(t0);\nRWByteAddressBuffer dst : register(u0);\n"
        "cbuffer C : register(b0) { uint mul; uint add; uint count; };\n"
        "[numthreads(64, 1, 1)] void main(uint3 id : SV_DispatchThreadID) { if (id.x >= count) return; dst.Store(id.x * 4, src.Load(id.x * 4) * mul + add); }\n";
    bf2fx::Bytes code;
    std::string error;
    if (!bf2gfx11::compileComputeSm5(source, "main", code, error)) { std::fprintf(stderr, "[COMPUTE check] shader did not compile: %s\n", error.c_str()); check.note(true); return; }
    const bf2rhi::PipelineRef pipeline = gpu.createComputePipeline(code.data(), code.size());
    const uint32_t count = 1000;
    std::vector<uint32_t> input(count), expectA(count), expectB(count);
    for (uint32_t i = 0; i < count; ++i) { input[i] = i * 7u + 1u; expectA[i] = input[i] * 5u + 3u; expectB[i] = expectA[i] * 3u; }
    const bf2rhi::BufferRef a = gpu.createBuffer(bf2rhi::BufferKind::Storage, count * 4, false, input.data());
    const bf2rhi::BufferRef b = gpu.createBuffer(bf2rhi::BufferKind::Storage, count * 4, false, nullptr);
    const bf2rhi::BufferRef c = gpu.createBuffer(bf2rhi::BufferKind::Storage, count * 4, false, nullptr);
    if (!pipeline || !a || !b || !c) { std::fprintf(stderr, "[COMPUTE check] pipeline or buffers could not be created: %s\n", gpu.lastError().c_str()); check.note(true); return; }
    bf2rhi::CommandList list;
    const uint32_t first[3] = { 5, 3, count }, second[3] = { 3, 0, count };
    bf2rhi::ComputeBindings k;
    k.srv[0] = a; k.uav[0] = b; k.constants = first; k.constantCount = 3;
    list.dispatch(pipeline, k, (count + 63) / 64, 1, 1);
    k.srv[0] = b; k.uav[0] = c; k.constants = second; k.constantCount = 3;
    list.dispatch(pipeline, k, (count + 63) / 64, 1, 1);
    gpu.submit(list);
    std::vector<uint8_t> outB, outC;
    const bool read = gpu.readBuffer(b, outB) && gpu.readBuffer(c, outC) && outB.size() >= count * 4 && outC.size() >= count * 4;
    if (!read) { std::fprintf(stderr, "[COMPUTE check] readback failed\n"); check.note(true); return; }
    const uint32_t* pb = reinterpret_cast<const uint32_t*>(outB.data());
    const uint32_t* pc = reinterpret_cast<const uint32_t*>(outC.data());
    for (uint32_t i = 0; i < count; ++i) { check.note(pb[i] != expectA[i]); check.note(pc[i] != expectB[i]); }
}
// The same for dispatches with textures: the first writes two levels of one texture and an integer texture, the second reads both, filters one, and changes a third in place (typed load).
void textureComputeSelfCheck(bf2rhi::Device& gpu)
{
    using namespace bf2rhi;
    static bf2selfcheck::Counter& check = bf2selfcheck::get("TEXCOMPUTE");
    if (!gpu.supportsTextureCompute()) { std::fprintf(stderr, "[TEXCOMPUTE check] this card or backend has no compute with textures\n"); return; }
    const char* const write =
        "cbuffer A : register(b0) { float4 scale; };\ncbuffer B : register(b1) { float4 add; };\n"
        "RWTexture2D<float4> fine : register(u0);\nRWTexture2D<float4> coarse : register(u1);\nRWTexture2D<uint> most : register(u2);\n"
        "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) { fine[id.xy] = float4(id.xy, 0, 1) * scale + add;\n"
        "  if (all(id.xy < uint2(16, 8))) coarse[id.xy] = float4(id.yx, 7, 9); uint before; InterlockedMax(most[id.xy / 8], id.x + id.y * 100, before); }\n";
    const char* const read =
        "Texture2D<float4> both : register(t0);\nTexture2D<uint> most : register(t5);\nTexture2D<float> none : register(t9);\nSamplerState smooth : register(s1);\n"
        "RWTexture2D<float> kept : register(u0);\nRWTexture2D<float4> values : register(u7);\n"
        "[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) { if (any(id.xy >= uint2(16, 8))) return;\n"
        "  values[id.xy] = float4(both.SampleLevel(smooth, float2(id.xy * 2 + 1) / float2(32, 16), 0).xy, both.Load(int3(id.xy, 1)).x, most.Load(int3(id.xy / 4, 0)));\n"
        "  kept[id.xy] = kept[id.xy] * 2 + id.x + 1 + none.Load(int3(0, 0, 0)); }\n";
    bf2fx::Bytes code[2];
    std::string error;
    PipelineRef pipeline[2];
    for (int i = 0; i < 2; ++i) {
        if (!bf2gfx11::compileComputeSm5(i ? read : write, "main", code[i], error)) { std::fprintf(stderr, "[TEXCOMPUTE check] shader %d did not compile: %s\n", i, error.c_str()); check.note(true); return; }
        pipeline[i] = gpu.createTextureComputePipeline(code[i].data(), code[i].size());
    }
    const auto make = [&](uint32_t width, uint32_t height, uint32_t levels, Format format) {
        TextureDesc d;
        d.width = width; d.height = height; d.levels = levels; d.format = format;
        d.usage = UsageSampled | UsageStorage;
        return gpu.createTexture(d);
    };
    const TextureRef picture = make(32, 16, 2, Format::RGBA32F), most = make(4, 2, 1, Format::R32Uint), kept = make(16, 8, 1, Format::R32F), values = make(16, 8, 1, Format::RGBA32F);
    if (!pipeline[0] || !pipeline[1] || !picture || !most || !kept || !values) { std::fprintf(stderr, "[TEXCOMPUTE check] pipelines or textures could not be created: %s\n", gpu.lastError().c_str()); check.note(true); return; }
    CommandList list;
    const std::vector<uint8_t> zero(16 * 8 * 4, 0);
    Region whole;
    whole.width = 16; whole.height = 8;
    list.updateTexture(kept, whole, zero.data(), 64, 512, 512);
    whole.width = 4; whole.height = 2;
    list.updateTexture(most, whole, zero.data(), 16, 32, 32);
    const float scale[4] = { 2, 4, 0, 1 }, add[4] = { 1, 3, 5, 0 };
    ComputeTextureBindings first, second;
    first.write[0] = picture; first.write[1] = picture; first.writeLevel[1] = 1; first.write[2] = most;
    first.constants[0] = scale; first.constantSize[0] = sizeof scale;
    first.constants[1] = add; first.constantSize[1] = sizeof add;
    list.dispatchTextures(pipeline[0], first, 4, 2, 1);
    second.read[0] = picture; second.read[5] = most;
    second.write[0] = kept; second.write[7] = values;
    list.dispatchTextures(pipeline[1], second, 2, 1, 1);
    list.dispatchTextures(pipeline[1], second, 2, 1, 1);   // the second one must see what the first one left in `kept`
    gpu.submit(list);
    std::vector<uint8_t> outKept, outValues;
    if (!gpu.readTexture(kept, 0, 0, outKept) || !gpu.readTexture(values, 0, 0, outValues) || outKept.size() < 16 * 8 * 4 || outValues.size() < 16 * 8 * 16) {
        std::fprintf(stderr, "[TEXCOMPUTE check] readback failed\n");
        check.note(true);
        return;
    }
    const float* const k = reinterpret_cast<const float*>(outKept.data());
    const float* const v = reinterpret_cast<const float*>(outValues.data());
    for (uint32_t y = 0; y < 8; ++y)
        for (uint32_t x = 0; x < 16; ++x) {
            const uint32_t at = y * 16 + x;
            check.note(k[at] != 3.0f * (x + 1.0f));
            check.note(std::fabs(v[at * 4] - ((2 * x + 0.5f) * 2 + 1)) > 0.02f || std::fabs(v[at * 4 + 1] - ((2 * y + 0.5f) * 4 + 3)) > 0.04f);
            check.note(v[at * 4 + 2] != static_cast<float>(y));
            check.note(v[at * 4 + 3] != static_cast<float>(x / 4 * 8 + 7 + (y / 4 * 8 + 7) * 100));
        }
}
} // namespace

static std::weak_ptr<bf2rhi::Device::Health> watchedHealth(const std::shared_ptr<bf2rhi::Device::Health>* set);

Device::Device(Direct3D* parent, std::unique_ptr<bf2rhi::Device> gpu) : parent_(parent), gpu_(std::move(gpu))
{
    gpuRef_ = gpu_.get();
    if (gpu_) {     // the watchdog of present() asks about the newest device, also when it is made again
        const std::shared_ptr<bf2rhi::Device::Health> health = gpu_->health();
        watchedHealth(&health);
    }
    if (computeLevel() >= 1 && gpu_) {
        if (!gpu_->supportsCompute()) std::fprintf(stderr, "bf2rhi: BF2_DX12_COMPUTE=%d refused: this backend has no compute (D3D12 only); the features that need it stay off\n", computeLevel());
        else if (computeLevel() >= 2) { computeSelfCheck(*gpu_); textureComputeSelfCheck(*gpu_); }
    }
    startSampler();
    if (gpu_ && gpu_->compilesPipelines() && bf2rhi::PipelineAhead::wanted()) {
        const bool store = bf2gfx11::hasShaderCache();
        pipelineAhead_.reset(new bf2rhi::PipelineAhead(store ? bf2gfx11::shaderCacheFolder() + "\\pipelines.bin" : std::string(),
            [](const bf2rhi::PipelineAhead::Take& take) { bf2gfx11::packedLines("pipelines.txt", take); }));      // nothing without a pack
        pipelines_.setAhead(pipelineAhead_.get());
        bf2rhi::PipelineAhead* const ahead = pipelineAhead_.get();
        bf2rhi::Device* const gpu = gpu_.get();
        bf2gfx11::setPipelineAhead(ahead, [ahead, gpu](const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel) {
            ahead->prepare(*gpu, vertex.data(), vertex.size(), pixel.data(), pixel.size());
        });
        bf2gfx11::setShaderBetter([ahead](const uint64_t from[2], const uint64_t to[2]) { ahead->better(from, to); });
        log("BF2_DX12_PIPEAHEAD: pipelines are made on the shader threads before their first draw%s", store ? "" : " (no shader store: nothing is learned)");
    }
    parent_->AddRef();
    // [CHOSEN, not recovered] BF2_DX_VSCOLORCLAMP=1: vs_1_x/vs_2_x colour outputs are clamped before interpolation, as Direct3D 9 does
    // (see FxBuild.cpp shaderJob). Off by default: the default look must stay as measured against D3D9 until this is compared.
    // Default ON since 2026-12-22 (D3D9 rule: oD0/oD1 of vs_1_x/vs_2_x are saturated before interpolation; an unclamped sum of sun and ambient above 1 makes
    // leaves too bright). BF2_DX_NOCOLORCLAMP=1 turns it off; the old BF2_DX_VSCOLORCLAMP=1 still forces it on.
    bf2fx::setVertexColorClamp(std::getenv("BF2_DX_NOCOLORCLAMP") == nullptr || std::getenv("BF2_DX_VSCOLORCLAMP") != nullptr);
    bf2fx::setVertexFogClamp(std::getenv("BF2_DX_NOFOGCLAMP") == nullptr);   // D3D9 clamps oFog to 0..1 before interpolation
    // [CHOSEN, not recovered] BF2_DX_PS1CLAMP=1: found 2026-12-25 on Dragon Valley, where only the grass is bluer than in D3D9 (its ps_1_3 reads the sky colour of the map from a constant).
    { const char* const ps1 = std::getenv("BF2_DX_PS1CLAMP"); bf2fx::setPixelConstantClamp(ps1 && ps1[0] == '1'); }
    elide_ = std::getenv("BF2_DX_NOELIDE") == nullptr;
    if (const char* ahead = std::getenv("BF2_DX_FRAMEAHEAD")) frameAhead_ = static_cast<uint32_t>(std::min(4, std::max(1, std::atoi(ahead))));
    // [CHOSEN, not recovered] BF2_DX_CTXOWNERCHUNK=1: with ordered contexts (drawContexts 3) the place of every open context is fixed in the queue, so what the owner records after the open can be handed over
    // in pieces like without contexts (the last range and the late queues then do not reach the translate thread in one lump at the end of the frame). Needs BF2_DX_CHUNK. Off: no pieces while a context is open.
    ownerChunk_ = std::getenv("BF2_DX_CTXOWNERCHUNK") && std::getenv("BF2_DX_CTXOWNERCHUNK")[0] == '1';
    if (const char* chunk = std::getenv("BF2_DX_CHUNK")) chunkDraws_ = static_cast<uint32_t>(std::max(0, std::atoi(chunk)));
    if (chunkDraws_) chunkFirst_ = std::max(8u, chunkDraws_ / 3);
    if (const char* first = std::getenv("BF2_DX_CHUNK_FIRST")) chunkFirst_ = static_cast<uint32_t>(std::max(1, std::atoi(first)));
    if (const char* us = std::getenv("BF2_DX_CHUNKUS")) {
        LARGE_INTEGER hz; QueryPerformanceFrequency(&hz);
        chunkTicks_ = static_cast<long long>(std::max(0, std::atoi(us))) * hz.QuadPart / 1000000;
    }
    if (const char* spin = std::getenv("BF2_DX_SPIN")) spinUs_ = static_cast<unsigned>(std::max(0, std::atoi(spin)));
    // [CHOSEN, not recovered] BF2_DX_HANDOFF=<microseconds> (off by default): the threads that hand a frame to each other wait awake for that long before they sleep, without touching the queue lock
    // (BF2_DX_SPIN takes the lock at every look), and a change wakes only the thread it is for. Without it every change wakes every thread that sleeps, seven times a frame.
    if (const char* us = std::getenv("BF2_DX_HANDOFF")) handOffUs_ = static_cast<unsigned>(std::min(2000, std::max(0, std::atoi(us))));
    // [CHOSEN, not recovered] BF2_DX_DEFER=1: the draw thread records draw packets and the submit thread translates them (DrawPacket). Needs the submit thread.
    split_ = std::getenv("BF2_DX_SPLIT") != nullptr;
    deferred_ = split_ || std::getenv("BF2_DX_DEFER") != nullptr;
    // [CHOSEN, not recovered] BF2_DX_FRAMEMEM=1: constant blocks in per-job memory (needs deferred draws; use it with BF2_MT=drawContexts=0, a recording context reads the shader's own vector).
    frameMem_ = deferred_ && std::getenv("BF2_DX_FRAMEMEM") != nullptr;
    frameMemPoison_ = std::getenv("BF2_DX_FRAMEMEM_POISON") != nullptr;
    {
        const char* direct = std::getenv("BF2_DX_CBDIRECT");
        constDirect_ = frameMem_ && direct && direct[0] == '1';
    }
    if (frameMem_) {
        arena_ = newArena();
        uint64_t address = 0;
        if (constDirect_) arena_->locate(arena_->allocBlock(256), address);
        log("BF2_DX_FRAMEMEM: constant blocks in per-job memory%s%s", frameMemPoison_ ? " (poison on)" : "",
            !constDirect_ ? "" : address ? "; BF2_DX_CBDIRECT: the shaders read them in place" : "; BF2_DX_CBDIRECT: the submit thread copies them (this backend has no shared memory)");
    }
    async_ = deferred_ || chunkDraws_ || std::getenv("BF2_DX_ASYNCSUBMIT") != nullptr;   // measured slower than the draw thread submitting itself (DX11 230 vs 380 fps), so opt-in
    if (async_ && lockPlaceOn()) {
        uint8_t* cpu = nullptr;
        placeOn_ = gpuRef_->createHostBuffer(bf2rhi::BufferKind::Vertex, 65536, cpu) != nullptr;
        log("BF2_DX_LOCKPLACE: %s", placeOn_ ? "dynamic buffers are written where the GPU reads them" : "this backend has no such memory, the copies stay");
    }
    // [CHOSEN, not recovered] BF2_DX_PARALLELX=<2..4> (needs BF2_DX_DEFER or SPLIT): long runs of draws are translated by several workers (see translateRun).
    if (!deferred_ && std::getenv("BF2_DX_PARALLELX")) log("BF2_DX_PARALLELX refused: it needs BF2_DX_DEFER=1 or BF2_DX_SPLIT=1");
    if (deferred_) {
        if (std::getenv("BF2_DX_CTXEXPAND")) { xAlways_ = true; xActive_.store(true, std::memory_order_release); }   // Q9: contexts translate on their own threads: the shared caches always lock
        if (const char* workers = std::getenv("BF2_DX_PARALLELX")) xWorkers_ = static_cast<uint32_t>(std::min(4, std::max(0, std::atoi(workers))));
        if (const char* minimum = std::getenv("BF2_DX_PARALLELX_MIN")) xMinDraws_ = static_cast<uint32_t>(std::max(8, std::atoi(minimum)));
    }
    if (async_) submitThread_ = std::thread([this] { submitMain(); });
    if (split_) translateThread_ = std::thread([this] { translateMain(); });
    if (split_ && gpuRef_ && gpuRef_->recordsAhead()) {   // BF2_DX12_RECWORKERS: recording threads for the owner's pieces
        const char* e = std::getenv("BF2_DX12_RECWORKERS");
        const int n = e ? std::min(3, std::max(0, std::atoi(e))) : 0;
        for (int i = 0; i < n; ++i) recThreads_.emplace_back([this] { recordMain(); });
        if (n) log("BF2_DX12_RECWORKERS=%d: %d thread(s) record the owner's pieces", n, n);
    }
}

thread_local Device* Device::t_context_ = nullptr;

// A read-back needs the GPU to have run the list, but a recording context's list only runs after the join. Refused with a log line (first 8).
void Device::refuseInContext(const char* what)
{
    static std::atomic<unsigned> logged{ 0 };
    if (logged.fetch_add(1) < 8) log("[ctx] %s refused inside a recording context (a recorded list cannot read back)", what);
}

// ------------------------------------------------------------------------------------------------ recording contexts (M12c, alternative B)

Device::Device(Device& owner, uint32_t slot) : parent_(owner.parent_), owner_(&owner), slot_(slot)
{
    gpuRef_ = owner.gpuRef_;
    parent_->AddRef();
    // A context only records: its draws are packets (deferred_), and the owner's submit thread translates and submits them. It has no submit thread,
    // no swap chain and no back buffer.
    deferred_ = true;
    async_ = split_ = false;
    elide_ = owner.elide_;
    frameMem_ = owner.frameMem_;   // [CHOSEN, not recovered] BF2_DX_FRAMEMEM with contexts: a context takes an arena from the owner at each open and hands it to its job at the end
    frameMemPoison_ = owner.frameMemPoison_;
    constDirect_ = owner.constDirect_;
    placeOn_ = owner.placeOn_;
    window_ = owner.window_;
    parameters_ = owner.parameters_;
    zeros_ = owner.zeros_;
    black_ = owner.black_;
    // [CHOSEN, not recovered] BF2_DX_CTXCHUNK=<draws> (off by default; ordered contexts only, openbf2.mt.drawContexts 3): a context hands its draws over in pieces, so the owner's translate
    // and submit threads start on the first piece while the worker still records the rest. The pieces take the place the context reserved, in order.
    if (const char* piece = std::getenv("BF2_DX_CTXCHUNK")) {
        chunkDraws_ = static_cast<uint32_t>(std::max(0, std::atoi(piece)));
        chunkFirst_ = std::max(8u, chunkDraws_ / 3);
        chunkTicks_ = owner.chunkTicks_;
    }
    defaults();
}

void Device::bindContext(Device* context)
{
    t_context_ = context;
    setContextLock(context ? &context->lock_ : nullptr);
    t_threadOpen = { 0, context != nullptr };   // no number until the recording is ready
    if (context && context->openFrom_) context->startRecording();
    t_threadOpen.number = context ? context->epoch_ : 0;
}

// Owner thread. The picture of the owner's state for the contexts that open now.
Device::OpenSnap* Device::takeOpenSnap()
{
    const size_t first = offsetof(State, vertexF), last = offsetof(State, viewport), maps = offsetof(State, transforms);
    auto targetsSame = [this](const OpenSnap& s) {
        for (uint32_t i = 0; i < 4; ++i) if (s.targets[i].surface != targets_[i].surface) return false;
        return s.depth.surface == depth_.surface;
    };
    if (OpenSnap* const s = lastOpenSnap_) {
        const char* const a = reinterpret_cast<const char*>(&s->state);
        const char* const b = reinterpret_cast<const char*>(&state);
        if (s->registers == registerVersion_ && targetsSame(*s) && !std::memcmp(a, b, first) && !std::memcmp(a + last, b + last, maps - last) && sameMap(s->state.transforms, state.transforms)
            && sameMap(s->state.lights, state.lights) && sameMap(s->state.lightEnabled, state.lightEnabled)) {
            s->users.fetch_add(1, std::memory_order_relaxed);
            return s;
        }
    }
    const uint64_t now = presentsEnqueued_;
    if (now >= openSnapSweep_) {   // a picture nobody took for a while must not keep textures of an old map alive
        openSnapSweep_ = now + 64;
        for (auto& s : openSnaps_)
            if (s.get() != lastOpenSnap_ && s->frame + 64 < now && !s->users.load(std::memory_order_acquire)) {
                holdAll(s->state, false);
                s->state = State();
                s->registers = 0;
                for (Target& t : s->targets) setTarget(t, nullptr);
                setTarget(s->depth, nullptr);
                s->frame = now;
            }
    }
    OpenSnap* found = nullptr;
    for (auto& s : openSnaps_) if (!s->users.load(std::memory_order_acquire)) { found = s.get(); break; }
    if (!found) { openSnaps_.emplace_back(new OpenSnap); found = openSnaps_.back().get(); }
    holdMove(found->state, state);
    copyStateFast(found->state, state, found->registers != registerVersion_);
    found->registers = registerVersion_;
    found->frame = now;
    for (uint32_t i = 0; i < 4; ++i) setTarget(found->targets[i], targets_[i].surface);
    setTarget(found->depth, depth_.surface);
    found->users.store(1, std::memory_order_relaxed);
    lastOpenSnap_ = found;
    return found;
}

// Owner thread, no context records: the pictures let go of what they hold.
void Device::dropOpenSnaps()
{
    lastOpenSnap_ = nullptr;
    for (auto& s : openSnaps_) {
        holdAll(s->state, false);
        for (Target& t : s->targets) setTarget(t, nullptr);
        setTarget(s->depth, nullptr);
    }
    openSnaps_.clear();
    dropLate();
}

void Device::dropLate()
{
    if (!lateDrops_.load(std::memory_order_acquire)) return;
    std::vector<Held*> late;
    { std::lock_guard<std::mutex> lock(lateMutex_); late.swap(late_); lateDrops_.store(false, std::memory_order_release); }
    for (Held* h : late) h->drop();
}

// Worker thread, at its first bind after the open: the part of beginChildFrame that needs nothing of the owner thread.
void Device::startRecording()
{
    D9_DEVICE_LOCK();   // the context's own lock
    OpenSnap& from = *openFrom_;
    openFrom_ = nullptr;
    constantSlots_.clear();
    dropLocals();
    std::vector<Held*> late;
    holdMove(state, from.state, &late);
    copyStateFast(state, from.state, registersFrom_ != from.registers || registersOwn_ != registerVersion_);
    registersFrom_ = from.registers;
    stateReplaced();
    registersOwn_ = registerVersion_;
    for (uint32_t i = 0; i < 4; ++i) if (targets_[i].surface != from.targets[i].surface || targets_[i].image != from.targets[i].image) setTarget(targets_[i], from.targets[i].surface);
    if (depth_.surface != from.depth.surface || depth_.image != from.depth.image) setTarget(depth_, from.depth.surface);
    from.users.fetch_sub(1, std::memory_order_release);
    list_.reset();
    resetEmitted();
    items_.clear();
    passes_.clear();
    packetCount_ = 0;
    for (Held* h : held_) if (!h->dropUnlessLast()) late.push_back(h);
    held_.clear();
    resetRefs();
    if (!late.empty()) {
        std::lock_guard<std::mutex> lock(owner_->lateMutex_);
        owner_->late_.insert(owner_->late_.end(), late.begin(), late.end());
        owner_->lateDrops_.store(true, std::memory_order_release);
    }
}

Device* Device::context(uint32_t slot)
{
    if (owner_ || slot >= kContextSlots) return nullptr;
    if (contexts_.size() <= slot) contexts_.resize(slot + 1);
    if (!contexts_[slot]) contexts_[slot].reset(new Device(*this, slot));
    return contexts_[slot].get();
}

// [CHOSEN, not recovered] Job life cycle (owner thread only). A job that comes back from the submit thread sits in free_ with its held list and its arena. Whoever takes it (enqueue, or the open of a
// context recording) first calls recycleJob: the held list is dropped (only the owner may), the arena goes to limbo_ with the owner epoch of that moment (a shader may still hold a block of it; it is
// reset when the epoch is two higher) and every flag is reset (expandedDone included: a job translated on a context thread must be translated again when the owner reuses it).
// A context gets rich vectors (items, passes, packets with their buffers) from such a job at open and a small stock of clean jobs and arenas for the pieces, so the worker thread never touches
// free_ and never allocates per piece. BF2_DX_NOJOBPOOL=1: as before (a new Job per frame and piece).
void Device::recycleJob(Job& job)
{
    if (deferred_) {
        for (Held* h : job.held) h->drop();
        job.held.clear();
        if (frameMem_ && job.arena) {
            const size_t bytes = job.arena->capacity();
            limbo_.push_back({ std::move(job.arena), frameCount(), bytes, job.gpuTicket });   // the owner's frame count, also on a context
            limboBytes_ += bytes;
            trimLimbo();
        }
    }
    job.pending = false;
    job.window = 0;
    job.windowDepth.reset();
    job.gpuTicket = 0;
    job.expandedDone = false;
    job.recorded.reset();
    job.recordedFrame = 0;
    job.recPhase = 0;
    job.present = false;
    job.interval = 0;
    job.inputStamp = 0;
    job.startNumber = 0;
    job.parts.clear();
    job.expanded.reset();
    job.list.reset();
}

void Device::trimLimbo()
{
    // [CHOSEN, not recovered] Counted in presented frames, not epochs: an owner epoch is one flush chunk and a frame has hundreds of them, so an epoch count freed arenas within a fraction of a frame.
    // Whether a block may still be read is not decided here: every reset bumps the generation of the arena header (FrameBlock::readable), so an early free is always safe for the readers.
    // Cap: with no Present for a long time (loading) the list would grow with every job; only then, with no context recording, the oldest arenas go once the list holds more than
    // 256 MB. A normal frame never reaches that.
    const uint64_t frames = frameCount();
    auto release = [this]() {
        LimboEntry e = std::move(limbo_.front());
        limbo_.pop_front();
        limboBytes_ -= e.bytes;
        e.arena->reset(frameMemPoison_);
        spare_.push_back(std::move(e.arena));
    };
    auto gpuDone = [this] { const uint64_t ticket = limbo_.front().ticket; return !ticket || gpuRef_->ticketDone(ticket); };   // BF2_DX_CBDIRECT: shaders may still read the blocks
    while (!limbo_.empty() && limbo_.front().frame + 3 <= frames && gpuDone()) release();
    if (activeChildren_.load() == 0)
        while (limbo_.size() > 1 && limboBytes_ > size_t(256) * 1024 * 1024 && gpuDone()) release();
}


void Device::trimFree()
{
    const size_t limit = size_t(4) * (size_t(frameAhead_) + contexts_.size()) + 16;
    std::vector<std::unique_ptr<Job>> excess;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        while (free_.size() > limit) { excess.push_back(std::move(free_.front())); free_.erase(free_.begin()); }
    }
    for (auto& j : excess) recycleJob(*j);   // the arena goes through limbo_; the job itself ends here
    while (spare_.size() > limit) spare_.pop_front();
}

std::unique_ptr<Device::Job> Device::takeJob()
{
    std::unique_ptr<Job> job;
    if (jobStash_.empty()) {   // four at a time: one lock for several opens
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (int i = 0; i < 4 && !free_.empty(); ++i) { jobStash_.push_back(std::move(free_.back())); free_.pop_back(); }
    }
    if (!jobStash_.empty()) { job = std::move(jobStash_.back()); jobStash_.pop_back(); }
    if (!job) job.reset(new Job);
    recycleJob(*job);
    return job;
}

// The effect instances of the recording that ended. BF2_DX_CTXLIVE: the entries stay (one per effect), the instances go back to their effects.
void Device::dropLocals()
{
    static const bool pooled = std::getenv("BF2_DX_CTXLIVE") != nullptr && std::getenv("BF2_DX_CTXLIVE")[0] == '1';
    if (!pooled || locals_.size() > 512) { locals_.clear(); return; }
    for (auto& l : locals_) l.second.object.reset();
}

// Context thread, end of the recording: the facade takes what its instances wrote, for the owner's next join.
void Device::closeLocals()
{
    if (!contextReturnsOn()) return;
    for (auto& l : locals_) if (l.second.object && l.second.close) l.second.close(l.second.object.get(), epoch_);
}

// Owner thread, before the worker starts: the context begins with the owner's state, targets and bound objects, an empty list and no elision state.
void Device::beginChildFrame(bool ordered, bool placeLater)
{
    D9_DEVICE_LOCK();   // the owner thread: the owner's lock
    Device& o = *owner_;
    if (rates_ != o.rates_ || ratesFor_ != o.ratesFor_) { rates_ = o.rates_; ratesFor_ = o.ratesFor_; passCacheValid_ = false; }
    if (!o.deferred_) o.resetEmitted();   // deferred: the translate thread owns the owner's emitted_ state and starts every job with resetEmitted() itself; resetting its shared_ptrs here raced with it (found 2026-12-23). [CHOSEN, not recovered] the context changes what the GPU holds between two owner jobs: the owner must not elide against what it emitted before
    const bool light = openOnWorker();   // startRecording does what is skipped here
    if (!light) {
        constantSlots_.clear();   // Q1: a context packs the effect constants it needs again (nothing is kept from the last list)
        dropLocals();               // the effect instances of the last recording end with it
    }
    epoch_ = g_epochCounter.fetch_add(1, std::memory_order_acq_rel) + 1;   // the owner thread: this open is the next point in the order
    g_openEpochs[slot_ % kContextSlots].store(epoch_, std::memory_order_release);
    o.dropLate();
    if (light) {
        openFrom_ = o.takeOpenSnap();
    } else if (openFast()) {
        holdMove(state, o.state);
        const bool registers = registersFrom_ != o.registerVersion_ || registersOwn_ != registerVersion_;
        copyStateFast(state, o.state, registers);
        registersFrom_ = o.registerVersion_;
    } else {
        holdAll(state, false);
        state = o.state;
        holdAll(state, true);
        registersFrom_ = o.registerVersion_;
    }
    if (!light) {
        stateReplaced();
        registersOwn_ = registerVersion_;
        for (uint32_t i = 0; i < 4; ++i) setTarget(targets_[i], o.targets_[i].surface);
        setTarget(depth_, o.depth_.surface);
    }
    if (frameMem_) {   // owner thread: an arena from the owner's spare ones (or a new one) for this recording
        if (!o.spare_.empty()) { arena_ = std::move(o.spare_.front()); o.spare_.pop_front(); }
        else if (!arena_) arena_ = newArena();
        ++frameEpoch_;
    }
    if (!light) {
        list_.reset();
        resetEmitted();
    }
    std::unique_ptr<Job> reserved;   // ordered: the place in the owner's queue (below)
    {
        static const bool off = std::getenv("BF2_DX_NOJOBPOOL") != nullptr;
        if (!off) {
            if (!openFast()) o.trimFree();   // enqueue does it for every piece of the owner
            std::unique_ptr<Job> rich = o.takeJob();   // the context records into the vectors of a finished job
            items_.swap(rich->items);
            passes_.swap(rich->passes);
            packets_.swap(rich->packets);
            if (ordered) reserved = std::move(rich); else stock_.push_back(std::move(rich));
            const size_t want = std::min<size_t>(8, lastPieces_ + 1);
            while (stock_.size() < want) stock_.push_back(o.takeJob());
            while (frameMem_ && arenaStock_.size() < want && !o.spare_.empty()) { arenaStock_.push_back(std::move(o.spare_.front())); o.spare_.pop_front(); }
            lastPieces_ = 0;
        }
        if (ordered && !reserved) reserved.reset(new Job);
        static unsigned long long nextLog = 0;
        if (perfOn() && o.activeChildren_.load() == 0 && GetTickCount64() >= nextLog) {   // flat numbers = no growth
            nextLog = GetTickCount64() + 10000;
            size_t freeCount, bytes = 0, jobBytes = 0;
            { std::lock_guard<std::mutex> lock(o.queueMutex_); freeCount = o.free_.size();
              for (auto& j : o.free_) jobBytes += j->list.memory() + j->expanded.memory() + j->packets.capacity() * sizeof(DrawPacket); }
            for (auto& l : o.limbo_) bytes += l.arena->capacity();
            for (auto& a : o.spare_) bytes += a->capacity();
            std::fprintf(stderr, "[ctx] pool: free_ %zu, limbo_ %zu, spare_ %zu, stock %zu, arena bytes %zu, job bytes %zu\n", freeCount, o.limbo_.size(), o.spare_.size(), stock_.size(), bytes, jobBytes);
        }
    }
    if (!light) {
        items_.clear();
        passes_.clear();
        packetCount_ = 0;
        for (Held* h : held_) h->drop();
        held_.clear();
        resetRefs();
    }
    pending_ = nullptr;
    queriesOpen_ = 0;
    chunkCount_ = 0;
    firstPiece_ = true;
    std::lock_guard<std::mutex> lock(childMutex_);
    finished_.reset();
    childDone_ = false;
    childActive_ = true;
    if (o.activeChildren_.fetch_add(1, std::memory_order_acq_rel) == 0 || o.openFrame_ != o.presentsEnqueued_) { g_openGeneration.fetch_add(1, std::memory_order_acq_rel); o.ownerRecordedOpen_.store(false, std::memory_order_release); }   // a new set of open contexts: the stamps of the last set are stale
    g_recordingContexts.fetch_add(1, std::memory_order_acq_rel);
    o.openFrame_ = o.presentsEnqueued_;
    openGen_ = g_openGeneration.load(std::memory_order_acquire);
    {   // what the owner had bound when the context opened is bound in the context too
        const uint64_t gen = g_openGeneration.load(std::memory_order_acquire);
        const bool fast = openFast();   // stores only when the value changes
        auto stamp = [gen, fast](std::atomic<uint64_t>& v) { if (fast && v.load(std::memory_order_acquire) == gen) return; v.store(gen, std::memory_order_release); };
        for (IDirect3DBaseTexture9* t : o.state.textures) if (BaseTexture* b = fromInterface(t)) if (b->image) stamp(b->image->ctxStamp.v);
        for (VertexBuffer* v : o.state.streams) if (v) stamp(v->data.ctxStamp.v);
        if (o.state.indices) stamp(o.state.indices->data.ctxStamp.v);
    }
    o.ordered_ = ordered;
    placeFrame_ = o.presentsEnqueued_;   // BF2_DX12_CTXRECORD: the frame this place belongs to (the owner thread opens it)
    if (ordered) {   // [CHOSEN, not recovered] openbf2.mt.drawContexts 3: the place of this recording in the owner's queue is fixed now, what the owner queues later goes behind it
        reserved->pending = true;
        placeholder_ = reserved.get();
        std::lock_guard<std::mutex> queueLock(o.queueMutex_);
        if (placeLater) {   // the recording starts now, placeContext says later where it goes
            o.unplaced_[slot_].waiting = true;
            o.unplaced_[slot_].jobs.push_back(std::move(reserved));
        } else {
            o.giveWindow(*reserved);
            o.queue_.push_back(std::move(reserved));
            ++o.pendingJobs_;
        }
    }
}

void Device::placeContext(uint32_t slot)
{
    if (owner_ || slot >= kContextSlots) return;
    if (!unplaced_[slot].waiting) return;   // no lock: only this thread, the owner's, writes it (the translate and submit threads take the queue lock often, and this runs for every open)
    {   // what the owner has recorded since the open goes first
        D9_DEVICE_LOCK();
        if (!items_.empty() || !list_.empty()) enqueue(false, 0);
    }
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        Unplaced& u = unplaced_[slot];
        for (auto& job : u.jobs) {
            if (job->pending) ++pendingJobs_;
            giveWindow(*job);
            queue_.push_back(std::move(job));
        }
        u.jobs.clear();
        u.waiting = false;
    }
    wakeConsumers();
}

void Device::placeAllContexts()
{
    if (owner_) return;
    for (uint32_t slot = 0; slot < kContextSlots; ++slot) {
        if (!unplaced_[slot].waiting) continue;   // as in placeContext
        static std::atomic<int> noted{ 0 };
        if (noted.fetch_add(1) < 6) log("[ctx] slot %u had no place yet at a join; it is placed here", slot);
        placeContext(slot);
    }
}

// Worker thread, after the engine list was played: what was recorded becomes a job (the owner translates and submits it).
void Device::endChildFrame()
{
    contextCheckinAll();   // effects still checked out by this context (a setter without a Begin/End) go back
    D9_DEVICE_LOCK();   // this thread is bound to the context: the context's lock
    std::unique_ptr<Job> job;
    if (!stock_.empty()) { job = std::move(stock_.back()); stock_.pop_back(); } else job.reset(new Job);
    job->items.swap(items_);
    job->passes.swap(passes_);
    job->packets.swap(packets_);
    std::swap(job->packetCount, packetCount_);
    job->held.swap(held_);
    swapRefs(*job);
    job->list.swap(list_);
    list_.reset();
    job->arena = std::move(arena_);   // the blocks of the packets live as long as the job (the owner recycles the arena when it reuses the job)
    resetEmitted();
    job->present = false;
    job->interval = 0;
    const bool reserved = placeholder_ != nullptr;
    static const bool expandHere = std::getenv("BF2_DX_CTXEXPAND") != nullptr && std::getenv("BF2_DX_CTXEXPAND")[0] == '1';
    static const size_t expandMin = std::getenv("BF2_DX_CTXEXPAND_MIN") ? size_t(std::strtoul(std::getenv("BF2_DX_CTXEXPAND_MIN"), nullptr, 10)) : size_t(0);
    bool expandedHere = false;
    if (expandHere && owner_ && owner_->xAlways_ && owner_->deferred_ && job->packetCount >= expandMin) {   // Q9: translate on this thread, while the packets are in its cache
        try { owner_->expandStandalone(*job); expandedHere = true; }
        catch (...) { std::fprintf(stderr, "[ctx] Q9: translation threw; the owner translates this job\n"); job->expanded.reset(); job->expandedDone = false; }
    }
    std::shared_ptr<bf2rhi::RecordedList> recordedHere;   // BF2_DX12_CTXRECORD: this thread records the translated list into a native one (D3D12), the submit thread sends it
    if (reserved && expandedHere && owner_->gpuRef_ && owner_->gpuRef_->recordsAhead() && job->parts.empty() && !job->expanded.empty()) {
        try { recordedHere = owner_->gpuRef_->recordAhead(job->expanded, placeFrame_); }
        catch (...) { std::fprintf(stderr, "[ctx] recording ahead threw; the submit thread records this job\n"); recordedHere.reset(); }
    }
    if (reserved) {   // ordered: the recording goes into the place that was reserved at open
        Device& o = *owner_;
        {
            std::lock_guard<std::mutex> queueLock(o.queueMutex_);
            Job& place = *placeholder_;
            place.items.swap(job->items);
            place.passes.swap(job->passes);
            place.packets.swap(job->packets);
            std::swap(place.packetCount, job->packetCount);
            place.held.swap(job->held);
            swapRefs(place, *job);
            place.list.swap(job->list);
            place.arena = std::move(job->arena);
            if (expandedHere) { place.expanded.swap(job->expanded); place.expandedDone = true; }
            if (recordedHere) { place.recorded = std::move(recordedHere); place.recordedFrame = placeFrame_; }
            place.present = false;
            place.interval = 0;
            place.pending = false;
            if (!o.unplaced_[slot_].waiting) --o.pendingJobs_;   // counted from the moment it has a place in queue_
        }
        placeholder_ = nullptr;
        o.wakeConsumers();
        job->pending = false; job->present = false; job->expandedDone = false;
        if (stock_.size() < 16) stock_.push_back(std::move(job));   // clean again (everything it held went into the place); its vectors are small, the rich ones are in the queue
    }
    dropSpareHolds();
    {   // BF2_DX_CTXLIVE: this thread gives the effect instances back, not the owner at the next open. No open number after this: nobody may find them again.
        static const bool pooled = std::getenv("BF2_DX_CTXLIVE") != nullptr && std::getenv("BF2_DX_CTXLIVE")[0] == '1';
        closeLocals();
        if (pooled) { dropLocals(); epoch_ = 0; if (t_context_ == this) t_threadOpen.number = 0; }
    }
    g_openEpochs[slot_ % kContextSlots].store(0, std::memory_order_release);   // no effect value is read for this recording any more
    {
        std::lock_guard<std::mutex> lock(childMutex_);
        if (!reserved) finished_ = std::move(job);   // ordered: the content is in the reserved job already
        childDone_ = true;
    }
    childSignal_.notify();
}

// Worker thread, in the middle of a recording (ordered contexts only). Same hand-over as endChildFrame, but the context goes on: a new place is put into the owner's queue right behind
// the one that is filled now (under the queue lock, before the filled one can be taken), the context starts a new list in a new pass (the pass state is kept: it opens with Load, not Clear),
// a new frame arena and no constant slots (they pointed into the arena that went away with the job).
void Device::contextPiece()
{
    Device& o = *owner_;
    if (!placeholder_ || queriesOpen_ || list_.empty()) { chunkCount_ = 0; return; }   // not ordered, or a query is open across the border: no piece
    ++lastPieces_;
    std::unique_ptr<Job> job;
    if (!stock_.empty()) { job = std::move(stock_.back()); stock_.pop_back(); }
    else {
        job.reset(new Job);
        job->items.reserve(chunkDraws_ * 2 + 16);     // the swap below hands these (empty, with room) to the context for its next piece: no growth by doubling per piece
        job->packets.reserve(chunkDraws_ + 8);
    }
    job->items.swap(items_);
    job->passes.swap(passes_);
    job->packets.swap(packets_);
    std::swap(job->packetCount, packetCount_);
    job->held.swap(held_);
    swapRefs(*job);
    job->list.swap(list_);
    list_.reset();
    job->arena = std::move(arena_);
    if (frameMem_) {
        if (!arenaStock_.empty()) { arena_ = std::move(arenaStock_.back()); arenaStock_.pop_back(); }
        else arena_ = newArena();
        ++frameEpoch_;
    }
    // [CHOSEN, not recovered] the slots are KEPT (found 2026-12-23): a terrain patch sends many draws with no setValue/CommitChanges between them, so the first draws after a piece border found no
    // slot and read the owner's shared block or zeros (black far terrain on an ordered context). A block that lives in the old arena (fsize) is copied into the new one; the old arena goes with the job below.
    if (frameMem_ && job->arena)
        for (auto& entry : constantSlots_) {
            ContextConstants& slot = entry.second;
            if (slot.held && slot.fsize && slot.fdata) {
                uint8_t* const copy = frameAlloc(slot.fsize, false);
                std::memcpy(copy, slot.fdata, slot.fsize);
                slot.fdata = copy;
            }
        }
    resetEmitted();
    chunkCount_ = 0;
    firstPiece_ = false;
    std::unique_ptr<Job> next;
    if (!stock_.empty()) { next = std::move(stock_.back()); stock_.pop_back(); } else next.reset(new Job);
    next->pending = true;
    Job* const following = next.get();
    {
        std::lock_guard<std::mutex> queueLock(o.queueMutex_);
        Unplaced& unplaced = o.unplaced_[slot_];
        const bool counted = !unplaced.waiting;
        const auto mine = [this](const std::unique_ptr<Job>& j) { return j.get() == placeholder_; };
        const auto at = std::find_if(o.queue_.begin(), o.queue_.end(), mine);
        if (counted && at == o.queue_.end()) {   // the place is gone: the owner has taken it. Cannot happen while it is pending; keep the draws for the end of the frame instead of losing them
            std::fprintf(stderr, "[ctx] piece: the reserved place is not in the queue\n");
            job->items.swap(items_); job->passes.swap(passes_); job->packets.swap(packets_); std::swap(job->packetCount, packetCount_); job->held.swap(held_); swapRefs(*job);
            job->list.swap(list_); arena_ = std::move(job->arena);
            return;
        }
        if (counted) {
            next->window = placeholder_->window;
            next->windowDepth = placeholder_->windowDepth;
            o.queue_.insert(at + 1, std::move(next));
            ++o.pendingJobs_;   // the new place; the filled one leaves the count below
        } else
            unplaced.jobs.push_back(std::move(next));   // only this context's jobs are in there, the reserved one is the last
        Job& place = *placeholder_;
        place.items.swap(job->items);
        place.passes.swap(job->passes);
        place.packets.swap(job->packets);
        std::swap(place.packetCount, job->packetCount);
        place.held.swap(job->held);
        swapRefs(place, *job);
        place.list.swap(job->list);
        place.arena = std::move(job->arena);
        place.present = false;
        place.interval = 0;
        place.pending = false;
        if (counted) --o.pendingJobs_;
    }
    placeholder_ = following;
    o.wakeConsumers();
    job->pending = false; job->present = false; job->expandedDone = false;
    if (stock_.size() < 16) stock_.push_back(std::move(job));   // clean again: it holds the small vectors the filled place had
}

void Device::retireCarried(uint32_t slot)
{
    // Any slot that is opened again before the frame's join (BF2_DX_CTXHUDLATE carries slot 15 over; BF2_DX_CTXSTEAL and the queue ranges reuse slots 13 and 14 inside one frame): the last recording of
    // the slot is finished and counted as joined first, else beginChildFrame counts the slot twice and activeChildren_ / g_recordingContexts never get back to 0.
    if (owner_ || slot >= contexts_.size() || !contexts_[slot]) return;
    placeContext(slot);   // nothing to do when it has its place (or is not open)
    Device& c = *contexts_[slot];
    bool active;
    {
        std::lock_guard<std::mutex> lock(c.childMutex_);
        active = c.childActive_;
    }
    if (active) {
        if (ordered_ || (carriedMask_ >> slot & 1u)) {   // ordered: the content is in the reserved place of the queue already, nothing to hand over
            std::unique_lock<std::mutex> lock(c.childMutex_);
            c.childSignal_.wait(lock, handOffUs_, [&c] { return c.childDone_; });
            c.childActive_ = false;
            activeChildren_.fetch_sub(1, std::memory_order_acq_rel);
            g_recordingContexts.fetch_sub(1, std::memory_order_acq_rel);
        }
        else
            joinChildren(false);   // not ordered: its finished job may not be queued yet and must keep the slot order of the others, so all of them are joined
    }
    carriedMask_ &= ~(1u << slot);
}

// waitCarried: a context that an earlier frame left recording is waited for even when keepMask names its slot.
uint32_t Device::joinChildren(bool flushOwnerFirst, uint32_t keepMask, bool waitCarried)
{
    if (owner_ || contexts_.empty()) return 0;
    placeAllContexts();
    if (waitCarried) keepMask &= ~carriedMask_;
    std::vector<std::unique_ptr<Job>> ready;
    for (size_t index = 0; index < contexts_.size(); ++index) {   // fixed order: slot 0, 1, 2 ...
        auto& c = contexts_[index];
        if (!c) continue;
        std::unique_lock<std::mutex> lock(c->childMutex_);
        if (!c->childActive_) continue;
        if ((keepMask >> index & 1u) && ordered_ && !c->childDone_) {   // still recording, ordered: its job is in the queue already, the owner does not need its end
            carriedMask_ |= 1u << index;
            continue;
        }
        c->childSignal_.wait(lock, handOffUs_, [&c] { return c->childDone_; });
        c->childActive_ = false;
        carriedMask_ &= ~(1u << index);
        activeChildren_.fetch_sub(1, std::memory_order_acq_rel);
        g_recordingContexts.fetch_sub(1, std::memory_order_acq_rel);
        if (c->finished_) ready.push_back(std::move(c->finished_));
    }
    if (!keepMask) carriedMask_ = 0;   // everything was waited for
    if (!keepMask && activeChildren_.load(std::memory_order_acquire) != 0) {   // every slot was joined: nothing may be counted as active any more
        static std::atomic<int> noted{ 0 };
        if (noted.fetch_add(1) < 6) log("[ctx] COUNT: %u contexts still counted as active after a full join", activeChildren_.load());
    }
    applyContextReturns();
    if (ready.empty()) return 0;
    if (flushOwnerFirst) {
        D9_DEVICE_LOCK();
        if (!items_.empty() || !list_.empty()) enqueue(false, 0);   // the owner's draws so far, then the contexts
    }
    const uint32_t count = static_cast<uint32_t>(ready.size());
    {   // the queue limit is a soft back-pressure for the owner's own jobs; these jobs always follow the one that was just queued
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (auto& job : ready) queue_.push_back(std::move(job));
    }
    wakeConsumers();
    return count;
}

void Device::joinPending(bool keepCarried)
{
    if (owner_ || !activeChildren_.load(std::memory_order_acquire)) return;
    joinChildren(false, keepCarried ? carriedMask_ : 0, false);        // a context only starts while the owner has recorded nothing, so its job goes first
}

bool Device::ownerIdle()
{
    D9_DEVICE_LOCK();
    return !owner_ && items_.empty() && list_.empty();
}

// [CHOSEN, not recovered] audit G. Owner thread, inside Reset after joinPending: an idle context still holds the old back buffer, depth surface and bound textures in its state, targets and last recording.
void Device::releaseForReset()
{
    std::lock_guard<std::mutex> lock(childMutex_);
    if (childActive_) return;   // joinPending waited for it; a context that is still recording keeps its objects until its job is joined
    for (size_t i = 0; i < packetCount_; ++i) {
        for (bf2rhi::TextureRef& t : packets_[i].texture) t.reset();
        for (DrawPacket::Stream& s : packets_[i].stream) s.buffer.reset();
        packets_[i].indexBuffer.reset();
        packets_[i].clearRun();
    }
    packetCount_ = 0;
    resetRefs();
    passCache_ = bf2rhi::PassDesc();   // the kept pass holds the targets of the last draw
    passCacheValid_ = false;
    items_.clear();
    passes_.clear();
    pending_ = nullptr;
    for (Held* h : held_) h->drop();
    held_.clear();
    holdAll(state, false);
    state = State();
    stateReplaced();
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    list_.reset();
    finished_.reset();
    childDone_ = false;
    resetEmitted();
    queriesOpen_ = 0;
    chunkCount_ = 0;
}

bool Device::sealForContext()
{
    if (owner_ || !submitThread_.joinable()) return false;
    if (!ordered_) joinChildren(false);        // they were opened before what the owner has recorded since: their jobs go first (ordered contexts hold their place in the queue already)
    D9_DEVICE_LOCK();
    if (!items_.empty() || !list_.empty()) enqueue(false, 0);
    return true;
}

Device::~Device()
{
    focus_.reset();     // the window gets its own procedure back
    if (hdr_.white > 0.0f) bf2gfx11::hdrOutput().room.store(0.0f);
    joinPending();      // audit G: a context still recording when the owner goes away finishes first
    if (!owner_) {
        bf2gfx11::shaderLaterStop();
        bf2gfx11::linkAheadStop();
        pipelines_.stopLater();
        if (pipelineAhead_) { bf2gfx11::setPipelineAhead(nullptr, nullptr); bf2gfx11::setShaderBetter(nullptr); }   // its threads have ended
    }
    if (submitThread_.joinable()) {
        syncGpu();
        { std::lock_guard<std::mutex> lock(queueMutex_); submitStop_ = true; }
        wake(WakeAll);
        if (translateThread_.joinable()) translateThread_.join();
        submitThread_.join();
        finishWatch_.reset();
        { std::lock_guard<std::mutex> lock(recMutex_); recStop_ = true; }
        recSignal_.notify();
        for (auto& t : recThreads_) t.join();
    }
    if (!owner_) computeForget(gpu_.get());
    for (Held* h : held_) h->drop();
    held_.clear();
    for (auto& j : jobStash_) free_.push_back(std::move(j));
    jobStash_.clear();
    for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
    holdAll(state, false);
    state = State();
    stateReplaced();
    list_.reset();
    resetEmitted();
    for (auto& v : fixedVertex_) v.second->Release();
    for (auto& v : fixedPixel_) v.second->Release();
    contexts_.clear();
    dropOpenSnaps();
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
using ::dice::hfe::mt::SpinSignal;
// BF2_DX_SLOWFRAME: a wait as a zone "<stage> waits for <what>". A wait site has fixed names, so each text is made once and kept.
class WaitZone {
public:
    WaitZone(const char* stage, const char* waitsFor) : stage_(stage), waitsFor_(waitsFor), start_(bf2rhi::slowframe::on() ? bf2rhi::slowframe::now() : 0) {}
    ~WaitZone()
    {
        if (!start_) return;
        const int64_t end = bf2rhi::slowframe::now();
        if (end - start_ < 100000) return;
        static std::mutex mutex;
        static std::map<std::pair<const char*, const char*>, std::string> names;   // a node keeps its place, so the text stays valid
        const char* name = nullptr;
        {
            std::lock_guard<std::mutex> lock(mutex);
            std::string& text = names[{ stage_, waitsFor_ }];
            if (text.empty()) text = std::string(stage_) + " waits for " + waitsFor_;
            name = text.c_str();
        }
        bf2rhi::slowframe::Log::get().zone(name, start_, end);
    }
    WaitZone(const WaitZone&) = delete;
    WaitZone& operator=(const WaitZone&) = delete;

private:
    const char* stage_;
    const char* waitsFor_;
    int64_t start_;
};
template <class Pred, class State>
void watchedWait(SpinSignal& signal, unsigned spinUs, std::unique_lock<std::mutex>& lock, const char* stage, const char* waitsFor,
                 Pred pred, State state)
{
    const WaitZone zone(stage, waitsFor);
    if (signal.waitFor(lock, spinUs, std::chrono::seconds(2), pred)) return;
    static std::atomic<int> reported{0};
    const bool report = reported.fetch_add(1) < 16;
    const ULONGLONG since = GetTickCount64() - 2000;
    if (report)
        log("[queue wait] %s has waited more than 2 s for %s; %s; %s; thread %lu", stage, waitsFor, state().c_str(),
            bf2rhi::SlowStep::running().c_str(), static_cast<unsigned long>(GetCurrentThreadId()));
    signal.wait(lock, 0, pred);
    if (report)
        log("[queue wait] %s goes on after %llu ms", stage, static_cast<unsigned long long>(GetTickCount64() - since));
}
// [CHOSEN, not recovered] BF2_DX_SPIN: poll the queue for up to `us` microseconds before the caller sleeps on the condition variable (a sleep and wake costs 20-60 us,
// more than a piece takes to translate). Returns true when the predicate held. The caller still takes the normal wait afterwards.
template <class Pred>
bool spinFor(std::mutex& mutex, unsigned us, Pred pred)
{
    const long long limit = bf2inputlat::qpcNow() + static_cast<long long>(us) * 1000 / bf2inputlat::tickNs();
    for (;;) {
        { std::lock_guard<std::mutex> lock(mutex); if (pred()) return true; }
        if (bf2inputlat::qpcNow() >= limit) return false;
        _mm_pause();
    }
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

void Device::recordMain()
{
    for (;;) {
        ::dice::hfe::mt::followCorePlan(::dice::hfe::mt::RoleRecord);
        Job* job = nullptr;
        {
            std::unique_lock<std::mutex> lock(recMutex_);
            recSignal_.wait(lock, handOffUs_, [this] { return recStop_ || !recQueue_.empty(); });
            if (recQueue_.empty()) return;
            job = recQueue_.front();
            recQueue_.pop_front();
            job->recPhase = 2;
        }
        std::shared_ptr<bf2rhi::RecordedList> recorded;
        const uint64_t frame = job->frameId;
        try { recorded = gpuRef_->recordAhead(job->expanded, frame); }
        catch (...) { std::fprintf(stderr, "[ctx] recording ahead threw; the submit thread records this job\n"); recorded.reset(); }
        {
            std::lock_guard<std::mutex> lock(recMutex_);
            job->recorded = std::move(recorded);
            job->recordedFrame = frame;
            job->recPhase = 3;
        }
        recSignal_.notify();
    }
}

void Device::claimRecord(Job& job)
{
    if (recThreads_.empty()) return;
    std::unique_lock<std::mutex> lock(recMutex_);
    if (job.recPhase == 1) {   // not started: it goes the serial way
        auto at = std::find(recQueue_.begin(), recQueue_.end(), &job);
        if (at != recQueue_.end()) recQueue_.erase(at);
    } else if (job.recPhase == 2) {
        recSignal_.wait(lock, handOffUs_, [&job] { return job.recPhase == 3; });
    }
    job.recPhase = 0;
}

bool Device::depthOfWindow(const std::vector<std::unique_ptr<Job>>& jobs, bf2rhi::CommandList& out, size_t& before)
{
    std::vector<const bf2rhi::CommandList*> lists;   // as submitMain sends them
    const bf2rhi::Texture* depth = nullptr;
    for (const auto& j : jobs) {
        if (j->windowDepth) depth = j->windowDepth.get();
        if (!deferred_) { if (!j->list.empty()) lists.push_back(&j->list); continue; }
        if (!j->expanded.empty()) lists.push_back(&j->expanded);
        for (const auto& part : j->parts) if (!part->empty()) lists.push_back(part.get());
    }
    if (!depth || lists.empty()) return false;
    if (!depthFirst_) depthFirst_.reset(new bf2rhi::DepthFirst);
    bf2rhi::DepthFirst::Counts counts;
    const char* why = nullptr;
    const long long started = bf2inputlat::qpcNow();
    const bool good = depthFirst_->build(lists.data(), lists.size(), depth, out, before, counts, why);
    // One line for the first windows, for each new reason, and with BF2_DX_DEPTHFIRST=2 for every 300th window.
    static unsigned windows = 0, shown = 0;
    static std::vector<const char*> reasons;
    const bool isNew = why && std::find(reasons.begin(), reasons.end(), why) == reasons.end();
    if (isNew) reasons.push_back(why);
    ++windows;
    if (isNew || shown < 3 || (bf2rhi::depthFirstMode() > 1 && windows % 300 == 0)) {
        ++shown;
        log("[depth first] window %u: %zu lists, %u draws, %u solid (%u with holes), %u in a lod change, %u with a changed buffer, %.2f ms, %u windows cut in two by the time limit; %s %s", windows, lists.size(), counts.draws, counts.solid, counts.holes, counts.cut,
            counts.changed, bf2inputlat::toMs(bf2inputlat::qpcNow() - started), windowsLate_, good ? "sent" : "not used", why ? why : good ? "" : "nothing solid");
    }
    return good;
}

void Device::submitMain()
{
    // A backend that records lists in parallel (D3D12 with BF2_DX12_PARALLEL) takes every list that is waiting as one batch.
    // [CHOSEN, not recovered] BF2_DX12_PARALLEL_MIN: the lists are grouped by draw count in the backend, so more of them can wait in one batch (one ExecuteCommandLists)
    // [CHOSEN, not recovered] BF2_DX12_EXECMERGE=1 (needs CTXRECORD): jobs that are ready one behind the other are taken as one batch and their recorded native lists go with ONE ExecuteCommandLists and
    // ONE Signal (cap 8, the batch ends at a present and before a job that a recorder is working on, so the submit thread never waits for a job that is not ready).
    const bool execMerge = std::getenv("BF2_DX12_EXECMERGE") && std::getenv("BF2_DX12_EXECMERGE")[0] == '1' && gpuRef_->recordsAhead();
    const uint32_t batchMax = gpuRef_->parallelWorkers() ? (std::getenv("BF2_DX12_PARALLEL_MIN") ? 32u : 8u) : (execMerge ? 8u : 1u);
    ::dice::hfe::mt::setThreadName("bf2-dx-submit");
    const bool holds = gpuRef_->holdsLists();
    std::vector<std::unique_ptr<Job>> kept;   // BF2_DX_DEPTHFIRST: the jobs of a window that is not complete yet. submitBusy_ stays true while there are any.
    for (;;) {
        ::dice::hfe::mt::followCorePlan(::dice::hfe::mt::RoleSubmit);
        std::vector<std::unique_ptr<Job>> batch;
        bool window = false;
        {
            const long long waitStart = bf2inputlat::qpcNow();
            std::deque<std::unique_ptr<Job>>& source = split_ ? ready_ : queue_;
            auto ready = [this, &source, &kept] { return (!source.empty() && !source.front()->pending) || (submitStop_ && (!split_ || translateDone_)) || (!kept.empty() && syncWaiters_); };
            if (spinUs_) spinFor(queueMutex_, spinUs_, ready);
            std::unique_lock<std::mutex> lock(queueMutex_);
            if (!ready()) ++submitSleeps_;
            // A window that gets no job for this long goes out as it is: the draw thread may wait for something that only the graphics card can answer.
            if (!kept.empty()) { if (!submitSignal_.waitFor(lock, handOffUs_, std::chrono::milliseconds(8), ready)) ++windowsLate_; }
            else
            watchedWait(submitSignal_, handOffUs_, lock, "submit thread", "a job from the draw thread", ready, [this] { return queueState(); });
            submitWaitTicks_ += static_cast<unsigned long long>(bf2inputlat::qpcNow() - waitStart);
            const bool more = !source.empty() && !source.front()->pending;
            if (!kept.empty() && (!more || source.front()->window != kept.front()->window)) {
                batch.swap(kept);
                window = true;
            }
            else if (!more) return;
            else if (source.front()->window) {
                kept.push_back(std::move(source.front()));
                source.pop_front();
            }
            // a job with a present ends the batch: the present runs after the lists before it and itself
            else do {
                batch.push_back(std::move(source.front()));
                source.pop_front();
            } while (batch.size() < batchMax && !batch.back()->present && !source.empty() && !source.front()->pending && !source.front()->window
                     && !(execMerge && (source.front()->recPhase == 1 || source.front()->recPhase == 2)));   // a piece that waits for a recorder (the claim below would record it serially before anything is sent) or is being recorded (the claim would wait): only as the first job of a batch
            submitBusy_ = true;
        }
        wake(split_ ? WakeTranslate : WakeDraw);   // room in ready_ for the translate thread (one stage: room in queue_ for the draw thread)
        if (batch.empty()) {   // a job of a window: it waits for the rest
            if (deferred_ && !split_) expand(*kept.back());
            continue;
        }
        for (auto& j : batch) claimRecord(*j);   // BF2_DX12_RECWORKERS: a piece nobody started on is recorded here, the serial way; a piece in the middle of recording is waited for
        if (deferred_ && !split_ && !window) {   // the translation of the draw packets runs here, before the context is used
            const unsigned long long expandStart = perfNow();
            for (auto& j : batch) expand(*j);
            consumerTicks_ += perfNow() - expandStart;
        }
        {
            std::lock_guard<std::mutex> gpu(gpuMutex_);
            const unsigned long long busyStart = perfNow();
            std::vector<bf2rhi::CommandList*> lists;   // in replay order: a job's expanded list, then its parts (BF2_DX_PARALLELX)
            size_t depthAt = ~size_t(0), number = 0;   // BF2_DX_DEPTHFIRST: depthList_, the depth of the solid things of this window, goes right before the list with the number depthAt
            if (window && !depthOfWindow(batch, depthList_, depthAt)) depthAt = ~size_t(0);
            auto sendLists = [this, &lists, execMerge] {
                if (execMerge && !lists.empty()) gpuRef_->flushRecorded();   // the collected native lists go before these
                if (lists.size() == 1) gpuRef_->submitOwned(*lists[0]);   // every list of a job is reset below
                else if (!lists.empty()) gpuRef_->submitBatch(lists.data(), lists.size());
                lists.clear();
            };
            auto sendDepth = [&] {                     // called before every list that is not empty
                if (number++ != depthAt) return;
                sendLists();
                if (execMerge) gpuRef_->flushRecorded();
                gpuRef_->submitOwned(depthList_);
                depthList_.reset();
            };
            for (auto& j : batch) {
                if (window && lists.size() >= std::max(batchMax, 8u)) sendLists();
                if (!deferred_) { if (!j->list.empty()) { bf2rhi::useEarlyDepth(j->list); sendDepth(); lists.push_back(&j->list); } continue; }
                if (!j->expanded.empty()) sendDepth();
                if (j->recorded && !j->expanded.empty()) {   // BF2_DX12_CTXRECORD: already a native list, in its place in the order
                    sendLists();
                    if (execMerge ? gpuRef_->submitRecordedMerge(*j->recorded, j->recordedFrame) : gpuRef_->submitRecorded(*j->recorded, j->recordedFrame)) continue;
                    // the frame had moved on: the translated list goes the old way
                }
                if (!j->expanded.empty()) lists.push_back(&j->expanded);
                for (auto& part : j->parts) if (!part->empty()) { sendDepth(); lists.push_back(part.get()); }
            }
            sendLists();
            if (execMerge) gpuRef_->flushRecorded();   // before the present and at the end of the batch
            Job& last = *batch.back();
            if (last.present) lastPresentOk_ = gpuRef_->present(last.interval);
            if (last.present && last.inputStamp) { static bf2inputlat::Acc acc; acc.add("frame top to present returned on the submit thread", bf2inputlat::toMs(bf2inputlat::qpcNow() - last.inputStamp), last.inputStamp, 3); }   // [TEMP] BF2_DX_INPUTLAT
            consumerTicks_ += perfNow() - busyStart;
        }
        if (holds && !batch.back()->present) {   // BF2_DX12_EXECLAZY: nothing more to do right now, so the GPU gets what is recorded
            bool more;
            { std::lock_guard<std::mutex> lock(queueMutex_); const auto& source = split_ ? ready_ : queue_; more = !source.empty() && !source.front()->pending; }
            if (!more) { std::lock_guard<std::mutex> gpu(gpuMutex_); gpuRef_->sendHeld(); }
        }
        unsigned presents = 0;
        const uint64_t sent = gpuRef_->submittedTicket();
        const uint64_t ticket = constDirect_ ? sent : 0;
        const unsigned startNumber = batch.back()->present ? batch.back()->startNumber : 0;
        for (auto& j : batch) {
            j->gpuTicket = ticket;
            j->list.reset();
            j->expanded.reset();
            j->parts.clear();
            j->recorded.reset();   // gives the native recorder back
            j->recordedFrame = 0;
            j->recPhase = 0;
            if (j->present) ++presents;
            j->present = false;
            j->window = 0;
            j->windowDepth.reset();
            j->expandedDone = false;   // a job translated on a context thread is translated again when the owner reuses it
            j->pending = false;
        }
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            for (unsigned i = 0; i < presents && framesQueued_; ++i) --framesQueued_;
            for (unsigned i = 0; i < presents; ++i) { ++presentsSent_; presentTicket_[presentsSent_ % kPaceFrames] = sent; }
            for (auto& j : batch) free_.push_back(std::move(j));
            submitBusy_ = false;
        }
        wake(WakeDraw);   // a frame slot, or a drained queue
        if (startNumber) {   // openbf2.gfx.lowLatency
            if (!finishWatch_) finishWatch_.reset(new FrameFinishWatch(*gpuRef_));
            finishWatch_->sent(startNumber, sent);
        }
    }
}

// Stage 1 of BF2_DX_SPLIT: expands the draw thread's lists (see expand) and hands them to the submit thread.
void Device::translateMain()
{
    ::dice::hfe::mt::setThreadName("bf2-dx-translate");
    // Lists that are recorded ahead (BF2_DX12_CTXRECORD): more of them may stand before the submit thread, so that the recording threads have work and BF2_DX12_EXECMERGE finds something to put together.
    const size_t readyMax = gpuRef_->recordsAhead() ? 8u : 2u;
    for (;;) {
        ::dice::hfe::mt::followCorePlan(::dice::hfe::mt::RoleTranslate);
        std::unique_ptr<Job> job;
        {
            const long long waitStart = bf2inputlat::qpcNow();
            auto ready = [this, readyMax] { return (submitStop_ && queue_.empty()) || (!queue_.empty() && !queue_.front()->pending && ready_.size() < readyMax); };
            if (spinUs_) spinFor(queueMutex_, spinUs_, ready);
            std::unique_lock<std::mutex> lock(queueMutex_);
            if (!ready()) ++translateSleeps_;
            watchedWait(translateSignal_, handOffUs_, lock, "translate thread", "a job or room in ready_", ready, [this] { return queueState(); });
            translateWaitTicks_ += static_cast<unsigned long long>(bf2inputlat::qpcNow() - waitStart);
            if (queue_.empty()) { translateDone_ = true; wake(WakeAll); return; }
            job = std::move(queue_.front());
            queue_.pop_front();
            translateBusy_ = true;
        }
        wake(WakeDraw);   // room in queue_ for the draw thread
        const unsigned long long started = perfNow();
        const bool translatedBefore = job->expandedDone;   // a context thread did it (and tried to record it)
        expand(*job);
        // BF2_DX12_CTXRECORD: the owner's pieces are recorded into a native list here too, on the translate thread, so the submit thread only executes them (D3D12; the same scan keeps lists with
        // uploads, queries or dynamic buffers without a discard in front on the serial way)
        if (!translatedBefore && gpuRef_->recordsAhead() && job->parts.empty() && !job->expanded.empty() && !recThreads_.empty()) {
            std::lock_guard<std::mutex> lock(recMutex_);   // a recording thread takes it; the piece keeps its place in ready_
            job->recPhase = 1;
            recQueue_.push_back(job.get());
            recSignal_.notify();
        } else if (!translatedBefore && gpuRef_->recordsAhead() && job->parts.empty() && !job->expanded.empty()) {
            try { job->recorded = gpuRef_->recordAhead(job->expanded, job->frameId); job->recordedFrame = job->frameId; }
            catch (...) { std::fprintf(stderr, "[ctx] recording ahead threw; the submit thread records this job\n"); job->recorded.reset(); }
        }
        translateTicks_ += perfNow() - started;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            ready_.push_back(std::move(job));
            translateBusy_ = false;
        }
        wake(WakeSubmit);
    }
}

void Device::syncGpu()
{
    if (t_context_) { refuseInContext("syncGpu"); return; }
    if (!owner_ && (activeChildren_.load(std::memory_order_acquire) || pendingJobs_)) {   // Q1 check: this waits for the recording contexts; a lock the owner holds here that a worker needs would deadlock
        static std::atomic<int> noted{ 0 };
        if (noted.fetch_add(1) < 4) log("[ctx] syncGpu with recording contexts open (%u active): it waits for them", activeChildren_.load());
    }
    if (!async_) return;
    // Waiting for the queues also waits for every open context's place: with the shared lock held (Image::lock reading back, Reset) a context that needs it would never finish.
    const unsigned pausedLevels = (!owner_ && activeChildren_.load(std::memory_order_acquire)) ? sharedMutex().releaseAll() : 0;
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        const unsigned long long syncStart = perfNow();
        ++syncWaiters_;
        submitSignal_.notify();
        watchedWait(drawSignal_, handOffUs_, lock, "syncGpu", "the queues to drain",
                    [this] { return queue_.empty() && ready_.empty() && !submitBusy_ && !translateBusy_; }, [this] { return queueState(); });
        --syncWaiters_;
        syncTicks_ += perfNow() - syncStart;
        ++syncCount_;
    }
    sharedMutex().reacquire(pausedLevels);
}

// Moves the recorded list to the submit thread; at most two frames wait there.
void Device::enqueue(bool present, uint32_t interval)
{
    if (!run_.check) run_.open = false;   // BF2_DX_DRAWRUN: the packet of an open run goes with this job (another thread may send the list between two records)
    const bool foreign = !owner_ && !present && drawThreadId_.load(std::memory_order_relaxed) && !onDrawThread();
    if (foreign) {
        static std::atomic<int> noted{0};
        if (noted.fetch_add(1) < 4) log("[dx] a thread that does not draw sends the list (thread %lu)", static_cast<unsigned long>(GetCurrentThreadId()));
    }
    std::unique_ptr<Job> job;
    // Recording contexts are open: the queue may be stuck behind the place of one that is still recording, and that context may need the shared device lock that the caller (Present,
    // sealForContext) holds. So the lock is let go while this thread waits for room or a frame slot, and taken again before the queue lock is free (order: shared, then queue).
    const unsigned pausedLevels = activeChildren_.load(std::memory_order_acquire) ? sharedMutex().releaseAll() : 0;
    {
        const unsigned long long waitStart = perfNow();
        std::unique_lock<std::mutex> lock(queueMutex_);
        if (present) {
            queuedSum_ += framesQueued_;
            ++queuedSamples_;
            queuedMax_ = std::max(queuedMax_, framesQueued_);
            watchedWait(drawSignal_, handOffUs_, lock, "draw thread (present)", "a frame slot",
                        [this] { return framesQueued_ < frameAhead_; }, [this] { return queueState(); });
            ++framesQueued_;
        }
        watchedWait(drawSignal_, handOffUs_, lock, "draw thread (enqueue)", "room in queue_",
                    [this] {
                        if (queue_.size() - pendingJobs_ < std::max<size_t>(chunkDraws_ ? 8u : 2u, size_t(frameAhead_) + 1)) return true;
                        // BF2_DX_CTXOWNERCHUNK: pieces behind a place that is not filled yet cannot be consumed before it is, so they do not count (hard cap 64 jobs)
                        return ownerChunk_ && pendingJobs_ && queue_.size() < 64;
                    }, [this] { return queueState(); });
        stallTicks_ += perfNow() - waitStart;
        if (!free_.empty()) { job = std::move(free_.back()); free_.pop_back(); }
    }
    sharedMutex().reacquire(pausedLevels);
    if (!job) job.reset(new Job);
    if (deferred_) {
        // The shaders of the finished job are not needed any more: only this thread may drop them (the reference counts are plain integers); recycleJob also parks its arena in limbo_.
        recycleJob(*job);
        trimFree();
        if (frameMem_) {   // the arena of this chunk goes with the job
            std::unique_ptr<FrameArena> next;
            if (!spare_.empty()) { next = std::move(spare_.front()); spare_.pop_front(); }
            else next = newArena();
            // Another thread sends the list (it reads a texture back): the draw thread may be packing constants into arena_ in this moment, without the lock. So arena_ stays, and the job gets the empty
            // one for its translation. The blocks that its packets name go with the next job of the draw thread, which is finished later than this one.
            if (!foreign) { std::swap(next, arena_); ++frameEpoch_; }
            job->arena = std::move(next);
        }
        job->items.swap(items_);
        job->passes.swap(passes_);
        job->packets.swap(packets_);
        std::swap(job->packetCount, packetCount_);
        job->held.swap(held_);
        job->texRefs.swap(texRefs_);   // BF2_DX_PACKREF: the lists the packets name go with them; the stamps of the old serial no longer match
        job->bufRefs.swap(bufRefs_);
        job->renderSnaps.swap(renderSnaps_);
        job->samplerSnaps.swap(samplerSnaps_);
        refSerial_ = nextSerial();
    }
    job->list.swap(list_);
    list_.reset();
    if (!deferred_) resetEmitted();
    chunkCount_ = 0;
    firstPiece_ = present;   // the next piece is the first of a frame when this one ended the frame
    ++piecesSent_;
    job->present = present;
    job->frameId = presentsEnqueued_;   // the frame of this piece (the present piece belongs to the frame it ends)
    if (present) frameOpen_.store(presentsEnqueued_ + 2, std::memory_order_release);
    if (present) ++presentsEnqueued_;   // BF2_DX12_CTXRECORD: the frame number of what follows
    if (present) { openWindow_ = 0; openWindowDepth_.reset(); }
    giveWindow(*job);
    job->interval = interval;
    if (!present && activeChildren_.load(std::memory_order_acquire)) ownerRecordedOpen_.store(true, std::memory_order_release);   // commands queued behind a place of an open context (a seal at a second open, a piece with BF2_DX_CTXOWNERCHUNK)
    job->inputStamp = (present && bf2inputlat::enabled()) ? bf2inputlat::frameStamp() : 0;
    job->startNumber = (present && FrameFinishWatch::wanted()) ? ::dice::hfe::latestart::currentNumber() : 0;
    { std::lock_guard<std::mutex> lock(queueMutex_); queue_.push_back(std::move(job)); }
    wakeConsumers();
}

bool Device::uploadsGoEarly(const CtxStamp& stamp)
{
    static const bool off = std::getenv("BF2_DX_CTXEARLY") && std::getenv("BF2_DX_CTXEARLY")[0] == '0';
    if (off || owner_ || !ordered_ || openFrame_ != presentsEnqueued_ || !activeChildren_.load(std::memory_order_acquire)) return false;   // no context of this frame yet: contexts carried over come before the last present, the normal order is right
    if (!list_.empty() || !items_.empty()) {   // the owner has recorded since the contexts opened: its own commands may read the old contents, so the write keeps the normal order
        static std::atomic<int> noted{0};
        if (noted.fetch_add(1) < 4) log("[ctx] an upload while contexts are open stays in the owner's order (the owner has recorded already)");
        return false;
    }
    if (ownerRecordedOpen_.load(std::memory_order_acquire)) {   // BF2_DX_CTXOWNERCHUNK: the owner queued draws behind a context's place; an early upload would go in front of them and change what they read
        static std::atomic<int> noted{0};
        if (noted.fetch_add(1) < 4) log("[ctx] an upload while contexts are open stays in the owner's order (the owner handed over a piece since the open)");
        return false;
    }
    if (stamp.v.load(std::memory_order_acquire) == g_openGeneration.load(std::memory_order_acquire)) {   // an open context bound it: the context job has to see the old contents
        static std::atomic<int> noted{0};
        if (noted.fetch_add(1) < 4) log("[ctx] an upload to a resource that an open context uses stays behind that context's place");
        return false;
    }
    return true;
}

uint64_t Device::framesDone()
{
    if (owner_) return owner_->framesDone();
    std::lock_guard<std::mutex> lock(queueMutex_);
    uint64_t next = std::max(framesDone_ + 1, presentsSent_ >= kPaceFrames ? presentsSent_ - kPaceFrames + 1 : 1);
    for (; next <= presentsSent_ && gpuRef_->ticketDone(presentTicket_[next % kPaceFrames]); ++next) framesDone_ = next;
    return framesDone_;
}

void Device::depthWindow(bool open)
{
    open = open && bf2rhi::depthFirstMode() != 0;      // a window that is open is closed, also when the switch went off in between
    if (!async_ || owner_ || t_context_ || (!open && !openWindow_)) return;
    D9_DEVICE_LOCK();
    if (!items_.empty() || !list_.empty()) enqueue(false, 0);   // what stands before the border
    openWindow_ = 0;
    openWindowDepth_.reset();
    if (!open) return;
    openWindowDepth_ = targetPass().depth;
    if (!openWindowDepth_) return;
    if (!++windowSerial_) ++windowSerial_;
    openWindow_ = windowSerial_;
}

// [CHOSEN, not recovered] May the frame before the one just handed over stay unfinished (BF2_DX_PACEMS)? The first rule asked the length of the last frame alone. With frames near the limit it
// changed its answer from frame to frame, and each change back to the ring waits for one whole frame more: a frame of 7.5 ms among frames of 3.7 ms (Fushe Pass, Faithful, 25.12.2026).
// BF2_DX_PACESTEADY: 1 (default) = the mean of about 32 frames decides, and within an eighth of the limit the answer stays as it is. 0 = the first rule.
// 2 = the ring holds as soon as the draw thread works for much less than a frame: then the card is the slow part, a longer queue brings no more frames, only one frame more of input delay.
bool Device::paceMayStayOpen(long long now, long long span, long long budget)
{
    static const int mode = [] { const char* e = std::getenv("BF2_DX_PACESTEADY"); return e ? std::atoi(e) : 1; }();
    if (mode <= 0) return span < budget;
    span = std::min(span, budget * 2);            // a loading stop is not a slow scene
    const long long work = std::min(paceLeft_ ? now - paceLeft_ : span, span);
    if (!paceSpan_) { paceSpan_ = span; paceWork_ = work; }
    paceSpan_ += (span - paceSpan_) / 32;
    paceWork_ += (work - paceWork_) / 32;
    long long shorter = budget - budget / 8, longer = budget + budget / 8;
    if (mode >= 2) {
        const long long little = budget / 8;      // what the threads behind the draw thread still have to do
        shorter = std::min(shorter, paceWork_ + paceWork_ / 2 + little);
        longer = std::min(longer, paceWork_ * 2 + little * 2);
    }
    if (paceSpan_ < shorter) paceDeep_ = true;
    else if (paceSpan_ > longer) paceDeep_ = false;
    return paceDeep_;
}

bool Device::framePace(unsigned ring)
{
    struct Left { long long& at; ~Left() { at = bf2inputlat::qpcNow(); } } left{ paceLeft_ };
    static const bool on = [] { const char* e = std::getenv("BF2_DX_FRAMEFENCE"); return e && e[0] == '1'; }();
    static const long long budget = [] { const char* e = std::getenv("BF2_DX_PACEMS"); return e ? static_cast<long long>(std::atof(e) * 1.0e6) / bf2inputlat::tickNs() : 0ll; }();
    if (!on || !async_ || owner_ || !ring || ring + 1 >= kPaceFrames || !gpuRef_->ticketWait(0, 0)) return false;
    const uint64_t frame = presentsEnqueued_;      // the one just handed over; the first is 1
    if (!frame) return true;
    const unsigned long long started = perfNow();
    const long long now = bf2inputlat::qpcNow();
    handedAt_[frame % kPaceFrames] = now;
    if (frame < ring) return true;
    uint64_t target = frame - (ring - 1);
    if (budget && paceMayStayOpen(now, now - handedAt_[target % kPaceFrames], budget) && !--target) return true;
    uint64_t ticket;
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        watchedWait(drawSignal_, handOffUs_, lock, "draw thread (frame pace)", "the present of an earlier frame", [this, target] { return presentsSent_ >= target; }, [this] { return queueState(); });
        ticket = presentTicket_[target % kPaceFrames];
    }
    const long long spinUntil = now + static_cast<long long>(std::max(handOffUs_, 100u)) * 1000 / bf2inputlat::tickNs();
    const bf2rhi::slowframe::Zone zone("draw thread (frame pace) waits for the graphics card");
    while (!gpuRef_->ticketDone(ticket)) {
        if (bf2inputlat::qpcNow() < spinUntil) { for (int i = 0; i < 16; ++i) _mm_pause(); continue; }
        gpuRef_->ticketWait(ticket, 1);
        if (bf2inputlat::qpcNow() - now > 1000000000ll / bf2inputlat::tickNs()) {   // as openbf2.mt.fenceLimit: a card that does not answer must not stop the game for ever
            static std::atomic<int> noted{0};
            if (noted.fetch_add(1) < 5) log("[fence] no answer from the graphics card for a second (frame pace)");
            break;
        }
    }
    stallTicks_ += perfNow() - started;
    return true;
}

void Device::queueEarly(bf2rhi::CommandList& list)
{
    if (list.empty()) return;
    std::unique_ptr<Job> job = takeJob();
    job->list.swap(list);
    job->present = false;
    job->interval = 0;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        // the first place of this frame that a context has not filled yet: places before the last present belong to contexts that were carried over
        const auto present = std::find_if(queue_.rbegin(), queue_.rend(), [](const std::unique_ptr<Job>& j) { return j->present; });
        auto at = std::find_if(present.base(), queue_.end(), [](const std::unique_ptr<Job>& j) { return j->pending; });
        if (at != queue_.end()) { job->window = (*at)->window; job->windowDepth = (*at)->windowDepth; }   // it must not cut the window in two
        queue_.insert(at, std::move(job));
    }
    wakeConsumers();
    static std::atomic<int> noted{0};
    if (noted.fetch_add(1) < 4) log("[ctx] an upload went in front of the open contexts' places");
}

void Device::flush(const char* reason)
{
    if (t_context_) { refuseInContext("flush"); return; }   // a recorded list never sends itself
    if (activeChildren_.load(std::memory_order_acquire)) { static std::atomic<int> noted{0}; if (noted.fetch_add(1) < 4) log("[ctx] flush (%s) with recording contexts not joined yet (the engine joins before its first world draw); the owner list goes %s", reason ? reason : "?", ordered_ ? "behind the places of the open contexts" : "first"); }
    D9_DEVICE_LOCK();
    if (list_.empty() && items_.empty()) return;   // items: recorded draws that no command follows yet
    const unsigned long long started = perfNow();
    if (async_) {
        enqueue(false, 0);
    } else {
        gpuRef_->submit(list_);
        list_.reset();
        resetEmitted();
    }
    perfStats().flush += perfNow() - started;
}

namespace {
bool dropCopiesOn() { static const bool on = [] { const char* e = std::getenv("BF2_DX_DROPCOPY"); return e && e[0] == '1'; }(); return on; }
bool memoryLogOn() { static const bool on = [] { const char* e = std::getenv("BF2_DX_MEMLOG"); return e && e[0] == '1'; }(); return on; }
}

void Device::handOverUploads()
{
    static const size_t limit = [] { const char* e = std::getenv("BF2_DX_UPLOADMB"); const long mb = e ? std::atol(e) : 32; return static_cast<size_t>(mb < 0 ? 0 : mb) << 20; }();   // 0 = off
    if (!limit || owner_ || t_context_ || list_.data().size() < limit) return;
    // only uploads (and other plain commands) wait: a draw, an open query or a context is left to the paths that cut there
    if (!async_ || !items_.empty() || packetCount_ || queriesOpen_ || activeChildren_.load(std::memory_order_acquire)) return;
    std::unique_ptr<Job> job(new Job);   // not from free_: this may be a loader thread, and only the draw thread may clean a used job
    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        watchedWait(drawSignal_, handOffUs_, lock, "loading thread (uploads)", "room in queue_", [this] { return queue_.size() < 4; }, [this] { return queueState(); });
        job->list.swap(list_);
        job->frameId = presentsEnqueued_;
        queue_.push_back(std::move(job));
    }
    list_.reset();
    if (!deferred_) resetEmitted();
    wakeConsumers();
}

void Device::dropCopies()
{
    if (!dropCopiesOn() || owner_ || images_.empty()) return;
    const uint64_t now = frameCount();
    for (size_t n = std::min<size_t>(images_.size(), 64); n && !images_.empty(); --n) {
        if (imageCursor_ >= images_.size()) imageCursor_ = 0;
        const ImageRef image = images_[imageCursor_].lock();
        if (!image) { images_[imageCursor_] = std::move(images_.back()); images_.pop_back(); continue; }
        ++imageCursor_;
        if (image->keepCopy || image->locked || !image->texture || image->usage || image->format->convert != Convert::None || now - image->touched < 600) continue;
        for (Level& l : image->data)
            if (l.depth == 1 && l.memory.size() >= 16384) { std::vector<uint8_t>().swap(l.memory); l.dropped = true; }
    }
}

void Device::memoryLog()
{
    static unsigned long long next = 0;
    if (!memoryLogOn() || owner_ || GetTickCount64() < next) return;
    next = GetTickCount64() + 10000;
    size_t live = 0, targets = 0, gpu = 0, targetBytes = 0, copies = 0, plain = 0;
    for (size_t i = 0; i < images_.size();) {
        const ImageRef image = images_[i].lock();
        if (!image) { images_[i] = std::move(images_.back()); images_.pop_back(); continue; }
        ++i;
        size_t size = 0, copy = 0;
        for (const Level& l : image->data) { size += static_cast<size_t>(l.slice) * l.depth; copy += l.memory.capacity(); }
        copies += copy;
        if (!image->texture) { plain += copy; continue; }
        if (image->usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) { ++targets; targetBytes += size; }   // one sample per pixel
        else { ++live; gpu += size; }
    }
    size_t jobs = 0, jobBytes = 0, arenas = 0;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (const auto& j : free_) { ++jobs; jobBytes += j->list.memory() + j->expanded.memory() + j->packets.capacity() * sizeof(DrawPacket); if (j->arena) arenas += j->arena->capacity(); }
    }
    for (const auto& l : limbo_) arenas += l.arena->capacity();
    for (const auto& a : spare_) arenas += a->capacity();
    size_t shaders = 0, code = 0;
    compiledMemory(shaders, code);
    PROCESS_MEMORY_COUNTERS_EX counters = {};
    counters.cb = sizeof counters;
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof counters);
    std::fprintf(stderr, "[mem] private %zu MB, working set %zu MB; %s; %zu textures %zu MB, %zu targets %zu MB; system copies %zu MB (%zu MB without a texture); %zu idle jobs %zu MB, arenas %zu MB; "
                 "%zu compiled shaders %zu MB\n", size_t(counters.PrivateUsage) >> 20, size_t(counters.WorkingSetSize) >> 20, gpuRef_->memoryText().c_str(), live, gpu >> 20, targets, targetBytes >> 20,
                 copies >> 20, plain >> 20, jobs, jobBytes >> 20, arenas >> 20, shaders, code >> 20);
    std::fflush(stderr);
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
    // EnhancedCompute.h: a compute shader may write it too. The bit goes no further: Direct3D 9 does not know it.
    const bool computeWrite = (usage & bf2gfx11::kUsageComputeWrite) && gpuRef_->supportsTextureCompute() && levels == 1 && faces == 1 && depth == 1 && creatingSamples_ <= 1 &&
                              (f->rhi == Format::RGBA16F || f->rhi == Format::RGBA32F || f->rhi == Format::RG16F || f->rhi == Format::R32F || f->rhi == Format::R16F);
    usage &= ~static_cast<DWORD>(bf2gfx11::kUsageComputeWrite);
    ImageRef image = std::make_shared<Image>();
    image->device = home();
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
        if (computeWrite) d.usage |= bf2rhi::UsageStorage;
        // StretchRect may need to draw into an image that was not created as a target (none so far).
        if ((d.usage & bf2rhi::UsageRenderTarget) && d.format == Format::BGRX8) d.format = Format::BGRA8; // copy compatible with the back buffer
        image->texture = gpuRef_->createTexture(d);
        if (!image->texture) {
            log("texture creation failed: %s", gpuRef_->lastError().c_str());
            return nullptr;
        }
    }
    image->touched = frameCount();
    if (!owner_ && (dropCopiesOn() || memoryLogOn())) images_.push_back(image);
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
    b->data.device = home();
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.memory.resize(length);
    b->data.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    if ((usage & D3DUSAGE_DYNAMIC) != 0 && placeOn_) b->data.allowPlaces();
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
    b->data.device = home();
    b->data.usage = usage;
    b->data.pool = pool;
    b->data.memory.resize(length);
    b->data.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Index, length, (usage & D3DUSAGE_DYNAMIC) != 0, nullptr);
    if ((usage & D3DUSAGE_DYNAMIC) != 0 && placeOn_) b->data.allowPlaces();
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
    from->image->contents(fromSub);
    to->image->contents(toSub);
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
            if (from.dropped) a->image->contents(face * a->image->levels + level + skip);
            if (from.memory.empty()) continue;
            const uint32_t sub = face * b->image->levels + level;
            b->image->data[sub].dropped = false;   // written as a whole
            b->image->memoryFor(sub);
            b->image->touched = frameCount();
            Level& to = b->image->data[sub];
            std::memcpy(to.memory.data(), from.memory.data(), std::min(to.memory.size(), from.memory.size()));
            b->image->upload(sub, nullptr);
            handOverUploads();
        }
    }
    return D3D_OK;
}

HRESULT Device::GetRenderTargetData(IDirect3DSurface9* source, IDirect3DSurface9* destination)
{
    if (t_context_) { refuseInContext("GetRenderTargetData"); return D3DERR_INVALIDCALL; }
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
    to->image->contents(toSub);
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
    sectionCount(ScStretch);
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
    sectionCount(ScTarget);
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
            const unsigned long long key = (uint64_t(targets_[0].image->d3dFormat) << 48) ^ (uint64_t(l.width) << 24) ^ l.height;
            if (targetLog && seen.insert(key).second)
                log("target set: D3DFORMAT %u %ux%u depth=%u", unsigned(targets_[0].image->d3dFormat), unsigned(l.width), unsigned(l.height),
                    unsigned(depth_.image ? depth_.image->d3dFormat : 0));
        }
        touch(state.viewport);
        touch(state.scissor);
        ++viewVersion_;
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

const bf2rhi::PassDesc& Device::drawPassRef()
{
    static const bool off = std::getenv("BF2_DX_NOPASSCACHE") != nullptr;
    static const bool check = [] { const char* e = std::getenv("BF2_DX_PASSCACHE"); const bool on = e && std::atoi(e) == 2; if (on) bf2selfcheck::get("PASSCACHE"); return on; }();
    const DWORD(&rs)[256] = state.render;
    PassKey k;
    for (uint32_t i = 0; i < 4; ++i) {
        k.image[i] = targets_[i].image.get();
        k.texture[i] = targets_[i].image ? targets_[i].image->texture.get() : nullptr;
        k.face[i] = targets_[i].face;
        k.level[i] = targets_[i].level;
    }
    k.depthImage = depth_.image.get();
    k.depthTexture = depth_.image ? depth_.image->texture.get() : nullptr;
    k.zWrite = rs[D3DRS_ZWRITEENABLE] != 0;
    k.stencilWrites = rs[D3DRS_STENCILENABLE] && rs[D3DRS_STENCILWRITEMASK] != 0;
    // a depth buffer that can be sampled and is not written: the answer also depends on the textures bound, so it is built every time
    const bool depends = k.depthTexture && depth_.image->texture->samples <= 1 && (depth_.image->texture->usage & bf2rhi::UsageSampled) && !k.zWrite && !k.stencilWrites;
    if (!off && !depends && passCacheValid_ && k == passKey_) {
        if (check) {
            const bf2rhi::PassDesc fresh = drawPass();
            bool same = fresh.colorCount == passCache_.colorCount && fresh.depth == passCache_.depth && fresh.depthReadOnly == passCache_.depthReadOnly && fresh.shadingRate == passCache_.shadingRate && fresh.shadingRateFor == passCache_.shadingRateFor;
            for (uint32_t i = 0; same && i < fresh.colorCount; ++i)
                same = fresh.color[i].texture == passCache_.color[i].texture && fresh.color[i].face == passCache_.color[i].face && fresh.color[i].level == passCache_.color[i].level;
            static bf2selfcheck::Counter& chk = bf2selfcheck::get("PASSCACHE");
            chk.note(!same);
            if (!same) log("[PASSCACHE check] the kept pass differs from the one built now");
        }
        return passCache_;
    }
    passCache_ = drawPass();
    passKey_ = k;
    passCacheValid_ = !depends;
    return passCache_;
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
    if (pass.depth && pass.colorCount == 1 && pass.color[0].texture && !pass.color[0].level) {   // openbf2.gfx.coarseShading: which target is the world
        const bf2rhi::Texture& t = *pass.color[0].texture;
        if (t.samples == 1 && !t.cube) coarseTargetSeen(t.width, t.height);
    }
    if (rates_ && pass.depth && pass.colorCount == 1 && pass.color[0].texture && !pass.color[0].level) {   // openbf2.gfx.coarseShading: the picture of the world, by its size
        const uint32_t tile = gpuRef_->shadingRateTile();
        const bf2rhi::Texture& t = *pass.color[0].texture;
        if (tile && t.samples == 1 && !t.cube && (t.width + tile - 1) / tile == rates_->width && (t.height + tile - 1) / tile == rates_->height) { pass.shadingRate = rates_; pass.shadingRateFor = ratesFor_; }
    }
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
    // A scissor rectangle round the whole target cuts nothing off. The passes of the game leave the scissor test on, and a drawn clear of the large shadow pictures is not a fast one.
    const RECT& cut = state.scissor;
    const bool cuts = l && state.render[D3DRS_SCISSORTESTENABLE] &&
                      (cut.left > 0 || cut.top > 0 || cut.right < static_cast<LONG>(l->width) || cut.bottom < static_cast<LONG>(l->height));
    const bool whole = !count && l && !v.X && !v.Y && v.Width >= l->width && v.Height >= l->height && !cuts;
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
    stateReplaced();   // the clear quad draws with the render states written above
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
    stateReplaced();
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ presentation

void Device::defaults()
{
    D9_DEVICE_LOCK();
    holdAll(state, false);
    state = State();
    stateReplaced();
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

namespace {
std::atomic<void (*)()>& quietEngine()
{
    static std::atomic<void (*)()> wait{ nullptr };
    return wait;
}
std::atomic<void (*)(const char*)> g_rendererLog{ nullptr };
char g_resetFault[512] = "";
// For the renderer log: the lines of log() go to stderr, which nobody keeps in a normal start.
HRESULT resetFailed(const char* what, const std::string& reason, const D3DPRESENT_PARAMETERS& p, HWND window)
{
    std::snprintf(g_resetFault, sizeof g_resetFault, "%s not created, %ux%u %s, window %s%s%s; %s", what, p.BackBufferWidth, p.BackBufferHeight,
                  p.Windowed ? "windowed" : "full screen", IsWindow(window) ? "there" : "GONE", IsIconic(window) ? ", minimised" : "",
                  GetForegroundWindow() == window ? ", in front" : ", not in front", reason.c_str());
    static unsigned hits = 0;                   // the engine asks again and again: hits 1 to 4, then powers of two
    ++hits;
    if (hits <= 4u || (hits & (hits - 1u)) == 0u) log("[TEMP reset] %s (hit %u)", g_resetFault, hits);
    return D3DERR_INVALIDCALL;
}
} // namespace

void tellRenderer(const char* line)
{
    if (void (*const write)(const char*) = g_rendererLog.load()) write(line);
    else log("%s", line);
}

// The player left the full screen game, or came back. FullScreenFocus calls it on the thread of the window; the engine's threads have ended their work then.
bool Device::turnFullScreen(FullScreenFocus::Turn turn)
{
    const bool enter = turn == FullScreenFocus::Enter;
    if (parameters_.Windowed || (enter && !hidden_ && !newChain_ && gpuRef_->inFullScreen())) return true;
    hidden_ = true;
    gpuRef_->hideWindow(true);
    if (gpuRef_->showing()) return false;
    if (void (*const quiet)() = quietEngine().load()) quiet();
    joinPending();
    D9_DEVICE_LOCK();
    flush("full screen");
    syncGpu();
    if (!enter) {
        gpuRef_->leaveFullScreen();
        log("full screen: another program is in front, the game is minimised");
        return true;
    }
    swapTexture_.reset();
    passCache_ = bf2rhi::PassDesc();
    passCacheValid_ = false;
    lastPresentOk_ = true;
    focus_->begin();
    swapTexture_ = gpuRef_->createSwapChain(window_, parameters_.BackBufferWidth, parameters_.BackBufferHeight, true);
    turnFailed_ = !swapTexture_;
    newChain_ = false;
    if (turnFailed_) resetFailed("swap chain after Alt+Tab", gpuRef_->lastError(), parameters_, window_);
    else log("full screen: the game is in front again%s", gpuRef_->inFullScreen() ? "" : ", but Windows did not give it the screen; it runs in its window");
    focus_->end(window_, true);
    return true;
}

HRESULT Device::Reset(D3DPRESENT_PARAMETERS* p)
{
    struct ResetGuard {   // audit G: no context opens while a reset runs (a context started during it would bind the buffers being freed)
        Device* d;
        explicit ResetGuard(Device* device) : d(device) { if (!d->owner_) d->resetting_.store(true, std::memory_order_release); }
        ~ResetGuard() { if (!d->owner_) d->resetting_.store(false, std::memory_order_release); }
    } resetGuard(this);
    joinPending();      // audit G: a reset waits for every recording context first
    D9_DEVICE_LOCK();
    if (!p) { log("[TEMP reset] Reset without parameters"); return D3DERR_INVALIDCALL; }
    flush("debug read-back");
    syncGpu();
    lastPresentOk_ = true;   // Present answers with the result of the frame before: a failed one from before this reset must not ask for a second reset
    dropOpenSnaps();
    for (auto& c : contexts_) if (c) c->releaseForReset();   // audit G: idle contexts let go of the old back buffer and bound objects
    resetEmitted();
    if (deferred_) {   // nothing recorded may keep the old back buffer alive through the resize
        items_.clear();
        passes_.clear();
        for (size_t i = 0; i < packetCount_; ++i) {
            for (bf2rhi::TextureRef& t : packets_[i].texture) t.reset();
            for (DrawPacket::Stream& s : packets_[i].stream) s.buffer.reset();
            packets_[i].indexBuffer.reset();
            packets_[i].clearRun();
        }
        packetCount_ = 0;
        resetRefs();
        passCache_ = bf2rhi::PassDesc();   // the kept pass holds the targets of the last draw
        passCacheValid_ = false;
        pending_ = nullptr;
        for (Held* h : held_) h->drop();
        held_.clear();
        for (auto& j : jobStash_) free_.push_back(std::move(j));
        jobStash_.clear();
        for (auto& j : free_) { for (Held* h : j->held) h->drop(); j->held.clear(); }
        list_.reset();
    }
    for (Target& t : targets_) setTarget(t, nullptr);
    setTarget(depth_, nullptr);
    if (backBuffer_) backBuffer_->Release();
    if (autoDepth_) autoDepth_->Release();
    backBuffer_ = autoDepth_ = nullptr;
    swapTexture_.reset();
    newChain_ = false;
    hdr_.resolved.reset();
    bf2gfx11::hdrOutput().gainMap = bf2gfx11::hdrOutput().beforeHud = nullptr;
    coarse_.forget();
    depthPictures_.reset();
    bf2gfx11::forgetDepthPictures();
    rates_.reset();
    passCacheValid_ = false;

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
        creatingSamples_ = want > 1 ? gpuRef_->supportedSamples(bf2rhi::Format::BGRA8, want) : 1u;
        if (want > 1 && creatingSamples_ < 2) log("MSAA %ux requested but the backend offers none: rendering without AA", want);
        else if (creatingSamples_ > 1) log("MSAA: back buffer and auto depth use %u samples (requested %u)", creatingSamples_, want);
    }
    backBuffer_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->BackBufferFormat,
                                    D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT);
    pipelines_.screen(p->BackBufferWidth, p->BackBufferHeight);
    if (!backBuffer_) { creatingSamples_ = 1; return resetFailed("back buffer", gpuRef_->lastError(), *p, window_); }
    if (p->EnableAutoDepthStencil) {
        autoDepth_ = standaloneSurface(p->BackBufferWidth, p->BackBufferHeight, p->AutoDepthStencilFormat,
                                       D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT);
        if (!autoDepth_) { creatingSamples_ = 1; return resetFailed("depth buffer", gpuRef_->lastError(), *p, window_); }
    }
    creatingSamples_ = 1;
    if (window_) {
        if (!focus_)
            focus_.reset(new FullScreenFocus([this](bool hidden) { hidden_ = hidden; gpuRef_->hideWindow(hidden); }, [this](FullScreenFocus::Turn turn) { return turnFullScreen(turn); }));
        focus_->begin();
        swapTexture_ = gpuRef_->createSwapChain(window_, p->BackBufferWidth, p->BackBufferHeight, !p->Windowed);
        focus_->end(window_, !p->Windowed);
        if (!swapTexture_) return resetFailed("swap chain", gpuRef_->lastError(), *p, window_);
        turnFailed_ = false;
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
    zeros_ = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, 256, false, zeros.data());
    bf2rhi::TextureDesc black;
    black.format = bf2rhi::Format::RGBA8;
    black_ = gpuRef_->createTexture(black);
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
    if (!gpuRef_->readTexture(t.image->texture, t.level, t.face, px)) return;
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

// The device the watchdog asks about; `set` puts another one in.
static std::weak_ptr<bf2rhi::Device::Health> watchedHealth(const std::shared_ptr<bf2rhi::Device::Health>* set)
{
    static std::mutex& lock = *new std::mutex;   // never destroyed: the watchdog runs until the process ends
    static std::weak_ptr<bf2rhi::Device::Health>& now = *new std::weak_ptr<bf2rhi::Device::Health>;
    std::lock_guard<std::mutex> guard(lock);
    if (set) now = *set;
    return now;
}

void Device::dumpFrameIfAsked()
{
    diagDrawIndex() = 0;
    g_presentCount.fetch_add(1);
    {   // Watchdog: a Present is missing for more than 5 s -> one log line per 5 s, then how the graphics card is doing (Device::health; no lock of the game is held)
        g_lastPresentTick.store(GetTickCount64());
        static const bool started = [] {
            std::thread([] {
                for (;;) {
                    Sleep(5000);
                    const unsigned long long last = g_lastPresentTick.load();
                    const unsigned long long now = GetTickCount64();
                    if (last && now - last > 5000)
                        std::fprintf(stderr, "[watchdog] no Present for %llu s (game thread or draw thread stuck; see dump hints in dx-mt-design.md)\n", (now - last) / 1000);
                    else continue;
                    std::fflush(stderr);   // before the driver is asked, which may hang too
                    if (const std::shared_ptr<bf2rhi::Device::Health> health = watchedHealth(nullptr).lock()) std::fprintf(stderr, "[watchdog] %s\n", health->text().c_str());
                    std::fflush(stderr);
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
        if (n > 600 && gpuRef_->readTexture(backBuffer_->image->texture, 0, 0, px) && px.size() >= size_t(w) * h * 4) {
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
        if (!gpuRef_->readTexture(backBuffer_->image->texture, 0, 0, pixels)) { log("shot %llu: readback failed", frame); return; }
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

// A stutter in play is often a pipeline or a shader that is made at its first draw. The line tells how much of that there was, and when.
void Device::noteDrawWork()
{
    static unsigned long long last = GetTickCount64();
    const unsigned long long now = GetTickCount64();
    if (now - last < 5000) return;
    const bf2rhi::PipelineCache::DrawCost pipelines = pipelines_.takeDrawCost();
    const bf2gfx11::LateLinks shaders = bf2gfx11::takeLateLinks();
    const bf2rhi::PipelineCache::LaterCost behind = pipelines_.takeLaterCost();
    if (behind.draws || behind.pipelines) {
        char line[200];
        std::snprintf(line, sizeof line, "made behind the game in the last %.0f s: %u pipelines (%u ms together, the longest %u ms), %u draws were left out meanwhile",
                      (now - last) / 1000.0, behind.pipelines, behind.ms, behind.longestMs, behind.draws);
        tellRenderer(line);
    }
    if (pipelines.count || shaders.count) {
        char line[256];
        std::snprintf(line, sizeof line, "made in a draw in the last %.0f s: %u pipelines (%u ms together, the longest %u ms), %u shaders (%u ms together, the longest %u ms)",
                      (now - last) / 1000.0, pipelines.count, pipelines.ms, pipelines.longestMs, shaders.count, shaders.ms, shaders.longestMs);
        tellRenderer(line);
        if (pipelineAhead_ && pipelines.count) {
            const bf2rhi::PipelineAhead::Why why = pipelineAhead_->takeWhy();
            const bf2rhi::PipelineAhead::Counts c = pipelineAhead_->counts();
            std::snprintf(line, sizeof line, "why in a draw: %u never made before on this computer, %u known but not ready, %u that can not be remembered. On this level %u made ahead, %u of them used, %u waited for; %u shaders still wait for a thread",
                          why.fresh, why.late, why.nameless, c.ready, c.used, c.waited, bf2gfx11::linkAheadWaiting());
            tellRenderer(line);
        }
    }
    last = now;
}

HRESULT Device::Present(const RECT*, const RECT*, HWND, const RGNDATA*)
{
    markDrawThread();   // the thread that presents (BF2_DX_LOCKSTATS classes, BF2_DX_NOSTATELOCK)
    markPresentThread();
    followHdr();
    joinPending(true);   // BF2_DX_CTXHUDLATE: a carried context stays; its place keeps the order
    D9_DEVICE_LOCK();
    frameCount_.fetch_add(1, std::memory_order_relaxed);   // arena lifetimes (trimLimbo)
    dropCopies();
    memoryLog();
    noteDrawWork();
    pipelines_.step(*gpuRef_);
    if (const bf2rhi::TextureRef& screen = backBuffer_->image->texture) pipelines_.screen(screen->width, screen->height);
    showPicture();
    dumpFrameIfAsked();
    coarse_.look(*gpuRef_, list_, backBuffer_->image->texture);
    if (rates_ != coarse_.rates() || ratesFor_ != coarse_.kinds()) { rates_ = coarse_.rates(); ratesFor_ = coarse_.kinds(); passCacheValid_ = false; }
    const UINT interval = parameters_.PresentationInterval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : 1;
    const unsigned long long started = perfNow();
    bool presented = !turnFailed_;
    if (async_ && swapTexture_) {
        enqueue(true, interval);   // submit and present run on the submit thread
        presented = lastPresentOk_.load();   // the result of the frame before: device loss is reported one frame late
        scratchUsed_[0] = scratchUsed_[1] = 0;
    } else {
        flush();
        scratchUsed_[0] = scratchUsed_[1] = 0;
        if (!swapTexture_) return presented ? D3D_OK : D3DERR_DEVICELOST;
        presented = gpuRef_->present(interval);
    }
    PerfStats& perf = perfTotals();
    const unsigned long long now = perfNow();
    perf.present += now - started;
    if (drawStatsOn()) drawStatsFrame();   // [TEMP] BF2_DX_DRAWSTATS
    if (bf2inputlat::enabled()) {   // [TEMP] BF2_DX_INPUTLAT: frames in flight = handed over and not presented by the submit thread + given to the GPU and not finished
        static unsigned long long sum = 0; static unsigned n = 0, worst = 0;
        unsigned queued;
        { std::lock_guard<std::mutex> lock(queueMutex_); queued = framesQueued_; }
        // frames in flight = presents handed over - presents the GPU has passed (one count: the old sum counted a frame twice between the Present signal and the end of the submit thread's present)
        static unsigned long long handed = 0;
        ++handed;
        const unsigned long long finished = gpuRef_->presentsFinished();
        const unsigned inFlight = finished == UINT64_MAX ? queued + gpuRef_->framesNotFinished() : static_cast<unsigned>(handed - std::min(handed, finished));
        sum += inFlight; worst = std::max(worst, inFlight);
        if (++n >= 600) {
            std::fprintf(stderr, "[TEMP inputlat] frames in flight at Present (handed over - finished on the GPU, the frame being presented included): mean %.2f, most %u over %u frames\n", double(sum) / n, worst, n);
            sum = 0; n = 0; worst = 0;
        }
    }
    if (++perf.frames >= PerfStats::PerfFrames) {
        perfGather();
        if (drawStatsOn()) drawStatsReport(perf.frames);   // [TEMP] BF2_DX_DRAWSTATS
        if (lockStatsOn()) lockStatsReport(perf.frames);   // [TEMP] BF2_DX_LOCKSTATS
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / perf.frames;
        if (perf.lastWall)
            log("perf: %u frames, %.1f ms/frame (%.1f fps): draw setup %.2f (shader link %.2f, pipeline %.2f), "
                "submit %.2f, present %.2f, effect begin/apply/end %.2f (save %.2f, apply %.2f, restore %.2f, commit %.2f x%llu); %llu draws/frame, %llu effect begins/frame, "
                "%zu pipelines, interval %u; %llu draws/frame inside DrawList lists, %llu as changes (BF2_DX_DRAWRUN)",
                perf.frames, (now - perf.lastWall) * ms, 1000.0 / ((now - perf.lastWall) * ms), perf.prepare * ms,
                perf.link * ms, perf.pipeline * ms, perf.flush * ms, perf.present * ms, perf.effect * ms, perf.effectSave * ms, perf.effectApply * ms, perf.effectRestore * ms, perf.effectCommit * ms, perf.effectCommits / perf.frames,
                perf.draws / perf.frames, perf.effectBegins / perf.frames, pipelines_.size(), interval, perf.listDraws / perf.frames, perf.runDraws / perf.frames);
        if (perf.lastWall)
            log("perf: %llu triangles/frame in indexed lists, shadow and depth passes included; %.1f draws/frame of 2000 triangles or more hold %llu of them", perf.triangles / perf.frames,
                static_cast<double>(perf.heavyDraws) / perf.frames, perf.heavyTriangles / perf.frames);
        if (perf.lastWall) {
            size_t sweeps, before, dropped;
            pipelines_.sweepStats(sweeps, before, dropped);
            log("perf: pipeline cache %zu entries, %zu sweeps (the last one started at %zu), %zu dropped in total (the pipelines of shaders that are gone)", pipelines_.size(), sweeps, before, dropped);
        }
        if (perf.lastWall)
            log("perf: constant packing %.2f ms/frame in the effect apply (%llu packs, %llu KB per frame, %llu blocks kept unchanged; the rest of apply is parameter evaluation and state setters)",
                perf.effectPack * ms, perf.effectPacks / perf.frames, perf.effectPackBytes / 1024 / perf.frames, perf.effectPackSkips / perf.frames);
        if (perf.lastWall && (perf.effectDirects || perf.effectMaps))
            log("perf: [TEMP] constants per frame: direct block fill %.3f ms (%llu fills), mapConstants + apply %.3f ms (%llu runs, shaders without a direct list)",
                perf.effectDirect * ms, perf.effectDirects / perf.frames, perf.effectMap * ms, perf.effectMaps / perf.frames);
        if (perf.lastWall && (perf.effectPlanApplies || perf.effectOldApplies))
            log("perf: pass plan %llu applies/frame (%llu constant blocks written, %llu skipped by the effect version, %llu dynamic states), old walk %llu applies/frame",
                perf.effectPlanApplies / perf.frames, perf.effectPlanPacks / perf.frames, perf.effectPlanFast / perf.frames, perf.effectPlanDynamic / perf.frames, perf.effectOldApplies / perf.frames);
        perf.effectPlanApplies = perf.effectOldApplies = perf.effectPlanPacks = perf.effectPlanFast = perf.effectPlanDynamic = 0;
        perf.effectPack = perf.effectPacks = perf.effectPackBytes = perf.effectPackSkips = 0;
        perf.effectDirect = perf.effectDirects = perf.effectMap = perf.effectMaps = 0;
        if (rates_) {
            unsigned long long all, coarse;
            gpuRef_->takeCoarseDraws(all, coarse);
            log("perf: coarse shading (openbf2.gfx.coarseShading %d, coarseSmoke %d, coarseWater %d): it counts for %llu of %llu draws/frame into the world picture", coarseShading().load(), coarseSmoke().load(), coarseWater().load(), coarse / perf.frames, all / perf.frames);
        }
        if (perf.lastWall && (perf.dropTarget || perf.dropShader || perf.dropLink || perf.dropPipeline || perf.dropIndices ||
                              perf.effectFailed))
            log("perf: dropped draws per frame: no target/declaration %llu, no shader %llu, link failed %llu, "
                "pipeline failed %llu, no index buffer %llu; effect calls refused %llu",
                perf.dropTarget / perf.frames, perf.dropShader / perf.frames, perf.dropLink / perf.frames,
                perf.dropPipeline / perf.frames, perf.dropIndices / perf.frames, perf.effectFailed / perf.frames);
        std::map<std::string, unsigned> techniques;
        {
            std::lock_guard<std::mutex> guard(perfTechniqueLock());   // context threads count into it too
            techniques.swap(perf.techniques);
        }
        if (perf.lastWall && !techniques.empty()) {
            std::string line = "perf: effect begins per frame by technique:";
            for (const auto& t : techniques) {
                char count[32];
                std::snprintf(count, sizeof count, "=%.2f", double(t.second) / perf.frames);
                line += " " + t.first + count;
            }
            log("%s", line.c_str());
        }
        perf.dropTarget = perf.dropShader = perf.dropLink = perf.dropPipeline = perf.dropIndices = perf.effectFailed = 0;
        perf.lastWall = now;
        const double framesCounted = perf.frames;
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
                        consumerTicks_.exchange(0) * ms, chunkDraws_, gpuRef_->parallelWorkers());
        bf2rhi::Device::SubmitTimes times;
        if (async_ && gpuRef_->takeSubmitTimes(times))
            log("perf: submit thread per frame: ExecuteCommandLists %.3f ms (%.1f calls, %.1f signals), Present call %.3f ms, waiting for the graphics card %.3f ms (all of it is in the busy time above)",
                times.execute * ms, double(times.executes) / framesCounted, double(times.signals) / framesCounted, times.present * ms, times.wait * ms);
        if (split_) log("perf: translate thread busy %.2f ms/frame (stage 1 of BF2_DX_SPLIT)", translateTicks_.exchange(0) * ms);
        if (chunkDraws_ || spinUs_) log("[TEMP chunk] per frame: %.1f pieces (first %u draws, then %u draws, time trigger %lld ticks, spin %u us); translate thread waited %.3f ms (%.1f sleeps), submit thread waited %.3f ms (%.1f sleeps)",
                                        double(piecesSent_.exchange(0)) / framesCounted, chunkFirst_, chunkDraws_, chunkTicks_, spinUs_, translateWaitTicks_.exchange(0) * ms, double(translateSleeps_.exchange(0)) / framesCounted,
                                        submitWaitTicks_.exchange(0) * ms, double(submitSleeps_.exchange(0)) / framesCounted);
        perf.listDraws = perf.listEffectBegins = perf.runDraws = 0;
        perf.triangles = perf.heavyDraws = perf.heavyTriangles = 0;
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
    ++viewVersion_;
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
    ++viewVersion_;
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
    D9_STATE_LOCK();
    if (static_cast<unsigned>(id) >= 256) return D3DERR_INVALIDCALL;
    touch(state.render[id]);
    if (state.render[id] != value) ++renderVersion_;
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
    D9_STATE_LOCK();
    const int i = stageIndex(stage);
    if (i < 0) return D3DERR_INVALIDCALL;
    touch(state.textures[i]);
    if (owner_) if (BaseTexture* b = fromInterface(texture)) if (b->image) b->image->ctxStamp.mark(openGen_);   // a context binds it: the owner's later write to it keeps its order
    if (state.textures[i] == texture) return D3D_OK;   // the same object: hold and drop would cancel
    ++textureVersion_;
    bindHold(heldOfTexture(texture), heldOfTexture(state.textures[i]));
    state.textures[i] = texture;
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
    D9_STATE_LOCK();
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
    D9_STATE_LOCK();
    if (stage == D3DDMAPSAMPLER) return D3D_OK; // displacement mapping: no such stage in D3D11
    const int i = stageIndex(stage);
    if (i < 0 || static_cast<unsigned>(id) >= 14) return D3DERR_INVALIDCALL;
    touch(state.sampler[i][id]);
    if (state.sampler[i][id] != value) ++samplerVersion_;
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
    D9_STATE_LOCK();
    if (stream >= kStreams) return D3DERR_INVALIDCALL;
    touch(state.streams[stream]);
    touch(state.streamOffset[stream]);
    touch(state.streamStride[stream]);
    if (owner_ && buffer) static_cast<VertexBuffer*>(buffer)->data.ctxStamp.mark(openGen_);
    bindState(state.streams[stream], static_cast<VertexBuffer*>(buffer));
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
    D9_STATE_LOCK();
    touch(state.indices);
    if (owner_ && indices) static_cast<IndexBuffer*>(indices)->data.ctxStamp.mark(openGen_);
    bindState(state.indices, static_cast<IndexBuffer*>(indices));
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
        ++registerVersion_;                                                                           \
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
    device_->stateReplaced();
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
    stateReplaced();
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
    // The owner's list has other writers: a texture or buffer that another thread unlocks records its upload there. Two writers at once tear the command bytes and the memory behind them.
    D9_DEVICE_LOCK();
    if (flags & D3DISSUE_BEGIN) { device->active().commands().beginQuery(query); device->active().noteQuery(true); }
    if (flags & D3DISSUE_END) { device->active().commands().endQuery(query); device->active().noteQuery(false); }
    flushed = false;
    issuedFrame = device->frameCount();
    return D3D_OK;
}

HRESULT Query::GetData(void* out, DWORD size, DWORD flags)
{
    const bool flush = (flags & D3DGETDATA_FLUSH) != 0;
    // [CHOSEN, not recovered] Asked in the frame of its End and without D3DGETDATA_FLUSH: the answer cannot be there yet, and D3D9 sends nothing for such a call. The present will.
    if (!flushed && !flush && type == D3DQUERYTYPE_OCCLUSION && issuedFrame == device->frameCount()) return S_FALSE;
    // The query must have reached the GPU before it can be answered. An occlusion query of an earlier frame went with that frame's present: sending the open list for it would only cut this
    // frame's list at every query that is read.
    if (!flushed && (flush || type != D3DQUERYTYPE_OCCLUSION)) device->flush("query GetData");
    flushed = true;
    // [CHOSEN, not recovered] BF2_DX_FASTQUERY=1: an Event query is answered from the backend's atomic numbers, with no device lock and no try_lock; while it is
    // not done the thread spins briefly with a pause, then waits on an OS event, so it does not take cache and power from the submit thread it waits for.
    if (type == D3DQUERYTYPE_EVENT && query && fastQueryOn()) {
        const int answer = device->gpu().queryPoll(query);
        if (answer == 1) { polls = 0; return S_OK; }
        if (answer == 0) {
            for (int i = 0; i < 64; ++i) _mm_pause();   // always: queryWait comes back at once while the End still waits for the submit thread
            if (++polls >= 200) device->gpu().queryWait(query, 1);
            return S_FALSE;
        }
    }
    polls = 0;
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
    q->device = home();
    if (type != D3DQUERYTYPE_TIMESTAMPFREQ) q->query = gpuRef_->createQuery(kind);
    *out = q;
    return D3D_OK;
}

} // namespace bf2d9

// ------------------------------------------------------------------------------------------------ drawing contexts, engine side (Switch.h)
// [CHOSEN, not recovered] M12c: the engine plays a recorded list (shadow maps first) on a worker thread. The worker records into its own Device
// (a context), the owner joins the finished recording in slot order before anything the owner queues later. See h1-h2-proposal.md.
namespace bf2d9 {
static thread_local void* t_effectManager = nullptr;
static thread_local void* t_sharedManager = nullptr;   // the engine's shared StateManager (null: replace any installed manager)
void* threadEffectManager(void* installed) { return (t_effectManager && installed) ? t_effectManager : installed; }
bool threadManagerIsShared(void* manager) { return manager && (manager == t_sharedManager || manager == t_effectManager); }   // the shared one or the context's own: both mean "no private manager"
} // namespace bf2d9

namespace bf2gfx11 {

IDirect3DDevice9* contextDevice(IDirect3DDevice9* owner) { return bf2d9::threadDevice(owner); }
bf2drawrun::Recorder* drawRunRecorder(IDirect3DDevice9* device) { return device && active() ? static_cast<bf2d9::Device*>(bf2d9::threadDevice(device)) : nullptr; }
void setDrawLabel(const char* label) { bf2d9::drawLabelSet(label); }

void* contextOpen(IDirect3DDevice9* ownerDevice, unsigned slot, bool sealOwner, bool ordered, bool placeLater)
{
    using bf2d9::Device;
    static std::atomic<unsigned> refused{ 0 };
    if (!ownerDevice || !active()) return nullptr;
    Device* const o = static_cast<Device*>(ownerDevice);
    if (o->ownerDevice()) return nullptr;
    if (o->resetting()) return nullptr;   // audit G: a Reset is running
    if (!o->ownerIdle() && !(sealOwner && o->sealForContext())) {   // the owner has recorded draws: a context would run them out of order (sealOwner: they go to the submit thread first)
        if (refused.fetch_add(1) < 4) bf2d9::log("[ctx] no recording context: the owner has recorded commands already (the list plays on the draw thread)");
        return nullptr;
    }
    o->retireCarried(slot);   // the same slot from the last frame (BF2_DX_CTXHUDLATE) has to be finished before it records again
    Device* const c = o->context(slot);
    if (!c) return nullptr;
    c->beginChildFrame(ordered, ordered && placeLater);
    return c;
}

void depthWindow(IDirect3DDevice9* ownerDevice, bool open)
{
    if (ownerDevice && active()) static_cast<bf2d9::Device*>(ownerDevice)->depthWindow(open);
}

bool framePace(IDirect3DDevice9* ownerDevice, unsigned ring)
{
    return ownerDevice && active() && static_cast<bf2d9::Device*>(ownerDevice)->framePace(ring);
}

static bool lockUsedOn()
{
    static const bool on = []() { const char* const text = std::getenv("BF2_DX_LOCKUSED"); return !text || std::atoi(text) != 0; }();
    return on && active();
}

void vertexLockUsed(IDirect3DVertexBuffer9* buffer, unsigned bytes)
{
    if (buffer && lockUsedOn()) static_cast<bf2d9::VertexBuffer*>(buffer)->data.lockUsed(bytes);
}

void indexLockUsed(IDirect3DIndexBuffer9* buffer, unsigned bytes)
{
    if (buffer && lockUsedOn()) static_cast<bf2d9::IndexBuffer*>(buffer)->data.lockUsed(bytes);
}

void contextPlace(IDirect3DDevice9* ownerDevice, unsigned slot)
{
    if (ownerDevice && active()) static_cast<bf2d9::Device*>(ownerDevice)->placeContext(slot);
}

void contextBind(void* handle, void* effectStateManager, void* sharedManager)
{
    bf2d9::Device::bindContext(static_cast<bf2d9::Device*>(handle));
    bf2d9::t_effectManager = effectStateManager;
    bf2d9::t_sharedManager = sharedManager;
}

bool onContextThread() { return bf2d9::t_effectManager != nullptr; }

unsigned contextClose(void* handle)
{
    bf2d9::Device* const c = static_cast<bf2d9::Device*>(handle);
    const unsigned draws = c->recordedPackets();     // before endChildFrame hands the packets over
    c->endChildFrame();                 // while still bound: the recording is taken under the context's own lock
    bf2d9::Device::bindContext(nullptr);
    bf2d9::t_effectManager = nullptr;
    bf2d9::t_sharedManager = nullptr;
    return draws;
}

IDirect3DDevice9* contextDeviceOf(void* handle) { return static_cast<bf2d9::Device*>(handle); }

void contextJoin(IDirect3DDevice9* ownerDevice)
{
    if (ownerDevice && active()) static_cast<bf2d9::Device*>(ownerDevice)->joinPending();
}

void contextJoinKeep(IDirect3DDevice9* ownerDevice, unsigned keepMask, bool waitCarried)
{
    if (ownerDevice && active()) static_cast<bf2d9::Device*>(ownerDevice)->joinChildren(false, keepMask, waitCarried);
}

} // namespace bf2gfx11

const char* bf2gfx11::cardName() { return bf2d9::card().c_str(); }
const char* bf2gfx11::resetFault() { return bf2d9::g_resetFault; }
void bf2gfx11::setRendererLog(void (*write)(const char*)) { bf2d9::g_rendererLog = write; }
void bf2gfx11::setQuietEngine(void (*wait)()) { bf2d9::quietEngine() = wait; }
