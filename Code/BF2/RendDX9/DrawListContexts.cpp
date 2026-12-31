#include "DrawListContexts.h"
#include "../Core/Mt/CoreGroup.h"     // followCorePlan
#include "../Core/Mt/MtSwitches.h"
#include "../Core/Mt/MtThread.h"       // setThreadName
#include "../Core/Mt/SpinSignal.h"

#if defined(BF2_GFX_DX11) && defined(BF2_IMAGE_RENDDX9)

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include "RendDX9Base.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Geom/EnhancedTextures.h"

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_rendererBase;
namespace Ra { void raShaderUseReleaseAll(); }   // Ra/RaShader.cpp
void effectContextStateEnter();   // Effect.cpp: technique and pass state of the effects this thread touches go to its own side table
void effectContextStateLeave();
extern void* g_stateManager;   // StateManager.cpp: the engine's shared StateManager
void* stateManagerContextCreate(void* contextDevice);      // StateManager.cpp
void  stateManagerContextBegin(void* handle);
void  stateManagerSnapshotRenderStates(std::vector<uint32_t>& out);
void  stateManagerContextStates(void* handle, const std::vector<uint32_t>& states);
void  stateManagerContextEnd(void* handle);
void* stateManagerContextInterface(void* handle);

namespace {

const unsigned kSlots = 28;     // as kContextSlots of the layer (Platform/Gfx11/d9/D9Device.h)

// One thread per slot, or (BF2_DX_CTXPOOL) no thread of its own: stateManagerContextBegin binds the context's StateManager and constant files to the thread that plays the list. Never destroyed: a thread that waits
// on its condition variable at process exit must not find the object gone.
struct Worker
{
    std::mutex              mutex;
    ::dice::hfe::mt::SpinSignal posted;     // the owner has set `list`
    ::dice::hfe::mt::SpinSignal finished;   // the worker has cleared `busy`
    const DrawList*         list = 0;       // the job
    DrawThreadState         state{};        // the owner thread's per-thread engine values at the call (BF2Render.cpp)
    DrawThreadViews*        views = 0;      // what `state` points at: this slot's own copies (written while the worker is idle)
    void*                   context = 0;
    bool                    busy = false;   // a job is posted or running
    void*                   manager = 0;    // the context's StateManager handle (made on the worker, once)
    std::thread             thread;
    unsigned                slot = 0;
    unsigned                frame = 0;      // playListsBeginFrame: the frame of the list it was given last
    std::vector<uint32_t>   states;         // the render states of the draw thread at the call (written while the worker is idle)
    std::shared_ptr<const void> shared;     // what the enhanced shaders get in the frame of the list (enhancedTexturesValuesNow). Changed by the draw thread only, while the worker is idle
    std::vector<double>     constants;      // world lists: the shader constants of the draw thread at the call
    // [TEMP] per-list counters (BF2_DX_CTXLOG=1): lists, draw packets and record time on the worker; printed every 300 lists
    unsigned long long      lists = 0, draws = 0, ticks = 0;
    double                  maxMs = 0;
};

std::atomic<Worker*> g_worker[kSlots];      // written by the draw thread; the HUD job and the game thread look for workers to wait for
unsigned g_frame = 0;                       // draw thread: playListsBeginFrame

// BF2_DX_CTXFRAMELATE, see playListsReleaseDraw.
std::mutex g_releaseLock;
bool g_releaseLeft = false;                 // the last worker that finishes says that the draw has left the game objects
const unsigned kMayStay = 0x9FF8u;          // slots 3..12 and 15 (kContextSlots of the layer)
const unsigned kCanStay = kMayStay | 4u;    // slot 2 only when the mask names it: the second terrain list draws from static buffers and flushes no queue. The first one flushes queues of this frame.
unsigned g_worldLate = 0;                    // draw thread: the slots of BF2_DX_CTXWORLDLATE that may go on after this frame
unsigned lateMask()
{
    static const unsigned mask = [] {
        const char* e = std::getenv("BF2_DX_CTXFRAMELATE");
        const unsigned v = e ? static_cast<unsigned>(std::strtoul(e, 0, 16)) : 0u;
        return (v == 1u ? kMayStay : v) & kCanStay;
    }();
    return ::dice::hfe::mt::value(::dice::hfe::mt::DrawContexts) >= 3 ? mask : 0u;
}
std::atomic<unsigned> g_busyWorkers(0);     // workers with `busy` set

// [TEMP] BF2_DX_CTXLOG=1: what the owner thread does around the contexts, summed per frame and printed every 300 frames (playListsJoin ends a frame).
// RETIRE-WHEN: the context scheduling is settled. Counters are touched by the draw thread only.
struct OwnerStats
{
    unsigned long long calls = 0, plainMin = 0, plainBusy = 0, plainOff = 0, refused = 0, opened = 0, helped = 0;   // playList calls by outcome
    double openMs = 0, waitMs = 0, joinMs = 0;   // owner: time inside contextOpen + hand-over, in playListWait, in playListsJoin
    unsigned long long frames = 0;
};
OwnerStats g_owner;
bool ctxLog() { static const bool on = std::getenv("BF2_DX_CTXLOG") != nullptr; return on; }
double msSince(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

// [CHOSEN, not recovered] Q11: how many context workers may record at the same time. A worker that has no processor of its own makes the frame slower than no context.
// Busy threads of the client with everything on (estimate, see META\notes\graphics\dx12\contexts-threads-2026-12-22.md): game, draw, extract, HUD job, 3 job pool workers, DX submit, DX translate, audio and
// network threads ~ 8 beside the context workers. The limit is the processors the process may use (affinity mask) minus that, 0..10. BF2_DX_CTXMAX=<n> sets it by hand; BF2_DX_CTXBASE=<n> changes the 8.
unsigned maxBusyWorkers()
{
    // BF2_DX_CTXFRAMELATE: the callers allow four more, for the workers that are still at the last frame.
    static const unsigned limit = [] {
        if (const char* e = std::getenv("BF2_DX_CTXMAX")) return static_cast<unsigned>(std::strtoul(e, 0, 10));
        unsigned base = 8;
        if (const char* b = std::getenv("BF2_DX_CTXBASE")) base = static_cast<unsigned>(std::strtoul(b, 0, 10));
        unsigned allowed = 1;
#if defined(_WIN32)
        DWORD_PTR processMask = 0, systemMask = 0;
        if (GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask))
        {
            allowed = 0;
            for (DWORD_PTR m = processMask; m; m >>= 1) allowed += static_cast<unsigned>(m & 1);
        }
#else
        allowed = std::thread::hardware_concurrency();
#endif
        unsigned inSet = 0;   // [CHOSEN, not recovered] the processors of the CPU set that openbf2.mt.domain 1 chose (the affinity mask does not show it: it still names every processor)
#if defined(_WIN32)
        {
            typedef BOOL (WINAPI* Query)(HANDLE, PULONG, ULONG, PULONG);
            const Query query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcessDefaultCpuSets"));
            ULONG need = 0;
            if (query) { query(GetCurrentProcess(), 0, 0, &need); inSet = static_cast<unsigned>(need); }   // ids of the default set, 0 = none chosen (every processor)
        }
#endif
        static const bool useSet = [] { const char* e = std::getenv("BF2_DX_CTXCPUSET"); return e && e[0] == '1'; }();   // off by default: counts the CPU set, not the affinity mask
        if (useSet && inSet && inSet < allowed) allowed = inSet;
        const unsigned free = allowed > base ? allowed - base : 0;
        const unsigned n = free > 10 ? 10 : free;
        std::fprintf(stderr, "[ctx] %u processor(s) allowed (CPU set of the process: %u%s), %u busy threads assumed, at most %u context worker(s) record at the same time (BF2_DX_CTXMAX to change, BF2_DX_CTXCPUSET=1 counts the CPU set)\n", allowed, inSet, useSet ? ", counted" : ", not counted", base, n);
        return n;
    }();
    return limit;
}
unsigned busyWorkers() { return g_busyWorkers.load(std::memory_order_acquire); }

// [CHOSEN, not recovered] BF2_DX_CTXSPIN=<microseconds> (0 = off, the default): a worker that has finished a list looks for the next one this long before it sleeps; a list handed over within that
// time starts without the wake-up delay of a sleeping thread, and the draw thread makes no system call. The cost is a busy processor for that time.
unsigned workerSpinUs()
{
    static const unsigned us = [] { const char* e = std::getenv("BF2_DX_CTXSPIN"); return e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u; }();
    return us;
}
// BF2_DX_HANDOFF (see Platform/Gfx11/d9/D9Device.h): the draw thread waits awake for a worker, which it needs at once.
unsigned ownerSpinUs()
{
    static const unsigned us = [] { const char* e = std::getenv("BF2_DX_HANDOFF"); return e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u; }();
    return us;
}
void waitForWorker(Worker& w)
{
    std::unique_lock<std::mutex> lock(w.mutex);
    w.finished.wait(lock, ownerSpinUs(), [&w] { return !w.busy; });
}

// [CHOSEN, not recovered] BF2_DX_CTXPOOL=<threads> (off by default; 1 = as many as BF2_DX_CTXMAX allows, 3 to 8): the lists wait in one queue and a few threads take them in order. With a thread per
// slot a frame of 16 lists wakes 16 threads (a system call each on the draw thread, 20 to 60 us until the list starts) and more of them want to run than there are free processors, so
// some lists went back to the draw thread (BF2_DX_CTXMAX). A thread of the pool that is done takes the next list at once.
unsigned poolThreads()
{
    static const unsigned n = [] {
        const char* e = std::getenv("BF2_DX_CTXPOOL");
        const unsigned v = e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u;
        if (v != 1u)
            return v > 16u ? 16u : v;
        unsigned room = maxBusyWorkers();
#if defined(_WIN32)
        // openbf2.mt.domain 2 to 4 gives these threads a few processors only: those, less the threads that work there all the time (extract and HUD job, job pool; submit, translate and
        // queue thread unless domain 3 or 4 took them away; with 4 the recording and queue threads of the layer).
        const int domain = ::dice::hfe::mt::value(::dice::hfe::mt::Domain);
        if (domain >= 2)
        {
            const ::dice::hfe::mt::CorePlan plan = ::dice::hfe::mt::makeCorePlan(domain > 4 ? 4 : domain);
            if (plan.valid)
            {
                const std::vector<ULONG>& own = plan.role[::dice::hfe::mt::RoleContext];
                const unsigned have = static_cast<unsigned>(own.empty() ? plan.others.size() : own.size());
                const unsigned taken = own.empty() && plan.role[::dice::hfe::mt::RoleSubmit].empty() ? 4u : 2u;
                room = have > taken ? have - taken : 0u;
            }
        }
#endif
        room = room < 3u ? 3u : room > 8u ? 8u : room;
        std::fprintf(stderr, "[ctx] BF2_DX_CTXPOOL: %u threads\n", room);
        return room;
    }();
    return n;
}

struct ListPool                             // never destroyed, as Worker
{
    std::mutex              mutex;
    std::condition_variable wake;
    std::deque<Worker*>     ready;          // lists that no thread has taken, in the order of the hand-over
    std::deque<Worker*>     first;          // BF2_DX_CTXHELP: the same, for lists that the draw thread waits for at the end of the frame; taken before the others
    bool empty() const { return first.empty() && ready.empty(); }
    Worker* take()
    {
        std::deque<Worker*>& from = first.empty() ? ready : first;
        Worker* const w = from.front();
        from.pop_front();
        return w;
    }
    std::atomic<unsigned>   posts;          // moves with every hand-over: what a thread that looks for work reads without the mutex
    unsigned                looking = 0, asleep = 0, threads = 0;   // mutex
    bool                    waking = false;     // mutex. A sleeping thread was woken and does not run yet; it wakes the next one itself (chainWake).
    // Mutex held. True: the caller wakes one sleeping thread. A system call costs the draw thread about as much as opening a context, so it makes one for several lists at most.
    bool chainWake()
    {
        if (!asleep || waking || first.size() + ready.size() <= looking) return false;    // a thread that looks for work already needs no system call
        waking = true;
        return true;
    }
    ListPool() : posts(0) {}
};
ListPool& pool() { static ListPool* const p = new ListPool; return *p; }

Worker* poolTake()
{
    ListPool& p = pool();
    static const unsigned spinUs = std::getenv("BF2_DX_CTXSPIN") ? workerSpinUs() : 50u;
    std::unique_lock<std::mutex> lock(p.mutex);
    while (p.empty())
    {
        ++p.looking;
        const unsigned seen = p.posts.load(std::memory_order_relaxed);
        lock.unlock();
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::microseconds(spinUs);
        bool changed = false, late = spinUs == 0;
        for (unsigned turn = 1; !changed && !late; ++turn)
        {
            const bool rested = ::dice::hfe::mt::restOn(p.posts, seen);
            changed = p.posts.load(std::memory_order_relaxed) != seen;
            late = (rested || (turn & 31u) == 0) && std::chrono::steady_clock::now() >= end;
        }
        lock.lock();
        --p.looking;
        if (!p.empty() || changed)
            continue;
        ++p.asleep;
        do
        {
            p.wake.wait(lock);
            p.waking = false;           // also when another thread was faster: the next hand-over wakes again
        } while (p.empty());
        --p.asleep;
    }
    Worker* const w = p.take();
    const bool wake = p.chainWake();
    lock.unlock();
    if (wake)
        p.wake.notify_one();
    return w;
}

// [CHOSEN, not recovered] BF2_DX_CTXHELP (a sum, 0 = off, the default; needs BF2_DX_CTXPOOL): 1 = the threads of the pool take the lists that the draw thread waits for at the end of the frame before
// those that may go on into the next one (BF2_DX_CTXFRAMELATE, BF2_DX_CTXHUDLATE); 2 = at the end of the frame the draw thread records such lists itself as long as no thread has taken them.
// Seen 2026-12-24 on Karkand: the draw thread waited there for 58 % of its time.
unsigned helpMode()
{
    static const unsigned mode = [] { const char* e = std::getenv("BF2_DX_CTXHELP"); return e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u; }();
    return poolThreads() ? mode : 0u;
}
bool hudLate();
bool neededAtJoin(unsigned slot) { return !(((hudLate() ? 0x8000u : 0u) | (g_frame ? lateMask() | g_worldLate : 0u)) >> slot & 1u); }

// A list for the draw thread at the end of the frame. Null: the threads have all of them.
Worker* poolTakeNeeded()
{
    ListPool& p = pool();
    std::lock_guard<std::mutex> lock(p.mutex);
    std::deque<Worker*>& from = helpMode() & 1u ? p.first : p.ready;
    for (std::deque<Worker*>::iterator it = from.begin(); it != from.end(); ++it)
        if (neededAtJoin((*it)->slot))
        {
            Worker* const w = *it;
            from.erase(it);
            return w;
        }
    return 0;
}

void run(Worker* own);
void poolRun(unsigned number)
{
    ::dice::hfe::mt::setThreadName(("ctx-pool-" + std::to_string(number)).c_str());
    run(0);
}

void poolPost(Worker* w)
{
    ListPool& p = pool();
    bool wake;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        (helpMode() & 1u && neededAtJoin(w->slot) ? p.first : p.ready).push_back(w);
        p.posts.fetch_add(1, std::memory_order_relaxed);
        while (p.threads < poolThreads())
        {
            ++p.threads;
            std::thread(poolRun, p.threads).detach();
        }
        wake = p.chainWake();
    }
    if (wake)
        p.wake.notify_one();
}

