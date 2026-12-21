// Batches menu quads, clips geometry and flushes on rendering-state changes.

#ifdef BF2_IMAGE_RENDDX9
#if !defined(_MSC_VER)
// [CHOSEN, not recovered] Compiler-typed native table entries.
#include "../../../RendDX9Abi/NativeVtable.h"
#include "IQuadDrawer.h"
#endif

#include "../../../RendDX9Abi/ThunkAbi.h"
#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../../RendDX9Abi/ModuleCommon.h"
#include "../../../RendDX9Abi/BfMemory.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"
#include "../../Core/EventManager.h"
#include "../../RendDX9/RendDX9Base.h"
#include "../../RendDX9/ShaderParameter.h"
#include "../../RendDX9/QueueProfiler.h"
#include "../../External/BFMeme/QuadTextEffect.h"
#include "../Debug.h"                         // renddx9abi::Debug, PE 0x10074300 / 0x10074690
#include "../../RendMisc/IRenderView.h"
#include "../../Core/PerfCache.h"
#include "../../Core/Mt/MtSwitches.h"
#include "QuadRecordMove.h"                     // [CHOSEN, not recovered]
#if !defined(_MSC_VER)
#include "../../Platform/X87Compat.h"
#endif

#include <cmath>
#include <stddef.h>
#include <string.h>
#include <new>
#include <vector>                             // [CHOSEN, not recovered] HUD geometry recordings

namespace dice {
namespace hfe {
namespace dx9rend {
extern void* g_shaderManager;                       // dword_1023B97C
extern void* g_rendererBase;                        // dword_1023B970 - the RendDX9Base (modeHeight)
void* shaderManagerGetEffect(void*, const char*);   // sub_10022EF0
void  effectBeginTechniqueStates(void*, const std::string&);
void  effectEndTechniqueStates(void*, const std::string&);
class Effect;
void* effectD3dxHandle(void* effect);           // [CHOSEN, not recovered]
void* effectGetShaderParameter(Effect*, const std::string&);   // sub_1001E420
int   bufferManagerSwapPool(int value);             // sub_100113B0 - BufferManager+0x08
void* bufferManagerCreateVertexBuffer(unsigned int count, unsigned int stride,
                                      unsigned int usage, const char* name);
// BufferManager.cpp - the shipped inline owner-side release: `if (!--wrapper[1]) { sub_10014510;
// engineFree }`, one seam. The destructor below makes it at 0x1008B23C..0x1008B259.
void  vertexBufferRelease(void* wrapper);
void* vertexBufferLock(void* wrapper, unsigned int offsetVerts, unsigned int countVerts,
                       unsigned int flags);          // sub_10014630
bool  vertexBufferUnlock(void* wrapper);             // sub_10014690

// Render-state and vertex-buffer operations used by the draw core.
void  stateManagerPush();                            // sub_100261A0 on dword_1023B984
void  stateManagerPop();                             // sub_100261B0
void  vertexBufferBindStream(void* wrapper, unsigned int stream);   // sub_100146C0
void  rendererDrawPrimitive(unsigned int primCount, unsigned int type,
                            unsigned int startVertex);              // sub_10005870
IRenderView* rendererGetRenderView();                // Renderer::getRenderView (0x1000CAF0)
bool  effectSetTechniqueByName(void* effect, const std::string& name);
unsigned int effectBegin(void* effect);              // sub_1001D780
void  effectBeginPass(void* effect, unsigned int index);   // sub_1001DBB0
void  effectEnd(void* effect);                       // sub_1001D7E0
}
namespace geom {

class MemeTexture;   // MenuRend/MemeTexture.cpp - the virtual dims/uv getters the batcher calls
void* memeTextureEngineTexture(const MemeTexture* texture);   // its +0x2C EngineTexture

extern const unsigned int CID_QuadDrawer  = 81031u;  // dword_1020AEF0
extern const unsigned int IID_IQuadDrawer = 80031u;  // queryInterface, 0x1008CA80


// The draw request - the 0xBC-byte block BF2's menu hands to every submit (read from the fields
// sub_1008B480 touches). Corners are 8 dwords each - the same shape the clip scratch uses.

struct QuadCorner
{
    float x, y, z;          // +0x00  screen-space; submit subtracts the half-pixel 0.5 from x/y
    float r, g, b, a;       // +0x0C  colour as four floats
    float pad;              // +0x1C
};

struct QuadDrawRequest
{
    float*        clipRect;     // +0x00  {x, y, w, h} or null = no clipping
    unsigned char blendByte;    // +0x04  cached-state key
    unsigned char pad05[3];
    unsigned int  stateDw08;    // +0x08  cached-state key (ctor default 7)
    unsigned int  stateDw0C;    // +0x0C  (default 8)
    unsigned int  stateDw10;    // +0x10  (default -1)
    unsigned int  stateDw14;    // +0x14  (default -1)
    unsigned char stateByte18;  // +0x18  cached-state key
    unsigned char pad19[3];
    MemeTexture*  texture2;     // +0x1C  the second texture layer, or null
    // +0x20: zeroed by every client Quad constructor and never read by the retail submit.
    // [CHOSEN, not recovered] OpenBF2 mod: the client's Quad::textEffect (QuadTextEffect.h).
    unsigned int  textEffect;   // +0x20
    unsigned char pad24[0x40 - 0x24];
    QuadCorner    corner[4];    // +0x40 / +0x60 / +0x80 / +0xA0
};

#if defined(_M_IX86)
static_assert(sizeof(QuadDrawRequest) == 0xC0, "the corners end at +0xC0; submit reads none beyond");
static_assert(offsetof(QuadDrawRequest, textEffect) == 0x20, "Quad::textEffect at +0x20");
static_assert(offsetof(QuadDrawRequest, corner) == 0x40, "x86 Quad corners at +0x40");
#else
static_assert(offsetof(QuadDrawRequest, textEffect) == 0x28, "x64 Quad::textEffect at +0x28");
// [PLATFORM] x64: the client's native dice::meme::Quad (External/BFMeme/Quad.h) - a pointer clip,
// an intptr_t texture2 and eight dwords before the corners.
static_assert(offsetof(QuadDrawRequest, texture2) == 0x20, "x64 Quad texture2 at +0x20");
static_assert(offsetof(QuadDrawRequest, corner) == 0x48, "x64 Quad corners at +0x48");
static_assert(sizeof(QuadDrawRequest) == 0xC8, "x64 Quad is 0xC8 bytes");
#endif

// One batch vertex - 44 bytes, 11 dwords, read from the immediate-mode append:
struct QuadVertex
{
    float x, y, z;          // +0x00
    float r, g, b, a;       // +0x0C
    float u1, v1;           // +0x1C  the submitting texture's uv
    float u2, v2;           // +0x24  the second layer's uv
};

static_assert(sizeof(QuadVertex) == 44, "the batch strides by 44 - see the ctor's zeroing loop");

namespace {
// [CHOSEN, not recovered] openbf2.hud.halfPixel: how far submit moves a quad's corners to hit pixel
// centres under the D3D9 sampling rule. 0 = retail (half a HUD unit, right only where one unit is
// one pixel), 1 = half a pixel at the current view scale (default), 2 = none (for a rasteriser
// whose pixel centres already sit at .5, as in D3D10 and later).
int g_halfPixelMode = 1;
float g_halfPixelX = 0.5f, g_halfPixelY = 0.5f;   // in HUD units, refreshed once per batch
// openbf2.hud.atlasInset: 1 = pull a quad's texture coordinates in from the edges of its atlas cell
// by the part of a texel the bilinear filter would otherwise read from the neighbouring cell.
int g_atlasInset = 0;
float g_pixelsPerUnit = 0.0f;                     // window pixels per HUD unit of the current view

void refreshHalfPixel()
{
    g_halfPixelX = g_halfPixelY = 0.5f;
    g_pixelsPerUnit = 0.0f;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    float pixelsX = 0.0f, pixelsY = 0.0f;
    if (view)
    {
        // The ortho view maps HUD units to clip space with proj[0] = 2 / width and proj[5] = 2 / height.
        const float* const viewport = view->getViewport();
        const float* const projection = view->getProjectionMatrixPtr()->m;
        pixelsX = viewport[2] * std::fabs(projection[0]) * 0.5f;   // pixels per HUD unit
        pixelsY = viewport[3] * std::fabs(projection[5]) * 0.5f;
        g_pixelsPerUnit = pixelsX;
    }
    if (g_halfPixelMode == 2)
    {
        g_halfPixelX = g_halfPixelY = 0.0f;
        return;
    }
    if (g_halfPixelMode != 1)
        return;
    if (pixelsX > 0.0f)
        g_halfPixelX = 0.5f / pixelsX;
    if (pixelsY > 0.0f)
        g_halfPixelY = 0.5f / pixelsY;
}

// The texture coordinate range of a quad pulled in from both edges by 0.5 - 0.5 / s texel, where s
// is the number of pixels the quad spends on one texel: the first and last pixel centres then sample
// no further out than the cell's own outermost texel centres. Nothing happens at s <= 1.
void insetCoordinates(float& from, float& to, float halfTexel, float quadPixels)
{
    const float texels = std::fabs(to - from) * 0.5f / halfTexel;
    if (!(texels > 0.0f) || !(quadPixels > texels))
        return;
    const float scale = quadPixels / texels;
    const float inset = (0.5f - 0.5f / scale) * 2.0f * halfTexel;
    const float direction = to > from ? 1.0f : -1.0f;
    from += direction * inset;
    to -= direction * inset;
}

// [CHOSEN, not recovered] openbf2.hud.atlasInset for one quad: corners 0 -> 1 run along u, 0 -> 3
// along v. The texture's half texels are those cached for the batch.
void insetQuad(const QuadDrawRequest* req, bool textured, float halfU, float halfV,
               float& u0, float& v0, float& u1, float& v1)
{
    if (!g_atlasInset || !textured || !(g_pixelsPerUnit > 0.0f) || !(halfU > 0.0f) || !(halfV > 0.0f))
        return;
    const QuadCorner& c0 = req->corner[0];
    const QuadCorner& c1 = req->corner[1];
    const QuadCorner& c3 = req->corner[3];
    insetCoordinates(u0, u1, halfU,
                     std::sqrt((c1.x - c0.x) * (c1.x - c0.x) + (c1.y - c0.y) * (c1.y - c0.y))
                         * g_pixelsPerUnit);
    insetCoordinates(v0, v1, halfV,
                     std::sqrt((c3.x - c0.x) * (c3.x - c0.x) + (c3.y - c0.y) * (c3.y - c0.y))
                         * g_pixelsPerUnit);
}
}

int quadDrawerAtlasInset() { return g_atlasInset; }
void setQuadDrawerAtlasInset(int mode) { g_atlasInset = mode ? 1 : 0; }
int quadDrawerHalfPixelMode() { return g_halfPixelMode; }
void setQuadDrawerHalfPixelMode(int mode)
{
    g_halfPixelMode = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
    refreshHalfPixel();
}

// Batches menu quads by texture and blend/depth state into a dynamic vertex buffer.
// Preserve primary, device-listener and event-listener order and the fixed vertex capacity.
// Device loss/core events can suspend drawing; begin/end capture constrain flush timing.
class QuadDrawer
{
public:
    QuadDrawer();

