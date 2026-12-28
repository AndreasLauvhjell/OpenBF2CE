// [CHOSEN, not recovered] DX11 renderer: the Direct3D 9 shaped layer. It implements the COM interfaces the
// renderer already calls (IDirect3D9, IDirect3DDevice9, resources) on top of bf2rhi. No d3d9.dll is loaded.
// The layer is single threaded, like a D3D9 device without D3DCREATE_MULTITHREADED.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <d3d9.h>
#include "../../../../RendDX9Abi/D3dx9Fallback.h"
#include "../rhi/Rhi.h"
#include "../SectionCounters.h"
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

namespace bf2d9 {

void log(const char* format, ...);
void tellRenderer(const char* line);   // one line in the log of the renderer (bf2gfx11::setRendererLog), else log()

// D3DCREATE_MULTITHREADED semantics: one lock per process for every device and resource call. With openbf2.mt.render above 2 the draw
// runs on the render thread while the game thread creates and locks resources, and the layer's command list is not thread safe.
// [CHOSEN, not recovered] The lock is taken ~60-100 times per draw (every state setter). The owner thread's repeat calls cost one thread-id
// compare; the first call of a thread takes a plain (non-recursive) mutex. BF2_DX_OLDLOCK=1 uses the std::recursive_mutex as before.
// [TEMP] BF2_DX_LOCKSTATS=1: how long the draw thread (the one that presents) and every other thread (game, extract, workers) wait for a device lock and hold it, per frame.
// RETIRE-WHEN the frame-time gap to D3D9 is explained. Two classes: 0 = other threads, 1 = the presenting thread.
struct LockStats { std::atomic<unsigned long long> waitTicks[2], holdTicks[2], waits[2], takes[2]; };
LockStats& lockStats();
bool lockStatsOn();
bool fastQueryOn();   // BF2_DX_FASTQUERY, on by default
void markDrawThread();   // the calling thread presents: class 1 from now on
void lockStatsReport(unsigned frames);
unsigned long long lockStatsNow();
unsigned lockStatsClass();
// [TEMP] BF2_DX_LOCKSTATS=1: every device-locked D3D9 call of a thread that does not present: calls and time (lock wait included) per function, per frame.
struct CallTimer {
    explicit CallTimer(const char* name) : name_(nullptr), start_(0) { if (lockStatsOn() && !lockStatsClass()) { name_ = name; start_ = lockStatsNow(); } }
    ~CallTimer() { if (name_) callNote(name_, lockStatsNow() - start_); }
    const char* name_;
    unsigned long long start_;
    static void callNote(const char* name, unsigned long long ticks);
};
class DeviceLock {
public:
    DeviceLock();
    void lock()
    {
        if (legacy_) { old_.lock(); return; }
        const DWORD me = GetCurrentThreadId();
        if (owner_.load(std::memory_order_relaxed) == me) { ++depth_; return; }   // only this thread can have stored its own id
        if (lockStatsOn()) {
            const unsigned c = lockStatsClass();
            if (!gate_.try_lock()) {
                const unsigned long long t0 = lockStatsNow();
                gate_.lock();
                lockStats().waitTicks[c].fetch_add(lockStatsNow() - t0, std::memory_order_relaxed);
                lockStats().waits[c].fetch_add(1, std::memory_order_relaxed);
            }
            lockStats().takes[c].fetch_add(1, std::memory_order_relaxed);
            holdStart_ = lockStatsNow();
            holdClass_ = c;
        } else gate_.lock();
        owner_.store(me, std::memory_order_relaxed);
        depth_ = 1;
        ++takes_;
    }
    void unlock()
    {
        if (legacy_) { old_.unlock(); return; }
        if (--depth_ == 0) { if (holdStart_) { lockStats().holdTicks[holdClass_].fetch_add(lockStatsNow() - holdStart_, std::memory_order_relaxed); holdStart_ = 0; } owner_.store(0, std::memory_order_relaxed); gate_.unlock(); }
    }
    // A thread that waits for recording contexts while it holds this lock must not hold it: a context that needs it (resource lock/unlock) would wait for ever. releaseAll lets go of every level
    // this thread holds (0: it holds none); reacquire takes the same number of levels again.
    unsigned releaseAll()
    {
        if (legacy_ || owner_.load(std::memory_order_relaxed) != GetCurrentThreadId()) return 0;
        const unsigned levels = depth_;
        depth_ = 1;
        unlock();
        return levels;
    }
    void reacquire(unsigned levels)
    {
        if (!levels) return;
        lock();
        depth_ = levels;
    }
    // calls by the owner thread and first takes since the last call (for the perf line)
    unsigned long long takes() const { return takes_; }
private:
    bool legacy_;
    std::atomic<DWORD> owner_{ 0 };
    unsigned depth_ = 0;
    unsigned long long holdStart_ = 0;   // lock stats: set while this thread holds the gate
    unsigned holdClass_ = 0;
    unsigned long long takes_ = 0;
    std::mutex gate_;
    std::recursive_mutex old_;
};
// [CHOSEN, not recovered] M12c lock split. sharedMutex() is the one process-wide lock (what deviceMutex() always was): resource objects (images, buffers,
// their lock/unlock/upload) and everything the owner device does use it. A thread bound to a recording context (Device::bindContext) takes the
// context's own DeviceLock in deviceMutex() for the calls on the context's state, so two contexts record in parallel. Order: context lock, then shared.
// The owner never takes a context lock; joinChildren waits on a condition variable, not under a device lock.
DeviceLock& sharedMutex();
DeviceLock& deviceMutex();
// The device an effect (created on `owner`) sets state on from this thread: the thread's recording context of that owner, else the owner itself.
IDirect3DDevice9* threadDevice(IDirect3DDevice9* owner);
bool threadManagerIsShared(void* manager);   // this thread has a bound context and `manager` is the engine's shared StateManager
void* threadEffectManager(void* installed);   // the effect state manager of this thread (a recording context has its own), else `installed`
// [TEMP] BF2_DX_DRAWSTATS=1 (D9Draw.cpp): draws per kind and how many follow each other with the same mesh and material (possible instances), printed with the perf line.
bool drawStatsOn();
void drawLabelSet(const char* label);
void drawStatsReport(uint32_t frames);
void drawStatsFrame();
void setContextLock(DeviceLock* lock);
// M12c effect check-out: a thread bound to a recording context takes an effect's use lock at its first parameter access or Begin and keeps it until End (or the
// end of the context's frame), so two contexts never write one effect's values at the same time. Waits at most 50 ms (then goes on and logs), so two
// contexts that each hold an effect the other wants cannot deadlock. Not a context thread: no-op.
// Asked several times per draw by the effect facade, so it is read from the thread's own memory without a call. `bound`: the thread records into a context. `number`: the number of that
// recording's open, 0 when no context is bound or its recording has ended. Written by Device::bindContext and at the end of a recording.
#if defined(_MSC_VER)
#define BF2_TLS_POD __declspec(thread)   // plain data: no check for a dynamic initializer at every use
#else
#define BF2_TLS_POD __thread
#endif
struct ThreadOpen { uint64_t number; bool bound; };
extern BF2_TLS_POD ThreadOpen t_threadOpen;
inline bool contextBound() { return t_threadOpen.bound; }
bool contextsRecording();   // Q1 check: some drawing context is open (the owner thread asks it before it uses an effect)
// [CHOSEN, not recovered] Q1: the constant block an effect packs for a device shader, per recording context. A thread bound to a context gets its own block (cleared when the context opens), so two contexts that
// use one effect never write the same bytes; the owner thread (null) keeps the block inside the shader object. The stamp belongs to the bytes, so it is kept here.
struct ContextConstants { std::vector<uint8_t> bytes; const uint8_t* fdata = nullptr; uint32_t fsize = 0; /* BF2_DX_FRAMEMEM in a context: the block is in the context's arena (fsize 0: `bytes` is the source) */ bool held = false; uint64_t stamp = 0; const void* stampObject = nullptr; };
ContextConstants* contextConstants(const void* shaderObject);
// BF2_DX_FRAMEMEM with contexts: the context device bound to this thread when it records into a frame arena of its own (null: the owner thread or no frame memory).
class Device;
Device* frameMemContext();
// Q1 step 3: one object per (recording context, key) for the effect facade (its own state instance of an effect). Null: the thread is not a context. Dropped when the context opens again.
// `close` runs on the context's thread when its recording ends, while the object is still there: the facade hands what the context wrote to contextReturn().
struct ContextLocal { std::shared_ptr<void> object; void (*close)(void* object, uint64_t epoch) = nullptr; };
// [CHOSEN, not recovered] What a finished recording gives back to the shared state. apply() runs on the owner thread at its next join, newest open first: a value that a later recording or the owner
// itself wrote stays. BF2_DX_CTXRETURN=0 turns it off (then a value that a context writes in one frame only is gone in the next frame, see EffectBase::closeContextLive).
struct ContextReturn {
    uint64_t epoch = 0;
    virtual ~ContextReturn() = default;
    virtual void apply() = 0;     // owner thread
    virtual void recycle() = 0;   // owner thread, after apply; the object belongs to its maker again
};
bool contextReturnsOn();
void contextReturn(ContextReturn* finished);   // any context thread
void applyContextReturns();                    // owner thread
// Q1 step 3 exact order: every contextOpen takes the next epoch number on the owner thread. A context knows the epoch of its open; the owner knows the latest one.
// The owner saves an effect's values before its first write in an epoch while a context is open (EffectBase::ownerWillWrite), a context copies the snapshot of its epoch.
uint64_t contextEpoch();          // the thread is bound to a context: the epoch of its open, else 0
uint64_t currentContextEpoch();   // the latest epoch (owner thread)
void openContextEpochs(uint64_t& oldest, uint64_t& newest);   // of the contexts whose thread still records; both 0 when none does
ContextLocal* contextLocal(const void* key);
void contextCheckout(std::timed_mutex& use);
void contextCheckin(std::timed_mutex& use);
void contextCheckinAll();   // this thread's context lock (null: none)
#define D9_DEVICE_LOCK() ::bf2d9::CallTimer d9CallTimer_(__FUNCTION__); std::lock_guard<::bf2d9::DeviceLock> d9DeviceLock_(::bf2d9::deviceMutex())
// [CHOSEN, not recovered] BF2_DX_NOSTATELOCK=1 (off by default): the setters that only write the owner's `state` skip the device lock when the calling thread is the one that presents (set at Present)
// and the device is not a context. Only that thread writes `state`; a context copies it on that thread (beginChildFrame); the other threads work on resources, not on `state`.
bool stateLockSkipped(bool isContext);
class StateLock {
public:
    explicit StateLock(bool isContext) : lock_(stateLockSkipped(isContext) ? nullptr : &deviceMutex()) { if (lock_) lock_->lock(); }
    ~StateLock() { if (lock_) lock_->unlock(); }
    StateLock(const StateLock&) = delete;
    StateLock& operator=(const StateLock&) = delete;
private:
    DeviceLock* lock_;
};
#define D9_STATE_LOCK() ::bf2d9::CallTimer d9CallTimer_(__FUNCTION__); ::bf2d9::StateLock d9StateLock_(owner_ != nullptr)
#define D9_SHARED_LOCK() ::bf2d9::CallTimer d9CallTimerS_(__FUNCTION__); std::lock_guard<::bf2d9::DeviceLock> d9SharedLock_(::bf2d9::sharedMutex())

// Where the CPU time of a frame goes. Printed to the log every PerfFrames presented frames (a few lines a minute).
struct PerfCounters {   // only unsigned long long: perfGather() adds them up as a row
    unsigned long long effectPack = 0, effectPacks = 0, effectPackBytes = 0, effectPackSkips = 0; unsigned long long effectPlanPacks = 0, effectPlanApplies = 0, effectOldApplies = 0, effectPlanFast = 0, effectPlanDynamic = 0; /* M13 plan: constants written straight from the parameters */ // packConstantBuffer inside the effect apply (item 8 profile)
    unsigned long long effectDirect = 0, effectDirects = 0, effectMap = 0, effectMaps = 0;   // [TEMP] split of the constant work: direct block fill vs mapConstants+apply (BF2_DX_PERF=1)
    unsigned long long effect = 0, effectBegins = 0, effectSave = 0, effectApply = 0, effectRestore = 0, effectCommit = 0, effectCommits = 0;
    // draws the layer dropped, by reason (a dropped draw is a missing object on screen)
    unsigned long long dropTarget = 0, dropShader = 0, dropLink = 0, dropPipeline = 0, dropIndices = 0;
    unsigned long long effectFailed = 0;
    unsigned long long listDraws = 0, listEffectBegins = 0;
    unsigned long long runDraws = 0;   // BF2_DX_DRAWRUN: draws recorded as changes (also counted in draws)
    unsigned long long triangles = 0, heavyDraws = 0, heavyTriangles = 0;   // indexed draws; heavy = one draw of 2000 triangles or more (what removing unseen triangles could be worth)
    unsigned long long draws = 0, prepare = 0, link = 0, pipeline = 0, flush = 0, present = 0, wall = 0;
};
struct PerfStats : PerfCounters {
    static constexpr unsigned PerfFrames = 600;
    unsigned frames = 0;
    unsigned long long lastWall = 0;
    std::map<std::string, unsigned> techniques; // effect begins by technique name, this period
};
// The counters of this thread. Each thread that draws has its own: up to ten count at the same time, and one shared block cost each of them a cache miss at every count.
PerfCounters& perfStats();
// The sum over all threads, for the thread that presents. perfGather() adds what was counted since its last call.
PerfStats& perfTotals();
void perfGather();
// PerfStats::techniques is a std::map that every thread that draws (the draw thread and the context threads) may insert into: only through this, and read/cleared under perfTechniqueLock().
void perfCountTechnique(const std::string& name);
std::mutex& perfTechniqueLock();
// [TEMP] BF2_DX_BLACKWATCH: one line per draw of the frame being built (slot 0) and of the one before (slot 1)
std::vector<std::string>& diagDraws(int slot);
bool diagEnabled();
bool perfOn();   // BF2_DX_PERF is on (and not BF2_DX_NOPERF): the counters that cost per draw run
std::string& diagTechnique(); // [TEMP] technique of the last effect Begin (this thread)
unsigned& diagDrawIndex(); // [TEMP bisect] draws seen so far in this frame (reset at Present)
unsigned long long perfNow();
void stub(const char* method); // logs a missing method once
// Called by the offline test to fail on any missing method.
unsigned stubCount();

#define BF2_D9_STUB(name) ::bf2d9::stub(name)
#include "D9Stubs.inc"

// Device state keeps bound objects alive without changing the reference count the application sees.
// [CHOSEN, not recovered] One 64-bit atomic holds both counts (low 32 bits: references the application sees, high 32 bits: holds of the device
// state and the recorded packets), so that "both are zero" is decided once, by exactly one thread, like Direct3D 9 (interlocked counts).
// Job threads (openbf2.mt.objectJobs, texture refs) add and release references of the same textures as the render thread; plain counters lost
// updates there and freed a texture that was still bound (use after free in SetRenderTarget, 2026-12-22).
// BF2_DX_UAFMARK=1: the destructor writes a poison value, and every later count change on that memory logs loudly ([TEMP], retire with the fault).
class Held {
public:
    virtual ~Held() { rc_.store(kPoison, std::memory_order_relaxed); }
    void hold() { check(rc_.fetch_add(kHold, std::memory_order_relaxed), "hold"); }
    void drop()
    {
        const uint64_t before = rc_.fetch_sub(kHold, std::memory_order_acq_rel);   // release on the decrement, acquire before the delete
        check(before, "drop");
        if (before == kHold) delete this;
    }
    // Lets a hold go when something else keeps the object alive; false: it is the last one and stays with the caller (who lets another thread destroy the object).
    bool dropUnlessLast()
    {
        for (uint64_t v = rc_.load(std::memory_order_relaxed); v != kHold;) {
            check(v, "drop");
            if (rc_.compare_exchange_weak(v, v - kHold, std::memory_order_acq_rel, std::memory_order_relaxed)) return true;
        }
        return false;
    }

protected:
    static constexpr uint64_t kHold = uint64_t(1) << 32;
    static constexpr uint64_t kPoison = 0xDEADDEADDEADDEADull;
    static bool uafMark() { static const bool on = std::getenv("BF2_DX_UAFMARK") != nullptr; return on; }
    static void check(uint64_t before, const char* what)
    {
        if (before == kPoison && uafMark()) ::bf2d9::log("[UAF] %s on a destroyed D3D9 object (count word is the destructor's poison value)", what);
    }
    ULONG addReference()
    {
        const uint64_t before = rc_.fetch_add(1, std::memory_order_relaxed);
        check(before, "AddRef");
        return static_cast<ULONG>((before & 0xFFFFFFFFull) + 1);
    }
    ULONG releaseReference()
    {
        const uint64_t before = rc_.fetch_sub(1, std::memory_order_acq_rel);
        check(before, "Release");
        if (before == 1) delete this;   // no references and no holds left: only this thread saw the word reach zero
        return static_cast<ULONG>((before & 0xFFFFFFFFull) - 1);
    }
    std::atomic<uint64_t> rc_{ 1 };     // references 1, holds 0
};

template<class T> Held* heldOf(T* object, std::true_type) { return static_cast<Held*>(object); }   // a class of this layer: a static cast
template<class T> Held* heldOf(T* object, std::false_type) { return dynamic_cast<Held*>(object); }
template<class T> void bindHeld(T*& slot, T* value)
{
    if (slot == value) return;   // hold and drop would cancel
    if (Held* h = heldOf(value, std::is_base_of<Held, T>())) h->hold();
    if (Held* h = heldOf(slot, std::is_base_of<Held, T>())) h->drop();
    slot = value;
}

// An object also answers for the D3D9 base interfaces its own interface is derived from (the engine asks a texture
// for IDirect3DBaseTexture9).
template<class Base, class Interface> bool answersAs(REFIID id, std::true_type) { return id == __uuidof(Base); }
template<class Base, class Interface> bool answersAs(REFIID, std::false_type) { return false; }
template<class Base, class Interface> bool answersAs(REFIID id)
{
    return answersAs<Base, Interface>(id, std::is_base_of<Base, Interface>());
}

template<class Stub, class Interface> class Com : public Stub, public Held {
public:
    virtual ~Com() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override
    {
        if (!out) return E_POINTER;
        if (id == __uuidof(IUnknown) || id == __uuidof(Interface) || answersAs<IDirect3DBaseTexture9, Interface>(id) ||
            answersAs<IDirect3DResource9, Interface>(id)) {
            this->AddRef();
            *out = static_cast<Interface*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return addReference(); }
    ULONG STDMETHODCALLTYPE Release() override { return releaseReference(); }
};

template<class T> void assignRef(T*& slot, T* value)
{
    if (value) value->AddRef();
    if (slot) slot->Release();
    slot = value;
}

// ------------------------------------------------------------------------------------------------ formats

enum class Convert : uint8_t { None, L8, A8L8, R8G8B8, X1R5G5B5, X4R4G4B4, A8B8G8R8X };

struct FormatMap {
    D3DFORMAT d3d;
    bf2rhi::Format rhi;
    uint8_t bytes;    // per pixel, or per 4x4 block
    bool block;
    Convert convert;  // applied when the lock memory is uploaded
};
const FormatMap* findFormat(D3DFORMAT format);
uint32_t rowBytes(const FormatMap& f, uint32_t width);
uint32_t rowCount(const FormatMap& f, uint32_t height);

// ------------------------------------------------------------------------------------------------ resources

class Device;

struct Level {
    uint32_t width = 0, height = 0, depth = 1, pitch = 0, slice = 0;
    std::vector<uint8_t> memory; // the D3D9 format; allocated at the first lock
    bool dropped = false;        // BF2_DX_DROPCOPY: the memory was given back, the contents are in the texture only
};

// Unique per object for the life of the process (a pointer can be reused after a delete, a serial never is).
inline uint64_t nextSerial() { static std::atomic<uint64_t> n{ 0 }; return ++n; }

// [CHOSEN, not recovered] openbf2.mt.drawContexts 3: the open generation of the contexts that last bound this resource (written by a context thread, read by the owner).
// Copying a resource does not copy the stamp.
struct CtxStamp {
    std::atomic<uint64_t> v{ 0 };
    CtxStamp() = default;
    CtxStamp(const CtxStamp&) {}
    CtxStamp& operator=(const CtxStamp&) { return *this; }
    // Every context binds the same few objects many times per frame: only the first store of a generation writes to the memory that the others read.
    void mark(uint64_t generation) { if (v.load(std::memory_order_acquire) != generation) v.store(generation, std::memory_order_release); }
};
uint64_t contextOpenGeneration();   // the number of the current set of open contexts (changes when the first context of a frame opens)

// Storage shared by a texture and its surfaces.
struct Image {
    CtxStamp ctxStamp;
    Device* device = nullptr;
    const FormatMap* format = nullptr;
    D3DFORMAT d3dFormat = D3DFMT_UNKNOWN;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    DWORD usage = 0;
    uint32_t faces = 1, levels = 1;
    std::vector<Level> data;       // face * levels + level
    bf2rhi::TextureRef texture;    // empty for system memory images
    uint64_t refStamp = 0;         // BF2_DX_PACKREF: the draw thread's reference list (Device::texRefs_) this image was last put into, and where; draw thread only
    uint32_t refIndex = 0;
    bool locked = false;
    RECT lockRect = {};
    uint32_t lockSub = 0;
    DWORD lockFlags = 0;
    // [TEMP] BF2_DX_MIPLOG=1: which sub-resources upload() wrote, and whether the first draw has been logged. RETIRE-WHEN: the trunk mip fault is closed.
    uint64_t uploadedMask = 0;
    bool mipLogged = false;

    Level& at(uint32_t face, uint32_t level) { return data[face * levels + level]; }
    // BF2_DX_DROPCOPY (Device::dropCopies): the presented frame of the last lock, and whether a lock came after the memory was given back (then the copy stays).
    uint64_t touched = 0;
    bool keepCopy = false;

    void memoryFor(uint32_t sub);
    void contents(uint32_t sub);                 // memoryFor, and a dropped level is read back from the texture first
    HRESULT lock(uint32_t face, uint32_t level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags);
    HRESULT unlock(uint32_t face, uint32_t level);
    void upload(uint32_t sub, const RECT* rect); // lock memory -> texture
    bool download(uint32_t sub);                 // texture -> lock memory (waits for the GPU)
};
using ImageRef = std::shared_ptr<Image>;

class Surface final : public Com<Stub_IDirect3DSurface9, IDirect3DSurface9> {
public:
    Surface(ImageRef image, uint32_t face, uint32_t level, IUnknown* container)
        : image(std::move(image)), face(face), level(level), container_(container) {}

    // A surface of a texture lives as long as the texture and counts its references there.
    ULONG STDMETHODCALLTYPE AddRef() override { return container_ ? container_->AddRef() : Com::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return container_ ? container_->Release() : Com::Release(); }
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override
    { return image->lock(face, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect() override { return image->unlock(face, level); }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_SURFACE; }

    ImageRef image;
    uint32_t face, level;

private:
    IUnknown* container_;
};

// Common part of the three texture kinds.
struct BaseTexture {
    ImageRef image;
    std::vector<std::unique_ptr<Surface>> surfaces;
    DWORD lod = 0;
};
// The BaseTexture behind an interface pointer this layer handed out.
BaseTexture* fromInterface(IDirect3DBaseTexture9* texture);

#define BF2_D9_TEXTURE_COMMON(Kind)                                                               \
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;                         \
    DWORD STDMETHODCALLTYPE GetLevelCount() override { return base.image->levels; }               \
    DWORD STDMETHODCALLTYPE SetLOD(DWORD v) override { const DWORD old = base.lod; base.lod = v; return old; } \
    DWORD STDMETHODCALLTYPE GetLOD() override { return base.lod; }                                \
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }                             \
    DWORD STDMETHODCALLTYPE GetPriority() override { return 0; }                                  \
    void STDMETHODCALLTYPE PreLoad() override {}                                                  \
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return Kind; }                         \
    HRESULT STDMETHODCALLTYPE SetAutoGenFilterType(D3DTEXTUREFILTERTYPE) override { return D3D_OK; } \
    D3DTEXTUREFILTERTYPE STDMETHODCALLTYPE GetAutoGenFilterType() override { return D3DTEXF_LINEAR; } \
    void STDMETHODCALLTYPE GenerateMipSubLevels() override                                        \
    { if (base.image && base.image->levels > 1) log("[FRONTIER] GenerateMipSubLevels on a texture with %u levels is not implemented (levels stay as uploaded)", unsigned(base.image->levels)); } \
    BaseTexture base;

class Texture final : public Com<Stub_IDirect3DTexture9, IDirect3DTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_TEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT level, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE LockRect(UINT level, D3DLOCKED_RECT* out, const RECT* rect, DWORD flags) override
    { return base.image->lock(0, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect(UINT level) override { return base.image->unlock(0, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT*) override { return D3D_OK; }
};

class CubeTexture final : public Com<Stub_IDirect3DCubeTexture9, IDirect3DCubeTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_CUBETEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* out, const RECT* rect,
                                       DWORD flags) override
    { return base.image->lock(face, level, out, rect, flags); }
    HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES face, UINT level) override
    { return base.image->unlock(face, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, const RECT*) override { return D3D_OK; }
};

class VolumeTexture final : public Com<Stub_IDirect3DVolumeTexture9, IDirect3DVolumeTexture9> {
public:
    BF2_D9_TEXTURE_COMMON(D3DRTYPE_VOLUMETEXTURE)
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DVOLUME_DESC* out) override;
    HRESULT STDMETHODCALLTYPE LockBox(UINT level, D3DLOCKED_BOX* out, const D3DBOX* box, DWORD flags) override;
    HRESULT STDMETHODCALLTYPE UnlockBox(UINT level) override { return base.image->unlock(0, level); }
    HRESULT STDMETHODCALLTYPE AddDirtyBox(const D3DBOX*) override { return D3D_OK; }
};