// The most lists that may be with the workers at the same time.
bool roomForList()
{
    return poolThreads() || busyWorkers() < maxBusyWorkers() + (lateMask() ? 4u : 0u);
}

// Records the list that was given to `w` on this thread: one of the pool or of the slot, or the draw thread (`helper`), which has no context of its own bound then.
void playOne(Worker* const w, std::vector<double>& mine, bool helper)
{
    const DrawList* list = 0;
    void* context = 0;
    DrawThreadState state{};
    const void* shared = 0;
    {
        std::unique_lock<std::mutex> lock(w->mutex);
        w->posted.wait(lock, workerSpinUs(), [w] { return w->list != 0; });
        list = w->list;
        context = w->context;
        state = w->state;
        shared = w->shared.get();
    }
    if (!helper) ::dice::hfe::mt::followCorePlan(::dice::hfe::mt::RoleContext);     // openbf2.mt.domain 4
    static const unsigned delayed = [] { const char* e = std::getenv("BF2_DX_CTXDELAY"); return e ? static_cast<unsigned>(std::strtoul(e, 0, 16)) : 0u; }();   // [TEMP] see handOver
    if (delayed >> w->slot & 1u) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ::bf2gfx11::contextBind(context, 0);
    if (!w->manager)
        w->manager = stateManagerContextCreate(::bf2gfx11::contextDeviceOf(context));
    const auto t0 = std::chrono::steady_clock::now();
    if (w->manager)
    {
        stateManagerContextBegin(w->manager);
        stateManagerContextStates(w->manager, w->states);
        ::bf2gfx11::contextBind(context, stateManagerContextInterface(w->manager), g_stateManager);
        try {   // [CHOSEN, not recovered] Q8: an exception in a list must not leave the reserved place in the owner's queue empty (the submit thread would wait for it for ever)
            struct EffectSide { EffectSide() { effectContextStateEnter(); } ~EffectSide() { effectContextStateLeave(); } } effectSide;   // [CHOSEN, not recovered] per-thread technique and pass state of the effect wrappers
            DrawThreadState threadCopy = state; threadCopy.worker = true;
            const DrawThreadStateScope threadState(threadCopy);   // the values of the thread that handed the list over, restored also when the list throws

            struct SharedValues
            {
                const void* before;
                explicit SharedValues(const void* now) : before(::dice::hfe::geom::enhancedTexturesUseValues(now)) {}
                ~SharedValues() { ::dice::hfe::geom::enhancedTexturesUseValues(before); }
            } sharedValues(shared);

            { std::lock_guard<std::mutex> lock(w->mutex); mine.swap(w->constants); }
            if (mine.empty())
            {
                RaConstantsImage image;             // the shader constant block this list writes is private to this thread
                list->play();
            }
            else
            {
                RaConstantsImage image(mine.data());   // world list: starts from the draw thread's constants at the call
                list->play();
            }
        } catch (...) {
            std::fprintf(stderr, "[ctx] slot %u: the list threw; what it recorded so far is kept\n", w->slot);
        }
        Ra::raShaderUseReleaseAll();   // a list that threw or ended inside a begun shader: the use locks of this thread go back
        stateManagerContextEnd(w->manager);
    }
    else
        std::fprintf(stderr, "[ctx] no StateManager for slot %u: the list is dropped\n", w->slot);
    const unsigned drawn = ::bf2gfx11::contextClose(context);
    {
        static const bool log = std::getenv("BF2_DX_CTXLOG") != nullptr;
        if (log)
        {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            ++w->lists; w->draws += drawn; w->ticks += static_cast<unsigned long long>(ms * 1000.0);
            if (ms > w->maxMs) w->maxMs = ms;
            if (w->lists % 300 == 0)
            {
                std::fprintf(stderr, "[ctx] slot %u: %llu lists, %.0f draws per list, %.3f ms per list (max %.3f ms)\n", w->slot, w->lists,
                             double(w->draws) / double(w->lists), double(w->ticks) / 1000.0 / double(w->lists), w->maxMs);
                w->lists = w->draws = w->ticks = 0; w->maxMs = 0;
            }
        }
    }
    {
        std::lock_guard<std::mutex> lock(w->mutex);
        w->list = 0;
        w->busy = false;
        g_busyWorkers.fetch_sub(1, std::memory_order_acq_rel);
    }
    w->finished.notify();
    if (lateMask())
    {
        std::lock_guard<std::mutex> lock(g_releaseLock);
        if (g_releaseLeft && !busyWorkers())
        {
            g_releaseLeft = false;
            ::dice::hfe::mt::setDrawInFlight(false);
        }
    }
}

