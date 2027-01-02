# Multithreading: dos and don'ts

For modders who write shaders or change C++ in this engine. The players' side (what the switches do, how to turn them off) is in [multithreading](multithreading.md) and its
[tutorial](tutorial-multithreading.md). How to bring a shader over from Direct3D 9 is in [shaders from DX9 to DX12](shader-dx9-to-dx12.md).

How sure each statement is: **[tested]** = compiled and run for this guide on 2026-12-26, outside the game. **[fault]** = we made this fault ourselves and repaired it.
**[code]** = read in the source. **[C++]**, **[D3D]** = general knowledge, not tested here. `[CHOSEN, not recovered]`: all of the multithreading is an addition of OpenBF2. The original game draws on the thread that also runs the game.

## The short version

- **You only write shaders or edit textures, maps or `.con` files?** Then you have no thread to think about. Read "If you only write shaders" and stop there.
- **You change C++?** One rule covers most faults: *the draw thread gets finished values, never a pointer to something the game still changes*.
- **Free nothing that a frame on its way can still read.** Most of our crashes were this one.
- **Do not add a thread of your own.** Use the job pool for many equal small jobs, and a draw list for drawing.
- **Put every new parallel path behind a switch** whose value 0 is the old path. Then you can prove who made a fault in one minute.

## Who does what

| Thread | It owns | It must not |
| --- | --- | --- |
| main (game thread) | the game objects, the tick, creating and destroying things, posting jobs | change what the draw that still runs reads |
| `bf2-render` (draw thread) | the Direct3D device, playing the draw lists | walk live game lists, create or destroy game objects |
| `bf2-extract` (spare thread) | building the draw lists and the HUD list of one frame | make device calls: they go into the list |
| `bf2-job-1` ... `bf2-job-N` | their own range of a job | Direct3D, effects, writing to anything shared |
| drawing contexts (DX11/DX12, `openbf2.mt.drawContexts`, off by default) | playing one list each, at the same time as others | share an unlocked renderer object with another list |
| `bf2-send` (server) | building and sending the packets of this tick | change what the AI of the next tick reads |

With `openbf2.mt.render 6` (the default) the draw thread draws frame N while the game thread already makes frame N+1. So "it was right when I queued it" is not enough.
It must still be right one frame later.

## If you only write shaders

A shader cannot make two threads collide. Three habits of old Battlefield 2 shaders still give a wrong picture when several threads draw:

- **Do set every render state your pass needs in the pass itself.** The draw before yours can come from another list, so what it left behind is not what you expect [code].
- **Do give each optional texture a flag of its own** (a `float` that is 1 when the texture is there). Do not test whether the texture is black: a stage that nobody sets can still hold the texture of an earlier draw [fault].
- **Don't count on the order of two draws** unless the engine orders them (transparent things are sorted; opaque things are grouped by shader).

Everything else in this guide is about C++.

## Do

**Data for the draw**

- Do read lights, flames, poses and other game data on the game thread and hand over a finished copy. The draw thread takes the copy [code].
- Do copy values into the call that you put on a draw list, never the address of a member of a live object (template 2).
- Do give a list the values of *its own* frame. A list that plays on another thread can play one frame later than you think [code].
- Do take the values of the main view for a second picture (scope lens, mirror) and change only those that differ. What the game thread published last can already belong to the next frame [code].
- Do use two textures or buffers in turn for contents that are new in every frame. A drawing context can still read the one of the frame before [code].
- Do put back every target, depth buffer and viewport that your pass changes [code].
- Do ask `bf2gfx11::contextDevice(device)` for the device before you read or set a target, a depth buffer or a viewport yourself. `renderDevice()` is always the device of the draw thread.
  A list that plays on a drawing context gets the values of a later part of the frame from it [fault: all smoke gone].
- Do call `flushRenderTargetsSeam()` before you hand a list to a drawing context in a new way of your own. A target change waits until the next draw, and a context copies what the device has now [fault: all objects of the night maps black].
- Do give a list the render target of *its own* place in the frame (`drawThreadStateKeepTargets`). "The target of the frame" is one value on the renderer, and the end of the post-production sets it back
  to the back buffer. A list that started late then drew the ground under the finished picture [fault: black ground, only now and then].