// Vertex and index buffers: a copy in system memory, uploaded at Unlock.
// [CHOSEN, not recovered] BF2_DX_LOCKPLACE=1 (off by default, D3D12 with the submit thread): a dynamic buffer locked with DISCARD gets its memory straight out of buffers that the GPU reads
// (cached memory, so reading it back is fine). The caller writes there and the draws name it: no copy at Unlock, none in the translation, none on the submit thread, and no command in the
// lists. A lock therefore ends no run of draws, and a list no longer depends on the updates of the lists before it (BF2_DX12_CTXRECORD can record it ahead).
// A ring hands out places from its current chunk one after the other. A full chunk goes to `idle` and is used again when the GPU has finished the frame in which it was given up.
struct PlaceRing {
    struct Chunk { bf2rhi::BufferRef buffer; uint8_t* cpu = nullptr; uint32_t size = 0; uint64_t frame = 0; };
    Chunk now;
    uint32_t base = 0;             // the place in use: base .. base + used
    uint32_t used = 0;
    std::vector<Chunk> idle;       // oldest first
    ~PlaceRing();
    // Moves on to a place of `size` bytes (256-byte aligned). `chunk`: the size of a new chunk. False: no memory within the limits, the old place stays.
    bool take(Device& owner, bf2rhi::BufferKind kind, uint32_t size, uint32_t chunk);
    uint8_t* at() const { return now.cpu + base; }
};
bool lockPlaceOn();