// A thread of one slot, or (own = 0) of the pool.
void run(Worker* own)
{
    if (own)
        ::dice::hfe::mt::setThreadName(("ctx-" + std::to_string(own->slot)).c_str());
    std::vector<double> mine;       // changes places with Worker::constants, so neither thread allocates
    for (;;)
        playOne(own ? own : poolTake(), mine, false);
}

} // namespace

// The hand-over of a list to the worker of `slot`: opens the context and wakes the worker. False: the layer refused.
static bool handOver(const DrawList& list, unsigned slot, bool world, bool placeLater);

bool playListAhead(const DrawList& list, unsigned slot)
{
    return playListSlotIdle(slot) && handOver(list, slot, true, true);
}

void playListPlace(unsigned slot)
{
    if (g_rendererBase && ::bf2gfx11::active()) ::bf2gfx11::contextPlace(static_cast<RendDX9Base*>(g_rendererBase)->device, slot);
}

void playList(const DrawList& list, unsigned slot, bool world, unsigned level)
{
    namespace mt = ::dice::hfe::mt;
    if (mt::value(mt::DrawContexts) < (world ? level : 1u) || mt::value(mt::Render) < 4 || slot >= kSlots || !::bf2gfx11::active())   // [CHOSEN, not recovered] openbf2.mt.drawContexts 1: the shadow list, 2: also the world lists
    {
        if (ctxLog()) { ++g_owner.calls; ++g_owner.plainOff; }
        list.play();
        return;
    }
    // [CHOSEN, not recovered] Q6: a list with fewer recorded calls than BF2_DX_CTXMIN plays on the draw thread (a context start costs more than it saves). Default 0: every list goes.
    static const unsigned minCalls = [] { const char* e = std::getenv("BF2_DX_CTXMIN"); return e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u; }();
    if (list.calls() < minCalls)
    {
        if (ctxLog()) { ++g_owner.calls; ++g_owner.plainMin; }
        playListWait(slot);     // the list of the frame before can still be recorded, by the same code
        list.play();
        return;
    }
    if (!roomForList())   // Q11: no free processor for one more recording thread: this thread plays the list, as with the switch off
    {
        if (ctxLog()) { ++g_owner.calls; ++g_owner.plainBusy; }
        playListWait(slot);
        list.play();
        return;
    }
    playListWait(slot);   // hardening: a list is never handed to a worker that is still busy (its hand-over would be lost and the context never closed)
    if (!handOver(list, slot, world, false)) list.play();   // the layer refused (the owner has recorded commands already): same as before
}

