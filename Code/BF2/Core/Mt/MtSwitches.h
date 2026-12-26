// [CHOSEN, not recovered] OpenBF2 multithreading layer, live switches. Console: openbf2.mt.<name> <int>.
// Every value 0 is the old single-thread path (behaviour of build ). Values change at a frame boundary: code
// reads a switch once per frame through snapshot() and keeps that value until the next frame.
//
// BF2_MT sets the start values: BF2_MT=packet=1,render=2 (names as in itemName, comma separated).
//
// BF2.exe and RendDX9.dll are separate images. The first image that calls table() allocates the shared table and
// publishes its address in the process environment, as Core/PerfCache.h does.
#ifndef CORE_MT_MTSWITCHES_H
#define CORE_MT_MTSWITCHES_H

#include "CoreWait.h"     // waitTurn
#include "WaitClock.h"    // [TEMP] BF2_STAGETIMES

#include <atomic>
#include <string>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !DEDICATED && defined(_WIN32)
#  define BF2_MT_SHARED 1
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
extern "C" __declspec(dllimport) unsigned long __stdcall GetTickCount(void);
extern "C" __declspec(dllimport) int __stdcall SwitchToThread(void);
extern "C" __declspec(dllimport) void __stdcall OutputDebugStringA(const char*);
#else
#  define BF2_MT_SHARED 0
#  if defined(_WIN32)
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
#  endif
#endif