**Freeing things**

- Do call `mt::waitForDraw()` on the game thread before you free or replace something that a draw can hold: a texture, a template, a list of instances (see `Geom/SkyDome.cpp`). It costs nothing when no draw runs.
- Do keep a reference on each texture that you publish for the draw, and drop the old reference *after* you let go of the lock: the last `Release` frees, and that can take long or take other locks [code].
- Do take an object out of every queue when it is destroyed. The queues hold plain pointers [fault].
- Do free what waits for "three frames later" by hand at a round reset and a level unload. After the last frame of a map there are no more frames [fault].

**Jobs**

- Do give each item a place of its own in the result, and let the game thread add up or apply the results in order after the jobs (template 1).
- Do take all memory before the job starts: `resize` first, then `parallelFor`.
- Do make each piece of work large enough. Waking a worker that sleeps takes 20 to 60 microseconds [code]. A whole job shorter than about 100 microseconds is hardly worth it.
- Do keep random numbers per job, with a seed that depends on the item and not on the thread.

**Locks and flags**

- Do hold a lock for as few lines as you can: take the data out, let go, then work with it.
- Do take two locks in the same order everywhere. In the DX11/DX12 layer: context lock first, then the shared one (`d9/D9Internal.h`).
- Do use `std::atomic` for a flag between threads, and write the flag *last*: first the data, then `store(release)`. The reader does `load(acquire)` first, then reads the data [C++].
- Do put counters that different threads write on lines of their own (`mt::Padded<T>`). Two counters side by side make both threads wait for the same piece of memory [fault: draw statistics that all contexts raised].

**Threads and switches**

- Do start a thread with `mt::startEngineThread("name", ...)` if you really need one. On x86 a plain `std::thread` rounds numbers in another way than the game thread [code]. `join` it before the program ends.
- Do read a switch once per frame and keep the value until the frame ends.
- Do build `BF2.exe` and `RendDX9.dll` together after any change in `Core/Mt/MtSwitches.h`. A mix stops at the start with `switch table mismatch`.

## Don't

- **Don't call Direct3D, an effect or a texture load from a job.** The texture and font managers have no lock of their own. Code that can run beside the object pass takes `passjobs::LoadLock` for a load [fault].
- **Don't write to a shared variable from a job**, not even `++count`. We tried it for this guide: 381 174 expected, 136 711 counted [tested].
- **Don't write to shared places from the object pass.** Use `passjobs::write`, `writePointer` and `call`: they put the write on a list, and the game thread carries it out in the original order.
- **Don't start a `parallelFor` inside a job, or from two threads.** The pool takes one job at a time. On the client the game thread posts them.
- **Don't let an exception leave a job.** The process ends [C++].
- **Don't call `mt::waitForDraw()` from a job or while you build a draw list.** The draw waits for the lists. If the thread that builds them waits for the draw, both stand still, and the wait gives up only after 10 seconds [code].
- **Don't hold a lock while you wait** for another thread or for the graphics card.
- **Don't read files, call Direct3D or write to the log under a lock that the draw path takes** [code].
- **Don't trust `static` variables in a function that several threads can now enter.** Much of the original code keeps scratch values there, because it had one thread. Look for them before you put old code into a job [code].
- **Don't trust "it only reads".** Many getters of the engine fill a cache at the first call: the matrices of a view, the bones of a soldier, the first build of a shader [fault, all three].
- **Don't use `volatile` or a plain `bool` as a signal between threads** [C++].
- **Don't copy a `std::string` or `std::vector` that another thread may be changing.** You get half of the old one and half of the new one [fault].
- **Don't remember an object by its address alone.** A new object can get the address of a freed one. Keep an age counter or a serial number beside it [code].
- **Don't set an effect value only "when it changed" without asking who changed it.** With `BF2_DX_CTXEFFECT` each drawing context has its own copy of an effect. Compare serial numbers, and send everything when in doubt [fault: far hills flat green].
- **Don't keep a `static` for something both modules need.** `BF2.exe` and `RendDX9.dll` each have their own copy of every static in a header. Shared things go into the table in `MtSwitches.h`. `RendDX9.dll` also cannot call functions of `BF2.exe` [fault].
- **Don't repair a fault with a `Sleep`.** It makes the fault rarer, so you find it later.
- **Don't multithread what is not slow.** Measure first. With heavy shaders the graphics card is usually the limit, and more threads do nothing for the frame rate then.