struct BufferData {
    CtxStamp ctxStamp;
    Device* device = nullptr;
    bf2rhi::BufferRef buffer;
    uint64_t refStamp = 0;         // BF2_DX_PACKREF: as Image::refStamp
    uint32_t refIndex = 0;
    std::vector<uint8_t> memory;
    DWORD usage = 0;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    uint32_t lockOffset = 0, lockSize = 0, locks = 0;
    DWORD lockFlags = 0;
    // [CHOSEN, not recovered] D3D9 turns SHORT2/SHORT4/UBYTE4 vertex data into floats; D3D11 has no such format, so the
    // layer converts the stream itself (Device::bindVertexStream). One copy per layout, redone after a write.
    struct Converted { uint32_t generation = 0; bf2rhi::BufferRef buffer; };
    uint32_t generation = 0;
    std::map<std::string, Converted> converted;
    const uint64_t serial = nextSerial();            // names this buffer in Device::convertedCopy: an address can be used again
    // BF2_DX_LOCKPLACE. canPlace never changes after creation. A buffer is in a place of its ring from a discard lock on; `buffer` and `memory` are used again when the ring has no room.
    // The three particle lists share one buffer and may play on three contexts at the same moment. In the lists each context saw its own contents, so each recording has a view of its own: the
    // place of its last lock, or the newest place of all when it has not locked the buffer itself. A view is touched by the thread of its device only.
    struct View { bf2rhi::BufferRef buffer; uint8_t* cpu = nullptr; uint32_t base = 0, used = 0; uint64_t epoch = 0; bool placed = false; };
    bool canPlace = false;
    std::unique_ptr<View[]> views;                   // the owner device, one per context slot, other threads
    View newest;                                     // placeLock
    std::atomic_flag placeLock = ATOMIC_FLAG_INIT;
    PlaceRing ring;                                  // sharedMutex, as lock() and unlock()
    void allowPlaces();
    View& view(Device& on);
    void placeAt(View& v, uint32_t size, bool keep);
    // What a draw of the device `on` binds now, and where the contents start in it.
    const bf2rhi::BufferRef& bound(Device& on, uint32_t& base)
    {
        base = 0;
        if (!canPlace) return buffer;
        const View& v = view(on);
        if (!v.placed) return buffer;
        base = v.base;
        return v.buffer;
    }
    const uint8_t* bytes(Device& on) { return canPlace && view(on).placed ? view(on).cpu : memory.data(); }
    HRESULT lock(UINT offset, UINT size, void** out, DWORD flags);
    void lockUsed(UINT size);      // only the first `size` bytes of the one outstanding lock were written
    HRESULT unlock();
};

class VertexBuffer final : public Com<Stub_IDirect3DVertexBuffer9, IDirect3DVertexBuffer9> {
public:
    HRESULT STDMETHODCALLTYPE Lock(UINT offset, UINT size, void** out, DWORD flags) override
    { sectionCount(ScLock); return data.lock(offset, size, out, flags); }
    HRESULT STDMETHODCALLTYPE Unlock() override { return data.unlock(); }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_VERTEXBUFFER; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    BufferData data;
    DWORD fvf = 0;
};

class IndexBuffer final : public Com<Stub_IDirect3DIndexBuffer9, IDirect3DIndexBuffer9> {
public:
    HRESULT STDMETHODCALLTYPE Lock(UINT offset, UINT size, void** out, DWORD flags) override
    { sectionCount(ScLock); return data.lock(offset, size, out, flags); }
    HRESULT STDMETHODCALLTYPE Unlock() override { return data.unlock(); }
    HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC* out) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return D3DRTYPE_INDEXBUFFER; }
    DWORD STDMETHODCALLTYPE SetPriority(DWORD) override { return 0; }
    void STDMETHODCALLTYPE PreLoad() override {}
    BufferData data;
    D3DFORMAT format = D3DFMT_INDEX16;
};

} // namespace bf2d9