// [TEMP] test only, RETIRE-WHEN the ground of Forgotten Hope 2 was seen right in the game: BF2_DX_CTXOLDTARGET=1 leaves drawThreadStateKeepTargets out (the fault of the black ground);
// BF2_DX_CTXDELAY=<slots, hexadecimal> lets the lists of these slots start 5 ms late (4 = the final colour of the ground), so that a list that starts late can be tried at any place.
static bool oldTargets() { static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXOLDTARGET"); return e && e[0] == '1'; }(); return on; }

static bool handOver(const DrawList& list, unsigned slot, bool world, bool placeLater)
{
    namespace mt = ::dice::hfe::mt;
    const auto openStart = std::chrono::steady_clock::now();
    IDirect3DDevice9* const device = static_cast<RendDX9Base*>(g_rendererBase)->device;
    // The context copies the targets of the owner's device, but a target change waits in the state manager until the next draw or clear of this thread. Without this, a list that starts right after
    // a pass with a target of its own draws into the target of that pass: the terrain of a night map plays on this thread, so all objects went into the lamp light texture and stayed black on the screen.
    flushRenderTargetsSeam();
    void* const context = ::bf2gfx11::contextOpen(device, slot, world, mt::value(mt::DrawContexts) >= 3, placeLater);
    if (!context)
    {
        if (ctxLog()) { ++g_owner.calls; ++g_owner.refused; g_owner.openMs += msSince(openStart); }
        return false;
    }
    Worker* slotWorker = g_worker[slot];
    if (!slotWorker)
    {
        slotWorker = new Worker;
        slotWorker->slot = slot;
        if (!poolThreads())
        {
            slotWorker->thread = std::thread(run, slotWorker);
            slotWorker->thread.detach();
        }
        g_worker[slot] = slotWorker;
    }
    Worker& w = *slotWorker;
    std::shared_ptr<const void> shared = ::dice::hfe::geom::enhancedTexturesValuesNow();      // the values of the list before go at the end, not under the lock
    {
        std::lock_guard<std::mutex> lock(w.mutex);
        w.context = context;
        w.state = drawThreadStateCaptureOwn(w.views);
        if (!oldTargets()) drawThreadStateKeepTargets(w.state);
        stateManagerSnapshotRenderStates(w.states);
        if (world) RaConstantsImage::snapshot(w.constants); else w.constants.clear();
        w.shared.swap(shared);
        w.list = &list;
        w.frame = g_frame;
        w.busy = true;
        g_busyWorkers.fetch_add(1, std::memory_order_acq_rel);
    }
    if (poolThreads()) poolPost(&w); else w.posted.notify();
    if (ctxLog()) { ++g_owner.calls; ++g_owner.opened; g_owner.openMs += msSince(openStart); }
    return true;
}

void playListWait(unsigned slot)
{
    if (slot >= kSlots || !g_worker[slot]) return;
    Worker* const w = g_worker[slot];
    const auto waitStart = std::chrono::steady_clock::now();
    waitForWorker(*w);
    if (ctxLog()) g_owner.waitMs += msSince(waitStart);
}

bool playListSlotIdle(unsigned slot)
{
    namespace mt = ::dice::hfe::mt;
    if (slot >= kSlots || mt::value(mt::DrawContexts) < 3 || mt::value(mt::Render) < 4 || !::bf2gfx11::active()) return false;
    if (!roomForList()) return false;
    Worker* const w = g_worker[slot];
    if (!w) return true;
    std::lock_guard<std::mutex> lock(w->mutex);
    return !w->busy;
}

// [CHOSEN, not recovered] BF2_DX_CTXHUDLATE=1 (drawContexts 3, off by default): the HUD context (slot 15) is not waited for at the end of the frame. Present is queued behind its
// place; the draw thread waits for it when it plays the HUD again (playListWait(15)), before the hud job fills the same deferred list (hudJobWait), and at Reset.
namespace {
bool hudLate()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXHUDLATE"); return e && e[0] == '1'; }();
    return on && ::dice::hfe::mt::value(::dice::hfe::mt::DrawContexts) >= 3;
}
}

