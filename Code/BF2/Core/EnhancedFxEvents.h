// [CHOSEN, not recovered] Effect start events from the game image (BF2.exe) to the renderer image (RendDX9.dll). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md. Client only.
// Branch ce/feature/dx12-enhanced. EffectBundle::startEffects (exe) pushes the bundle name and position; the renderer side (Geom/EffectFlashLights.cpp) drains the ring
// once per frame and starts flash lights and heat haze. The two images are separate, so the ring is shared the way Core/PerfCache.h shares its table: the first
// image that calls ring() allocates it and publishes the address in the process environment (BF2_ENHANCED_FXRING, with the process id).
// Threading: the game thread only writes plain data here (rule of Geom/EnhancedTextures.h). A tiny spin lock guards push/pop so any thread may call them.
// `wanted` is set by the renderer image only while a switch needs the events; with it 0 a push returns at once (cost: one atomic load per bundle start).
#ifndef CORE_ENHANCEDFXEVENTS_H
#define CORE_ENHANCEDFXEVENTS_H

#include <atomic>
#include <cstdio>
#include <cstring>

#if !DEDICATED && defined(_WIN32)
#  define BF2_ENHANCEDFX_SHARED 1
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#  define BF2_ENHANCEDFX_SHARED 0
#endif

namespace dice { namespace hfe { namespace enhancedfx {

struct Event { char name[40]; float pos[3]; unsigned long long key; int kind; float radius, damage; };   // kind 0 = bundle started, 1 = fire bundle stopped or destroyed (positions of fires use the separate Move table), 2 = a weapon exploded, 3 = a vehicle or other thing with armour exploded (radius, damage: pushBlast); key = the bundle's address (identity only, never dereferenced)

struct Ring
{
    std::atomic<int> wanted;
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    static const unsigned kEvents = 512, kMoves = 64, kTracers = 256;       // kEvents: a power of two. Enough that a battle of 64 players loses no light
    unsigned head = 0, tail = 0;     // head: next write, tail: next read; kEvents slots, the oldest is dropped when full
    Event events[kEvents];
    std::atomic<unsigned> dropped;   // start/stop events overwritten because the ring was full (the renderer side logs it once)
    // Positions of live fire bundles: one slot per bundle (key), overwritten in place, so at most one position per fire per frame and they never take a ring slot from a start event.
    struct Move { unsigned long long key; float pos[3]; };
    Move moves[kMoves];
    unsigned moveCount = 0;
    // Where the tracers are after the newest step of the simulation: one slot per tracer, as above. The renderer asks for them by itself (tracersWanted).
    struct Tracer { unsigned long long key; float pos[3]; char mesh[20]; };
    Tracer tracers[kTracers];
    unsigned tracerCount = 0;
    std::atomic<int> tracersWanted;
    std::atomic<float> glowReach;    // the glow of a lamp stays in the picture this many times farther away (openbf2.gfx.enhanced.vanillaLightGlowReach), 1 = as in the original, 0 = not drawn (vanillaLightGlow 0)
    // Particle systems (their templates, only to compare) that wheels and tracks have started since the level began: openbf2.gfx.enhanced.wheelDust.
    static const unsigned kWheelKinds = 256;                                // the 44 effects of the original game for wheels hold 78
    const void* wheelKinds[kWheelKinds];
    unsigned wheelKindCount = 0;
    // Muzzles of hot weapons, one slot per weapon as above: openbf2.gfx.enhanced.barrelSmoke, and the heat haze and the glow of the metal (heatHazeBarrel, barrelGlow).
    static const unsigned kBarrels = 64;
    struct Barrel { unsigned long long key; float pos[3], along[3]; float heat; bool ownView, overheated; };      // heat 0..1 = cool to too hot, more = locked; ownView: held by the player that looks; along: the way the shot goes
    Barrel barrels[kBarrels];
    unsigned barrelCount = 0;
    std::atomic<int> barrelsWanted;
    std::atomic<int> sightFlat;      // 1 = the weapon shows a flat picture of the sight then (zoomLod), 0 = its 3D model
    std::atomic<unsigned> sights;    // counts on with each step of the simulation in which the player that looks aims with a weapon in the hands (openbf2.gfx.enhanced.sightBlur)
    // Rounds of the player that looks, one slot per round as above: openbf2.gfx.enhanced.bulletWake. start = where the round began its flight.
    static const unsigned kBullets = 64;
    struct Bullet { unsigned long long key; float start[3], pos[3], speed, calibre; };          // metres per second, metres
    Bullet bullets[kBullets];
    unsigned bulletCount = 0;
    std::atomic<int> bulletsWanted;
    Ring() : wanted(0), dropped(0), tracersWanted(0), glowReach(1.0f), barrelsWanted(0), sightFlat(0), sights(0), bulletsWanted(0) {}
};

inline Ring& ring()
{
#if BF2_ENHANCEDFX_SHARED
    static Ring* shared = 0;
    if (!shared)
    {
        char value[48] = { 0 };
        const unsigned long n = GetEnvironmentVariableA("BF2_ENHANCED_FXRING8", value, sizeof(value));
        void* p = 0;
        unsigned long owner = 0;
        if (n > 0 && n < sizeof(value) && std::sscanf(value, "%lu %p", &owner, &p) == 2 && owner == GetCurrentProcessId() && p)
            shared = static_cast<Ring*>(p);
        else
        {
            static Ring own;
            snprintf(value, sizeof(value), "%lu %p", GetCurrentProcessId(), static_cast<void*>(&own));      // no std:: because Python.h of the engine turns the name into _snprintf
            SetEnvironmentVariableA("BF2_ENHANCED_FXRING8", value);
            shared = &own;
        }
    }
    return *shared;
#else
    static Ring own;
    return own;
#endif
}

// True while the renderer asks for events. The hooks test it first, so a hook reads no name and no position while every switch is off.
inline bool wanted() { return ring().wanted.load(std::memory_order_relaxed) != 0; }

inline void push(const char* name, float x, float y, float z, unsigned long long key = 0, int kind = 0, float radius = 0.0f, float damage = 0.0f)
{
    Ring& r = ring();
    if (!r.wanted.load(std::memory_order_relaxed)) return;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    Event& e = r.events[r.head & (Ring::kEvents - 1u)];
    std::strncpy(e.name, name, sizeof(e.name) - 1);
    e.name[sizeof(e.name) - 1] = 0;
    e.pos[0] = x; e.pos[1] = y; e.pos[2] = z;
    e.key = key; e.kind = kind; e.radius = radius; e.damage = damage;
    ++r.head;
    if (r.head - r.tail > Ring::kEvents) { r.tail = r.head - Ring::kEvents; r.dropped.fetch_add(1, std::memory_order_relaxed); }
    r.lock.clear(std::memory_order_release);
}

// An explosion with the radius (metres) and the damage that the weapon or the vehicle has in its .con files (GameLogicExplosion::handleExplosion). Only read: openbf2.gfx.enhanced.shockwave.
inline void pushBlast(float x, float y, float z, float radius, float damage, bool armour)
{
    if (radius > 0.0f && damage > 0.0f) push("", x, y, z, 0, armour ? 3 : 2, radius, damage);
}

// Fire bundles (names e_samb_*fire*, e_dstate_*fire*, any case): the only ones that send position updates. Plain character loop, no allocation.
inline bool isFireBundleName(const char* n)
{
    auto low = [](char c) { return (c >= 'A' && c <= 'Z') ? char(c + 32) : c; };
    const char* const p0 = "e_samb_"; const char* const p1 = "e_dstate_";
    bool ok = true;
    for (int i = 0; p0[i]; ++i) if (low(n[i]) != p0[i]) { ok = false; break; }
    if (!ok) { ok = true; for (int i = 0; p1[i]; ++i) if (low(n[i]) != p1[i]) { ok = false; break; } }
    if (!ok) return false;
    for (const char* s = n; *s; ++s)
        if (low(s[0]) == 'f' && low(s[1]) == 'i' && low(s[2]) == 'r' && low(s[3]) == 'e') return true;
    return false;
}

// Wind under a helicopter near the ground (e_ade_helidraft_*, started by AirDraftEffectBundle at the point on the ground). It ends and moves like a fire.
inline bool isDraftBundleName(const char* n)
{
    const char* const p = "e_ade_helidraft_";
    for (int i = 0; p[i]; ++i) if (((n[i] >= 'A' && n[i] <= 'Z') ? char(n[i] + 32) : n[i]) != p[i]) return false;
    return true;
}
inline bool isKeptBundleName(const char* n) { return isFireBundleName(n) || isDraftBundleName(n); }

// A bundle ended (stopEffects or destructor). The renderer side ends the light that carries the same key.
// Only fires and helicopter winds sent a start that the renderer keeps, so only they send a stop (name filter; `name` may be null).
inline void pushStop(const char* name, unsigned long long key) { if (name && isKeptBundleName(name)) push("", 0.0f, 0.0f, 0.0f, key, 1); }

// Where the bundle is now (a fire on a moving vehicle). Only for fire bundles; a no-op while no switch wants events.
inline void pushMove(const char* name, float x, float y, float z, unsigned long long key)
{
    Ring& r = ring();
    if (!r.wanted.load(std::memory_order_relaxed) || !isKeptBundleName(name)) return;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    unsigned i = 0;
    while (i < r.moveCount && r.moves[i].key != key) ++i;
    if (i == r.moveCount && r.moveCount < Ring::kMoves) ++r.moveCount;
    if (i < r.moveCount) { r.moves[i].key = key; r.moves[i].pos[0] = x; r.moves[i].pos[1] = y; r.moves[i].pos[2] = z; }
    r.lock.clear(std::memory_order_release);
}

// A tracer moved (GenericProjectile::handleUpdate of its round). mesh = name of the tracer's geometry template. More than 256 tracers between two frames: the newest ones are left out.
inline bool tracersWanted() { return ring().tracersWanted.load(std::memory_order_relaxed) != 0; }
inline void wantTracers(bool value) { ring().tracersWanted.store(value ? 1 : 0, std::memory_order_relaxed); }
inline void pushTracer(unsigned long long key, const char* mesh, float x, float y, float z)
{
    Ring& r = ring();
    if (!r.tracersWanted.load(std::memory_order_relaxed)) return;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    unsigned i = 0;
    while (i < r.tracerCount && r.tracers[i].key != key) ++i;
    if (i == r.tracerCount && r.tracerCount < Ring::kTracers) ++r.tracerCount;
    if (i < r.tracerCount)
    {
        Ring::Tracer& t = r.tracers[i];
        t.key = key; t.pos[0] = x; t.pos[1] = y; t.pos[2] = z;
        std::strncpy(t.mesh, mesh, sizeof(t.mesh) - 1);
        t.mesh[sizeof(t.mesh) - 1] = 0;
    }
    r.lock.clear(std::memory_order_release);
}
template <class F> inline void drainTracers(F f)
{
    Ring& r = ring();
    Ring::Tracer local[Ring::kTracers];
    unsigned n;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    n = r.tracerCount;
    for (unsigned i = 0; i < n; ++i) local[i] = r.tracers[i];
    r.tracerCount = 0;
    r.lock.clear(std::memory_order_release);
    for (unsigned i = 0; i < n; ++i) f(local[i].key, local[i].mesh, local[i].pos[0], local[i].pos[1], local[i].pos[2]);
}

// A round of the player that looks moved (GenericProjectile::handleUpdate). More than 64 of them between two frames: the newest ones are left out.
inline bool bulletsWanted() { return ring().bulletsWanted.load(std::memory_order_relaxed) != 0; }
inline void wantBullets(bool value) { ring().bulletsWanted.store(value ? 1 : 0, std::memory_order_relaxed); }
inline void noteBullet(unsigned long long key, const float start[3], const float pos[3], float speed, float calibre)
{
    Ring& r = ring();
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    unsigned i = 0;
    while (i < r.bulletCount && r.bullets[i].key != key) ++i;
    if (i < Ring::kBullets)
    {
        if (i == r.bulletCount) ++r.bulletCount;
        Ring::Bullet& b = r.bullets[i];
        b.key = key; b.speed = speed; b.calibre = calibre;
        for (int k = 0; k < 3; ++k) { b.start[k] = start[k]; b.pos[k] = pos[k]; }
    }
    r.lock.clear(std::memory_order_release);
}
template <class F> inline void drainBullets(F f)
{
    Ring& r = ring();
    Ring::Bullet local[Ring::kBullets];
    unsigned n;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    n = r.bulletCount;
    for (unsigned i = 0; i < n; ++i) local[i] = r.bullets[i];
    r.bulletCount = 0;
    r.lock.clear(std::memory_order_release);
    for (unsigned i = 0; i < n; ++i) f(local[i]);
}

// The player that looks aims through the sight of the weapon in the hands. The renderer only looks whether the number changes.
inline void noteSight(bool flat)
{
    ring().sightFlat.store(flat ? 1 : 0, std::memory_order_relaxed);
    ring().sights.fetch_add(1u, std::memory_order_relaxed);
}
inline bool sightFlat() { return ring().sightFlat.load(std::memory_order_relaxed) != 0; }
inline unsigned sightTick() { return ring().sights.load(std::memory_order_relaxed); }

// The muzzle of a hot weapon (GenericFireArm). overheated stays set until the renderer has read it. More than 64 weapons between two frames: the newest ones are left out.
inline bool barrelsWanted() { return ring().barrelsWanted.load(std::memory_order_relaxed) != 0; }
inline void wantBarrels(bool value) { ring().barrelsWanted.store(value ? 1 : 0, std::memory_order_relaxed); }
inline void noteBarrel(unsigned long long key, const float pos[3], const float along[3], float heat, bool ownView, bool overheated)
{
    Ring& r = ring();
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    unsigned i = 0;
    while (i < r.barrelCount && r.barrels[i].key != key) ++i;
    if (i < Ring::kBarrels)
    {
        Ring::Barrel& b = r.barrels[i];
        if (i == r.barrelCount) { ++r.barrelCount; b.key = key; b.overheated = false; }
        for (int k = 0; k < 3; ++k) { b.pos[k] = pos[k]; b.along[k] = along[k]; }
        b.heat = heat; b.ownView = ownView; b.overheated = b.overheated || overheated;
    }
    r.lock.clear(std::memory_order_release);
}
template <class F> inline void drainBarrels(F f)
{
    Ring& r = ring();
    Ring::Barrel local[Ring::kBarrels];
    unsigned n;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    n = r.barrelCount;
    for (unsigned i = 0; i < n; ++i) local[i] = r.barrels[i];
    r.barrelCount = 0;
    r.lock.clear(std::memory_order_release);
    for (unsigned i = 0; i < n; ++i) f(local[i]);
}

// A wheel or a track starts an effect: each of its particle systems is noted once. Seldom, only when the ground under the wheel changes or it touches the ground again.
inline void noteWheelKind(const void* kind)
{
    Ring& r = ring();
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    unsigned i = 0;
    while (i < r.wheelKindCount && r.wheelKinds[i] != kind) ++i;
    if (i == r.wheelKindCount && r.wheelKindCount < Ring::kWheelKinds) r.wheelKinds[r.wheelKindCount++] = kind;
    r.lock.clear(std::memory_order_release);
}
inline bool isWheelKind(const void* kind)
{
    Ring& r = ring();
    bool known = false;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    for (unsigned i = 0; i < r.wheelKindCount && !known; ++i) known = r.wheelKinds[i] == kind;
    r.lock.clear(std::memory_order_release);
    return known;
}
// The templates end with the level.
inline void clearWheelKinds()
{
    Ring& r = ring();
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    r.wheelKindCount = 0;
    r.lock.clear(std::memory_order_release);
}

// Renderer side: takes every pending position (the table is emptied).
template <class F> inline void drainMoves(F f)
{
    Ring& r = ring();
    Ring::Move local[Ring::kMoves];
    unsigned n;
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    n = r.moveCount;
    for (unsigned i = 0; i < n; ++i) local[i] = r.moves[i];
    r.moveCount = 0;
    r.lock.clear(std::memory_order_release);
    for (unsigned i = 0; i < n; ++i) f(local[i].key, local[i].pos[0], local[i].pos[1], local[i].pos[2]);
}

inline bool pop(Event& out)
{
    Ring& r = ring();
    while (r.lock.test_and_set(std::memory_order_acquire)) {}
    const bool any = r.tail != r.head;
    if (any) out = r.events[r.tail++ & (Ring::kEvents - 1u)];
    r.lock.clear(std::memory_order_release);
    return any;
}

// The glow of a lamp of the levels: a flat bright card that hangs beside the light (glow2, glow3, glow4, glowshit, glow_red, also with _xp2). Not the glow sticks and the like.
inline bool isLampGlowName(const char* n)
{
    static const char* const kNames[] = { "glow2", "glow3", "glow4", "glowshit", "glow_red" };
    for (const char* const known : kNames)
    {
        int i = 0;
        while (known[i] && ((n[i] >= 'A' && n[i] <= 'Z') ? char(n[i] + 32) : n[i]) == known[i]) ++i;
        if (!known[i] && (!n[i] || n[i] == '_')) return true;
    }
    return false;
}
inline float glowReach() { return ring().glowReach.load(std::memory_order_relaxed); }
inline void setGlowReach(float value) { ring().glowReach.store(value, std::memory_order_relaxed); }

inline void want(bool value) { ring().wanted.store(value ? 1 : 0, std::memory_order_relaxed); }

} } }

#endif