    void  addRef() { ++m_refCount; }
    int   getRef() const { return m_refCount; }
    int   release();
    void* queryInterface(unsigned int iid) const;

    void  flush();                                  // +0x10
    void  beginFrame();                             // +0x14
    void  resetState();                             // +0x18
    void  endFrame();                               // +0x1C
    void  submit(MemeTexture* tex, QuadDrawRequest* req,
                 float u0, float v0, float u1, float v1);   // sub_1008B480
    // [CHOSEN, not recovered] Geometry recordings (IQuadDrawer, mod/hud-perf).
    int   createRecording();
    void  releaseRecording(int id);
    void  beginRecording(int id);
    void  endRecording();
    bool  replayRecording(int id);
    bool  replayRecordingMoved(int id, float dx, float dy);
    bool  isRecording() const;
    // [CHOSEN, not recovered] openbf2.mt.hudJob, see DeferredFrame.
    void  flushDeferred();
    void  playDeferred(int slot);
    void  handleECCoreEvent(int category, unsigned int id, unsigned char* payload);
    void  onDeviceLost()  { m_suspended = 1; }
    void  onDeviceReset() { m_basePos = 0; m_suspended = 0; }
    void  dtor();

    // [CHOSEN, not recovered] Named native access for QuadOutputCache's shared capture state.
    unsigned char& captureMode() { return m_captureMode; }
    unsigned int& captureVertexCount() { return m_vertexCount; }
    void* capturedTexture() { return m_cachedTexture; }
    const QuadVertex& captureVertex(unsigned int i) { return m_vertices[i]; }

    // The listener thunks receive a subobject: the device listener (shipped this + 4) or the ECCore
    // listener (shipped this + 8).
    static QuadDrawer* fromDeviceListener(void* sub)
    {
        return reinterpret_cast<QuadDrawer*>(static_cast<char*>(sub)
                                             - offsetof(QuadDrawer, m_deviceLostVptr));
    }
    static QuadDrawer* fromECCoreListener(void* sub)
    {
        return reinterpret_cast<QuadDrawer*>(static_cast<char*>(sub)
                                             - offsetof(QuadDrawer, m_ecCoreVptr));
    }

private:
    void  initialize();
    void  cacheState(MemeTexture* tex, QuadDrawRequest* req);
    void  uploadStateParams();                      // sub_1008B290
    void  recordAppended(unsigned int firstVertex);  // [CHOSEN, not recovered] recordings

    void*          m_vptr;
    void*          m_deviceLostVptr;
    void*          m_ecCoreVptr;
    int            m_refCount;
    unsigned char  m_registered;
    unsigned char  m_suspended;
    unsigned char  m_pad12[2];
    unsigned int   m_passIndex;
    void*          m_effect;
    void*          m_params[14];
    unsigned char  m_captureMode;
    unsigned char  m_pad55[3];
    unsigned int   m_basePos;
    unsigned char  m_enabled;
    unsigned char  m_pad5D[3];
    unsigned int   m_vertexCount;
    QuadVertex     m_vertices[24576];
    MemeTexture*   m_cachedTexture;
    MemeTexture*   m_cachedTexture2;
    unsigned char  m_cachedBlend;
    unsigned char  m_pad6D[3];
    unsigned int   m_cachedDw08;
    unsigned int   m_cachedDw0C;
    unsigned int   m_cachedDw10;
    unsigned int   m_cachedDw14;
    unsigned char  m_cachedByte18;
    unsigned char  m_pad81[3];
    float          m_halfTexelU1;
    float          m_halfTexelU2;
    float          m_halfTexelV1;
    float          m_halfTexelV2;
    void*          m_vertexBuffer;
};

#if defined(_M_IX86)
static_assert(sizeof(QuadDrawer) == 0x108098,
              "RefFactory_geom_Meme_QuadDrawer allocates 0x108098 - see 0x1007C950");
#endif

namespace {

void forgetUploadedParams();                  // defined before uploadStateParams

// [CHOSEN, not recovered] OpenBF2 mod: SDF text state. The QuadDrawer is a singleton, and its
// retail size is locked above, so the submit side's cached text mode lives here instead of in the
// object. It is part of the batch key like the cached blend state. Only the thread that submits
// quads reads or writes it; the device thread takes the mode from DeferredBatch::textEffect.
unsigned int g_cachedTextEffect = ::dice::meme::QuadTextEffectNone;

// PortedMenuShader QuadWithTexture passes 3 ("sdf") and 4 ("sdfoutline"), after the retail
// notex/tex/masked passes. Only the mod's shader has them.
const unsigned int kSdfFillPass = 3;
const unsigned int kSdfOutlinePass = 4;
bool g_reportedMissingSdfPass = false;

// [CHOSEN, not recovered] OpenBF2 mod: SDF text tuning, set by the openbf2.hud.font.* console
// commands (RendererConsole.cpp). Outline = reach of the dark rim, fill = growth of the coloured fill past the
// glyph edge, both in HUD units, one value for a 1440p screen and one for 4K. The HUD is laid out
// at 720 units high, so the screen height / 720 is the pixels per unit (2 at 1440p, 3 at 4K); the
// value used is interpolated linearly in that scale. Defaults are the values tested so far.
float g_sdfTuning[4] = { 0.6f, 0.5f, 0.1f, 0.1f };   // outline 1440, outline 4K, fill 1440, fill 4K
void* g_sdfParamOutline = 0;                         // shader SDFOUTLINE of g_sdfParamEffect
void* g_sdfParamFill = 0;                            // shader SDFFILL of g_sdfParamEffect
void* g_sdfParamEffect = 0;                          // effect the two handles were looked up on
float g_sdfLastScale = 0.0f;

void RD9_THUNK qd_addRef(void* s RD9_THUNK_EDX) { static_cast<QuadDrawer*>(s)->addRef(); }
int  RD9_THUNK qd_getRef(void* s RD9_THUNK_EDX) { return static_cast<QuadDrawer*>(s)->getRef(); }
int  RD9_THUNK qd_release(void* s RD9_THUNK_EDX) { return static_cast<QuadDrawer*>(s)->release(); }

void* RD9_THUNK qd_queryInterface(void* s RD9_THUNK_EDX, unsigned int iid)
{
    return static_cast<QuadDrawer*>(s)->queryInterface(iid);
}

void RD9_THUNK qd_flush(void* s RD9_THUNK_EDX)      { static_cast<QuadDrawer*>(s)->flush(); }
void RD9_THUNK qd_beginFrame(void* s RD9_THUNK_EDX) { static_cast<QuadDrawer*>(s)->beginFrame(); }
void RD9_THUNK qd_resetState(void* s RD9_THUNK_EDX) { static_cast<QuadDrawer*>(s)->resetState(); }
void RD9_THUNK qd_endFrame(void* s RD9_THUNK_EDX)   { static_cast<QuadDrawer*>(s)->endFrame(); }
// [CHOSEN, not recovered] Recording slots appended after the retail table.
int  RD9_THUNK qd_createRecording(void* s RD9_THUNK_EDX)          { return static_cast<QuadDrawer*>(s)->createRecording(); }
void RD9_THUNK qd_releaseRecording(void* s RD9_THUNK_EDX, int id) { static_cast<QuadDrawer*>(s)->releaseRecording(id); }
void RD9_THUNK qd_beginRecording(void* s RD9_THUNK_EDX, int id)   { static_cast<QuadDrawer*>(s)->beginRecording(id); }
void RD9_THUNK qd_endRecording(void* s RD9_THUNK_EDX)             { static_cast<QuadDrawer*>(s)->endRecording(); }
bool RD9_THUNK qd_replayRecording(void* s RD9_THUNK_EDX, int id)  { return static_cast<QuadDrawer*>(s)->replayRecording(id); }
bool RD9_THUNK qd_replayRecordingMoved(void* s RD9_THUNK_EDX, int id, float dx, float dy)
{ return static_cast<QuadDrawer*>(s)->replayRecordingMoved(id, dx, dy); }
bool RD9_THUNK qd_isRecording(void* s RD9_THUNK_EDX) { return static_cast<QuadDrawer*>(s)->isRecording(); }

#if !defined(_MSC_VER)
// [CHOSEN, not recovered] Match the shared consumer interface under the native ABI.
void* const kQuadDrawerVtable[] =
{
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, addRef, qd_addRef),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, getRef, qd_getRef),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, release, qd_release),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, queryInterface, qd_queryInterface),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, flush, qd_flush),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, beginFrame, qd_beginFrame),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, resetState, qd_resetState),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, endFrame, qd_endFrame),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, createRecording, qd_createRecording),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, releaseRecording, qd_releaseRecording),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, beginRecording, qd_beginRecording),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, endRecording, qd_endRecording),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, replayRecording, qd_replayRecording),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, replayRecordingMoved, qd_replayRecordingMoved),
    BF2_NATIVE_SLOT(::dice::hfe::geom::IQuadDrawer, isRecording, qd_isRecording),
};
#else
void* const kQuadDrawerVtable[15] =
{
    reinterpret_cast<void*>(&qd_addRef),          // +0x00  0x10132630  ICF_incrementDwordAt0xC
    reinterpret_cast<void*>(&qd_getRef),          // +0x04  0x10051710  ICF_getDwordAt0xC
    reinterpret_cast<void*>(&qd_release),         // +0x08
    reinterpret_cast<void*>(&qd_queryInterface),  // +0x0C
    reinterpret_cast<void*>(&qd_flush),           // +0x10
    reinterpret_cast<void*>(&qd_beginFrame),      // +0x14
    reinterpret_cast<void*>(&qd_resetState),      // +0x18
    reinterpret_cast<void*>(&qd_endFrame),        // +0x1C
    // [CHOSEN, not recovered] Recording slots, IQuadDrawer order.
    reinterpret_cast<void*>(&qd_createRecording), // +0x20
    reinterpret_cast<void*>(&qd_releaseRecording),// +0x24
    reinterpret_cast<void*>(&qd_beginRecording),  // +0x28
    reinterpret_cast<void*>(&qd_endRecording),    // +0x2C
    reinterpret_cast<void*>(&qd_replayRecording), // +0x30
    reinterpret_cast<void*>(&qd_replayRecordingMoved),// +0x34 ()
    reinterpret_cast<void*>(&qd_isRecording)      // +0x38 ()
};
#endif

