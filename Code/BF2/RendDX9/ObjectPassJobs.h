// [CHOSEN, not recovered] openbf2.mt.objectJobs: the object pass on the job pool.
//
// Retail draws one object after the other, and each draw writes to shared places: the render queues, the entry pool, the
// material parameter blocks of the mesh template. Here several threads draw different objects at the same time. Each chunk
// of objects gets a context with its own entry pool and packet arena, and every shared write is put on a list instead of
// being done. When all objects are drawn the game thread carries out the lists in the original object order, so the queues
// and the material blocks end up as after the serial pass.
//
// At the end of each object its live parameter block is copied into the context's packet arena. The sweep of the frame
// packet (renderPacketExtractBegin) then has nothing left to do for this frame.
//
// An object whose draw cannot run off the game thread (unknown geometry, lightmap to load, additive glass) is drawn by the
// game thread at its place in the order while the lists are carried out.
//
// Owner of the code: RenderQueues.cpp (the pool and arena internals live there). RendDX9.dll only.
#ifndef BF2_RENDDX9_OBJECTPASSJOBS_H
#define BF2_RENDDX9_OBJECTPASSJOBS_H

#include <cstring>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace passjobs {

struct Context;

/// The context of the object this thread draws, null outside the pass jobs.
extern thread_local Context* t_context;
inline bool active() { return t_context != 0; }

// Writes to data that several objects share. Done at once outside the pass jobs, else put on the list.
void writeWord(void* target, unsigned int bits);
void writePointer(void* target, void* value);
void addWord(unsigned int* target, unsigned int amount);
typedef void (*CallFn)(void* a, void* b);
void call(CallFn function, void* a, void* b);

/// A shared parameter holder value of four bytes (float, int, unsigned, 32-bit bool).
template <class T> struct Same { typedef T Type; };     // the value converts to the target's type
template <class T> void write(T& target, typename Same<T>::Type value)
{
    static_assert(sizeof(T) == sizeof(unsigned int), "writeWord copies four bytes");
    unsigned int bits;
    std::memcpy(&bits, &value, sizeof(bits));
    writeWord(&target, bits);
}
/// The one-byte fields (bools of the material parameter holder).
inline void storeByte(void* target, void* value)
{
    *static_cast<unsigned char*>(target) = static_cast<unsigned char>(reinterpret_cast<std::size_t>(value));
}
inline void write(unsigned char& target, unsigned char value)
{
    call(&storeByte, &target, reinterpret_cast<void*>(static_cast<std::size_t>(value)));
}

/// openbf2.mt.shadowFresh. The mesh draw copied the sun shadow matrices of its record into this object parameter block
/// (Ra::RaObjectParameters). withWorld: multiplied by the block's world matrix, and without the occluder matrix.
/// Call before the entries of the block are queued.
void noteShadowBlock(const void* objectParameters, bool withWorld);

/// True: the draw of item `index` may run on a worker. Called on a worker; must not change anything.
typedef bool (*TestFn)(void* user, unsigned int index);
typedef void (*DrawFn)(void* user, unsigned int index);

/// A job that runs beside the pass (openbf2.mt.tailJobs). It has no context: it must not add render queue entries.
struct SideJob
{
    void (*run)(void* user);
    void* user;
};

/// Game thread. Draws the items 0..count-1 on the job pool and carries out their lists in item order.
void run(unsigned int count, TestFn test, DrawFn draw, void* user);

/// Game thread. Side jobs for the next run(), which returns when they are done too.
void setSideJobs(const SideJob* jobs, unsigned int count);
/// Game thread, after the object pass: true when a run() did the side jobs. False: the pass was serial and nothing ran.
bool takeSideJobsDone();

// openbf2.mt.passEarly. The jobs of the pass write nothing that the previous draw reads, so they may run while it still
// draws. Everything else has to wait for draw phase 2: carrying out the lists (queues, material blocks), the objects that
// the game thread draws, and the jobs in `late`, which run beside that.
typedef void (*GateFn)(void* user);
/// Game thread, before the object pass: `gate` waits for the draw. run() calls it between its two halves.
void setGate(GateFn gate, void* user, const SideJob* late, unsigned int lateCount);
/// Calls the gate if it has not been called. For a pass that does not use the jobs, before its first object.
void passGate();
/// True until the gate was called. An object whose draw reads the second view is then left to the game thread.
bool gatePending();
/// Game thread, after the object pass: true when run() did the late jobs.
bool takeLateJobsDone();

/// Resource loads (textures, fonts) while several threads draw: the managers have no lock of their own. Does nothing
/// outside the pass jobs.
struct LoadLock
{
    LoadLock();
    ~LoadLock();
private:
    LoadLock(const LoadLock&);
    LoadLock& operator=(const LoadLock&);
    bool m_locked;
};

/// BF2Render.cpp: the early object pass of the frame ring may use the jobs; it calls renderPacketExtractBegin afterwards.
void setAllowed(bool allowed);
bool allowed();

} // namespace passjobs
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_OBJECTPASSJOBS_H
