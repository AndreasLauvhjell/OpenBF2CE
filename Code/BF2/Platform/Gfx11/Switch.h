// [CHOSEN, not recovered] DX11/DX12 renderer: the start-up choice between Direct3D 9 and the layer over bf2rhi.
// Set the environment variable BF2_GFX_DX11=1 before the game starts to use D3D11, or BF2_GFX_DX12=1 for D3D12
// (which wins when both are set).
#pragma once

struct IDirect3D9;

namespace bf2gfx11 {

// True when the layer renders (D3D11 or D3D12).
bool active();
// "dx9" (the real Direct3D 9 path), "dx11" or "dx12": the renderer chosen at start. Names the shader cache folders.
const char* rendererName();
// The graphics card that the last device of DX11 or DX12 runs on (BF2_GFX_ADAPTER). Empty before the first one and with DX9.
const char* cardName();
// Why the last Reset of the DX11 or DX12 device failed, with the state of the window and of the card. Empty when none did.
const char* resetFault();
// Alt+Tab in full screen (d9/D9FullScreen.h): the layer calls `wait` on the game thread before it changes the swap chain. It returns when no other thread of the
// engine draws. Null = nobody else draws.
void setQuietEngine(void (*wait)());
// Where the layer writes the few lines that belong in the log of the renderer. Any thread. Null = only the error output.
void setRendererLog(void (*write)(const char* line));
// Direct3DCreate9 of the chosen renderer. `home` is the folder of the game in Documents: the compiled shaders of DX11 and DX12 are kept in
// <home>\cache\_shared\<dx11|dx12>, for all mods and shader sets together. Null or not usable: beside the game executable, as before.
IDirect3D9* createDirect3D(unsigned sdkVersion, const char* home = nullptr);

// Direct3D 9 only: the D3DX that the renderer calls. 25 = the pair of the original game (d3dx9_24.dll compiles the mesh effects, d3dx9_25.dll does the rest), so the
// compiled effects are the same as those of the original. 43 = d3dx9_43.dll with the compiler of d3dx9_31.dll, when a file of the pair is missing or with
// BF2_DX9_D3DX=43 set before the start. The choice is made once and does not change. 0 with DX11 and DX12, which use no D3DX file.
unsigned d3dxGeneration();
// One line for the log: which D3DX runs and why.
const char* d3dxGenerationText();
// D3DXCreateEffectCompiler of d3dx9_24.dll. Null unless d3dxGeneration() is 25.
void* d3dx24CreateEffectCompiler();

// [TEMP] BF2_DX_DRAWSTATS=1: the engine names the kind of draw (the current QueueProfiler title) for the draw counter of the layer. Null = none. Thread local.
void setDrawLabel(const char* label);

} // namespace bf2gfx11