void hudJobWait()
{
    if (hudLate() || (lateMask() & 0x8000u)) playListWait(15);
}

void playListsBeginFrame(unsigned frame, bool ring)
{
    g_frame = frame;
    g_worldLate = frame && ring && lateMask() ? renderQueuesLateSlots() : 0u;
}

unsigned playListsWorldLate() { return g_worldLate; }

void playListsJoinShadows()
{
    if (!lateMask()) { playListsJoin(); return; }
    playListWait(0);
    if (g_rendererBase) ::bf2gfx11::contextJoinKeep(static_cast<RendDX9Base*>(g_rendererBase)->device, ~1u, false);
}

void playListsReleaseDraw()
{
    ::dice::hfe::mt::setDrawPhase(3);       // this thread has left them; contexts may still record
    if (lateMask() && g_frame)
    {
        std::lock_guard<std::mutex> lock(g_releaseLock);
        if (busyWorkers()) { g_releaseLeft = true; return; }
    }
    ::dice::hfe::mt::setDrawInFlight(false);
}

void playListsNextDraw()
{
    if (!lateMask()) return;
    std::lock_guard<std::mutex> lock(g_releaseLock);
    g_releaseLeft = false;
}

void playListsWaitOlder(unsigned frame)
{
    if (!lateMask()) return;
    const ::dice::hfe::mt::WaitScope waitScope("contexts of the draw before");     // [TEMP] BF2_STAGETIMES
    for (unsigned slot = 0; slot < kSlots; ++slot)
    {
        Worker* const w = g_worker[slot];
        if (!w) continue;
        std::unique_lock<std::mutex> lock(w->mutex);
        if (w->busy && w->frame != frame)
            w->finished.wait(lock, ownerSpinUs(), [w, frame] { return !w->busy || w->frame == frame; });
    }
}