// Suspends drawing on device loss and resets the vertex cursor before resuming.
// BufferManager recreates GPU resources at priority 3, before this listener at priority 4.
void RD9_THUNK qd_onDeviceLost(void* s RD9_THUNK_EDX)
{
    QuadDrawer::fromDeviceListener(s)->onDeviceLost();
}
void RD9_THUNK qd_onDeviceReset(void* s RD9_THUNK_EDX)
{
    QuadDrawer::fromDeviceListener(s)->onDeviceReset();
}
void RD9_THUNK qd_listenerNullsub(void* RD9_THUNK_EDX) { /* 0x1008AF70: ret */ }

void* const kQuadDrawerListenerVtable[3] =
{
    reinterpret_cast<void*>(&qd_onDeviceLost),    // +0x00
    reinterpret_cast<void*>(&qd_onDeviceReset),   // +0x04
    reinterpret_cast<void*>(&qd_listenerNullsub)  // +0x08
};

// Forwards the event from its listener subobject; userData is the fourth event argument.
void RD9_THUNK qd_handleECCoreEvent(void* s RD9_THUNK_EDX, int category, unsigned int id,
                                     void* /*node*/, unsigned char* payload)
{
    QuadDrawer::fromECCoreListener(s)->handleECCoreEvent(category, id, payload);
}

// The core-event interface has one virtual slot; the adjacent table belongs to the device listener.
#if !defined(_MSC_VER)
// [CHOSEN, not recovered] Match the shared consumer interface under the native ABI.
void* const kQuadDrawerECCoreVtable[] =
{
    BF2_NATIVE_SLOT(::dice::hfe::IEventListener, handleEvent, qd_handleECCoreEvent),
};
#else
void* const kQuadDrawerECCoreVtable[1] =
{
    reinterpret_cast<void*>(&qd_handleECCoreEvent),  // +0x00
};
#endif

// Shared clipping scratch: paired position/color and UV buffers plus triangle-fan output.
// Initialization keeps each position/color vertex's unused eighth word at 1.0.
unsigned int g_clipInitFlags = 0;                  // dword_1024AAA0
float        g_clipUvA[16];                        // dword_1024AA20
float        g_clipUvB[16];                        // dword_1024AA60 (the 8-pair buffer)
float        g_clipScratchB[8 * 8];                // unk_1024A820
float        g_clipScratchA[8 * 8];                // unk_1024A920
float        g_clipFanOut[8 * 11];                 // dword_1024A6C0

// sub_101C4D30 - lerp the 7 meaningful dwords of a scratch vertex (pos3 + colour4).
void clipLerpVertex(float* out, const float* a, const float* b, float t)
{
    for (int i = 0; i < 7; ++i)
        out[i] = (b[i] - a[i]) * t + a[i];
}

} // anonymous namespace

// [CHOSEN, not recovered] openbf2.mt.hudJob: the HUD tree is painted on another thread than the one that owns the device. Between
// quadDrawerBeginDeferred and quadDrawerEndDeferred a flush does not draw: it moves the batch, with the engine textures and the state it
// would have uploaded, to the end of a list. quadDrawerPlayDeferred sends the list on the device thread, with one vertex buffer lock.
// Two lists: the device thread may send the one of frame N while the other thread fills the one of frame N+1.
struct DeferredBatch
{
    void*         texture;
    void*         texture2;
    unsigned char blend;
    unsigned char byte18;
    unsigned int  dw08, dw0C, dw10, dw14;
    unsigned int  textEffect;               // [CHOSEN, not recovered] SDF text: QuadTextEffect of the batch
    unsigned int  first, count;             // in DeferredFrame::vertices
};

struct DeferredFrame
{
    std::vector<DeferredBatch> batches;
    std::vector<QuadVertex>    vertices;
    float view[16];
    float projection[16];
    bool  matrices;
};

static DeferredFrame g_deferred[2];
static int           g_deferredWrite = -1;  // the list that a flush writes to. Only the painting thread uses it between begin and end

// dword_10247C38 - ModuleGeomMisc's singleton instance slot. Now non-null: the class registers.
extern IBase* g_QuadDrawer;


// Creates shader parameters and a dynamic default-pool vertex buffer, then registers device and core listeners.

// PE 0x1008B0E0
QuadDrawer::QuadDrawer()
    : m_vptr(const_cast<void**>(kQuadDrawerVtable))
    , m_deviceLostVptr(const_cast<void**>(kQuadDrawerListenerVtable))
    , m_ecCoreVptr(const_cast<void**>(kQuadDrawerECCoreVtable))
    , m_refCount(1)
    , m_registered(0)
    , m_suspended(0)
    , m_captureMode(0)
    , m_basePos(0)
    , m_enabled(1)
    , m_vertexCount(0)
    , m_cachedTexture(0)
    , m_cachedTexture2(0)
    , m_cachedBlend(1)
    , m_cachedDw08(7)
    , m_cachedDw0C(8)
    , m_cachedDw10(0xFFFFFFFF)
    , m_cachedDw14(0xFFFFFFFF)
    , m_cachedByte18(0)
    , m_halfTexelU1(0.0f)
    , m_halfTexelU2(0.0f)
    , m_halfTexelV1(0.0f)
    , m_halfTexelV2(0.0f)
    , m_vertexBuffer(0)
{
#if defined(_M_IX86)
    static_assert(offsetof(QuadDrawer, m_deviceLostVptr) == 4
                      && offsetof(QuadDrawer, m_ecCoreVptr) == 8,
                  "the listener thunks are handed this + 4 and this + 8");
#endif
    // [CHOSEN, not recovered] Retain defined native padding/pass-index storage;
    // PE 0x1008B0E0 leaves those bytes unwritten before the initialization call.
    m_pad12[0] = 0; m_pad12[1] = 0;
    m_pad55[0] = 0; m_pad55[1] = 0; m_pad55[2] = 0;
    m_pad5D[0] = 0; m_pad5D[1] = 0; m_pad5D[2] = 0;
    m_pad6D[0] = 0; m_pad6D[1] = 0; m_pad6D[2] = 0;
    m_pad81[0] = 0; m_pad81[1] = 0; m_pad81[2] = 0;
    m_passIndex = 0;

    ::memset(m_vertices, 0, sizeof(m_vertices));   // the shipped 24576-iteration zeroing loop

    initialize();
}

// Looks up the menu effect and its 14 parameters, creates the dynamic default-pool vertex
// buffer, then registers the device-lost/reset listener and the ECCore handler. Called once,
// as the constructor's last action.
// PE 0x1008AC10
void QuadDrawer::initialize()
{
    m_effect = ::dice::hfe::dx9rend::shaderManagerGetEffect(
        ::dice::hfe::dx9rend::g_shaderManager, "mods/xpack/shaders/PortedMenuShader");

    static const char* const kParamNames[14] =
    {
        "matWORLD", "matVIEW", "matPROJ", "ALPHABLEND", "SRCBLEND", "DESTBLEND",
        "ALPHATEST", "ALPHAFUNC", "ALPHAREF", "ZMODE", "ZFUNC", "ZWRITEENABLE",
        "TEXLAYER0", "TEXLAYER1"
    };
    // [CHOSEN, not recovered] The null-effect and null-event-manager guards below are native
    // additions: PE 0x1008AC10 calls lookupParameterOnce (0x1001E420) on the effect and the event
    // manager's slot +0x2C unguarded, a null dereference when either is missing.
    for (int i = 0; i < 14; ++i)
        m_params[i] = m_effect
            ? ::dice::hfe::dx9rend::effectGetShaderParameter(
                  static_cast<::dice::hfe::dx9rend::Effect*>(m_effect), std::string(kParamNames[i]))
            : 0;

    const int savedPool = ::dice::hfe::dx9rend::bufferManagerSwapPool(0);   // default
    m_vertexBuffer = ::dice::hfe::dx9rend::bufferManagerCreateVertexBuffer(
        24576, 44, 0x208 /* DYNAMIC | WRITEONLY */, "QuadDrawer");
    ::dice::hfe::dx9rend::bufferManagerSwapPool(savedPool);

    // RendDX9_registerDeviceLostResetListener(this + 4, 4) - the shipped order: after the pool
    // restore, before the ECCore handler. No test of the base global (dword_1023B970), as
    // shipped; ModuleGeomMisc's singletons are created after the Renderer's constructor built it.
    ::dice::hfe::dx9rend::registerDeviceLostResetListener(&m_deviceLostVptr, 4);

    if (::dice::hfe::eventManager)
    {
        ::dice::hfe::eventManager->registerEventHandler(
            ECCore, reinterpret_cast<IEventListener*>(&m_ecCoreVptr), 0);
    }
    m_registered = 1;

    ::renddx9abi::logf("QuadDrawer: built at 0x%p - effect=0x%p, 14 params, dynamic VB "
                       "wrapper=0x%p (pool swapped DEFAULT for usage 0x208), ECCore handler "
                       "registered LIVE at priority 0",
                       static_cast<const void*>(this), m_effect, m_vertexBuffer);
}