namespace dice {
namespace hfe {
namespace mt {

enum Item
{
    Log = 0,            // unused (kept so the item numbers do not move)
    ViewUpdate,         // 0|1  step 2: the update work of renderFrame runs in its own stage before render
    Packet,             // 0|1  step 3: draw from a FramePacket on the calling thread
    Render,             // 0|1|2|3|4|5  step 4: 5 = like 4, but only the shadow-map pass must finish before the poses are restored (the rest of the draw overlaps the tick); 4 = the whole draw overlaps the next game tick (experimental); 2 = the draw stage runs on the render thread (caller waits); 3 = also present and the GPU fence overlap the next game tick (needs a multithreaded device, set at start)
    Pacing,             // 0|1  step 4: late input sampling for the game thread
    FramesInFlight,     // 1..3 step 4: packets in the ring
    Workers,            // -1|0..N step 5: job pool size, 0 = every job runs serially, -1 = auto (physical cores minus 2, at most 3, none below 4 cores)
    Domain,             // 0|1  1: the threads stay on one group of cores with a shared L3 cache, CoreGroup.h (default 1); client: 2 = the game and the draw thread also get a core of their own, 3 = and the threads of the DX11/DX12 layer the second group, 4 = and the drawing contexts too
    Shuffle,            // 0|1  step 5 debug: run jobs in random order
    NametagUpdate,      // 0|1  step 6: NametagManager::update() (game logic) runs on the game thread before the draw stage
    TerrainCullEarly,   // 0|1  step 6: the terrain culler update (camera only) runs on the game thread before the draw stage
    ObjectsEarly,       // 0|1  step 6: light preparation and the object pass (entry building) run on the game thread before the draw stage
    RingObjects,        // 0|1  render 6 / D2: with the ring the light preparation, the object pass and the packet extract run in front of the wait for the previous draw (not with the expansion pack)
    RingUpdate,         // 0|1  render 6 / E2: sky, light manager and decal updates run in front of the wait for the previous draw (before the ring object pass)
    RingWeather,        // 0|1  render 6 / G2: storm and rain update in front of the wait
    RingUndergrowth,    // 0|1  render 6 / G2: undergrowth wind update in front of the wait
    RingParticles,      // 0|1  render 6 / I2: particle update runs while the previous draw paints nametags and the HUD (after draw phase 2)
    RingTerrain,        // 0|1  render 6 / I2: terrain cull runs while the previous draw paints nametags and the HUD (after draw phase 2)
    RingSafe,           // 0|1  render 6 / K2: the ring early phase starts only after draw phase 2 (world, transparent and first person drawn): the previous draw no longer reads bone palettes and object records while this frame rewrites them
    RingView,           // 0|1  render 6 / N2 (with ringSafe): the second view and the shader camera constants of this frame are set before the early cull and object pass
    RingNametags,       // 0|1  render 6 / F2: the nametag update runs in front of the wait for the previous draw
    RingExtractAsync,   // 0|1  render 6: the packet extract runs on its own thread while the game thread updates nametags, particles and terrain (default 1)
    TerrainPrefill,     // 0|1  server: the job pool looks up the terrain heights for vehicle collision before the pass (default 1)
    CullJobs,           // 0|1  client: the frustum query's per-object tests run on the job pool (default 1)
    PassJobs,           // 0|1  client: the per-instance half of the static mesh object pass runs on the job pool (default 1)
    InterpJobs,         // 0|1  client: the matrix maths of the frame interpolation runs on the job pool (default 1)
    LazyScope,          // 0|1  server: the root groups for the scope pass are built when a scope pass asks (default 1)
    MaskJobs,           // 0|1  server: the state masks of most networked objects are built on the job pool (default 1)
    TickAlign,          // 0|1  server: the frame limiter wakes just after the next tick is due (default 1)
    AnimJobs,           // 0|1  client: the skeleton solves of the visual updates run on the job pool (default 1)
    ObjectJobs,         // 0|1  client, render 6: the whole object pass (entry building and the packet copies) runs on the job pool (default 1)
    TailJobs,           // 0|1  client, render 6: nametag update, particle update and terrain cull run as jobs beside the object pass (default 1)
    WorldAnimJobs,      // 0|1  client: the soldiers' animation systems are updated on the job pool in the world stage (default 1)
    AiThread,           // 0|1  server: the AI of the next tick runs on its own thread while this tick's packets are sent (default 1)
    InterpFast,         // 0|1  client: the frame interpolation handles the objects of the last snapshot, one job per object tree, and leaves the grid alone (default 1)
    ShadowEarly,        // 0|1  client, render 6: the shadow maps are drawn while the game thread updates the HUD, and their object searches run beside the object pass (default 1)
    AbilityTicks,       // 0|1  server: the heal, repair and ammo aura of a vehicle runs 30 times a second as in retail, not on every tick of a faster server (default 1)
    TerrainAside,       // 0|1  server: with terrainPrefill, the terrain lookups run on bf2-send beside the collision pass, and a part that is clear of the ground skips its vertex loop (default 1; 2 = also run the loop and count differences)
    PassEarly,          // 0|1  client, render 6 with ringSafe 2: the jobs of the object pass run while the previous frame is still drawn; only what the draw reads (queues, material blocks, the second view) waits for draw phase 2 (default 1)
    TailOverlap,        // 0|1  client, render 6: the rest of the frame work (deferred destroys, update stage, HUD update) runs while the previous frame is presented, and the two threads spin longer before they sleep at the hand-off (default 1)
    PlayerFrameOnce,    // 0|1  the per-frame player update asks once per frame, not once per player, whether the commander screen is up and whether any particle system is a gas cloud (default 1)
    MasksBeside,        // 0|1  server, with aiThread: the state masks of the tick are built by the send stage, so they run beside the AI too (default 1)
    SpawnGroupTicks,    // 0|1  server: whether a spawn group is open is looked up 30 times a second as in retail, not on every tick of a faster server (default 1)
    EffectInputs,       // 0|1  an effect bundle finds only the speed, height and engine values that its own table uses, and none without a particle system or sound (default 1)
    HistoryAsync,       // 0|1  client: the saved favourite and history servers are asked without waiting for their answers (default 1; 0 = retail: up to 2.5 s for each server that does not answer, at program start)
    MaterialTable,      // 0|1  materials and material pairs with ids below 256 are read from a flat table, not from the map and the hash (default 1)
    QueryFast,          // 0|1  object searches test the distance before the filter, and the filters of the vehicle aura, the mine warning and the flag triggers stop at the first answer (default 1)
    TargetTicks,        // 0|1  server: a wire-guided launcher without a missile in the air refreshes its target 30 times a second as in retail, not on every tick of a faster server; a shot refreshes it at once (default 0: the target may be up to 3 ticks old at 120 Hz)
    GroupMasksAside,    // 0|1  server, with masksBeside and maskJobs: the state masks of the spawn groups are built on the job pool, so their object searches run beside the AI (default 1)
    TriggerTicks,       // 0|1  server: the script triggers (flag zones) get the retail budget of 5 searches per 1/30 s, spread over the ticks, not 5 on every tick (default 1)
    QueueList,          // 0|1  client: the frame packet visits only the draw queues that hold entries, not every shader's queue, and holds the packet lock only then (default 1)
    HudJob,             // 0|1  client: the HUD is updated and painted right after the cull, on the spare thread beside the object pass, into a list of quad batches; the render thread only sends that list (default 1)
    FrustumMemo,        // 0|1  client: an orthographic frustum with the same size, distances and transformation as one of the last eight is copied, not calculated again (default 1)
    ShadowFresh,        // 0|1  client, render 6: objects get the sun shadow matrices of the shadow map drawn in the same frame; the object pass ran before it and copied those of the frame before (default 1)
    FrameValues,        // 0|1  client, render 6: the draw gets its own copy of the second view, the camera constants, the frame times and the frame number, so the game thread may set those of the next frame (default 1)
    NametagFrame,       // 0|1  client: the nametag draw reads finished values and does the texts itself; add and remove of tags then need not wait for the draw (default 1)
    ShadowList,         // 0|1  client, render 6 with frameValues: the game thread builds the shadow maps as a list of calls with their values and the draw only plays it, so the tick need not wait for the shadow maps (default 1: with worldBeside about 15 % shorter frames, 2026-12-19)
    DecalList,          // 0|1  client, with shadowList: the game thread also builds the decals (bullet holes, blood) as a list of calls, so decals and their owners may change while the draw runs (default 1)
    ParticleList,       // 0|1  client, with shadowList: the game thread also builds the particle passes as lists of calls, so effects may start, end and move while the draw runs (default 1)
    SkyList,            // 0|1  client, with shadowList: the sky dome, the lightning and the rain are built as lists of calls too (default 1)
    RoadList,           // 0|1  client, with shadowList: the compiled roads are built as a list of calls too (default 1)
    PacketMaterials,    // 0|1  client, with packet: each queued entry reads a per frame copy of its material block, so the next object pass may write the live block (default 1)
    TerrainList,        // 0|1  client, with shadowList: both terrain passes (ground, water, light passes) are built as lists of calls too (default 1)
    ListJob,            // 0|1  client, with shadowList and shadowEarly: the lists are built on the spare thread; the draw waits for them, the tick only for the shadow maps (default 1)
    GrassList,          // 0|1  client, with shadowList: the undergrowth is built as a list of calls too, not with its simple shader (default 1)
    OvergrowthList,     // 0|1  client, with shadowList: the overgrowth queues its plants when the lists are built, not during the draw (default 1)
    PhaseEarly,         // 0|1  client: draw phase 2 is reported when the lists are finished, if the rest of the draw reads nothing that the game changes (default 0: slower in 14 runs)
    ListAhead,          // 0|1|2  client, with listJob: the shadow maps are built during the update stage already, when the draw before has ended by then (default 0: no gain measured, the draw is rarely done by then). 2 = also while its present and fence still run (needs tailOverlap)
    ListStages,         // 0|1  client, with listJob: the draw waits for each list when it gets to it, not for all of them after the shadow maps (default 1)
    DirectParams,       // 0|1  client: the Ra shaders' parameters go to the registers they feed, not through the D3DX effect (default 1)
    FenceLimit,         // 0|1  client: the wait for the graphics card after a frame ends after 1 s without an answer, instead of never (default 1)
    WorldBeside,        // 0|1  client, with listJob, listStages and overgrowthList: the draw flushes the world queues while the plants are recorded and draws the plants after them (default 1)
    FrameRest,          // 0|1  client, with frameValues and tailOverlap: the draw gets post-processing, the sun flare and the light colours as values of its own frame (default 1)
    LensRing,           // 0|1  client, render 6: the lens of a PiP scope has its own visible objects, queues and packet, made on the game thread and the job pool before the draw, so lensSerial is not needed (default 1)
    FewCores,           // 0|1  client: with one physical core the spare thread (lists, HUD, extract, tail) is off (default 1)
    DeviceRestore,      // 0|1  client: a lost graphics device is restored by the game thread between two frames, not by the thread that presents (default 1; 0 hangs)
    PassLights,         // 0|1  client, with passEarly: also in frames with point or spot lights, when everything of the previous draw that reads them is a finished list (default 1)
    TextureRefs,        // 0|1  client: the light map references of the draw entries are counted per thread, not with two Direct3D calls per entry (default 1)
    StreamClock,        // 0|1  client: the scan that loads meshes ahead runs 30 times a second, or at once when the camera jumps, not in every 4th frame (default 1)
    CullLoops,          // 0|1  client: a tree part that is wholly in view is collected in one loop (default 1)
    PassSlices,         // 0|1  client, with objectJobs: the threads of the object pass take eight objects at a time, so no thread is left with a long part at the end (default 1)
    HeightClock,        // 0|1  client: the rays under and over a soldier or vehicle mesh (shadow fade, ground and roof light) run about 60 times a second and when it has moved 0.5 m, not in every frame (default 1)
    TagCamera,          // 0|1  client: the nametag update asks for the camera of the viewer once, not once per player (default 1)
    ClientTriggers,     // 0|1  client: the trigger areas (TriggerManager) are searched 30 times a second as in retail, not on every tick of a faster simulation (default 1)
    TickLean,           // 0|1  client, tick: remote fire walks the players without the score sort; the world position of a weapon or engine is not worked out only to test a distance that does not count for it (default 1)
    TagParked,          // 0|1  client: a nametag that update() parked behind the near plane is left out of the draw. Retail draws its icon and bars, and the graphics card clips them (default 1)
    FastStart,          // 0|1  client and level editor: the program start asks the graphics device for its memory instead of the DirectX diagnostics service (3 to 6 s), and the two clock measurements take 50 ms each, not a second (default 1)
    LoadAhead,          // 0|1  client and level editor: while a level loads, a few threads unpack the packed mesh and texture files that the renderer is about to open (default 1)
    DrawLean,           // 0|1  client: the world pass finds the entries and streams of a material with less searching and sets the values that all entries of a material share once, and the nametag draw walks its items plainly (default 1)
    QueryLoops,         // 0|1  object searches by position and radius walk the trees in one loop, without a call per tree node; the same objects in the same order (default 1)
    AreaLean,           // 0|1  the combat area test reads the corners of an area plainly, without a vector call per corner; the same answer (default 1)
    CrushLean,          // 0|1  the vehicle crush test of a soldier does not copy the object list that its own search replaces at once; the same test (default 1)
    BspLoop,            // 0|1  Windows: a ray search in a collision mesh walks its tree in one loop, without a call per tree node; the same faces in the same order, the same hit (default 1)
    UnbuiltBones,       // 0|1  client, overlapped draw: an entry with bone matrices whose shader the draw builds first (its first use) is left out of that one frame, because its bones were not copied into the frame packet and the game thread may free them (default 1)
    LightRetire,        // 0|1  client: an expansion pack light wrapper that the game removes is freed three light frames later, because the frame light lists of a draw in flight still point at it (default 1)
    ShaderTableLock,    // 0|1  client: the Ra shader table and the first build of a shader take one lock, because object pass workers, the game thread and the draw thread use them at once (default 1)
    DrawContexts,       // 0|1|2  DX11|DX12 layer, overlapped draw: engine lists (the shadow maps first; 2 = also the two terrain lists of the world pass) are recorded|1  DX11|DX12 layer, overlapped draw: engine lists (the shadow maps first) are recorded on a second thread into their own drawing context of the layer and joined in play order; 0 = every list plays on the draw thread as before (default 0). Needs openbf2.mt.render 4 or more
    DecalsEarly,        // 0|1  client, with decalList on the spare thread: the decal list is recorded before draw phase 1, because the decal draw reads records and owner transforms that the next tick changes (default 1)
    CollisionPoseOwner, // 0|1  client: a soldier's collision skeleton asked for off the game thread (a ray search on a worker or the draw thread) is returned as it is, without the switch of the live character mode and animation systems that only the game thread may do (default 1)
    LensSerial,         // 0|1  client: while a PiP scope lens shows, the game thread waits for the draw (render 2), because the lens culls and queues game objects inside the draw (default 1)
    ItemCount
};

inline const char* itemName(int item)
{
    static const char* const names[ItemCount] = { "log", "viewUpdate", "packet", "render", "pacing",
                                                  "framesInFlight", "workers", "domain", "shuffle", "nametagUpdate", "terrainCullEarly", "objectsEarly", "ringObjects", "ringUpdate", "ringWeather", "ringUndergrowth", "ringParticles", "ringTerrain", "ringSafe", "ringView", "ringNametags", "ringExtractAsync", "terrainPrefill", "cullJobs", "passJobs", "interpJobs", "lazyScope", "maskJobs", "tickAlign",
                                                  "animJobs", "objectJobs", "tailJobs", "worldAnimJobs", "aiThread", "interpFast", "shadowEarly", "abilityTicks", "terrainAside", "passEarly", "tailOverlap", "playerFrameOnce", "masksBeside", "spawnGroupTicks", "effectInputs", "historyAsync", "materialTable", "queryFast", "targetTicks", "groupMasksAside", "triggerTicks", "queueList", "hudJob", "frustumMemo", "shadowFresh", "frameValues", "nametagFrame", "shadowList", "decalList", "particleList", "skyList", "roadList", "packetMaterials", "terrainList", "listJob", "grassList", "overgrowthList", "phaseEarly", "listAhead", "listStages", "directParams", "fenceLimit", "worldBeside", "frameRest", "lensRing", "fewCores", "deviceRestore", "passLights", "textureRefs", "streamClock", "cullLoops", "passSlices", "heightClock", "tagCamera", "clientTriggers", "tickLean", "tagParked", "fastStart", "loadAhead", "drawLean", "queryLoops", "areaLean", "crushLean", "bspLoop", "unbuiltBones", "lightRetire", "shaderTableLock", "drawContexts", "decalsEarly", "collisionPoseOwner", "lensSerial" };
    return names[item];
}


// Layout guard. BF2.exe and RendDX9.dll share one Table through BF2_MT_TABLE and nothing else checks that both were built from the same
// header. kTableVersion is raised by hand whenever the layout or meaning of a field changes; the size and item count catch a forgotten bump.
// [CHOSEN, not recovered]
static const unsigned long kTableMagic = 0x4D543031UL;   // "MT01"
static const unsigned long kTableVersion = 3;

struct Table
{
    unsigned long guardMagic;       // first in the table: kTableMagic
    unsigned long guardVersion;     // kTableVersion of the module that made the table
    unsigned long guardBytes;       // sizeof(Table) of that module
    unsigned long guardItems;       // ItemCount of that module
    int value[ItemCount];   // in use now; applyLimits can hold it below the chosen value
    int chosen[ItemCount];  // from BF2_MT or the console
    int generation;         // incremented by every console change; threads compare it to notice a change
    // The fields below change while the threads run; they start a new cache line so that the read-mostly switch values above
    // are not invalidated in the other cores (false sharing).
    alignas(64) std::atomic<int> drawInFlight;      // 1 while the render thread draws a frame the game thread has already left (render 4)
    volatile int deferredDestroys;  // destroyObjects calls that were postponed because of it (count, for the log)
    std::atomic<unsigned long> drawThread;  // id of the thread that runs the overlapped draw while drawInFlight is set
    // Contended acquisitions of a shared lock (culler, HUD): another thread held it. Atomic: both threads count.
    alignas(64) std::atomic<int> lockWaits;
    volatile int waitsGivenUp;      // waits that ended without an answer (waitGaveUp)
    volatile int drawWaits;         // times a game-thread structural change had to wait for that draw (count, for the log)
    // render 5: how far the overlapped draw has come. 0 = still reads the game objects' poses (shadow maps), 1 = the object poses are
    // no longer read (what follows uses the packet and the render-side data). Reset to 0 by setDrawInFlight(true).
    alignas(64) std::atomic<int> drawPhase;
    // openbf2.mt.shadowEarly: 1 = the posted draw stops after the shadow maps (phase 1) until the game thread opens the gate.
    std::atomic<int> drawGate;
    // RendDX9.dll has its own copy of every static in these headers. What both modules must share is here.
    // The job pool and the game thread belong to the program module (JobPool.h sharedParallelFor).
    std::atomic<int> poolWorkers;
    void* poolRun;
    unsigned long gameThread;
    void* loadAhead;                    // LoadAheadList below; set by the program module (IO/File/FileManager.cpp)
    void* visualUpdate;                 // Game/Objects/Game/VisualUpdateBatch.h UpdateFn, set by the program module
    // Above 0 while several threads run engine code that is normally serial (the object pass jobs). Lazy caches then
    // take their lock, and the measurement tables are left alone.
    alignas(64) std::atomic<int> parallelRegion;
    // [CHOSEN, not recovered] PiP scope: where the weapon's animation has moved the scope, as tangents in the first-person view
    // (right, up), and its size against that at rest.
    std::atomic<float> lensModel[3];
    int lensWanted;                     // PiP scope: 1 while the local player is zoomed with a lens weapon (game thread)
    int lensRingOk;                     // PiP scope: 1 when its settings and the game allow openbf2.mt.lensRing (RendDX9, game thread)
    int localServer;                    // 1 when this process also simulates the server (set by the program module)
    void* freeRemovedLights;            // openbf2.mt.lightRetire: set by RendDX9.dll while removed lights wait to be freed, else null
};

inline void initialise(Table& t)
{
    std::memset(&t, 0, sizeof(t));
    t.guardMagic = kTableMagic;
    t.guardVersion = kTableVersion;
    t.guardBytes = static_cast<unsigned long>(sizeof(Table));
    t.guardItems = static_cast<unsigned long>(ItemCount);
    t.value[FramesInFlight] = 2;
#if !DEDICATED
    // [CHOSEN, not recovered] The client starts with the measured setup (004 and Z test bats, 2026-12-19/20): render thread
    // (render 6) with its frame packet and rings, job workers by core count (-1 = auto). Without these the game thread drew
    // itself unless BF2_MT was set. Each one stays a live switch (openbf2.mt.<name>) and BF2_MT still overrides it.
    // The server keeps workers 0: it was measured that way.
    t.value[Packet] = 1;
    t.value[Render] = 6;
    t.value[Workers] = -1;
    t.value[NametagUpdate] = 1;
    t.value[TerrainCullEarly] = 1;
    t.value[ObjectsEarly] = 1;
    t.value[RingObjects] = 1;
    t.value[RingUpdate] = 1;
    t.value[RingWeather] = 1;
    t.value[RingUndergrowth] = 1;
    t.value[RingParticles] = 1;
    t.value[RingTerrain] = 1;
    t.value[RingSafe] = 2;
    t.value[RingView] = 1;
    t.value[RingNametags] = 1;
#endif
    t.lensModel[2].store(1.0f);
    t.value[RingExtractAsync] = 1;
    t.value[TerrainPrefill] = 1;
    t.value[CullJobs] = 1;
    t.value[PassJobs] = 1;
    t.value[InterpJobs] = 1;
    t.value[LazyScope] = 1;
    t.value[MaskJobs] = 1;
    t.value[TickAlign] = 1;
    t.value[AnimJobs] = 1;
    t.value[ObjectJobs] = 1;
    t.value[TailJobs] = 1;
    t.value[WorldAnimJobs] = 1;
    t.value[AiThread] = 1;
    t.value[InterpFast] = 1;
    t.value[ShadowEarly] = 1;
    t.value[AbilityTicks] = 1;
    t.value[TerrainAside] = 1;
    t.value[PassEarly] = 1;
    t.value[TailOverlap] = 1;
    t.value[PlayerFrameOnce] = 1;
    t.value[MasksBeside] = 1;
    t.value[SpawnGroupTicks] = 1;
    t.value[EffectInputs] = 1;
    t.value[HistoryAsync] = 1;
    t.value[MaterialTable] = 1;
    t.value[QueryFast] = 1;
    t.value[TargetTicks] = 0;
    t.value[GroupMasksAside] = 1;
    t.value[TriggerTicks] = 1;
    t.value[QueueList] = 1;
    t.value[FrustumMemo] = 1;
    t.value[ShadowFresh] = 1;
    t.value[FrameValues] = 1;
    t.value[NametagFrame] = 1;
    t.value[ShadowList] = 1;
    t.value[DecalList] = 1;
    t.value[ParticleList] = 1;
    t.value[SkyList] = 1;
    t.value[RoadList] = 1;
    t.value[PacketMaterials] = 1;
    t.value[TerrainList] = 1;
    t.value[ListJob] = 1;
    t.value[GrassList] = 1;
    t.value[OvergrowthList] = 1;
    t.value[PhaseEarly] = 0;
    t.value[ListAhead] = 0;
    t.value[ListStages] = 1;
    t.value[DirectParams] = 1;
    t.value[FenceLimit] = 1;
    t.value[WorldBeside] = 1;
    t.value[FrameRest] = 1;
    t.value[HudJob] = 1;
    t.value[LensRing] = 1;
    t.value[Domain] = 1;
    t.value[LensSerial] = 1;
    t.value[FewCores] = 1;
    t.value[DeviceRestore] = 1;
    t.value[PassLights] = 1;
    t.value[TextureRefs] = 1;
    t.value[StreamClock] = 1;
    t.value[CullLoops] = 1;
    t.value[PassSlices] = 1;
    t.value[HeightClock] = 1;
    t.value[TagCamera] = 1;
    t.value[ClientTriggers] = 1;
    t.value[TickLean] = 1;
    t.value[TagParked] = 1;
    t.value[FastStart] = 1;
    t.value[LoadAhead] = 1;
    t.value[DrawLean] = 1;
    t.value[QueryLoops] = 1;
    t.value[AreaLean] = 1;
    t.value[CrushLean] = 1;
    t.value[BspLoop] = 1;
    t.value[UnbuiltBones] = 1;
    t.value[LightRetire] = 1;
    t.value[ShaderTableLock] = 1;
    t.value[DecalsEarly] = 1;
    t.value[CollisionPoseOwner] = 1;
    std::memcpy(t.chosen, t.value, sizeof(t.chosen));
    const char* const start = std::getenv("BF2_MT");
    if (!start)
        return;
    for (int i = 0; i < ItemCount; ++i)
    {
        const char* p = start;
        const std::size_t n = std::strlen(itemName(i));
        while ((p = std::strstr(p, itemName(i))) != 0)
        {
            const bool startOk = (p == start) || p[-1] == ',';
            if (startOk && p[n] == '=')
            {
                t.value[i] = std::atoi(p + n + 1);
                break;
            }
            p += n;
        }
    }
    std::memcpy(t.chosen, t.value, sizeof(t.chosen));
}

// A module that attaches to a table made by another module with a different layout stops here, loudly: reading the wrong memory would
// switch features off or on without a word.
#if BF2_MT_SHARED
inline void refuseWrongTable(const Table* t)
{
    char text[480];
    std::sprintf(text, "[FATAL] openbf2.mt switch table mismatch: this module has magic %08lX version %lu size %lu items %lu, the shared table has magic %08lX version %lu size %lu items %lu. BF2.exe and RendDX9.dll come from different builds; copy ALL files of one build together.\n",
                 kTableMagic, kTableVersion, static_cast<unsigned long>(sizeof(Table)), static_cast<unsigned long>(ItemCount),
                 t->guardMagic, t->guardVersion, t->guardBytes, t->guardItems);
    std::fputs(text, stderr);
    std::fflush(stderr);
    OutputDebugStringA(text);
    std::exit(3);   // [CHOSEN, not recovered] not a second ExitProcess declaration: <windows.h> (noreturn) conflicts with it in the TUs that include it first
}
#endif

inline Table& table()
{
#if BF2_MT_SHARED
    static Table* shared = 0;
    if (!shared)
    {
        char text[48] = { 0 };
        const unsigned long n = GetEnvironmentVariableA("BF2_MT_TABLE", text, sizeof(text));
        void* p = 0;
        unsigned long owner = 0;
        // The process id guards against a restarted game that inherited its parent's variable.
        if (n > 0 && n < sizeof(text) && std::sscanf(text, "%lu %p", &owner, &p) == 2
            && owner == GetCurrentProcessId() && p)
        {
            shared = static_cast<Table*>(p);
            if (shared->guardMagic != kTableMagic || shared->guardVersion != kTableVersion
                || shared->guardBytes != sizeof(Table) || shared->guardItems != static_cast<unsigned long>(ItemCount))
                refuseWrongTable(shared);
        }
        else
        {
            static Table own;
            initialise(own);
            // not snprintf: the Python headers rename it. text[48] is enough.
            std::sprintf(text, "%lu %p", GetCurrentProcessId(), static_cast<void*>(&own));
            SetEnvironmentVariableA("BF2_MT_TABLE", text);
            shared = &own;
        }
    }
    return *shared;
#else
    static Table own;
    static bool ready = (initialise(own), true);
    (void)ready;
    return own;
#endif
}

template <int N> int get()                  { return table().value[N]; }
template <int N> void set(int v)
{
    // Keep every value in the range its code can handle.
    if (v < 0 && !(N == Workers && v == -1)) v = 0;   // workers -1 = auto
    if (N == FramesInFlight) { if (v < 1) v = 1; if (v > 3) v = 3; }
    if (N == Workers && v > 16) v = 16;
    table().value[N] = v;
    table().chosen[N] = v;
    ++table().generation;
}

/// openbf2.mt.lensRing can work with these switch values, openbf2.mt.listAhead aside: that one is off while a lens shows
/// (limitedValues), because it would make the lists of the next frame while the lens has its own targets selected.
inline bool lensRingWith(const int (&v)[ItemCount])
{
    return v[LensRing] && table().lensRingOk && v[Render] >= 6 && v[RingSafe] && v[RingView] && v[FrameValues] && v[Packet]
        && v[PacketMaterials] && v[RingObjects] && v[ObjectsEarly];
}
inline bool lensInRing() { return lensRingWith(table().value) && !table().value[ListAhead]; }

/// The values the next frame uses: the chosen ones, held down where this computer has too few cores for them or a
/// lens shows. Returns whether a
/// value changes. `physicalCores` are those the process may use. Game thread, at a frame boundary. Where nothing is held down
/// the values are left alone.
inline bool limitedValues(int physicalCores, int (&wanted)[ItemCount])
{
    const Table& t = table();
    static bool held = false;
    const bool few = t.chosen[FewCores] && physicalCores <= 1;
    const bool lens = t.lensWanted && t.chosen[LensSerial] && !lensRingWith(t.chosen);
    const bool ahead = t.lensWanted && t.chosen[ListAhead] && lensRingWith(t.chosen);
    if (!few && !lens && !ahead && !held)
        return false;
    held = few || lens || ahead;
    std::memcpy(wanted, t.chosen, sizeof(wanted));
    if (few)
    {
        // One core (measured 2026-12-19): the spare thread only takes time from the game and the draw. From two cores on the full
        // setup is the fastest one.
        wanted[ListJob] = wanted[HudJob] = wanted[RingExtractAsync] = wanted[TailOverlap] = wanted[ShadowList] = 0;
    }
    if (ahead)
        wanted[ListAhead] = 0;
    if (lens && wanted[Render] > 2)
        wanted[Render] = 2;
    return std::memcmp(wanted, t.value, sizeof(wanted)) != 0;
}

inline int value(Item item)                 { return table().value[item]; }

/// render 4: set by the game thread before it posts a draw it will not wait for, cleared by the render thread when
/// the draw stage is done with the game objects. ObjectManager::destroyObjects waits while it is set.
inline bool drawInFlight()                  { return table().drawInFlight.load(std::memory_order_acquire) != 0; }
inline void setDrawInFlight(bool on)
{
    if (on)
        table().drawPhase.store(0, std::memory_order_release);
    table().drawInFlight.store(on ? 1 : 0, std::memory_order_release);
}
/// Called by the draw when it has finished the part that reads the game objects' poses (the shadow-map pass).
inline long long nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/// The phase only rises during a draw: the thread that builds the lists may report a later one than the draw itself.
inline void setDrawPhase(int phase)
{
    std::atomic<int>& now = table().drawPhase;
    int seen = now.load(std::memory_order_relaxed);
    while (seen < phase && !now.compare_exchange_weak(seen, phase, std::memory_order_acq_rel)) {}
}
inline void countDeferredDestroy()          { ++table().deferredDestroys; }
inline void countLockWait()                 { table().lockWaits.fetch_add(1, std::memory_order_relaxed); }
inline void setDrawThread()
{
#if BF2_MT_SHARED
    table().drawThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
#endif
}

/// True on the render thread while a draw overlaps the game tick (render 4). The logging tables (frame timing, measure log) are
/// written by the game thread at the same time, so the draw thread leaves them alone then: no data race, no false sharing.
inline bool onOverlappedDrawThread()
{
#if BF2_MT_SHARED
    Table& t = table();
    return t.drawInFlight.load(std::memory_order_acquire) && t.drawThread.load(std::memory_order_relaxed) == GetCurrentThreadId();
#else
    return false;
#endif
}

/// True on the thread that paints the HUD into a list (openbf2.mt.hudJob). The logging tables belong to the game thread.
inline bool& onHudJob()                     { static thread_local bool flag = false; return flag; }

/// The files that the main thread will open next, in order (openbf2.mt.loadAhead, IO/File/ZipAhead.h). Main thread only; the
/// list ends with the object.
class LoadAheadList
{
public:
    typedef int (*Fn)(const char* name);    // queues one file; null ends the list