void playListsJoinAll()
{
    for (unsigned slot = 0; slot < kSlots; ++slot)
    {
        Worker* const w = g_worker[slot];
        if (!w) continue;
        waitForWorker(*w);
    }
    if (g_rendererBase && ::bf2gfx11::active()) ::bf2gfx11::contextJoin(static_cast<RendDX9Base*>(g_rendererBase)->device);
}

void playListsWaitWorld()
{
    for (unsigned slot = 0; slot < kSlots; ++slot)
        if (slot != 15u)
            playListWait(slot);
}

void playListsJoin()
{
    const auto joinStart = std::chrono::steady_clock::now();
    // What may go on recording: the HUD (BF2_DX_CTXHUDLATE), and with BF2_DX_CTXFRAMELATE the lists of an overlapped frame. A slot that an earlier frame left recording and this frame did not
    // use again is waited for: its list and the values of its frame are written again for the frame after this one.
    const unsigned late = (hudLate() ? 0x8000u : 0u) | (g_frame ? lateMask() | g_worldLate : 0u);
    if (helpMode() & 2u)
    {
        static std::vector<double> s_mine;
        while (Worker* const w = poolTakeNeeded())
        {
            playOne(w, s_mine, true);
            if (ctxLog()) ++g_owner.helped;
        }
    }
    for (unsigned slot = 0; slot < kSlots; ++slot)
    {
        Worker* const w = g_worker[slot];
        if (!w)
            continue;
        if ((late >> slot & 1u) && (w->frame == g_frame || !lateMask()))
            continue;
        waitForWorker(*w);
    }
    if (g_rendererBase)
    {
        if (late) ::bf2gfx11::contextJoinKeep(static_cast<RendDX9Base*>(g_rendererBase)->device, late, lateMask() != 0);
        else ::bf2gfx11::contextJoin(static_cast<RendDX9Base*>(g_rendererBase)->device);
    }
    if (ctxLog())
    {
        g_owner.joinMs += msSince(joinStart);
        if (++g_owner.frames % 300 == 0)
        {
            const double f = 300.0;
            std::fprintf(stderr, "[ctx] owner per frame: %.2f list calls (%.2f opened, %.2f refused by the layer, %.2f below CTXMIN, %.2f over CTXMAX, %.2f switch off); open+hand-over %.3f ms, waits for a slot %.3f ms, join at frame end %.3f ms, %.2f lists recorded by this thread there\n",
                         g_owner.calls / f, g_owner.opened / f, g_owner.refused / f, g_owner.plainMin / f, g_owner.plainBusy / f, g_owner.plainOff / f,
                         g_owner.openMs / f, g_owner.waitMs / f, g_owner.joinMs / f, g_owner.helped / f);
            g_owner = OwnerStats();
            g_owner.frames = 300;
        }
    }
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#else

namespace dice {
namespace hfe {
namespace dx9rend {

void playList(const DrawList& list, unsigned, bool, unsigned) { list.play(); }
bool playListAhead(const DrawList&, unsigned) { return false; }
void playListPlace(unsigned) {}
void playListWait(unsigned) {}
bool playListSlotIdle(unsigned) { return false; }
void playListsJoin() {}
void playListsJoinAll() {}
void playListsWaitWorld() {}
void hudJobWait() {}
void playListsBeginFrame(unsigned, bool) {}
unsigned playListsWorldLate() { return 0; }
void playListsJoinShadows() {}
void playListsReleaseDraw() { ::dice::hfe::mt::setDrawInFlight(false); }
void playListsNextDraw() {}
void playListsWaitOlder(unsigned) {}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
