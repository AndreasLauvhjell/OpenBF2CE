// [CHOSEN, not recovered] openbf2.mt.drawContexts: plays a recorded DrawList on a worker thread into a drawing context of the DX11/DX12 layer
// (Platform/Gfx11). Off (value 0), on D3D9, or when the layer refuses the context: exactly DrawList::play() on the calling thread, as before.
#ifndef BF2_RENDDX9_DRAWLISTCONTEXTS_H
#define BF2_RENDDX9_DRAWLISTCONTEXTS_H

#include "DrawList.h"
#include "DrawThreadState.h"

namespace dice {
namespace hfe {
namespace dx9rend {

/// `world`: a list of the world pass (terrain), played in the middle of the draw thread's own recording: needs openbf2.mt.drawContexts 2, starts from a copy of the
/// shader constants as they are when it is called, and the layer sends what the draw thread recorded so far first.
/// Draw thread. `slot` is the order of the play sites (shadows 0): the layer joins the recordings in slot order, ahead of what the owner records later.
/// `level`: the openbf2.mt.drawContexts value a world list needs (2: terrain lists; 3: ordered contexts, the other world lists: they reserve their place in the owner's queue and do not make the next seal wait).
void playList(const DrawList& list, unsigned slot, bool world = false, unsigned level = 2);
/// Draw thread: starts a world list on its worker BEFORE its turn in the frame. playListPlace(slot) says later where it belongs; the draw thread may draw what comes first in between. The list starts
/// from the draw thread's device state, effect values and shader constants as they are now. False: nothing was started (the switch, no free worker, or the layer refused): play it at its turn.
bool playListAhead(const DrawList& list, unsigned slot);
void playListPlace(unsigned slot);
/// Draw thread: waits until every list given to playList has been recorded and hands the recordings to the layer. Needed before the list memory is
/// reused and before the draw phase that says "poses are no longer read". Does nothing when no list is on a worker.
void playListsJoin();
/// Draw thread: waits until the worker of `slot` has finished the list it was given (the list memory of that slot may be reused afterwards).
void playListWait(unsigned slot);
/// Draw thread: true when `slot` can take a list now without a wait (no worker yet, or its worker has finished), and a recording thread may start (the processor limit). BF2_DX_CTXSTEAL.
bool playListSlotIdle(unsigned slot);
/// Draw thread: waits for EVERY worker including the carried HUD context (BF2_DX_CTXHUDLATE) and joins all contexts. For a device loss / Reset, a level unload and shutdown: nothing may play
/// engine objects (effects, buffers, textures) while they are released.
void playListsJoinAll();
/// Draw thread: waits for the worker of every list except the HUD. The lists handed over so far do not see what this thread changes on the renderer after that (the lens of a PiP scope has its own
/// view, targets and depth buffer), and their slots can take the lists of the second picture.
void playListsWaitWorld();
/// [CHOSEN, not recovered] BF2_DX_CTXFRAMELATE=1 (drawContexts 3, off by default; or a hex mask of slots): the draw thread does not wait at the end of the frame for the contexts of the plants, grass,
/// roads, sky, decals, particles, weather and HUD. Present is queued behind their places and the next frame starts beside them. "A draw is in flight" (waitForDraw) then lasts until the last of them
/// has finished, so what frees engine objects waits for them as before. Terrain, shadows and the ranges of the world queues are always waited for: the frame end reuses what they read.
/// Draw thread, start of an overlapped draw: the number of the frame its game thread gave it. Lists given to playList until playListsJoin belong to it. 0: the frame waits for all its contexts.
/// `ring`: the frame draws from its own side of the frame ring; only then BF2_DX_CTXWORLDLATE lets the contexts of the world queues go on too.
void playListsBeginFrame(unsigned frame, bool ring);
/// Draw thread: the slots of the world queues that this frame does not wait for at its end (BF2_DX_CTXWORLDLATE, renderQueuesLateSlots), 0 = it waits for all of them.
unsigned playListsWorldLate();
/// RenderQueues.cpp: those slots as the switches have them now, 0 = off. The game thread waits for older frames before it fills a ring side again when this is not 0.
unsigned int renderQueuesLateSlots();
/// Draw thread, after the shadow maps: waits for the shadow list only; contexts carried over from the last frame go on.
void playListsJoinShadows();
/// Draw thread, when the draw has left the game objects: in place of setDrawInFlight(false). With contexts still recording the last one of them clears the flag.
void playListsReleaseDraw();
/// Game thread, right before setDrawInFlight(true) for the next draw: contexts of the last frame do not clear the flag any more.
void playListsNextDraw();
/// Any thread but a worker: waits for the contexts of every frame but `frame`. What frames use in turn (view copies, lists) may be written again then.
void playListsWaitOlder(unsigned frame);
/// Hud job thread: with BF2_DX_CTXHUDLATE=1 waits for the HUD context of the last frame before the deferred HUD list of two frames ago is cleared and filled again. Otherwise nothing.
void hudJobWait();

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
