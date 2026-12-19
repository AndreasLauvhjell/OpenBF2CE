// [CHOSEN, not recovered] openbf2.mt.deviceThread. The draw thread decides what to draw; the Direct3D 9 runtime and the driver
// took a third of its time. With this switch the draw stage writes its device calls into a ring and the thread "bf2-device"
// makes them, while the draw thread goes on. The calls keep their order.
//
// All code reaches the device through one object (deviceStreamWrap). Only the thread between deviceStreamBegin and deviceStreamEnd
// writes to the ring; every other call goes straight to Direct3D, as before. A call that returns something waits until the ring is
// empty and is then made directly. deviceStreamEnd returns when every call has been made, so "the draw has ended" still means that
// nobody uses the device.
//
// The stream holds plain values and resource pointers only. It is the place where another renderer can read the frame.
// Plan: META\notes\performance\render-thread-w3-2026-12-19.md.
#ifndef BF2_RENDDX9_DEVICESTREAM_H
#define BF2_RENDDX9_DEVICESTREAM_H

struct IDirect3DDevice9;
struct IDirect3DVertexBuffer9;
struct IDirect3DIndexBuffer9;
struct IDirect3DQuery9;

namespace dice {
namespace hfe {
namespace dx9rend {

/// Returns the object that all code uses as the device. The caller's reference moves to it.
IDirect3DDevice9* deviceStreamWrap(IDirect3DDevice9* device);

/// Draw thread: the following device calls of this thread go to the device thread. False when the switch is off.
bool deviceStreamBegin();
/// Draw thread: waits until every call has been made.
void deviceStreamEnd();
/// Before direct work on a resource (a surface or texture lock, D3DX on a surface): waits until the ring is empty.
/// Does nothing on a thread that does not stream.
void deviceStreamSync();
/// Ends the device thread. Before the image unloads.
void deviceStreamShutdown();

/// Buffer locks of the draw stage. Returns memory that is copied into the buffer at this place of the stream, or null: then the
/// caller locks the buffer itself (the stream is empty by then). `lockBytes` goes to Direct3D, `copyBytes` is what the caller may write.
void* deviceStreamLock(IDirect3DVertexBuffer9* buffer, unsigned int offset, unsigned int lockBytes, unsigned int copyBytes, unsigned int flags);
void* deviceStreamLock(IDirect3DIndexBuffer9* buffer, unsigned int offset, unsigned int lockBytes, unsigned int copyBytes, unsigned int flags);
/// True when the lock came from deviceStreamLock. False: the caller unlocks the buffer itself.
bool deviceStreamUnlock(void* buffer);

/// Query calls of the draw stage. The result of a streamed query comes one or more calls later: until then S_FALSE.
long deviceQueryIssue(IDirect3DQuery9* query, unsigned long flags);
long deviceQueryGetData(IDirect3DQuery9* query, void* data, unsigned long size, unsigned long flags);

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_DEVICESTREAM_H