// Meme_QuadDrawer_release (0x1008CAB0): --refcount(+0x0C); at zero, Meme_QuadDrawer_dtor + free.
int QuadDrawer::release()
{
    const int remaining = --m_refCount;
    if (!remaining)
    {
        dtor();
        ::renddx9abi::engineFree(this);
    }
    return remaining;
}

// Releases shader parameters, effect and vertex buffer before unregistering core and device listeners.
// PE 0x1008B1C0
// PE 0x1008B460: the table-restoring wrapper is folded into this native body.
void QuadDrawer::dtor()
{
    m_vptr           = const_cast<void**>(kQuadDrawerVtable);
    m_deviceLostVptr = const_cast<void**>(kQuadDrawerListenerVtable);
    m_ecCoreVptr     = const_cast<void**>(kQuadDrawerECCoreVtable);

    for (int i = 0; i < 14; ++i)
    {
        if (m_params[i])
        {
            static_cast<::dice::hfe::dx9rend::ShaderParameter*>(m_params[i])->release();
        }
    }
    if (m_effect)
    {
        ::dice::hfe::dx9rend::effectRelease(
            static_cast<::dice::hfe::dx9rend::Effect*>(m_effect));
    }
    if (m_vertexBuffer)
    {
        // `--wrapper->refCount; if zero { sub_10014510; free }` - the BufferManager's tracking set
        // holds the other reference, so on a live manager this only drops the QuadDrawer's.
        // The shipped release is unguarded; the guard stays [CHOSEN] for the harness host, whose
        // device-less createVertexBuffer answers null (the same reason as the parameter guards).
        ::dice::hfe::dx9rend::vertexBufferRelease(m_vertexBuffer);
    }
    if (::dice::hfe::eventManager)
    {
        ::dice::hfe::eventManager->unregisterEventHandler(
            ECCore, reinterpret_cast<IEventListener*>(&m_ecCoreVptr));
    }

    // RendDX9_unregisterDeviceLostResetListener(this + 4). Unguarded, as shipped.
    ::dice::hfe::dx9rend::unregisterDeviceLostResetListener(&m_deviceLostVptr);

    m_registered = 0;                                      // mov byte [esi+10h], 0
}

// Meme_QuadDrawer_queryInterfaceById (0x1008CA80): iid 1 and iid 80031.
void* QuadDrawer::queryInterface(unsigned int iid) const
{
    if (iid == RD9_IID_IBASE || iid == IID_IQuadDrawer)
        return const_cast<QuadDrawer*>(this);
    return 0;
}

// Updates draw enable from the application-active byte and suspends on deactivation.
// Only device reset clears suspension, so reactivation requires the renderer's reset sequence.
// PE 0x1008B0B0
void QuadDrawer::handleECCoreEvent(int category, unsigned int id, unsigned char* payload)
{
    if (category == 5 && id == 15)
    {
        const unsigned char active = *payload;
        m_enabled = active;
        if (!active)
            m_suspended = 1;
    }
}

// +14/+1C (1008AED0/1008AF10): the lookup belongs to the member Effect's
// technique map, not ShaderManager's effect cache. No null-effect guard exists.
void QuadDrawer::beginFrame()
{
    if (g_deferredWrite >= 0)
        return;                                                         // openbf2.mt.hudJob: playDeferred does it
    forgetUploadedParams();                                             // every frame starts from nothing
    ::dice::hfe::dx9rend::effectBeginTechniqueStates(m_effect, std::string("Menu"));
    m_basePos = 0;
    refreshHalfPixel();                                      // [CHOSEN, not recovered]
}

// PE 0x1008AF10
void QuadDrawer::endFrame()
{
    if (g_deferredWrite >= 0)
        return;
    ::dice::hfe::dx9rend::effectEndTechniqueStates(m_effect, std::string("Menu"));
}

// 1008B410, previously omitted from the primary table. Deliberately does not
// reset blend, cachedDw14, U2 or V2; the final tail call uploads this mixed state.
void QuadDrawer::resetState()
{
    m_cachedTexture = nullptr;
    m_cachedTexture2 = nullptr;
    m_vertexCount = 0;
    m_cachedDw08 = 7;
    m_cachedDw0C = 8;
    m_cachedDw10 = 0xFFFFFFFFu;
    m_cachedByte18 = 0;
    m_halfTexelU1 = 0.0f;
    m_halfTexelV1 = 0.0f;
    g_cachedTextEffect = ::dice::meme::QuadTextEffectNone;   // [CHOSEN, not recovered] SDF text
    if (g_deferredWrite < 0)
        uploadStateParams();
}

namespace {

// The submit's state-cache refresh, factored exactly as the shipped body repeats it twice: cache
// the request's key fields and recompute the four half-texel offsets from the textures' page dims
// (virtual +0x3C/+0x40 on each Meme texture).
void cacheHalfTexels(QuadDrawer* self, MemeTexture* tex, MemeTexture* tex2,
                     float* u1, float* v1, float* u2, float* v2)
{
    typedef int (__thiscall* GetDimFn)(void*);
    if (tex)
    {
        void** vtbl = *reinterpret_cast<void***>(tex);
        const int w = reinterpret_cast<GetDimFn>(vtbl[0x3C / 4])(tex);
        const int h = reinterpret_cast<GetDimFn>(vtbl[0x40 / 4])(tex);
        *u1 = 0.5f / static_cast<float>(w);
        *v1 = 0.5f / static_cast<float>(h);
        if (tex2)
        {
            void** vtbl2 = *reinterpret_cast<void***>(tex2);
            const int w2 = reinterpret_cast<GetDimFn>(vtbl2[0x3C / 4])(tex2);
            const int h2 = reinterpret_cast<GetDimFn>(vtbl2[0x40 / 4])(tex2);
            *u2 = 0.5f / static_cast<float>(w2);
            *v2 = 0.5f / static_cast<float>(h2);
        }
        else
        {
            *u2 = 0.0f;
            *v2 = 0.0f;
        }
    }
    else
    {
        *u1 = 0.0f;
        *v1 = 0.0f;
    }
    (void)self;
}

} // anonymous namespace

void QuadDrawer::cacheState(MemeTexture* tex, QuadDrawRequest* req)
{
    m_cachedTexture  = tex;
    m_cachedTexture2 = static_cast<MemeTexture*>(req->texture2);
    m_cachedBlend    = req->blendByte;
    m_cachedDw08     = req->stateDw08;
    m_cachedDw0C     = req->stateDw0C;
    m_cachedDw10     = req->stateDw10;
    m_cachedDw14     = req->stateDw14;
    m_cachedByte18   = req->stateByte18;
    g_cachedTextEffect = req->textEffect;                    // [CHOSEN, not recovered] SDF text
    cacheHalfTexels(this, tex, m_cachedTexture2,
                    &m_halfTexelU1, &m_halfTexelV1, &m_halfTexelU2, &m_halfTexelV2);
    refreshHalfPixel();                                      // [CHOSEN, not recovered]
}


// Submits a quad, subtracting half a pixel from the request's corner coordinates in place.
// Flushes on state changes or capacity limits unless capturing, then clips and triangulates the geometry.

// HUD cost probe: set while submit's own state-change flush runs.

// [CHOSEN, not recovered] moved replay: collected while a recording is open.
static bool             s_moveRecording = false;
static quadmove::Bounds s_moveBounds;
static float            s_replayDx = 0.0f;
static float            s_replayDy = 0.0f;
static float            s_replayDu = 0.0f;   // second texture layer
static float            s_replayDv = 0.0f;

