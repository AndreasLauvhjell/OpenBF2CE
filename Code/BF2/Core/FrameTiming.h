// Optional per-frame timing breakdown for the client.
//
// [CHOSEN, not recovered] OpenBF2 diagnostic; retail ships its Profiler as no-ops and has nothing
// like this.
//
// Measurement runs only while a user has asked for it. The environment variable BF2_FRAME_TIMING=1
// turns it on at startup (UserFrameTiming). BF2_FRAME_TIMING_LOG names the log file (default:
// frame-timing.log in the working directory). While nobody uses it every hook is one pointer test
// and one flag test. The dedicated image and non-Windows builds compile every hook to nothing.
// setUser, the other users and snapshot() are for on-screen overlays, which this tree does not have.
//
// BF2.exe and RendDX9.dll are separate images, so each has its own copy of the inline statics
// below. The first image that calls table() allocates the shared table and publishes its address
// in the process environment (BF2_FRAME_TIMING_TABLE); the other image picks it up from there.
//
// The engine main loop calls lap() between its stages, so the lap sections add up to the real
// frame interval. RendDX9 adds nested measurements (Present, GPU fence wait, draw calls) that are
// part of the Render lap.

#ifndef CORE_FRAMETIMING_H
#define CORE_FRAMETIMING_H

#if !DEDICATED && defined(_WIN32)
#  define BF2_FRAME_TIMING_ENABLED 1
#else
#  define BF2_FRAME_TIMING_ENABLED 0
#endif

#include "DetailLog.h"    // [TEMP] 004
#include "Mt/MtSwitches.h" // 005 render 4: onOverlappedDrawThread

#if BF2_FRAME_TIMING_ENABLED
#  include <windows.h>     // include sites already have it; QueryPerformanceCounter, environment
#  include <cstdio>
#  include <cstdlib>
#  include <cstring>
#  include "TempLog.h"     // [TEMP] HUD cost probe line obeys openbf2.debug.log
#endif

namespace dice {
namespace hfe {
namespace frametiming {

// Main-loop stages in the order BF2Engine::mainLoop runs them.
enum Section
{
    SecOutside = 0,     // between two mainLoop calls: the Windows message pump
    SecSetup,           // idle sleep, shutdown checks, demo begin
    SecLockFps,         // the game.lockFps busy-wait
    SecInput,           // clocks, tick calculation, input, movie queue
    SecMenu,            // main menu / movie drawing
    SecSoundHud,        // sound update and HUD information layer
    SecSimulation,      // game->update (fixed 30 Hz ticks)
    SecPython,          // python host update
    SecWorld,           // frame events, object grid, ragdolls, object/player frame updates
    SecRender,          // BF2Render beforeFrame + render (scene, HUD, Present, GPU fence)
    SecConsole,         // console, queued commands, file monitor, debug counters, status
    SecFrameEnd,        // dedicated limiter (unused on the client), arena, demo end
    SecLapCount,

    // Nested inside SecRender: Renderer::renderFrame in RendDX9, split with renderLap() into
    // consecutive stages in this order. They add up to the renderFrame time; the rest of the
    // SecRender lap is engine-side BF2Render work (reported as "eng").
    SecRUpdate = SecLapCount,   // frame setup and per-frame updates (wind, sky, weather, lights,
                                //   particles, decals, HUD prep), and the tail after the fence
    SecRCull,           // ObjectDrawer view/time passes in the fog block (object visibility)
    SecRShadows,        // light frame prep and LightManager::renderShadowMaps
    SecRObjects,        // frame clear, shader constants, ObjectDrawer draw-list pass
    SecROpaque,         // z-only, terrain, overgrowth, world queues, undergrowth, roads, sky
    SecRTransparent,    // fog pass, transparency, decals, water, particles, weather
    SecRFirstPerson,    // first-person queues (weapon, hands)
    SecRNametags,       // NametagManager draw
    SecRHudPaint,       // BF2HudManager paint (the in-game HUD; Flash is only the menu)
    SecRFrameEvents,    // debug-graph samples and the per-frame ECPhysics/ECCore/6000 event posts,
                        //   whose handlers run inline (menu and debug-text drawing hang off them)
    SecRHud,            // the rest up to endScene: frame-rate stats, debug overlays, console,
                        //   particle end-frame, endScene
    SecPresent,         // Present
    SecGpuFence,        // the GPU-throttle fence wait

    // Nested inside SecSimulation: GameClient::update split with simLap() (and simAdd() for the
    // prediction replays, which run inside receive). They add up to the client's game->update time.
    SecSimFirst,
    SecSPlayer = SecSimFirst,   // local Player::update, prediction setting, before receive
    SecSReceive,        // receive: packet decode and ghost updates (replays excluded)
    SecSReplay,         // prediction replays: handleControlObjectState re-simulating the local vehicle
    SecSEvents,         // stepWorld: events, triggers, gameLogic, remote players' weapon/sprint state
    SecSObjects,        // sampleLocalInput + objectManager->updateObjects (every object's handleUpdate)
    SecSPhysics,        // local vehicle mobile physics + physicsNodeManager->update
    SecSRemote,         // predictRemoteObjects + yaw stabilisation
    SecSCollision,      // updateWorldCollision
    SecSLocalPred,      // stepLocalPrediction + physics/response post-frame
    SecSSound,          // the sound update on the last step
    SecSSend,           // channel state, jitter summary, votes, transmit, net graph