## Template 1: many equal things on the job pool

Compiled and run outside the game: the same answer in 200 runs with 2 workers (half of them in mixed order) and in one run without workers. ThreadSanitizer found no data race [tested].
The include paths start at `Code/BF2`.

```cpp
#include "Core/Mt/JobPool.h"
#include <cmath>
#include <vector>

namespace mt = dice::hfe::mt;

struct Point  { float x, y, z; };
struct Result { float distance; bool isNear; };
struct Work   { const Point* points; Result* results; float limit; };      // plain data only

// Runs on any thread, in any order, several at the same time.
static void distanceJob(void* context, unsigned begin, unsigned end)
{
    const Work& work = *static_cast<const Work*>(context);
    for (unsigned i = begin; i < end; ++i)
    {
        const Point& p = work.points[i];
        Result& r = work.results[i];                    // place i belongs to item i alone
        r.distance = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
        r.isNear = r.distance < work.limit;
    }
}

// Game thread.
static unsigned countNear(const std::vector<Point>& points, std::vector<Result>& results, float limit)
{
    results.resize(points.size());                      // all memory is taken before the jobs start
    Work work = { points.data(), results.data(), limit };
    mt::JobPool::instance().parallelFor(static_cast<unsigned>(points.size()), 64, distanceJob, &work, "job: distances");

    unsigned count = 0;                                 // all jobs are done here: the game thread adds up, in order
    for (std::size_t i = 0; i < results.size(); ++i)
        count += results[i].isNear ? 1u : 0u;
    return count;
}
```

`64` is the smallest piece a thread takes. This works in `BF2.exe`. In `RendDX9.dll` call `mt::sharedParallelFor` with the same arguments, and only when `mt::onGameThread()` and `mt::sharedPoolWorkers() > 0`; otherwise call
`distanceJob(&work, 0, count)` yourself. On the server the pool has no workers unless somebody sets `openbf2.mt.workers`; the same code then runs on one thread.

## Template 2: a renderer call that can be recorded

A renderer function can be called while a thread builds a draw list. Then it must not touch the device. It puts itself and a copy of its values on the list, and the draw thread plays it later.
`Glow` and `drawGlow` stand for your own effect [tested with a stand-in for the drawing, not in the game].

```cpp
#include "RendDX9/DrawList.h"

namespace dx9rend = dice::hfe::dx9rend;

static void glow(const Glow& live)
{
    if (dx9rend::DrawList* const list = dx9rend::drawListRecording())
    {
        struct Call
        {
            float strength;                             // the value, not a pointer to the live object
            static void run(const void* p) { drawGlow(static_cast<const Call*>(p)->strength); }
        };
        const Call call = { live.strength };
        dx9rend::drawListAdd(*list, call);
        return;
    }
    drawGlow(live.strength);                            // nobody records: straight to the device
}
```

- `Call` is copied byte by byte. Plain numbers and pointers only: no `std::string`, no `std::vector`, no reference counter.
- An array goes behind the call: `drawListAdd(*list, call, data, bytes)`, and `drawListData<Call>(p)` reads it in `run`.
- A pointer to a buffer, texture or effect may stand in a `Call`. Whoever frees it must call `mt::waitForDraw()` first.

## Step by step: put old code on several threads

1. **Measure.** `BF2_STAGETIMES=1` or `BF2_DX_SAMPLER=2` says where the time goes. Leave alone what takes less than about 0.1 ms.
2. **List what the code writes.** Members, statics, caches behind getters, reference counters. Follow every call it makes.
3. **List who else reads or writes that** during the same time: the tick, the draw of the frame before, the draw lists, the HUD.
4. **Split it in three:** collect the inputs (game thread), work (jobs, no shared writes), apply the results in the old order (game thread).
5. **Add a switch** (below). Value 0 runs the old code, unchanged.
6. **Test** with the list in "Before you share".