void QuadDrawer::submit(MemeTexture* tex, QuadDrawRequest* req,
                        float u0, float v0, float u1, float v1)
{
    for (int c = 0; c < 4; ++c)
    {
        req->corner[c].x -= g_halfPixelX;
        req->corner[c].y -= g_halfPixelY;
    }

    if (s_moveRecording)
    {
        if (req->texture2 && !req->clipRect)               // its second uv is not written without a clip rect
            s_moveBounds.blocked = true;
        for (int c = 0; c < 4; ++c)
            s_moveBounds.note(req->corner[c].x, req->corner[c].y);
        if (req->clipRect)
            s_moveBounds.noteClip(req->clipRect);
        else
            s_moveBounds.unclipped = true;
    }

    if (m_captureMode)
    {
        cacheState(tex, req);
    }
    else
    {
        // the state-change comparison, texture identity by the wrapped EngineTexture at +0x2C
        bool texChanged;
        if (m_cachedTexture)
            texChanged = !tex
                || memeTextureEngineTexture(tex) != memeTextureEngineTexture(m_cachedTexture);
        else
            texChanged = tex != 0;

        bool tex2Changed;
        MemeTexture* rt2 = static_cast<MemeTexture*>(req->texture2);
        if (rt2 && m_cachedTexture2)
            tex2Changed = memeTextureEngineTexture(rt2) != memeTextureEngineTexture(m_cachedTexture2);
        else
            tex2Changed = (rt2 != 0) != (m_cachedTexture2 != 0);

        if (texChanged || tex2Changed
            || req->blendByte   != m_cachedBlend
            || req->stateDw08   != m_cachedDw08
            || req->stateDw0C   != m_cachedDw0C
            || req->stateDw10   != m_cachedDw10
            || req->stateByte18 != m_cachedByte18
            || req->stateDw14   != m_cachedDw14
            || req->textEffect  != g_cachedTextEffect   // [CHOSEN, not recovered] SDF text
            || m_vertexCount + 6 >= 0x6000)
        {
            flush();                                       // vslot +0x10
            cacheState(tex, req);
        }
    }
    const unsigned int recordFirst = m_vertexCount;    // [CHOSEN, not recovered] recordings

    if (!req->clipRect)
    {
        insetQuad(req, tex != nullptr, m_halfTexelU1, m_halfTexelV1, u0, v0, u1, v1);
        // Appends triangles (c3,c0,c1) and (c1,c2,c3). Secondary UVs remain unchanged, including stale reused values.
        QuadVertex* v = &m_vertices[m_vertexCount];
        m_vertexCount += 6;

        const QuadCorner& c0 = req->corner[0];
        const QuadCorner& c1 = req->corner[1];
        const QuadCorner& c2 = req->corner[2];
        const QuadCorner& c3 = req->corner[3];

        v[0].x = c3.x; v[0].y = c3.y; v[0].z = c3.z;
        v[0].r = c3.r; v[0].g = c3.g; v[0].b = c3.b; v[0].a = c3.a;
        v[0].u1 = u0; v[0].v1 = v1;

        v[1].x = c0.x; v[1].y = c0.y; v[1].z = c0.z;
        v[1].r = c0.r; v[1].g = c0.g; v[1].b = c0.b; v[1].a = c0.a;
        v[1].u1 = u0; v[1].v1 = v0;

        v[2].x = c1.x; v[2].y = c1.y; v[2].z = c1.z;
        v[2].r = c1.r; v[2].g = c1.g; v[2].b = c1.b; v[2].a = c1.a;
        v[2].u1 = u1; v[2].v1 = v0;

        v[3].x = v[2].x; v[3].y = v[2].y; v[3].z = v[2].z;
        v[3].r = v[2].r; v[3].g = v[2].g; v[3].b = v[2].b; v[3].a = v[2].a;
        v[3].u1 = v[2].u1; v[3].v1 = v[2].v1;

        v[4].x = c2.x; v[4].y = c2.y; v[4].z = c2.z;
        v[4].r = c2.r; v[4].g = c2.g; v[4].b = c2.b; v[4].a = c2.a;
        v[4].u1 = u1; v[4].v1 = v1;

        v[5].x = v[0].x; v[5].y = v[0].y; v[5].z = v[0].z;
        v[5].r = v[0].r; v[5].g = v[0].g; v[5].b = v[0].b; v[5].a = v[0].a;
        v[5].u1 = v[0].u1; v[5].v1 = v[0].v1;
        recordAppended(recordFirst);                   // [CHOSEN, not recovered]
        return;
    }

    // The clipped path
    insetQuad(req, tex != nullptr, m_halfTexelU1, m_halfTexelV1, u0, v0, u1, v1);
    const float clipX0 = req->clipRect[0];
    const float clipY0 = req->clipRect[1];
    const float clipX1 = req->clipRect[0] + req->clipRect[2];
    const float clipY1 = req->clipRect[1] + req->clipRect[3];

    // the once-per-boot scratch init the shipped flags gate; ours zero-initialise statically, the
    // colour pads are set to 1.0 here to match bits 2/3
    if (!(g_clipInitFlags & 4))
    {
        g_clipInitFlags |= 4 | 8 | 1 | 2 | 16;
        for (int i = 0; i < 8; ++i)
        {
            g_clipScratchA[8 * i + 7] = 1.0f;
            g_clipScratchB[8 * i + 7] = 1.0f;
        }
    }

    // seed polygon: the four corners + the caller uv at the four combinations
    float (*src)[8]  = reinterpret_cast<float(*)[8]>(g_clipScratchA);
    float (*dst)[8]  = reinterpret_cast<float(*)[8]>(g_clipScratchB);
    float (*uvSrc)[2] = reinterpret_cast<float(*)[2]>(g_clipUvA);
    float (*uvDst)[2] = reinterpret_cast<float(*)[2]>(g_clipUvB);

    // The seed polygon is the request's OWN corner array (already the 8-dword scratch shape), in
    // order 0..3, with the uv quadruple the shipped code writes into dword_1024AA20:
    // (u0,v0) (u1,v0) (u1,v1) (u0,v1).
    const float cornerUv[4][2] =
        { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    for (int i = 0; i < 4; ++i)
    {
        const QuadCorner& c = req->corner[i];
        src[i][0] = c.x; src[i][1] = c.y; src[i][2] = c.z;
        src[i][3] = c.r; src[i][4] = c.g; src[i][5] = c.b; src[i][6] = c.a;
        uvSrc[i][0] = cornerUv[i][0];
        uvSrc[i][1] = cornerUv[i][1];
    }
    int count = 4;

    for (int pass = 0; pass < 4 && count > 0; ++pass)
    {
        const int axis    = (pass == 0 || pass == 2) ? 0 : 1;
        const bool isMin  = pass < 2;
        const float bound = (pass == 0) ? clipX0 : (pass == 1) ? clipY0
                          : (pass == 2) ? clipX1 : clipY1;

        int outCount = 0;
        for (int i = 0; i < count; ++i)
        {
            float* cur  = src[i];
            float* prev = src[(i + count - 1) % count];
            float* uvC  = uvSrc[i];
            float* uvP  = uvSrc[(i + count - 1) % count];

            const bool curIn  = isMin ? (cur[axis]  >= bound) : (cur[axis]  <= bound);
            const bool prevIn = isMin ? (prev[axis] >= bound) : (prev[axis] <= bound);

            if (curIn != prevIn)
            {
                const float t = (bound - prev[axis]) / (cur[axis] - prev[axis]);
                clipLerpVertex(dst[outCount], prev, cur, t);           // sub_101C4D30
                uvDst[outCount][0] = (uvC[0] - uvP[0]) * t + uvP[0];
                uvDst[outCount][1] = (uvC[1] - uvP[1]) * t + uvP[1];
                ++outCount;
            }
            if (curIn)
            {
                ::memcpy(dst[outCount], cur, 8 * sizeof(float));
                uvDst[outCount][0] = uvC[0];
                uvDst[outCount][1] = uvC[1];
                ++outCount;
            }
        }
        count = outCount;
        float (*ts)[8] = src;   src = dst;   dst = ts;
        float (*tu)[2] = uvSrc; uvSrc = uvDst; uvDst = tu;
    }

    if (count < 3)
        return;

    // assemble the surviving polygon into the 11-dword fan buffer
    float (*fan)[11] = reinterpret_cast<float(*)[11]>(g_clipFanOut);
    for (int i = 0; i < count; ++i)
    {
        ::memcpy(fan[i], src[i], 7 * sizeof(float));       // pos3 + colour4
        fan[i][7] = uvSrc[i][0];
        fan[i][8] = uvSrc[i][1];
        fan[i][9]  = 0.0f;
        fan[i][10] = 0.0f;
    }

    // the second-layer uv: project each vertex into the clip rect through texture2's own virtual
    // uv getters (+0x4C uOffset, +0x50 vOffset, +0x54 uvWidth, +0x58 uvHeight)
    if (req->texture2)
    {
        MemeTexture* t2 = static_cast<MemeTexture*>(req->texture2);
        void** vtbl = *reinterpret_cast<void***>(t2);
        typedef float (__thiscall* GetF)(void*);
        const float uOff = reinterpret_cast<GetF>(vtbl[0x4C / 4])(t2);
        const float vOff = reinterpret_cast<GetF>(vtbl[0x50 / 4])(t2);
        const float uW   = reinterpret_cast<GetF>(vtbl[0x54 / 4])(t2);
        const float uH   = reinterpret_cast<GetF>(vtbl[0x58 / 4])(t2);
        if (s_moveRecording)
            s_moveBounds.noteSecond(uW / req->clipRect[2], uH / req->clipRect[3]);
        for (int i = 0; i < count; ++i)
        {
            fan[i][9]  = uOff + uW * ((fan[i][0] - req->clipRect[0]) / req->clipRect[2]);
            fan[i][10] = vOff + uH * ((fan[i][1] - req->clipRect[1]) / req->clipRect[3]);
        }
    }

    // fan emission: (0, i+1, i+2) triangles into the batch
    for (int i = 0; i + 2 < count; ++i)
    {
        QuadVertex* v = &m_vertices[m_vertexCount];
        m_vertexCount += 3;
        const float* tri[3] = { fan[0], fan[i + 1], fan[i + 2] };
        for (int k = 0; k < 3; ++k)
        {
            v[k].x = tri[k][0]; v[k].y = tri[k][1]; v[k].z = tri[k][2];
            v[k].r = tri[k][3]; v[k].g = tri[k][4]; v[k].b = tri[k][5]; v[k].a = tri[k][6];
            v[k].u1 = tri[k][7]; v[k].v1 = tri[k][8];
            v[k].u2 = tri[k][9]; v[k].v2 = tri[k][10];
        }
    }
    recordAppended(recordFirst);                       // [CHOSEN, not recovered]
}

// [CHOSEN, not recovered] Geometry recordings (mod/hud-perf). Retail builds every HUD quad again
// on every frame; a HUD element whose output has not changed (the in-game chat box with outlined
// text is the expensive case, nine quads per glyph) can record its submitted quads once and replay
// them on later frames. Replay appends the recorded vertices with the recorded batch state through
// the same state-change and capacity rules as submit, so draw order and batching match a normal
// paint. The recordings live outside the class so the retail QuadDrawer layout is unchanged.
namespace {

struct RecordedBatch
{
    MemeTexture*  texture;
    MemeTexture*  texture2;
    unsigned char blend;
    unsigned int  dw08, dw0C, dw10, dw14;
    unsigned char byte18;
    unsigned int  textEffect;   // [CHOSEN, not recovered] SDF text effect of the batch (g_cachedTextEffect)
    std::vector<QuadVertex> vertices;
};

struct Recording
{
    bool used;
    bool complete;
    std::vector<RecordedBatch> batches;
    quadmove::Bounds move;
};

std::vector<Recording> g_recordings;
int g_activeRecording = -1;

bool recordingIsValid(int id)
{
    return id >= 0 && static_cast<unsigned int>(id) < g_recordings.size() && g_recordings[id].used;
}

} // anonymous namespace

int QuadDrawer::createRecording()
{
    for (unsigned int i = 0; i < g_recordings.size(); ++i)
    {
        if (!g_recordings[i].used)
        {
            g_recordings[i].used = true;
            g_recordings[i].complete = false;
            g_recordings[i].batches.clear();
            return static_cast<int>(i);
        }
    }
    Recording recording;
    recording.used = true;
    recording.complete = false;
    g_recordings.push_back(recording);
    return static_cast<int>(g_recordings.size() - 1);
}

void QuadDrawer::releaseRecording(int id)
{
    if (!recordingIsValid(id))
        return;
    if (g_activeRecording == id)
    {
        g_activeRecording = -1;
        s_moveRecording = false;
    }
    g_recordings[id].used = false;
    g_recordings[id].complete = false;
    std::vector<RecordedBatch>().swap(g_recordings[id].batches);
}

void QuadDrawer::beginRecording(int id)
{
    if (!recordingIsValid(id))
        return;
    g_recordings[id].batches.clear();
    g_recordings[id].complete = false;
    g_activeRecording = id;
    s_moveRecording = true;
    s_moveBounds.reset();
}

void QuadDrawer::endRecording()
{
    if (g_activeRecording >= 0)
    {
        g_recordings[g_activeRecording].complete = true;
        g_recordings[g_activeRecording].move = s_moveBounds;
    }
    g_activeRecording = -1;
    s_moveRecording = false;
}

// Copies the vertices submit just appended (from firstVertex) into the active recording, starting
// a new batch whenever the cached batch state differs from the previous batch's.
void QuadDrawer::recordAppended(unsigned int firstVertex)
{
    if (g_activeRecording < 0 || m_captureMode || m_vertexCount <= firstVertex)
        return;
    std::vector<RecordedBatch>& batches = g_recordings[g_activeRecording].batches;
    const bool sameState = !batches.empty()
        && batches.back().texture  == m_cachedTexture
        && batches.back().texture2 == m_cachedTexture2
        && batches.back().blend    == m_cachedBlend
        && batches.back().dw08     == m_cachedDw08
        && batches.back().dw0C     == m_cachedDw0C
        && batches.back().dw10     == m_cachedDw10
        && batches.back().dw14     == m_cachedDw14
        && batches.back().byte18   == m_cachedByte18
        && batches.back().textEffect == g_cachedTextEffect;
    if (!sameState)
    {
        RecordedBatch batch;
        batch.texture  = m_cachedTexture;
        batch.texture2 = m_cachedTexture2;
        batch.blend    = m_cachedBlend;
        batch.dw08     = m_cachedDw08;
        batch.dw0C     = m_cachedDw0C;
        batch.dw10     = m_cachedDw10;
        batch.dw14     = m_cachedDw14;
        batch.byte18   = m_cachedByte18;
        batch.textEffect = g_cachedTextEffect;
        batches.push_back(batch);
    }
    std::vector<QuadVertex>& vertices = batches.back().vertices;
    vertices.insert(vertices.end(), &m_vertices[firstVertex], &m_vertices[m_vertexCount]);
}

// [CHOSEN, not recovered] 004H.
bool QuadDrawer::isRecording() const
{
    return g_activeRecording >= 0;
}

bool QuadDrawer::replayRecordingMoved(int id, float dx, float dy)
{
    if (!recordingIsValid(id))
        return false;
    const Recording& recording = g_recordings[id];
    if (!recording.move.fits(dx, dy) && !(recording.batches.empty() && recording.move.outside(dx, dy)))
        return false;
    s_replayDx = dx;
    s_replayDy = dy;
    s_replayDu = g_recordings[id].move.ku * dx;
    s_replayDv = g_recordings[id].move.kv * dy;
    const bool drawn = replayRecording(id);
    s_replayDx = 0.0f;
    s_replayDy = 0.0f;
    s_replayDu = 0.0f;
    s_replayDv = 0.0f;
    return drawn;
}

// Appends a complete recording. Each batch goes through submit's state comparison (textures by
// their wrapped EngineTexture) and flushes on a change; vertices are copied in whole triangles and
// flushed when the batch buffer fills, as submit does.
bool QuadDrawer::replayRecording(int id)
{
    if (!recordingIsValid(id) || !g_recordings[id].complete || g_activeRecording >= 0 || m_captureMode)
        return false;

    const std::vector<RecordedBatch>& batches = g_recordings[id].batches;
    // An empty recording draws nothing again only when every quad of it was, and still is, outside the clip rect
    // (a flag name outside the minimap). Otherwise it is painted again.
    if (batches.empty())
        return g_recordings[id].move.outside(s_replayDx, s_replayDy);
    for (std::vector<RecordedBatch>::const_iterator batch = batches.begin(); batch != batches.end(); ++batch)
    {
        bool texChanged;
        if (m_cachedTexture)
            texChanged = !batch->texture
                || memeTextureEngineTexture(batch->texture) != memeTextureEngineTexture(m_cachedTexture);
        else
            texChanged = batch->texture != 0;

        bool tex2Changed;
        if (batch->texture2 && m_cachedTexture2)
            tex2Changed = memeTextureEngineTexture(batch->texture2)
                != memeTextureEngineTexture(m_cachedTexture2);
        else
            tex2Changed = (batch->texture2 != 0) != (m_cachedTexture2 != 0);

        if (texChanged || tex2Changed
            || batch->blend  != m_cachedBlend
            || batch->dw08   != m_cachedDw08
            || batch->dw0C   != m_cachedDw0C
            || batch->dw10   != m_cachedDw10
            || batch->byte18 != m_cachedByte18
            || batch->dw14   != m_cachedDw14
            || batch->textEffect != g_cachedTextEffect)
        {
            flush();
            m_cachedTexture  = batch->texture;
            m_cachedTexture2 = batch->texture2;
            m_cachedBlend    = batch->blend;
            m_cachedDw08     = batch->dw08;
            m_cachedDw0C     = batch->dw0C;
            m_cachedDw10     = batch->dw10;
            m_cachedDw14     = batch->dw14;
            m_cachedByte18   = batch->byte18;
            g_cachedTextEffect = batch->textEffect;
            cacheHalfTexels(this, m_cachedTexture, m_cachedTexture2,
                            &m_halfTexelU1, &m_halfTexelV1, &m_halfTexelU2, &m_halfTexelV2);
        }

        const QuadVertex* source = batch->vertices.empty() ? 0 : &batch->vertices[0];
        unsigned int remaining = static_cast<unsigned int>(batch->vertices.size());
        while (remaining)
        {
            if (m_vertexCount + 6 >= 0x6000)
                flush();
            unsigned int space = 0x6000 - 6 - m_vertexCount;
            unsigned int count = remaining < space ? remaining : space;
            count -= count % 3;
            if (!count)
                count = remaining < 3 ? remaining : 3;
            ::memcpy(&m_vertices[m_vertexCount], source, count * sizeof(QuadVertex));
            if (s_replayDx != 0.0f || s_replayDy != 0.0f)
                for (unsigned int k = 0; k < count; ++k)
                {
                    m_vertices[m_vertexCount + k].x = source[k].x + s_replayDx;
                    m_vertices[m_vertexCount + k].y = source[k].y + s_replayDy;
                    m_vertices[m_vertexCount + k].u2 = source[k].u2 + s_replayDu;
                    m_vertices[m_vertexCount + k].v2 = source[k].v2 + s_replayDv;
                }
            m_vertexCount += count;
            source += count;
            remaining -= count;
        }
    }
    return true;
}

// [CHOSEN, not recovered] The tuned SDF text values at a screen scale (screen height / 720). Shared
// with the SDF name tags (NameTagRendererSdf.inl).
void sdfTuningValues(float scale, float& outline, float& fill)
{
    outline = g_sdfTuning[0] + (g_sdfTuning[1] - g_sdfTuning[0]) * (scale - 2.0f);
    fill = g_sdfTuning[2] + (g_sdfTuning[3] - g_sdfTuning[2]) * (scale - 2.0f);
    if (outline < 0.0f) outline = 0.0f;
    if (outline > 1.0f) outline = 1.0f;     // the distance field holds 2 units
    if (fill < 0.0f) fill = 0.0f;
    if (fill > 0.5f) fill = 0.5f;
}

namespace {

// sub_1008AF80 - the engine blend enum -> D3DBLEND. The default arm is one (2).
unsigned int mapBlendEnum(unsigned int v)
{
    switch (v)
    {
    case 1:  return 1;    // zero
    case 3:  return 3;    // srccolor
    case 4:  return 4;    // invsrccolor
    case 5:  return 9;    // destcolor
    case 6:  return 10;   // invdestcolor
    case 7:  return 5;    // srcalpha
    case 8:  return 6;    // invsrcalpha
    case 9:  return 7;    // destalpha
    case 10: return 8;    // invdestalpha
    case 11: return 11;   // srcalphasat
    default: return 2;    // one
    }
}

// sub_1008B030 - the engine compare enum -> D3DCMP. 5 and 6 are swapped (engine notequal=5,
// greater=6); the default arm is always (8).
unsigned int mapCmpEnum(unsigned int v)
{
    switch (v)
    {
    case 1:  return 1;
    case 2:  return 2;
    case 3:  return 3;
    case 4:  return 4;
    case 5:  return 6;    // notequal
    case 6:  return 5;    // greater
    case 7:  return 7;
    default: return 8;    // always
    }
}

// The three ShaderParameter operations the upload uses. The handle and its 12-slot owner contract
// are recovered types; call their methods normally rather than spelling their ABI positions here.
void paramSetValue(void* handle, const void* data, unsigned int count)
{
    static_cast<dx9rend::ShaderParameter*>(handle)->setValue(data, count);
}
void paramSetBool(void* handle, unsigned char value)
{
    static_cast<dx9rend::ShaderParameter*>(handle)->setBool(value);
}
void paramSetInt(void* handle, int value)
{
    static_cast<dx9rend::ShaderParameter*>(handle)->setInt(value);
}

// [CHOSEN, not recovered] OpenBF2 mod: sends the SDF text tuning to the shader parameters SDFOUTLINE
// and SDFFILL (a shader without them leaves the lookup on the unbound owner, whose setFloat does
// nothing). The scale is the screen height / 720; a missing renderer falls back to 2 (1440p).
// Device thread only (uploadBatchState).
void uploadSdfTuning(void* effect)
{
    if (!effect)
        return;
    if (effect != g_sdfParamEffect)
    {
        g_sdfParamEffect = effect;
        g_sdfParamOutline = ::dice::hfe::dx9rend::effectGetShaderParameter(
            static_cast< ::dice::hfe::dx9rend::Effect*>(effect), std::string("SDFOUTLINE"));
        g_sdfParamFill = ::dice::hfe::dx9rend::effectGetShaderParameter(
            static_cast< ::dice::hfe::dx9rend::Effect*>(effect), std::string("SDFFILL"));
        g_sdfLastScale = 0.0f;
    }

    float scale = 2.0f;
    const ::dice::hfe::dx9rend::RendDX9Base* const base =
        static_cast<const ::dice::hfe::dx9rend::RendDX9Base*>(::dice::hfe::dx9rend::g_rendererBase);
    if (base && base->modeHeight)
        scale = static_cast<float>(base->modeHeight) / 720.0f;

    float outline = 0.0f;
    float fill = 0.0f;
    sdfTuningValues(scale, outline, fill);

    if (g_sdfParamOutline)
        static_cast< ::dice::hfe::dx9rend::ShaderParameter*>(g_sdfParamOutline)->setFloat(outline);
    if (g_sdfParamFill)
        static_cast< ::dice::hfe::dx9rend::ShaderParameter*>(g_sdfParamFill)->setFloat(fill);

    if (scale != g_sdfLastScale)
    {
        g_sdfLastScale = scale;
        ::renddx9abi::logf("QuadDrawer: SDF text scale %.3f (screen height / 720): outline %.3f, fill %.3f "
                           "HUD units, shader parameters %s", static_cast<double>(scale),
                           static_cast<double>(outline), static_cast<double>(fill),
                           (g_sdfParamOutline && g_sdfParamFill) ? "looked up" : "MISSING");
    }
}

// [CHOSEN, not recovered] OpenBF2 mod: the retail PortedMenuShader has no SDF passes. Then the
// glyph is drawn with the plain textured pass (the distance field shows as soft text) and the
// missing shader is reported once, instead of beginning a pass that does not exist.
unsigned int clampSdfPass(unsigned int pass, unsigned int passCount)
{
    if (pass >= kSdfFillPass && pass >= passCount)
    {
        if (!g_reportedMissingSdfPass)
        {
            g_reportedMissingSdfPass = true;
            ::renddx9abi::logf("QuadDrawer: SDF text needs PortedMenuShader pass %u, but the "
                               "loaded shader has %u passes; drawing it as plain text. Install "
                               "the mod's Shaders/PortedMenuShader.fx.",
                               pass, passCount);
        }
        return 1;
    }
    return pass;
}

// [CHOSEN, not recovered] "hudflush": retail writes every state parameter of PortedMenuShader on each
// flush. A value equal to the one already written this frame is not written again. Only this drawer writes these
// twelve parameters (QuadOutputCache shares the effect but writes TEXLAYER0 alone, which is not filtered here).
struct UploadedParams
{
    const void* effect;             // the D3DX effect the values went to
    unsigned int known;             // bit per parameter index
    int          values[12];
    float        matrices[3][16];
};
UploadedParams g_uploaded;

void forgetUploadedParams()
{
    g_uploaded.known = 0;
}

void forgetUploadedParamsAfterReload(const void* effect)
{
    if (g_uploaded.effect != effect)
    {
        g_uploaded.effect = effect;
        g_uploaded.known = 0;
    }
}

bool sameAsUploaded(bool same)
{
    if (same && ::dice::hfe::perfcache::on(::dice::hfe::perfcache::HudFlush))
    {
        return true;
    }
    return false;
}

void uploadInt(void* const* params, int index, int value)
{
    const bool same = (g_uploaded.known & (1u << index)) != 0 && g_uploaded.values[index] == value;
    if (sameAsUploaded(same))
        return;
    paramSetInt(params[index], value);
    g_uploaded.values[index] = value;
    g_uploaded.known |= 1u << index;
}

void uploadBool(void* const* params, int index, unsigned char value)
{
    const bool same = (g_uploaded.known & (1u << index)) != 0 && g_uploaded.values[index] == value;
    if (sameAsUploaded(same))
        return;
    paramSetBool(params[index], value);
    g_uploaded.values[index] = value;
    g_uploaded.known |= 1u << index;
}

void uploadMatrix(void* const* params, int index, const float* value)       // index 0..2
{
    const bool same = (g_uploaded.known & (1u << index)) != 0
        && ::memcmp(g_uploaded.matrices[index], value, sizeof(g_uploaded.matrices[index])) == 0;
    if (sameAsUploaded(same))
        return;
    paramSetValue(params[index], value, 0);
    ::memcpy(g_uploaded.matrices[index], value, sizeof(g_uploaded.matrices[index]));
    g_uploaded.known |= 1u << index;
}

const std::string& quadTechniqueName()
{
    static const std::string name("QuadWithTexture");
    return name;
}

} // anonymous namespace

// The openbf2.hud.font.* console commands' access to the tuning (RendererConsole.cpp).
float sdfTuningGet(int which)
{
    return (which >= 0 && which < 4) ? g_sdfTuning[which] : 0.0f;
}

void sdfTuningSet(int which, float value)
{
    if (which >= 0 && which < 4)
        g_sdfTuning[which] = value;
}


// Uploads texture, blend, depth and shader state. A value of -1 preserves the alpha-test setting.
// Depth -1 selects an always-pass test and disables depth writes without changing zmode.

static unsigned int uploadBatchState(void* effectObject, void* const* params, const DeferredBatch& state, bool second,
                                     const float* viewMatrix, const float* projMatrix);

void QuadDrawer::uploadStateParams()
{
    DeferredBatch state;
    state.texture  = m_cachedTexture ? memeTextureEngineTexture(m_cachedTexture) : 0;        // +0x2C
    state.texture2 = m_cachedTexture2 ? memeTextureEngineTexture(m_cachedTexture2) : 0;
    state.blend    = m_cachedBlend;
    state.byte18   = m_cachedByte18;
    state.dw08     = m_cachedDw08;
    state.dw0C     = m_cachedDw0C;
    state.dw10     = m_cachedDw10;
    state.dw14     = m_cachedDw14;
    state.textEffect = g_cachedTextEffect;
    dx9rend::IRenderView* const view = ::dice::hfe::dx9rend::rendererGetRenderView();
    m_passIndex = uploadBatchState(m_effect, m_params, state, m_cachedTexture2 != 0,
                                   view->getViewMatrixPtr()->m, view->getProjectionMatrixPtr()->m);
}

// Returns the pass of the technique: 0 without a texture, 1 with one, 2 with a second layer.
static unsigned int uploadBatchState(void* effectObject, void* const* params, const DeferredBatch& state, bool second,
                              const float* viewMatrix, const float* projMatrix)
{
    forgetUploadedParamsAfterReload(::dice::hfe::dx9rend::effectD3dxHandle(effectObject));

    unsigned int pass;
    if (state.texture)
    {
        paramSetValue(params[12], state.texture, 0);                      // TEXLAYER0
        if (second)
        {
            paramSetValue(params[13], state.texture2, 0);   // TEXLAYER1
            pass = 2;
        }
        else
        {
            pass = 1;
            // [CHOSEN, not recovered] OpenBF2 mod: a single-layer SDF glyph takes the SDF pass.
            if (state.textEffect == ::dice::meme::QuadTextEffectSdfFill)
                pass = kSdfFillPass;
            else if (state.textEffect == ::dice::meme::QuadTextEffectSdfOutline)
                pass = kSdfOutlinePass;
            if (pass != 1)
                uploadSdfTuning(effectObject);
        }
    }
    else
    {
        paramSetValue(params[12], 0, 0);
        pass = 0;
    }

    uploadBool(params, 3, state.blend);                             // alphablend
    if (state.blend)
    {
        uploadInt(params, 4, static_cast<int>(mapBlendEnum(state.dw08)));     // srcblend
        uploadInt(params, 5, static_cast<int>(mapBlendEnum(state.dw0C)));     // destblend
    }

    if (state.dw10 != 0xFFFFFFFFu)
    {
        uploadBool(params, 6, 1);                                     // alphatest
        uploadInt(params, 7, static_cast<int>(mapCmpEnum(state.dw10)));       // alphafunc
        uploadInt(params, 8, static_cast<int>(state.byte18));       // alpharef
    }

    if (state.dw14 == 0xFFFFFFFFu)
    {
        uploadInt(params, 10, 8);                                     // zfunc = always
        uploadBool(params, 11, 0);                                    // zwriteenable off
    }
    else
    {
        uploadBool(params, 9, 1);                                     // zmode
        uploadInt(params, 10, static_cast<int>(mapCmpEnum(state.dw14)));      // zfunc
        uploadBool(params, 11, 1);                                    // zwriteenable
    }

    // sub_100791E0's shared identity - built once behind a flag in the original; a local static
    // carries the same value with the same one-time shape.
    static const float kIdentity[16] =
    {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    uploadMatrix(params, 0, viewMatrix);                              // matWORLD
    uploadMatrix(params, 1, kIdentity);                               // matVIEW
    uploadMatrix(params, 2, projMatrix);                              // matPROJ
    return pass;
}


namespace {
// .rdata 0x1020B6E8, the file name of this TU's Debug emitters.
const char kQuadDrawerFile[] =
    "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\GeomMisc\\MenuRend\\QuadDrawer.cpp";
}

// PE 0x1008C7D0, slot +0x10. Uploads and draws queued vertices, then resets the batch; disabled or
// suspended drawing drops the batch. Uses discard or no-overwrite locking according to the
// vertex-buffer cursor, inside the "QuadDrawer" profiler scope (PE 0x1024AAA8, guard 0x1024AD10).
// Flushing while capturing emits Debug type 6 (QuadDrawer.cpp:521), fatal in retail (see
// MemeTexture::unsupportedOperation). A count of exactly 0x6000 leaves the batch untouched; only a
// larger one reports (type 1, line 562) and clears it (shipped quirk).
void QuadDrawer::flush()
{
    if (m_suspended || !m_enabled)
    {
        m_vertexCount = 0;
        return;
    }
    if (m_captureMode)
        ::renddx9abi::Debug(DebugTypeError, kQuadDrawerFile, 521, "")
            << "try to flush between begin/end capture";

    if (g_deferredWrite >= 0)                                           // openbf2.mt.hudJob
    {
        flushDeferred();
        return;
    }

    static dx9rend::QueueProfiler profiler(std::string("QuadDrawer"));
    profiler.begin();

    const unsigned int count = m_vertexCount;
    if (!count || count >= 0x6000)
    {
        if (count > 0x6000)
        {
            ::renddx9abi::Debug(DebugTypeInfo, kQuadDrawerFile, 562, "")
                << count << " > " << 0x6000
                << " Dynamic VertexBuffer overrun detected, setting vertexCount to zero...";
            m_vertexCount = 0;
        }
        dx9rend::QueueProfiler::end();
        return;
    }


    if (count + m_basePos >= 0x6000)
        m_basePos = 0;

    void* dst = m_basePos
        ? ::dice::hfe::dx9rend::vertexBufferLock(m_vertexBuffer, m_basePos, count,
                                                 0x1000 /* D3DLOCK_NOOVERWRITE */)
        : ::dice::hfe::dx9rend::vertexBufferLock(m_vertexBuffer, 0, 0,
                                                 0x2000 /* D3DLOCK_DISCARD */);
    if (dst)
        ::memcpy(dst, m_vertices, 44u * count);
    ::dice::hfe::dx9rend::vertexBufferUnlock(m_vertexBuffer);

    ::dice::hfe::dx9rend::stateManagerPush();

    ::dice::hfe::dx9rend::effectSetTechniqueByName(m_effect, quadTechniqueName());
    uploadStateParams();
    const unsigned int passCount = ::dice::hfe::dx9rend::effectBegin(m_effect);
    m_passIndex = clampSdfPass(m_passIndex, passCount);
    ::dice::hfe::dx9rend::effectBeginPass(m_effect, m_passIndex);

    ::dice::hfe::dx9rend::vertexBufferBindStream(m_vertexBuffer, 0);
    ::dice::hfe::dx9rend::rendererDrawPrimitive(count / 3u, 4u /* D3DPT_TRIANGLELIST */,
                                                m_basePos);

    m_basePos += count;
    m_vertexCount = 0;

    ::dice::hfe::dx9rend::effectEnd(m_effect);
    ::dice::hfe::dx9rend::stateManagerPop();
    dx9rend::QueueProfiler::end();
}


void QuadDrawer::flushDeferred()
{
    const unsigned int count = m_vertexCount;
    m_vertexCount = 0;
    if (!count || count >= 0x6000)
        return;
    DeferredFrame& frame = g_deferred[g_deferredWrite];
    if (!frame.matrices)
    {
        dx9rend::IRenderView* const view = ::dice::hfe::dx9rend::rendererGetRenderView();
        ::memcpy(frame.view, view->getViewMatrixPtr()->m, sizeof(frame.view));
        ::memcpy(frame.projection, view->getProjectionMatrixPtr()->m, sizeof(frame.projection));
        frame.matrices = true;
    }
    DeferredBatch batch;
    batch.texture  = m_cachedTexture ? memeTextureEngineTexture(m_cachedTexture) : 0;
    batch.texture2 = m_cachedTexture2 ? memeTextureEngineTexture(m_cachedTexture2) : 0;
    batch.blend    = m_cachedBlend;
    batch.byte18   = m_cachedByte18;
    batch.dw08     = m_cachedDw08;
    batch.dw0C     = m_cachedDw0C;
    batch.dw10     = m_cachedDw10;
    batch.dw14     = m_cachedDw14;
    batch.textEffect = g_cachedTextEffect;
    batch.first    = static_cast<unsigned int>(frame.vertices.size());
    batch.count    = count;
    frame.vertices.insert(frame.vertices.end(), &m_vertices[0], &m_vertices[0] + count);
    frame.batches.push_back(batch);
}

// Device thread. The same calls per batch as flush; the vertices go to the buffer in as few locks as fit.
void QuadDrawer::playDeferred(int slot)
{
    const DeferredFrame& frame = g_deferred[slot & 1];
    if (m_suspended || !m_enabled || frame.batches.empty())
        return;

    static dx9rend::QueueProfiler profiler(std::string("QuadDrawer"));
    profiler.begin();
    forgetUploadedParams();
    ::dice::hfe::dx9rend::effectBeginTechniqueStates(m_effect, std::string("Menu"));

    for (std::size_t i = 0; i < frame.batches.size();)
    {
        const unsigned int first = frame.batches[i].first;
        unsigned int count = 0;
        std::size_t end = i;
        while (end < frame.batches.size() && count + frame.batches[end].count < 0x6000)
            count += frame.batches[end++].count;
        void* const dst = ::dice::hfe::dx9rend::vertexBufferLock(m_vertexBuffer, 0, 0, 0x2000 /* D3DLOCK_DISCARD */);
        if (dst)
            ::memcpy(dst, &frame.vertices[first], sizeof(QuadVertex) * count);
        ::dice::hfe::dx9rend::vertexBufferUnlock(m_vertexBuffer);

        for (; i < end; ++i)
        {
            const DeferredBatch& batch = frame.batches[i];
            ::dice::hfe::dx9rend::stateManagerPush();
            ::dice::hfe::dx9rend::effectSetTechniqueByName(m_effect, quadTechniqueName());
            const unsigned int pass = uploadBatchState(m_effect, m_params, batch, batch.texture2 != 0, frame.view, frame.projection);
            const unsigned int passCount = ::dice::hfe::dx9rend::effectBegin(m_effect);
            ::dice::hfe::dx9rend::effectBeginPass(m_effect, clampSdfPass(pass, passCount));
            ::dice::hfe::dx9rend::vertexBufferBindStream(m_vertexBuffer, 0);
            ::dice::hfe::dx9rend::rendererDrawPrimitive(batch.count / 3u, 4u /* D3DPT_TRIANGLELIST */, batch.first - first);
            ::dice::hfe::dx9rend::effectEnd(m_effect);
            ::dice::hfe::dx9rend::stateManagerPop();
        }
    }
    ::dice::hfe::dx9rend::effectEndTechniqueStates(m_effect, std::string("Menu"));
    dx9rend::QueueProfiler::end();
    m_basePos = 0;                              // the next direct flush starts with a discard
}

// [CHOSEN, not recovered] openbf2.mt.hudJob, called by the renderer.
void quadDrawerBeginDeferred(int slot)
{
    DeferredFrame& frame = g_deferred[slot & 1];
    frame.batches.clear();
    frame.vertices.clear();
    frame.matrices = false;
    g_deferredWrite = slot & 1;
}

void quadDrawerEndDeferred()
{
    g_deferredWrite = -1;
}

void quadDrawerPlayDeferred(int slot)
{
    if (g_QuadDrawer)
        static_cast<QuadDrawer*>(static_cast<void*>(g_QuadDrawer))->playDeferred(slot);
}

// The seam the two Meme::Texture draw slots call - the shipped call is a direct `call sub_1008B480`
// with ecx = dword_10247C38.

void quadDrawerSubmit(void* drawer, void* memeTexture, void* request,
                      float u0, float v0, float u1, float v1)
{
    static_cast<QuadDrawer*>(drawer)->submit(
        static_cast<MemeTexture*>(memeTexture),
        static_cast<QuadDrawRequest*>(request), u0, v0, u1, v1);
}

// [CHOSEN, not recovered] Owner-TU seams for QuadOutputCache's capture bracket.
unsigned char& quadDrawerCaptureMode(void* drawer)
{
    return static_cast<QuadDrawer*>(drawer)->captureMode();
}
unsigned int& quadDrawerCaptureVertexCount(void* drawer)
{
    return static_cast<QuadDrawer*>(drawer)->captureVertexCount();
}
void* quadDrawerCapturedTexture(void* drawer)
{
    return static_cast<QuadDrawer*>(drawer)->capturedTexture();
}
void quadDrawerCopyCaptureVertex(void* drawer, unsigned int index, float* output)
{
    const QuadVertex& vertex = static_cast<QuadDrawer*>(drawer)->captureVertex(index);
    memcpy(output, &vertex, sizeof(vertex));
    // The original FLD/FSTP copies quiet signaling NaNs in these seven fields.
    const unsigned int loaded[] = {1, 2, 4, 5, 6, 8, 10};
    for (unsigned int field : loaded)
    {
#if !defined(_MSC_VER)
        output[field] = bf2x87::store(bf2x87::wide(output[field]));
#elif defined(_M_IX86)
        float* const value = &output[field];
        __asm {
            mov eax, value
            fld dword ptr [eax]
            fstp dword ptr [eax]
        }
#else
        // [CHOSEN, not recovered] SSE has no floating load/store conversion.
        volatile float one = 1.0f;
        output[field] *= one;
#endif
    }
}

// RefFactory_geom_Meme_QuadDrawer, 0x1007C950.
IBase* __fastcall createQuadDrawer(unsigned int iid, IBase* outer)
{
    if (outer)
        return 0;

    void* storage = ::renddx9abi::engineAlloc(sizeof(QuadDrawer));
    if (!storage)
        return 0;

    QuadDrawer* self = new (storage) QuadDrawer();

    void* itf = self->queryInterface(iid);
    if (!itf)
        self->release();
    return static_cast<IBase*>(itf);
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