// [CHOSEN, not recovered] Drawing contexts (M12c, openbf2.mt.drawContexts). The engine plays one recorded list on a worker thread into its own
// context of the layer; the owner device joins it, in order, before anything it records later.
struct IDirect3DDevice9;
struct IDirect3DVertexBuffer9;
struct IDirect3DIndexBuffer9;
namespace bf2gfx11 {

// The context this thread records into (see contextBind), else `owner`. For code that holds a device pointer made on another thread.
IDirect3DDevice9* contextDevice(IDirect3DDevice9* owner);
// Owner (draw) thread: opens the context of `slot`; it starts from the owner's state. Null when the layer is off or the owner has recorded commands
// already: then the caller plays the list on its own thread, as before. sealOwner: a list that plays in the middle of the owner's draws (the world pass) -
// the layer sends what the owner has recorded so far to the submit thread first, so the context comes after it (this joins the contexts that are still open).
// ordered (openbf2.mt.drawContexts 3): the context reserves its place in the owner's job queue when it opens, so the seal does not wait for the contexts that are still recording; the submit thread waits at that place until the recording ends.
// placeLater (ordered only): the recording starts now, but its place in the frame is where the owner is when it calls contextPlace. Until then the owner goes on recording what comes before it.
void* contextOpen(IDirect3DDevice9* owner, unsigned slot, bool sealOwner, bool ordered = false, bool placeLater = false);
// Owner thread: gives the context of `slot` its place, behind everything the owner has recorded so far. Nothing to do when it has one. A join, Present or Reset gives it one too.
void contextPlace(IDirect3DDevice9* owner, unsigned slot);
// [CHOSEN, not recovered] Call just before Unlock: only the first `bytes` of the outstanding lock were written. The engine locks whole ring buffers with discard and fills a small part;
// D3D9 maps those for free, this layer copies what was locked. Zero = nothing to upload (a discard still takes fresh memory). Not for nested locks (then the whole range is kept). BF2_DX_LOCKUSED=0 turns it off.
void vertexLockUsed(IDirect3DVertexBuffer9* buffer, unsigned bytes);
void indexLockUsed(IDirect3DIndexBuffer9* buffer, unsigned bytes);
// Worker thread: records into the context until contextClose; `effectStateManager` is the engine StateManager made for the context (effects use it
// instead of the one they were created with). Close ends the recording (it becomes a job for the owner).
// sharedManager: the engine's shared StateManager. Only an effect that has exactly that one installed uses the context's own; a private manager (RaShader::build, raDirectBindings) stays. null = every manager is replaced (old rule).
void contextBind(void* handle, void* effectStateManager, void* sharedManager = nullptr);
unsigned contextClose(void* handle);   // returns the number of draw packets the context recorded
IDirect3DDevice9* contextDeviceOf(void* handle);
// True on a thread that is bound to a recording context (contextBind .. contextClose): a worker that plays a list.
bool onContextThread();
// Owner thread, outside every lock: waits for the open contexts and queues their jobs ahead of the owner's next ones. Present and Reset do it too.
void contextJoin(IDirect3DDevice9* owner);
// BF2_DX_CTXHUDLATE, BF2_DX_CTXFRAMELATE (drawContexts 3): the same, but ordered contexts whose slot is in `keepMask` are not waited for. Their places stay in the owner's queue, Present is
// queued behind them, and the owner waits for one only when it opens that slot again (contextOpen), at Reset, or at the next full join. waitCarried: a context that was already left
// recording by an earlier frame is waited for all the same.
void contextJoinKeep(IDirect3DDevice9* owner, unsigned keepMask, bool waitCarried);
// [CHOSEN, not recovered] BF2_DX_FRAMEFENCE=1 (D3D12). Draw thread, right after Present: does the work of the engine's fence ring of length `ring` (waits until the graphics card has finished
// the frame ring-1 before the one just presented) with the numbers the submit thread keeps anyway. The ring's own event query costs one more command list, one more ExecuteCommandLists and one
// more signal in every frame. BF2_DX_PACEMS=<ms>: a frame that was handed over less than this long ago may stay unfinished (one frame more than `ring`), so a short frame does not wait for the
// submit thread and the card in turn; long frames, where a waiting frame is felt as delay, keep the ring. The mean of many frames decides
// (BF2_DX_PACESTEADY, on), so frames near the limit do not change the rule from one to the next. False: off or not possible, the caller uses its ring.
bool framePace(IDirect3DDevice9* owner, unsigned ring);
// [CHOSEN, not recovered] openbf2.gfx.depthFirst (off by default). Draw thread: `open` before the first solid thing of the world pass, and once more with false behind the last one. What is recorded
// between the two calls (the lists of the contexts that get their place there too) goes to the graphics card together, and the depth of its solid things goes in front of it, so the card does not
// shade pixels that are covered later. The picture stays the same. See rhi/RhiDepthFirst.h.
void depthWindow(IDirect3DDevice9* owner, bool open);

} // namespace bf2gfx11