### Add a switch

1. `Core/Mt/MtSwitches.h`: a name in the `enum` right before `ItemCount`, with a comment that says what it does.
2. The same place at the end of the list in `itemName()`. The order must be the same.
3. The start value in `initialise()`. New things start at 0.
4. Raise `kTableVersion`.
5. `Game/Main/OpenBF2Console.cpp`: a line `BF2_MT_CONSOLE("mt.myThing", MyThing)`.
6. A row in the table of [multithreading](multithreading.md).
7. Build `BF2.exe` and `RendDX9.dll`, and copy both.

## What you see and why

| What you see | Usual cause | First test |
| --- | --- | --- |
| Crash now and then, at another place each time | something was freed while the draw still read it | `openbf2.mt.render 0`: is it gone? Then `BF2_MEMGUARD=1` (it watches the memory of `RendDX9.dll`) and read the log |
| Crash at map change or round start | something waited for a frame that never came, or a list still played | `openbf2.mt.render 0` |
| Things flicker, or stand in the pose of another frame | live data read on the draw thread | `openbf2.mt.packet 0` and `openbf2.mt.render 0` |
| Right for one frame, wrong from then on | a value that is "only set when it changes" got lost in a copy | `openbf2.mt.drawContexts 0` |
| Wrong texture or colour on some objects | a state left behind by another list | set the state in the pass |
| The game stands still for ever | two threads wait for each other, or a lock is held during a wait | the log: `[watchdog]`, `[queue wait]` |
| The picture stands still for 10 s and goes on | a job or list waited for the draw | the log: `[mt] a wait for the draw gave up after 10 s` |
| Another answer in each run | the order of the jobs decides | `openbf2.mt.shuffle 1` makes it happen more often |
| Right, but slower than before | jobs too small, a shared counter, or a lock per item | larger pieces, one counter per thread |

`openbf2.mt.workers 0` puts all jobs back on the game thread. `openbf2.mt.render 0` puts the draw back there. If a fault stays with both at 0 and `openbf2.mt.packet 0`, it is probably not a threading fault.

## Faults we made, and what they taught

| What happened | Cause | Rule |
| --- | --- | --- |
| Water and far leaves missing | two list builders took the same entry from a pool without a lock | a pool that two threads use needs a lock, or one pool per thread |
| Crash during a fight with explosions | a projectile was freed while it stood in a draw queue | leave the queue before you die |
| Crash at every map change with expansion pack lights | lights waited three frames for their end, and the map had no more frames | empty the waiting list by hand |
| Far hills flat green | a context set a value in its own copy of an effect, and the copy was thrown away | bring written values back, or send them every time |
| All smoke gone with `openbf2.gfx.smokeLightMap 1` | the pass asked the draw thread's device for the target to go back to, but its list played on a drawing context | take the device from `contextDevice` |
| Shader constants of zero on Kubra Dam | constant memory was used again while an old draw still pointed at it | ask for the age before every use, on every path |
| Picture stood still for 2 s, or a crash later | a query wrote into the command list without the lock | every writer takes the lock, also the small ones |
| Six threads slower than one | each draw took a shared lock and raised a shared counter | keep the last answer per thread |
| Frame lines in the menu had the colours of another picture | an empty texture was not cleared, so the one of the draw before stayed | set or clear every texture you read |

## Before you share

- [ ] The switch at 0 gives the old picture and the old behaviour.
- [ ] Same picture with the switch at 0 and 1, from the same place.
- [ ] `openbf2.mt.shuffle 1` for some minutes: nothing changes.
- [ ] `openbf2.mt.workers 0` and `3`, `openbf2.mt.render 0` and `6`.
- [ ] DX9, and DX11 and DX12 with the speed switches (`+dx11 2`, `+dx12 2`): they use more threads than the plain start.
- [ ] Three map changes in a row, a round restart, and Alt+Tab in full screen.
- [ ] A fight with explosions and vehicles, not only a quiet place.
- [ ] A slow computer too. Faults hide on a fast one, because the draw is finished before the game thread needs it.
- [ ] You wrote down which threads can enter your code. One comment line is enough.