    LoadAheadList() : m_fn(value(LoadAhead) ? reinterpret_cast<Fn>(table().loadAhead) : 0) {}
    ~LoadAheadList()                        { if (m_fn) m_fn(0); }

    bool on() const                         { return m_fn != 0; }
    void add(const std::string& name) const { if (m_fn && !name.empty()) m_fn(name.c_str()); }

private:
    LoadAheadList(const LoadAheadList&);
    LoadAheadList& operator=(const LoadAheadList&);

    Fn m_fn;
};

/// True while the object pass jobs run. Thread safe, one load.
/// True on a thread that builds state masks beside the AI (openbf2.mt.groupMasksAside).
inline bool& onMaskJob()                    { static thread_local bool flag = false; return flag; }

inline bool inParallelRegion()              { return table().parallelRegion.load(std::memory_order_acquire) > 0; }

struct ParallelRegion
{
    ParallelRegion()  { table().parallelRegion.fetch_add(1, std::memory_order_acq_rel); }
    ~ParallelRegion() { table().parallelRegion.fetch_sub(1, std::memory_order_acq_rel); }
private:
    ParallelRegion(const ParallelRegion&);
    ParallelRegion& operator=(const ParallelRegion&);
};

/// openbf2.mt.shadowEarly. The game thread closes the gate before it posts the draw and opens it when the frame is complete.
inline void closeDrawGate()                 { table().drawGate.store(1, std::memory_order_release); }
inline void openDrawGate()                  { table().drawGate.store(0, std::memory_order_release); }
/// True while the draw stands at the closed gate. It reads and writes nothing then, so there is nothing to wait for.
inline bool drawStandsAtGate()
{
    Table& t = table();
    return t.drawGate.load(std::memory_order_acquire) != 0 && t.drawPhase.load(std::memory_order_acquire) >= 1;
}
/// Draw thread, after the shadow maps.
inline void waitAtDrawGate()
{
#if BF2_MT_SHARED
    unsigned turn = 0;
    while (const int gate = table().drawGate.load(std::memory_order_acquire))
        if (!waitTurn(table().drawGate, gate, turn))
            SwitchToThread();
#endif
}

/// True when a wait that started at `startTick` (GetTickCount) must end, because the draw will never answer. Going on is not safe then:
/// the draw may still read. So the limit is far above any frame; it was 200 ms, which one slow frame on a busy processor reaches.
inline bool waitGaveUp(unsigned long startTick)
{
#if BF2_MT_SHARED
    if (GetTickCount() - startTick < 10000)
        return false;
    ++table().waitsGivenUp;
    std::fprintf(stderr, "[mt] a wait for the draw gave up after 10 s\n");
    std::fflush(stderr);
    return true;
#else
    (void)startTick;
    return true;
#endif
}

/// For a structural change of data the overlapped draw iterates (particle instance lists): the game thread waits here until the
/// draw has left the game objects. No wait on the draw's own thread, none when no draw is in flight; gives up as waitGaveUp says.
inline void waitForDraw()
{
#if BF2_MT_SHARED
    Table& t = table();
    if (!t.drawInFlight.load(std::memory_order_acquire) || t.drawThread.load(std::memory_order_relaxed) == GetCurrentThreadId())
        return;
    ++t.drawWaits;
    const unsigned long start = GetTickCount();
    const WaitScope waitScope("draw left the world");
    unsigned turn = 0;
    while (t.drawInFlight.load(std::memory_order_acquire) && !drawStandsAtGate() && !waitGaveUp(start))
        if (!waitTurn(t.drawInFlight, 1, turn))
            SwitchToThread();
#endif
}

/// openbf2.mt.lightRetire. A removed lamp keeps its light source for three light frames. Before a check that no destroyed object is
/// left (round reset, level unload) the game thread frees the waiting ones here, after the draw that may still read them.
inline void freeRemovedLights()
{
#if BF2_MT_SHARED
    if (!table().freeRemovedLights)
        return;
    waitForDraw();
    reinterpret_cast<void (*)()>(table().freeRemovedLights)();
#endif
}

/// render 5: the game thread waits until the overlapped draw has passed `phase` (its object-pose reads are done) or has ended. The
/// simulation transforms may be restored and the next tick may run after this. Gives up like waitForDraw.
inline void waitForDrawPhase(int phase)
{
#if BF2_MT_SHARED
    Table& t = table();
    if (!t.drawInFlight.load(std::memory_order_acquire) || t.drawThread.load(std::memory_order_relaxed) == GetCurrentThreadId())
        return;
    ++t.drawWaits;
    const unsigned long start = GetTickCount();
    const WaitScope waitScope(phase >= 2 ? "draw phase 2" : "draw phase 1");
    unsigned turn = 0;
    for (;;)
    {
        const int now = t.drawPhase.load(std::memory_order_acquire);        // the end of the draw is seen after 4 us at most: it raises the phase before
        if (!t.drawInFlight.load(std::memory_order_acquire) || now >= phase || drawStandsAtGate() || waitGaveUp(start))
            break;
        if (!waitTurn(t.drawPhase, now, turn))
            SwitchToThread();
    }
#else
    (void)phase;
#endif
}

/// True when waitForDrawPhase(phase) would return at once.
inline bool drawHasPassed(int phase)
{
#if BF2_MT_SHARED
    Table& t = table();
    return !t.drawInFlight.load(std::memory_order_acquire) || t.drawPhase.load(std::memory_order_acquire) >= phase;
#else
    (void)phase;
    return true;
#endif
}

/// A copy of every switch, taken once per frame by the main thread. Frame code reads the snapshot, never the table.
struct Snapshot
{
    int value[ItemCount];
    int generation;
    int operator[](Item item) const { return value[item]; }
};

inline Snapshot snapshot()
{
    Snapshot s;
    std::memcpy(s.value, table().value, sizeof(s.value));
    s.generation = table().generation;
    return s;
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_MTSWITCHES_H