    // Nested inside SecSEvents: the start of GameClient::stepWorld, each part measured with a
    // Scope. SecERemote is the whole remote-player loop and includes SecEFire.
    SecEventsFirst,
    SecEEvents = SecEventsFirst,   // eventManager->processEvents
    SecETriggers,       // updateTriggerManager
    SecEGameLogic,      // gameLogic->update
    SecERemote,         // the remote-player loop: reload, sprint and fire state onto their vehicles
    SecEFire,           // sendFireMessages inside that loop
    SecESort,           // getPlayersSortedByScore, the list the loop walks (inside SecERemote)
    SecEReload,         // the reload messages (10) inside the loop
    SecESprint,         // the sprint messages (41/42) inside the loop
    SecCount
};

// Per-frame counts that go with the debug breakdowns.
enum Counter
{
    CntVehiclePlayers = 0,  // players in a ghosted vehicle visited by the remote-player loop
    CntFireMessages,        // sendFireMessages calls from that loop
    CntReloadMessages,      // reload messages (10) from that loop
    CntSprintMessages,      // sprint messages (41/42) from that loop
    CntCount
};

// Who asked for measurement. Measurement runs while at least one bit is set.
enum User
{
    UserPerfGraph   = 1,    // openbf2.stats.perf
    UserFrameTiming = 2,    // openbf2.stats.frame (also writes the log)
    UserDebugEvents = 8     // openbf2.debug.stats.frame.sevent (also writes the log)
};

// The users that write the frame-timing log.
const unsigned kLogUsers = UserFrameTiming | UserDebugEvents;

// Averages of the last finished report interval (about two seconds), for on-screen display.
struct Snapshot
{
    bool     valid;
    double   fps;
    double   frameMs;       // average frame time
    double   maxFrameMs;    // worst single frame
    double   gameMs;        // simulation + python + world
    double   renderMs;      // the whole render lap, Present and fence included
    double   capWaitMs;     // game.lockFps busy-wait
    double   presentMs;
    double   fenceMs;       // GPU-throttle fence wait
    double   engRenderMs;   // the part of the render lap outside Renderer::renderFrame
    double   sectionMs[SecCount];   // every section, ms per frame
    double   perFrame[CntCount];    // every counter, per frame
    unsigned drawCalls;
    unsigned long long primitives;
};

// [TEMP] [CHOSEN, not recovered] HUD cost probe (thread "HUD render cost"): extra timers and
// counters inside hudpnt and hudrst, written as a second "[TEMP hud]" line per report interval
// while openbf2.debug.log is on. [RETIRE-WHEN: hud-perf-measured] test tree only, never committed.
enum Probe
{
    // timers (ticks, reported as ms per frame)
    PrQdFlushTime = 0,  // QuadDrawer::flush with a non-empty batch: lock, copy, effect, draw
    PrMemePaint,        // Ref2System::paint as a whole (the Meme HUD tree, flushes included)
    PrOverlayQueue,     // BF2.exe drawDiagnosticOverlays: building and queueing the openbf2.stats text
    PrDebugTextDraw,    // DebugTextWriterManager::draw before EndScene (all queued debug text)
    PrDebugRenderer,    // AI debug-draw event + DebugRenderer::flush
    PrParticleEnd,      // ParticleSystemManager end-frame
    PrDeviceEndScene,   // IDirect3DDevice9::EndScene itself
    PrStatOverlays,     // the renderer's own statistics/frame-time/culling/state overlays
    PrTimerCount,
    // counters (reported per frame)
    PrQdSubmit = PrTimerCount,  // quads submitted to the QuadDrawer
    PrQdVerts,          // vertices drawn by QuadDrawer flushes
    PrQdDraws,          // QuadDrawer flushes that drew
    PrQdFlushTex,       // ... caused by a texture change in submit
    PrQdFlushTex2,      // ... caused by a second-layer texture change
    PrQdFlushState,     // ... caused by a blend/alpha/depth key change
    PrQdFlushFull,      // ... caused by a full batch
    PrQdFlushOther,     // ... called from outside submit (endPaint and other owners)
    PrQdClipped,        // submits that took the clipping path
    PrFontLines,        // Font::Ported text draws (one discard lock + effect each)
    PrDebugTextLines,   // lines queued in DebugTextWriters when their manager draws
    // [TEMP] render probe (phase 2+3): timers
    PrOdQueryGrid,      // ObjectDrawer grid/frustum queries (updateVisible + draw)
    PrOdSort,           // ObjectDrawer set sorts
    PrOdOccluders,      // ObjectDrawer occluder build + occlusion cull
    PrOdDistance,       // ObjectDrawer visual distance updates
    PrOdDrawObjects,    // ObjectDrawer per-object draw submission (into the render queues)
    PrRaBegin,          // RaShader::begin: technique, Begin, global parameters
    PrRaBeginPass,      // RaShader::beginPass (D3DX pass state + shaders)
    PrRaApplyTemplate,  // RaShader::applyTemplateParameters
    PrRaApplyInstance,  // RaShader::applyInstanceParameters
    PrRaPreDraw,        // state manager pre-draw apply in RaShader::draw
    PrRaDip,            // the device DrawIndexedPrimitive in RaShader::draw
    PrRaEnd,            // RaShader::endPass + end
    PrMatStreams,       // material stream binding (materialApplyStreams)
    PrOtherDraw,        // renderer DrawPrimitive/DrawIndexedPrimitive wrappers (non-Ra draws)
    // [TEMP] render probe: counters
    PrOdQueried,        // objects returned by the grid queries
    PrOdDrawn,          // objects submitted by the draw loops
    PrRaBegins,         // shader switches
    PrRaPasses,         // passes begun
    PrRaDraws,          // Ra draws issued
    PrRaParams,         // effect parameters applied (D3DX Set* calls)
    PrMatStreamsCount,  // material stream binds
    // [TEMP] section split probe (sub-laps inside update/shadows/objects/opaque)
    PrUpSky, PrUpWeather, PrUpUndergrowth, PrUpLights, PrUpParticles, PrUpDecals, PrUpHudPrep,
    PrUpEnvPost,
    PrShPrepare, PrShSelector, PrShMaps,
    PrObClear, PrObParticles, PrObConstants, PrObDeferred,
    PrOpZOnly, PrOpTerrainBegin, PrOpHemi, PrOpOvergrowth, PrOpWorldQueues, PrOpUndergrowth,
    PrOpTerrainEnd, PrOpRoads, PrOpSky,
    PrVoipUpdate,       // [TEMP] BF2VoipClient::updateClient per frame (main loop)
    PrPunkBuster,       // [TEMP] PunkBuster client/server event pump per frame (main loop)
    // [TEMP] mesh draw probe (static-mesh cache plan, stage 1)
    PrMeshStatic, PrMeshBundled, PrMeshSkinned,          // ticks in each mesh type's draw slot
    PrSmLod, PrSmParams, PrSmLights, PrSmMaterials,       // ticks inside StaticMesh::drawVanilla
    PrMeshStaticCount, PrMeshBundledCount, PrMeshSkinnedCount,
    PrSmStill, PrSmSameLights, PrSmStillSameLights,       // counts: unchanged transform / light list
    // [TEMP] split probe 2: shadow maps, particle update, HUD prep, nametags
    PrShDirCandidates, PrShDirRecords, PrShDirFollowers, PrShDirMap, PrShPoint, PrShSpot,
    PrShFinalize,
    PrShCandidateCount, PrShRecordCount,                  // counts: directional candidates / records
    PrPsHousekeep, PrPsPrepare, PrPsNsa, PrPsParticles, PrPsMesh, PrPsTrail,
    PrPsInstanceCount,                                    // count: instances in the ten buckets
    PrHpLayout, PrHpMap, PrHpAmmo, PrHpVehicle, PrHpRef2, PrHpChat, PrHpModes, PrHpNotify,
    PrNtUpdate, PrNtPlayers, PrNtOrders, PrNtObjects,
    PrNtItemCount,                                        // count: nametag items in the manager
    // [TEMP] split probe 3: directional shadow sub-steps, NametagManager::update per step
    PrShSetup, PrShRecordLoop, PrShChildren, PrShSubmit, PrShAttach, PrShOvergrowth,
    PrShChildCount, PrShFollowerCount, PrShOccluderDraws,  // counts
    PrNtPre, PrNtPosition, PrNtView, PrNtFade, PrNtProject, PrNtSeats, PrNtText,
    PrNtShownCount, PrNtRebuildCount,                     // counts
    PrProbeCount
};

#if BF2_FRAME_TIMING_ENABLED

// [TEMP] 004: work charged to a render stage or a probe lap (per report interval).
struct Work
{
    unsigned long long draws, prims, states;
};

struct Table
{
    Work        total;                  // [TEMP] 004: running counts since the interval start
    Work        renderMark, lapMark;    // [TEMP] 004: counts at the last render lap / probe lap
    Work        renderWork[SecCount];   // [TEMP] 004
    Work        lapWork[PrProbeCount];  // [TEMP] 004
    long long   frameMark[SecCount];    // [TEMP] 004: accum at the end of the previous frame
    unsigned long long frameDraws;      // [TEMP] 004: draws at the end of the previous frame
    long long   probe[PrProbeCount];    // [TEMP] HUD cost probe, see enum Probe
    unsigned    reportSeq;              // [TEMP] HUD cost probe: report intervals finished
    long long   subLast;                // [TEMP] section split probe: last sub-lap mark
    long long   frequency;
    long long   lastLap;
    long long   lastReport;
    long long   frameStart;
    long long   renderLast;
    long long   simLast;        // GameClient::update stopwatch
    long long   simCarry;       // time simAdd charged inside the running simLap
    long long   accum[SecCount];
    unsigned long long counts[CntCount];
    long long   maxFrame;
    unsigned    frames;
    unsigned    drawCalls;
    unsigned long long primitives;
    unsigned    users;      // User bits; zero means every hook returns at once
    bool        logTried;   // the log file was opened (or the attempt failed) once
    std::FILE*  log;
    Snapshot    snapshot;
    // [TEMP] 004L: one record per frame (BF2_FRAMES_LOG). Six floats: seconds since the first record, frame ms,
    // work ms (frame minus the lockFps wait), present ms, GPU fence ms, input-to-present ms.
    enum { kFrameBuffer = 4096, kFrameFloats = 6 };
    long long   inputStamp;     // end of the input section of the running frame
    long long   presentStamp;   // return of Present of the running frame
    volatile long drawLatencyUs;  // [TEMP] input-to-present of the newest frame the overlapped draw thread presented
    long long   recFirst;       // time of the first record, zero before it
    unsigned    recCount;       // records waiting in recBuf
    bool        recTried;
    std::FILE*  recFile;
    float       recBuf[kFrameBuffer * kFrameFloats];
    unsigned long owner;        // the thread that closes the frames; it alone writes while a parallel region runs
};

inline long long now()
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

// Clears the running interval and restarts every stopwatch from now.
inline void restartInterval(Table* t)
{
    for (int i = 0; i < SecCount; ++i)
        t->accum[i] = 0;
    for (int i = 0; i < CntCount; ++i)
        t->counts[i] = 0;
    for (int i = 0; i < PrProbeCount; ++i)   // [TEMP] HUD cost probe
        t->probe[i] = 0;
    t->maxFrame   = 0;
    t->frames     = 0;
    t->drawCalls  = 0;
    t->primitives = 0;
    std::memset(t->renderWork, 0, sizeof(t->renderWork));   // [TEMP] 004
    std::memset(t->lapWork, 0, sizeof(t->lapWork));
    std::memset(&t->total, 0, sizeof(t->total));
    std::memset(&t->renderMark, 0, sizeof(t->renderMark));
    std::memset(&t->lapMark, 0, sizeof(t->lapMark));
    std::memset(t->frameMark, 0, sizeof(t->frameMark));   // [TEMP] 004
    t->frameDraws = 0;
    const long long n = now();
    t->lastLap    = n;
    t->lastReport = n;
    t->frameStart = n;
    t->renderLast = n;
    t->simLast    = n;
    t->simCarry   = 0;
}

// Opens the log once and writes its column header.
inline void openLog(Table* t)
{
    if (t->logTried)
        return;
    t->logTried = true;

    char path[512];
    const DWORD n = GetEnvironmentVariableA("BF2_FRAME_TIMING_LOG", path, sizeof(path));
    if (n == 0 || n >= sizeof(path))
        std::strcpy(path, "frame-timing.log");
    t->log = std::fopen(path, "w");
    // Confirmation on stderr (the start bats capture it), so a run without a timing log shows
    // where it tried to write.
    std::fprintf(stderr, "[frame-timing] log %s: %s\n", t->log ? "open" : "FAILED to open", path);
    std::fflush(stderr);
    if (t->log)
    {
        std::fprintf(t->log,
            "# BF2 frame timing. Each line averages one report interval; times are ms per frame.\n"
            "# The lap columns (outside..end) add up to the frame time. The second block splits\n"
            "# render: eng (engine-side BF2Render) + update..fence add up to render. The third block\n"
            "# splits the client sim (game->update): splayr..ssend add up to sim. The fourth block\n"
            "# splits sevent: eevent..eremote (eremote includes efire, esort, ereload, esprint);\n"
            "# vplayr, firemsg, reload and sprint are counts per frame.\n"
            "# draws/prims are per frame.\n"
            "#  secs frames    fps  frame    max | outside  setup lockfps  input   menu sndhud"
            "    sim python  world render console    end |    eng update   cull shadow objdrw"
            " opaque transp 1stpers  ntags hudpnt frmevt hudrst present  fence |"
            " splayr  srecv sreplay sevent  sobj  sphys sremote scoll slpred ssound  ssend |"
            " eevent etrigr egamel eremote  efire  esort ereload esprint vplayr firemsg reload sprint |"
            "  draws    prims\n");
        std::fflush(t->log);
    }
}

// [TEMP] 004L: opens the per-frame file once. Without BF2_FRAMES_LOG nothing is written.
// File: 24 byte header (4 bytes "BF2F", uint32 version 1, uint32 floats per record, uint32 zero, double wall
// seconds of the first record), then records of kFrameFloats floats.
inline void openFrames(Table* t)
{
    if (t->recTried)
        return;
    t->recTried = true;
    char path[512];
    const DWORD n = GetEnvironmentVariableA("BF2_FRAMES_LOG", path, sizeof(path));
    if (n == 0 || n >= sizeof(path))
        return;
    t->recFile = std::fopen(path, "wb");
    if (!t->recFile)
        return;
    const unsigned header[4] = { 0x46324642u /* "BF2F" */, 1u, static_cast<unsigned>(Table::kFrameFloats), 0u };
    const double wall = ::dice::hfe::detaillog::wallSeconds();
    std::fwrite(header, sizeof(header), 1, t->recFile);
    std::fwrite(&wall, sizeof(wall), 1, t->recFile);
    std::fflush(t->recFile);
}

inline void flushFrames(Table* t)
{
    if (t->recFile && t->recCount)
    {
        std::fwrite(t->recBuf, sizeof(float) * Table::kFrameFloats, t->recCount, t->recFile);
        std::fflush(t->recFile);
    }
    t->recCount = 0;
}

// Called by endFrame before the section marks move on, so the section deltas are this frame's.
inline void recordFrame(Table* t, long long n, long long frame)
{
    if (!t->recTried)
        openFrames(t);
    if (!t->recFile)
        return;
    if (t->recFirst == 0)
        t->recFirst = n - frame;
    const double toMs = 1000.0 / static_cast<double>(t->frequency);
    float* r = t->recBuf + t->recCount * Table::kFrameFloats;
    r[0] = static_cast<float>(static_cast<double>(n - t->recFirst) / static_cast<double>(t->frequency));
    r[1] = static_cast<float>(static_cast<double>(frame) * toMs);
    r[2] = static_cast<float>(static_cast<double>(frame - (t->accum[SecLockFps] - t->frameMark[SecLockFps])) * toMs);
    r[3] = static_cast<float>(static_cast<double>(t->accum[SecPresent] - t->frameMark[SecPresent]) * toMs);
    r[4] = static_cast<float>(static_cast<double>(t->accum[SecGpuFence] - t->frameMark[SecGpuFence]) * toMs);
    const long long latency = t->presentStamp - t->inputStamp;
    r[5] = latency > 0 ? static_cast<float>(static_cast<double>(latency) * toMs) : 0.0f;
    // [TEMP] With the overlapped draw the main thread does not present: take the time the draw thread measured. It
    // belongs to the frame before this one. A stamp taken at the post would miss the whole draw.
    const long drawUs = InterlockedExchange(&t->drawLatencyUs, 0);
    if (drawUs > 0)
        r[5] = static_cast<float>(drawUs) * 0.001f;
    if (++t->recCount == static_cast<unsigned>(Table::kFrameBuffer))
        flushFrames(t);
}

// The shared table. Null only if the allocation failed.
inline Table* table()
{
    static bool   s_initialized = false;
    static Table* s_table       = 0;
    if (s_initialized)
        return s_table;
    s_initialized = true;

    char value[64];
    DWORD n = GetEnvironmentVariableA("BF2_FRAME_TIMING_TABLE", value, sizeof(value));
    if (n > 0 && n < sizeof(value))
    {
        void* published = 0;
        if (std::sscanf(value, "%p", &published) == 1 && published)
        {
            s_table = static_cast<Table*>(published);
            return s_table;
        }
    }

    // First image to get here owns the table. It lives until process exit.
    Table* t = static_cast<Table*>(std::calloc(1, sizeof(Table)));
    if (!t)
        return 0;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    t->frequency = f.QuadPart;
    restartInterval(t);

    n = GetEnvironmentVariableA("BF2_FRAME_TIMING", value, sizeof(value));
    if (n > 0 && n < sizeof(value) && value[0] != '0')
    {
        t->users = UserFrameTiming;
        openLog(t);
    }

    std::sprintf(value, "%p", static_cast<void*>(t));
    SetEnvironmentVariableA("BF2_FRAME_TIMING_TABLE", value);
    s_table = t;
    return s_table;
}

// [TEMP] Set by the draw thread for the length of a draw: its calls are not measured, and the answer must cost nothing there.
inline bool& quietThread()                  { static thread_local bool quiet = false; return quiet; }

// The table while measurement is running, otherwise null.
inline Table* activeTable()
{
    if (quietThread())
        return 0;
    Table* t = table();
    if (t && t->users && (::dice::hfe::mt::onOverlappedDrawThread() || ::dice::hfe::mt::onHudJob()
        || (::dice::hfe::mt::inParallelRegion() && GetCurrentThreadId() != t->owner)))     // openbf2.mt.listJob: a region of another thread may run at any time
        return 0;       // 005 render 4: the render thread does not write the table the game thread writes at the same time
    return (t && t->users) ? t : 0;
}

// Turns one user's request on or off. Starting from idle restarts the interval, so the first
// report does not include the idle time; switching openbf2.stats.frame on opens the log.
inline void setUser(User user, bool on)
{
    Table* t = table();
    if (!t)
        return;
    const unsigned before = t->users;
    t->users = on ? (before | user) : (before & ~static_cast<unsigned>(user));
    if (!before && t->users)
    {
        restartInterval(t);
        t->snapshot.valid = false;
    }
    if (on && (user & kLogUsers))
        openLog(t);
}

inline bool hasUser(User user)
{
    Table* t = table();
    return t && (t->users & user) != 0;
}

// Charges the time since the previous lap to the given main-loop section.
inline void lap(Section section)
{
    Table* t = activeTable();
    if (!t)
        return;
    const long long n = now();
    t->accum[section] += n - t->lastLap;
    if (::dice::hfe::mt::tracing())     // [TEMP] Core/Mt/JobTrace.h
    {
        static const char* const names[] = { "outside", "setup", "lockFps", "input", "menu", "sound+HUD", "sim", "python", "world", "render", "console", "frame end" };
        if (section < SecLapCount)
            ::dice::hfe::mt::traceEnding(names[section], static_cast<long long>(static_cast<double>(n - t->lastLap) * 1.0e9 / static_cast<double>(t->frequency)));
    }
    t->lastLap = n;
    if (section == SecInput)        // [TEMP] 004L input-to-present
        t->inputStamp = n;
}

// Starts the renderFrame stopwatch (RendDX9).
inline void renderBegin()
{
    Table* t = activeTable();
    if (t)
    {
        t->renderLast = now();
        t->renderMark = t->total;       // [TEMP] 004
    }
}

// [TEMP] 004: names the stage or pass that just ended, for the captured frame (Core/DetailLog.h).
inline void markStage(int section)
{
    static const char* const names[] = { "update", "cull", "shadow", "objdrw", "opaque", "transp",
        "1stpers", "ntags", "hudpnt", "frmevt", "hudrst", "present", "fence" };
    if (section >= SecRUpdate && section <= SecGpuFence)
        ::dice::hfe::detaillog::mark(names[section - SecRUpdate]);
}

inline void markPass(int probe)
{
    static const char* const names[] = { "up.sky", "up.weather", "up.ugUpd", "up.lights", "up.particles",
        "up.decals", "up.hudPrep", "up.envPost", "sh.prepare", "sh.selector", "sh.maps", "ob.clear",
        "ob.partBegin", "ob.consts", "ob.deferred", "op.zonly", "op.terrBegin", "op.hemi", "op.overgrowth",
        "op.worldQueues", "op.undergrowth", "op.terrEnd", "op.roads", "op.sky" };
    if (probe >= PrUpSky && probe <= PrOpSky)
        ::dice::hfe::detaillog::mark(names[probe - PrUpSky]);
}

// [TEMP] 004: adds what was drawn and requested since `mark` to `into`, and moves the mark.
inline void chargeWork(Table* t, Work& into, Work& mark)
{
    into.draws  += t->total.draws - mark.draws;
    into.prims  += t->total.prims - mark.prims;
    into.states += t->total.states - mark.states;
    mark = t->total;
}

// [TEMP] Input-to-present with the overlapped draw (openbf2.mt.render 4 and up). The game thread reads the input stamp
// when it posts the draw job; the draw thread hands it back after Present.
inline long long currentInputStamp()
{
    Table* t = activeTable();
    return t ? t->inputStamp : 0;
}

inline long long& drawInputStamp()
{
    static thread_local long long stamp = 0;
    return stamp;
}

// Does nothing on a thread without a stamp, so the game thread's own Present is not counted twice.
inline void drawPresented()
{
    const long long stamp = drawInputStamp();
    Table* t = table();
    if (!stamp || !t || !t->users)
        return;
    drawInputStamp() = 0;
    const long long us = (now() - stamp) * 1000000 / t->frequency;
    InterlockedExchange(&t->drawLatencyUs, static_cast<long>(us));
}

// Charges the time since the previous render lap to the given nested render section.
inline void renderLap(Section section)
{
    Table* t = activeTable();
    if (!t)
        return;
    const long long n = now();
    t->accum[section] += n - t->renderLast;
    t->renderLast = n;
    if (section == SecPresent)      // [TEMP] 004L input-to-present
        t->presentStamp = n;
    chargeWork(t, t->renderWork[section], t->renderMark);   // [TEMP] 004
    markStage(section);                                     // [TEMP] 004
}

// Starts the GameClient::update stopwatch.
inline void simBegin()
{
    Table* t = activeTable();
    if (t)
    {
        t->simLast  = now();
        t->simCarry = 0;
    }
}

// Charges the time since the previous sim lap, minus what simAdd charged meanwhile, to section.
inline void simLap(Section section)
{
    Table* t = activeTable();
    if (!t)
        return;
    const long long n = now();
    t->accum[section] += n - t->simLast - t->simCarry;
    t->simLast  = n;
    t->simCarry = 0;
}

// Charges an inner measurement (start = now() before it) to section and takes it out of the
// running sim lap.
inline void simAdd(Section section, long long start)
{
    Table* t = activeTable();
    if (!t || !start)
        return;
    const long long d = now() - start;
    t->accum[section] += d;
    t->simCarry       += d;
}

// Charges an inner measurement (start = simStart() before it) to section without taking it out of
// the running sim lap: for sections nested inside another measured one.
inline void addNested(Section section, long long start)
{
    Table* t = activeTable();
    if (!t || !start)
        return;
    t->accum[section] += now() - start;
}

// now() while measurement runs, else 0 (pair with simAdd or addNested).
inline long long simStart()
{
    return activeTable() ? now() : 0;
}

// Closes one engine frame; publishes a snapshot (and a log line while openbf2.stats.frame is on)
// about every two seconds.
inline void endFrame()
{
    if (Table* const shared = table())
        shared->owner = GetCurrentThreadId();
    Table* t = activeTable();
    if (!t)
        return;
    const long long n = now();
    const long long frame = n - t->frameStart;
    t->frameStart = n;
    if (frame > t->maxFrame)
        t->maxFrame = frame;
    ++t->frames;

    // [TEMP] 004: a frame over 30 ms writes the time of every section inside it, in the order of the columns.
    if (t->log && (t->users & kLogUsers) && frame * 1000 > 30 * t->frequency)
    {
        std::fprintf(t->log, "[TEMP hitch] at %.3f frameMs %.1f draws %llu |",
                     ::dice::hfe::detaillog::wallSeconds(), static_cast<double>(frame) * 1000.0 / t->frequency,
                     t->total.draws - t->frameDraws);
        for (int i = 0; i < SecCount; ++i)
            std::fprintf(t->log, " %.3f", static_cast<double>(t->accum[i] - t->frameMark[i]) * 1000.0 / t->frequency);
        std::fprintf(t->log, "\n");
    }
    recordFrame(t, n, frame);       // [TEMP] 004L, before the marks move on
    for (int i = 0; i < SecCount; ++i)
        t->frameMark[i] = t->accum[i];
    t->frameDraws = t->total.draws;

    const long long span = n - t->lastReport;
    if (span < 2 * t->frequency || t->frames == 0)
        return;

    flushFrames(t);                 // [TEMP] 004L
    const double toMs = 1000.0 / static_cast<double>(t->frequency) / t->frames;
    const double secs = static_cast<double>(span) / static_cast<double>(t->frequency);
    double nested = 0.0;
    for (int i = SecLapCount; i < SecSimFirst; ++i)          // the render-nested sections only
        nested += static_cast<double>(t->accum[i]);
    {
        Snapshot& snap   = t->snapshot;
        snap.fps         = t->frames / secs;
        snap.frameMs     = secs * 1000.0 / t->frames;
        snap.maxFrameMs  = static_cast<double>(t->maxFrame) * 1000.0 / static_cast<double>(t->frequency);
        snap.gameMs      = static_cast<double>(t->accum[SecSimulation] + t->accum[SecPython]
                                               + t->accum[SecWorld]) * toMs;
        snap.renderMs    = static_cast<double>(t->accum[SecRender]) * toMs;
        snap.capWaitMs   = static_cast<double>(t->accum[SecLockFps]) * toMs;
        snap.presentMs   = static_cast<double>(t->accum[SecPresent]) * toMs;
        snap.fenceMs     = static_cast<double>(t->accum[SecGpuFence]) * toMs;
        snap.engRenderMs = (static_cast<double>(t->accum[SecRender]) - nested) * toMs;
        for (int i = 0; i < SecCount; ++i)
            snap.sectionMs[i] = static_cast<double>(t->accum[i]) * toMs;
        for (int i = 0; i < CntCount; ++i)
            snap.perFrame[i] = static_cast<double>(t->counts[i]) / t->frames;
        snap.drawCalls   = t->drawCalls / t->frames;
        snap.primitives  = t->primitives / t->frames;
        snap.valid       = true;
    }

    if (t->log && (t->users & kLogUsers))
    {
        double lapSum = 0.0;
        for (int i = 0; i < SecLapCount; ++i)
            lapSum += static_cast<double>(t->accum[i]);
        std::fprintf(t->log, "%7.2f %6u %6.1f %6.3f %6.3f |",
                     secs, t->frames, t->frames / secs, lapSum * toMs,
                     static_cast<double>(t->maxFrame) * 1000.0 / static_cast<double>(t->frequency));
        for (int i = 0; i < SecLapCount; ++i)
            std::fprintf(t->log, " %6.3f", static_cast<double>(t->accum[i]) * toMs);
        std::fprintf(t->log, " | %6.3f", (static_cast<double>(t->accum[SecRender]) - nested) * toMs);
        for (int i = SecLapCount; i < SecSimFirst; ++i)
            std::fprintf(t->log, " %6.3f", static_cast<double>(t->accum[i]) * toMs);
        std::fprintf(t->log, " |");
        for (int i = SecSimFirst; i < SecEventsFirst; ++i)
            std::fprintf(t->log, " %6.3f", static_cast<double>(t->accum[i]) * toMs);
        std::fprintf(t->log, " |");
        for (int i = SecEventsFirst; i < SecCount; ++i)
            std::fprintf(t->log, " %6.3f", static_cast<double>(t->accum[i]) * toMs);
        for (int i = 0; i < CntCount; ++i)
            std::fprintf(t->log, " %6.1f", static_cast<double>(t->counts[i]) / t->frames);
        std::fprintf(t->log, " | %6u %8llu\n",
                     t->drawCalls / t->frames,
                     t->primitives / t->frames);
        std::fflush(t->log);
    }

    // [TEMP] HUD cost probe line, under openbf2.debug.log (the BF2.exe copy of the switch).
    if (t->log && (t->users & UserFrameTiming) && templog::enabled())
    {
        const double perFrame = 1.0 / t->frames;
        std::fprintf(t->log,
            "[TEMP hud] qdFlushMs %.3f memeMs %.3f overlayQMs %.3f dbgTextMs %.3f dbgRendMs %.3f"
            " partEndMs %.3f endSceneMs %.3f statOvlMs %.3f | quads %.1f verts %.1f qdDraws %.2f"
            " (tex %.2f tex2 %.2f state %.2f full %.2f other %.2f) clipped %.1f fontLines %.1f"
            " dbgLines %.1f\n",
            t->probe[PrQdFlushTime] * toMs, t->probe[PrMemePaint] * toMs,
            t->probe[PrOverlayQueue] * toMs, t->probe[PrDebugTextDraw] * toMs,
            t->probe[PrDebugRenderer] * toMs, t->probe[PrParticleEnd] * toMs,
            t->probe[PrDeviceEndScene] * toMs, t->probe[PrStatOverlays] * toMs,
            t->probe[PrQdSubmit] * perFrame, t->probe[PrQdVerts] * perFrame,
            t->probe[PrQdDraws] * perFrame, t->probe[PrQdFlushTex] * perFrame,
            t->probe[PrQdFlushTex2] * perFrame, t->probe[PrQdFlushState] * perFrame,
            t->probe[PrQdFlushFull] * perFrame, t->probe[PrQdFlushOther] * perFrame,
            t->probe[PrQdClipped] * perFrame, t->probe[PrFontLines] * perFrame,
            t->probe[PrDebugTextLines] * perFrame);
        std::fprintf(t->log,
            "[TEMP rend] odQueryMs %.3f odSortMs %.3f odOccluderMs %.3f odDistanceMs %.3f"
            " odDrawObjMs %.3f | raBeginMs %.3f raPassMs %.3f raTemplMs %.3f raInstMs %.3f"
            " raPreDrawMs %.3f raDipMs %.3f raEndMs %.3f streamsMs %.3f otherDrawMs %.3f |"
            " queried %.1f drawnObjs %.1f begins %.1f passes %.1f raDraws %.1f params %.1f"
            " streams %.1f\n",
            t->probe[PrOdQueryGrid] * toMs, t->probe[PrOdSort] * toMs,
            t->probe[PrOdOccluders] * toMs, t->probe[PrOdDistance] * toMs,
            t->probe[PrOdDrawObjects] * toMs, t->probe[PrRaBegin] * toMs,
            t->probe[PrRaBeginPass] * toMs, t->probe[PrRaApplyTemplate] * toMs,
            t->probe[PrRaApplyInstance] * toMs, t->probe[PrRaPreDraw] * toMs,
            t->probe[PrRaDip] * toMs, t->probe[PrRaEnd] * toMs,
            t->probe[PrMatStreams] * toMs, t->probe[PrOtherDraw] * toMs,
            t->probe[PrOdQueried] * perFrame, t->probe[PrOdDrawn] * perFrame,
            t->probe[PrRaBegins] * perFrame, t->probe[PrRaPasses] * perFrame,
            t->probe[PrRaDraws] * perFrame, t->probe[PrRaParams] * perFrame,
            t->probe[PrMatStreamsCount] * perFrame);
        std::fprintf(t->log,
            "[TEMP split] up: sky %.3f weather %.3f ugUpd %.3f lights %.3f particles %.3f decals %.3f"
            " hudPrep %.3f envPost %.3f | sh: prepare %.3f selector %.3f maps %.3f |"
            " ob: clear %.3f partBegin %.3f consts %.3f deferred %.3f | op: zonly %.3f terrBegin %.3f"
            " hemi %.3f overgrowth %.3f worldQueues %.3f undergrowth %.3f terrEnd %.3f roads %.3f"
            " sky %.3f | main: voip %.3f punkbuster %.3f\n",
            t->probe[PrUpSky] * toMs, t->probe[PrUpWeather] * toMs,
            t->probe[PrUpUndergrowth] * toMs, t->probe[PrUpLights] * toMs,
            t->probe[PrUpParticles] * toMs, t->probe[PrUpDecals] * toMs,
            t->probe[PrUpHudPrep] * toMs, t->probe[PrUpEnvPost] * toMs,
            t->probe[PrShPrepare] * toMs, t->probe[PrShSelector] * toMs, t->probe[PrShMaps] * toMs,
            t->probe[PrObClear] * toMs, t->probe[PrObParticles] * toMs,
            t->probe[PrObConstants] * toMs, t->probe[PrObDeferred] * toMs,
            t->probe[PrOpZOnly] * toMs, t->probe[PrOpTerrainBegin] * toMs,
            t->probe[PrOpHemi] * toMs, t->probe[PrOpOvergrowth] * toMs,
            t->probe[PrOpWorldQueues] * toMs, t->probe[PrOpUndergrowth] * toMs,
            t->probe[PrOpTerrainEnd] * toMs, t->probe[PrOpRoads] * toMs, t->probe[PrOpSky] * toMs,
            t->probe[PrVoipUpdate] * toMs, t->probe[PrPunkBuster] * toMs);
        {
            // [TEMP] 004: draws, triangles and state requests per frame, by render stage and probe lap.
            static const char* const stage[] = { "update", "cull", "shadow", "objdrw", "opaque", "transp",
                "1stpers", "ntags", "hudpnt", "frmevt", "hudrst", "present", "fence" };
            static const char* const lap[] = { "up.sky", "up.weather", "up.ugUpd", "up.lights",
                "up.particles", "up.decals", "up.hudPrep", "up.envPost", "sh.prepare", "sh.selector",
                "sh.maps", "ob.clear", "ob.partBegin", "ob.consts", "ob.deferred", "op.zonly",
                "op.terrBegin", "op.hemi", "op.overgrowth", "op.worldQueues", "op.undergrowth",
                "op.terrEnd", "op.roads", "op.sky" };
            const double pf = 1.0 / t->frames;
            std::fprintf(t->log, "[TEMP passwork]");
            for (int i = 0; i < SecGpuFence - SecRUpdate + 1; ++i)
            {
                const Work& w = t->renderWork[SecRUpdate + i];
                if (w.draws || w.states)
                    std::fprintf(t->log, " %s.draws %.1f %s.prims %.0f %s.states %.1f", stage[i], w.draws * pf,
                                 stage[i], w.prims * pf, stage[i], w.states * pf);
            }
            std::fprintf(t->log, "\n[TEMP lapwork]");
            for (int i = 0; i < PrOpSky - PrUpSky + 1; ++i)
            {
                const Work& w = t->lapWork[PrUpSky + i];
                if (w.draws || w.states)
                    std::fprintf(t->log, " %s.draws %.1f %s.prims %.0f %s.states %.1f", lap[i], w.draws * pf,
                                 lap[i], w.prims * pf, lap[i], w.states * pf);
            }
            std::fprintf(t->log, "\n");
        }
        std::fprintf(t->log,
            "[TEMP mesh] staticMs %.3f bundledMs %.3f skinnedMs %.3f | sm: lodMs %.3f paramsMs %.3f"
            " lightsMs %.3f materialsMs %.3f | static %.1f bundled %.1f skinned %.1f | still %.1f"
            " sameLights %.1f stillSameLights %.1f\n",
            t->probe[PrMeshStatic] * toMs, t->probe[PrMeshBundled] * toMs,
            t->probe[PrMeshSkinned] * toMs, t->probe[PrSmLod] * toMs, t->probe[PrSmParams] * toMs,
            t->probe[PrSmLights] * toMs, t->probe[PrSmMaterials] * toMs,
            t->probe[PrMeshStaticCount] * perFrame, t->probe[PrMeshBundledCount] * perFrame,
            t->probe[PrMeshSkinnedCount] * perFrame, t->probe[PrSmStill] * perFrame,
            t->probe[PrSmSameLights] * perFrame, t->probe[PrSmStillSameLights] * perFrame);
        std::fprintf(t->log,
            "[TEMP split2] sh: dirCand %.3f dirRecords %.3f dirFollowers %.3f dirMap %.3f point %.3f"
            " spot %.3f finalize %.3f | cand %.1f records %.1f | ps: housekeep %.3f prepare %.3f"
            " nsa %.3f particles %.3f mesh %.3f trail %.3f | instances %.1f | hp: layout %.3f"
            " map %.3f ammo %.3f vehicle %.3f ref2 %.3f chat %.3f modes %.3f notify %.3f |"
            " nt: update %.3f players %.3f orders %.3f objects %.3f | items %.1f\n",
            t->probe[PrShDirCandidates] * toMs, t->probe[PrShDirRecords] * toMs,
            t->probe[PrShDirFollowers] * toMs, t->probe[PrShDirMap] * toMs,
            t->probe[PrShPoint] * toMs, t->probe[PrShSpot] * toMs, t->probe[PrShFinalize] * toMs,
            t->probe[PrShCandidateCount] * perFrame, t->probe[PrShRecordCount] * perFrame,
            t->probe[PrPsHousekeep] * toMs, t->probe[PrPsPrepare] * toMs,
            t->probe[PrPsNsa] * toMs, t->probe[PrPsParticles] * toMs, t->probe[PrPsMesh] * toMs,
            t->probe[PrPsTrail] * toMs, t->probe[PrPsInstanceCount] * perFrame,
            t->probe[PrHpLayout] * toMs, t->probe[PrHpMap] * toMs, t->probe[PrHpAmmo] * toMs,
            t->probe[PrHpVehicle] * toMs, t->probe[PrHpRef2] * toMs, t->probe[PrHpChat] * toMs,
            t->probe[PrHpModes] * toMs, t->probe[PrHpNotify] * toMs,
            t->probe[PrNtUpdate] * toMs, t->probe[PrNtPlayers] * toMs,
            t->probe[PrNtOrders] * toMs, t->probe[PrNtObjects] * toMs,
            t->probe[PrNtItemCount] * perFrame);
        std::fprintf(t->log,
            "[TEMP split3] sh: setup %.3f recordLoop %.3f children %.3f submit %.3f attach %.3f"
            " overgrowth %.3f | childObjs %.1f followers %.1f occluderDraws %.1f | nt: pre %.3f"
            " position %.3f view %.3f fade %.3f project %.3f seats %.3f text %.3f | shown %.1f"
            " rebuilds %.1f\n",
            t->probe[PrShSetup] * toMs, t->probe[PrShRecordLoop] * toMs,
            t->probe[PrShChildren] * toMs, t->probe[PrShSubmit] * toMs,
            t->probe[PrShAttach] * toMs, t->probe[PrShOvergrowth] * toMs,
            t->probe[PrShChildCount] * perFrame, t->probe[PrShFollowerCount] * perFrame,
            t->probe[PrShOccluderDraws] * perFrame,
            t->probe[PrNtPre] * toMs, t->probe[PrNtPosition] * toMs, t->probe[PrNtView] * toMs,
            t->probe[PrNtFade] * toMs, t->probe[PrNtProject] * toMs, t->probe[PrNtSeats] * toMs,
            t->probe[PrNtText] * toMs, t->probe[PrNtShownCount] * perFrame,
            t->probe[PrNtRebuildCount] * perFrame);
        std::fflush(t->log);
    }
    ++t->reportSeq;   // [TEMP] HUD cost probe: tells Meme Node::paint to dump its per-node table
    for (int i = 0; i < PrProbeCount; ++i)
        t->probe[i] = 0;

    for (int i = 0; i < SecCount; ++i)
        t->accum[i] = 0;
    for (int i = 0; i < CntCount; ++i)
        t->counts[i] = 0;
    t->maxFrame   = 0;
    t->frames     = 0;
    t->drawCalls  = 0;
    t->primitives = 0;
    std::memset(t->renderWork, 0, sizeof(t->renderWork));   // [TEMP] 004
    std::memset(t->lapWork, 0, sizeof(t->lapWork));
    std::memset(&t->total, 0, sizeof(t->total));
    std::memset(&t->renderMark, 0, sizeof(t->renderMark));
    std::memset(&t->lapMark, 0, sizeof(t->lapMark));
    std::memset(t->frameMark, 0, sizeof(t->frameMark));   // [TEMP] 004
    t->frameDraws = 0;
    t->lastReport = n;
}

// The last interval's averages, or null when measurement is off or no interval has finished.
inline const Snapshot* snapshot()
{
    Table* t = activeTable();
    return (t && t->snapshot.valid) ? &t->snapshot : 0;
}

// Measures a nested section (RendDX9) for the lifetime of the object.
class Scope
{
public:
    explicit Scope(Section section) : m_table(activeTable()), m_section(section), m_start(0)
    {
        if (m_table)
            m_start = now();
    }
    ~Scope()
    {
        stop();
    }
    // Ends the measurement early; the destructor then adds nothing.
    void stop()
    {
        if (m_table)
            m_table->accum[m_section] += now() - m_start;
        m_table = 0;
    }
private:
    Scope(const Scope&);
    Scope& operator=(const Scope&);
    Table*    m_table;
    Section   m_section;
    long long m_start;
};

// Adds n to a per-frame counter.
inline void count(Counter counter, unsigned int n)
{
    Table* t = activeTable();
    if (t)
        t->counts[counter] += n;
}

// Counts one draw call of the given primitive count.
inline void countDraw(unsigned int primitives)
{
    Table* t = activeTable();
    if (!t)
        return;
    ++t->drawCalls;
    t->primitives += primitives;
    ++t->total.draws;                   // [TEMP] 004
    t->total.prims += primitives;
}

// [TEMP] 004: one render state, texture, sampler or shader constant request to the state manager.
inline void countState()
{
    Table* t = activeTable();
    if (t)
        ++t->total.states;
}

// [TEMP] HUD cost probe: adds n to a counter probe.
inline void probeCount(Probe probe, long long n = 1)
{
    Table* t = activeTable();
    if (t)
        t->probe[probe] += n;
}

// [TEMP] Mesh draw probe: now() while measuring, else 0.
inline long long probeStart()
{
    return activeTable() ? now() : 0;
}

// [TEMP] Mesh draw probe: charges the time since start to a probe and returns now (0 when off).
inline long long probeSince(Probe probe, long long start)
{
    Table* t = activeTable();
    if (!t || !start)
        return 0;
    const long long n = now();
    t->probe[probe] += n - start;
    return n;
}

// [TEMP] Section split probe: starts a run of sub-laps.
inline void probeMark()
{
    Table* t = activeTable();
    if (t)
    {
        t->subLast = now();
        t->lapMark = t->total;          // [TEMP] 004
    }
}

// [TEMP] Section split probe: charges the time since the previous mark or sub-lap to a probe.
inline void probeLap(Probe probe)
{
    Table* t = activeTable();
    if (!t)
        return;
    const long long n = now();
    t->probe[probe] += n - t->subLast;
    t->subLast = n;
    chargeWork(t, t->lapWork[probe], t->lapMark);   // [TEMP] 004
    markPass(probe);                                // [TEMP] 004
}

// [TEMP] HUD cost probe: charges the object's lifetime to a timer probe.
class ProbeScope
{
public:
    explicit ProbeScope(Probe probe) : m_table(activeTable()), m_probe(probe), m_start(0)
    {
        if (m_table)
            m_start = now();
    }
    ~ProbeScope()
    {
        if (m_table)
            m_table->probe[m_probe] += now() - m_start;
    }
private:
    ProbeScope(const ProbeScope&);
    ProbeScope& operator=(const ProbeScope&);
    Table*    m_table;
    Probe     m_probe;
    long long m_start;
};

#else   // BF2_FRAME_TIMING_ENABLED

inline void probeCount(Probe, long long = 1) {}
inline long long probeStart() { return 0; }
inline long long probeSince(Probe, long long) { return 0; }
inline void probeMark() {}
inline void probeLap(Probe) {}
class ProbeScope
{
public:
    explicit ProbeScope(Probe) {}
};

inline void setUser(User, bool)       {}
inline bool hasUser(User)             { return false; }
inline void lap(Section)              {}
inline void renderBegin()             {}
inline void renderLap(Section)        {}
inline long long  currentInputStamp()     { return 0; }
inline long long& drawInputStamp()        { static long long stamp = 0; return stamp; }
inline void drawPresented()               {}
inline void endFrame()                {}
inline void countDraw(unsigned int)   {}
inline void countState()                {}   // [TEMP] 004
inline void count(Counter, unsigned int) {}
inline void simBegin()                {}
inline void simLap(Section)           {}
inline void simAdd(Section, long long) {}
inline long long simStart()           { return 0; }
inline void addNested(Section, long long) {}
inline const Snapshot* snapshot()     { return 0; }
class Scope
{
public:
    explicit Scope(Section) {}
    void stop() {}
};

#endif  // BF2_FRAME_TIMING_ENABLED

} // namespace frametiming
} // namespace hfe
} // namespace dice

#endif // CORE_FRAMETIMING_H
