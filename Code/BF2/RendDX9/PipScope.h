// [CHOSEN, not recovered] OpenBF2 picture-in-picture (PiP) sniper scope prototype.
//
// No retail image has this; it is an OpenBF2 design for own use, and the issue discussion of the
// approach is still pending, so it must not go into an upstream pull request as it stands.
// Guide and switches: docs/pip-scope.md.
//
// While the local player is zoomed, BF2.exe keeps the main world view at the base FOV and
// publishes the zoomed vertical FOV through openbf2.renderer.pipScopeZoomFov
// (Game/Main/BF2Render.cpp). Renderer::renderFrame then runs one extra world-only pass with a
// scope RenderView into a square render target and composites it as a disc where the aim is,
// before the first-person queues are drawn (RendDX9/BF2Render.cpp, Renderer::renderPipScope).

#ifndef RENDDX9_PIPSCOPE_H
#define RENDDX9_PIPSCOPE_H

struct IDirect3DSurface9;

namespace dice {
namespace hfe {
namespace dx9rend {

struct EngineTexture;

// What one scope pass needs, decided by pipScopeBegin.
struct PipScopeFrame
{
    unsigned int targetSize;     // square render target side, pixels
    float        scopeFov;       // vertical FOV of the scope view, radians
    float        zoomFov;        // vertical FOV of the zoomed full-screen view it reproduces
    float        lensRadius;     // lens radius, fraction of the screen height
    float        lodZoom;        // RenderView zoom for LOD and culling (the zoomed view's), 0 = keep
    bool         reuse;          // keep the last picture: nothing is bound, draw no scope pass
};

// Where the lens goes on the screen this frame.
struct PipScopePlace
{
    float x;            // lens centre, -1 (left edge) .. 1 (right edge)
    float y;            // lens centre, -1 (bottom) .. 1 (top)
    float viewScale;    // magnification of the whole view by a held breath, 1 = none
    float modelScale;   // size of the scope's eyepiece against its place at rest, 1 = at rest
};

// openbf2.renderer.pipScopeFollowAim: the lens and its picture follow the free aim.
bool pipScopeGetFollowAim();

// openbf2.renderer.pipScopeTreeDetail: true = the lens's trees and bushes use the lens's own LOD
// zoom; false (default) = the main view's zoom, so the two views keep one near/far split.
bool pipScopeGetTreeDetail();

// The lens as the last composite drew it (pipScopeGetLens). The lens picture is square (aspect 1):
// a world point at camera-space tangents (tx, ty) = (dot(d, right), dot(d, up)) / dot(d, forward),
// d = point - position, lies at centre + (tx, ty) / rimTan * radius pixels, inside the disc when
// tx^2 + ty^2 <= rimTan^2. With openbf2.renderer.pipScopeInterval above 1 the picture may be one
// drawn a frame or more earlier with a slightly different camera.
struct PipScopeLens
{
    bool         shown;
    float        axes[12];   // the lens camera: right, up, forward, position (camera matrix rows)
    float        tan;        // tangent of the angle from the lens axis to its rim
    float        centreX;    // disc centre, pixels from the left of the screen
    float        centreY;    // disc centre, pixels from the bottom of the screen
    float        radius;     // disc radius, pixels
    float        width;      // screen, pixels
    float        height;
    unsigned int tick;       // GetTickCount when it was drawn
};

// openbf2.renderer.pipScopeTags: 0 off, 1 soldier nametags follow the lens, 2 every nametag and 3D
// icon follows it, 3 the nametag code draws its own lens copy and pipScopeMapTag does nothing.
int pipScopeGetTagsMode();

// A consistent copy of the lens shown now; false when no lens shows. Safe from any thread.
bool pipScopeGetLens(PipScopeLens& lens);

// openbf2.renderer.pipScopeTags: a nametag whose screen place (x, y: -1..1, y up, as
// NametagManager::projectToScreen gives it) lies on the lens disc moves to where the lens shows its
// world point `world` (3 floats). False = the lens covers the tag and does not show its point: hide
// it. Outside the disc, without a lens or with the switch off it returns true and changes nothing.
// `soldier`: a player nametag (switch 1 moves only those). Switch 3 leaves every tag alone.
bool pipScopeMapTag(bool soldier, const float* world, float& x, float& y);

// Decides whether a scope pass runs this frame. When it does, the current render target 0 and
// depth-stencil surface are saved, the scope target and its own depth surface are bound and
// cleared, and `frame` is filled. `aimMatrix` is the camera matrix of the aim (16 floats; the main
// view's without free aim), used for the scope shadow and to turn a reused picture with the aim.
// Returns false (nothing bound) otherwise.
// `planned` is pipScopePlan's answer for this frame (openbf2.mt.lensRing), or null.
bool pipScopeBegin(PipScopeFrame& frame, float referenceFov, const float* aimMatrix,
                   const PipScopePlace& place, const PipScopeFrame* planned);

// openbf2.mt.lensRing: the game thread decides the lens of a frame and culls for it; the draw thread draws it later, while the
// game thread prepares the next one. Game thread:
// True when the settings allow it (no pipScopeMainInterval, no pipScopeCheapMain: those change the main view).
bool pipScopeRingOk();
// Keeps the settings of this frame for its draw. `side` is the ring side, 0 or 1.
void pipScopeKeepSettings(unsigned int side);
// What pipScopeBegin will decide for a screen of this height. False: no lens in this frame.
bool pipScopePlan(PipScopeFrame& frame, float referenceFov, const float* aimMatrix, const PipScopePlace& place,
                  unsigned int screenHeight);
// Draw thread: the settings kept for `side`, -1 = the live ones.
void pipScopeUseSettings(int side);
// Draw thread: a frame without a lens.
void pipScopeSkip();

// Rebinds the saved render target and depth surface and draws the scope target as a disc at its
// place on the screen (or leaves it for pipScopeCompositeOverWeapon). Only after a successful
// pipScopeBegin.
void pipScopeEndAndComposite();

// The lens target's surface between pipScopeBegin and pipScopeEndAndComposite, null otherwise.
// Borrowed. Terrain::drawMain copies it, instead of the back buffer, into the accumulation map.
IDirect3DSurface9* pipScopeActiveTarget();

// The same time span: the lens picture as a texture, and its depth buffer as one that shaders can read (INTZ, DX11 and DX12), null
// without. Both have the size of the lens' render view. rendererDepthStencilSurface() is the depth surface of the lens then.
EngineTexture* pipScopeColourTexture();
EngineTexture* pipScopeDepthTexture();

// The disc that this frame shows, in pixels from the top left of the main picture; radius 0 = no lens. Draw thread, valid after
// Renderer::renderPipScope.
void pipScopeDisc(float& x, float& y, float& radius);
// ... true between Renderer::renderPipScope and pipScopeCompositeOverWeapon when that will draw the disc, over the weapon.
bool pipScopeDiscOverWeapon();

// True while the calling thread works for the lens and not for the main view: the game thread and the job pool that cull and queue its
// objects, the draw thread that draws it, and the threads that record lists of it. What belongs to the main view alone (a picture of
// the frame before, a target of its size, a count per frame) is left alone then.
bool pipScopeInLens();
// Renderer::renderPipScope without openbf2.mt.lensRing: the lens has no queues of its own, so the thread says it.
void pipScopeSetSerialLens(bool on);

// With openbf2.renderer.pipScopeOverWeapon 1 the lens of this frame is drawn here instead, after the
// first-person queues. Does nothing otherwise.
void pipScopeCompositeOverWeapon();

// True while the lens shows and openbf2.renderer.pipScopeCheapMain is on: `detail` scales the main
// view's zoom for LOD and cull distances, `grass` tells whether the main view draws undergrowth.
bool pipScopeGetCheapMain(float& detail, bool& grass);

// RenderQueues.cpp: set the main pass's first-person queue entries aside around the scope pass,
// and put them back (dropping the scope pass's own first-person entries).
void renderQueuesStashFirstPerson();
void renderQueuesRestoreFirstPerson();

// RenderQueues.cpp: empty the queues renderQueuesFlushWorldPass draws, without drawing them.
void renderQueuesDropWorldPass();

// openbf2.renderer.pipScopeMainInterval: the world outside the lens is drawn every Nth frame.
// Asked once per frame, with the main view's camera and projection matrices (16 floats each): true
// when this frame must not draw the world, because pipScopeWorldPicture(true) shows the last one.
bool pipScopeHoldsWorld(const float* viewMatrix, const float* projection);

// Call when the world is finished, before the lens and the first-person queues. `held` is this
// frame's pipScopeHoldsWorld answer: draws the last world picture, turned with the camera, or keeps
// a copy of the one just drawn.
void pipScopeWorldPicture(bool held);

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_PIPSCOPE_H
