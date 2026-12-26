// [CHOSEN, not recovered] One registration point for the extra textures of the enhanced shaders (branch ce/feature/dx12-enhanced).
//
// What it does: an enhanced effect declares plain effect textures with fixed names (OBF2LightsTexture and others; also the float4 OBF2SunDirection, set on the draw thread from the LightManager like TerrainDraw does; later OBF2TerrainHeightTexture,
// scene copy, depth). `Effect::bind` / `Effect::~Effect` (RendDX9/Effect.cpp) call Attach / Detach. Attach keeps handles only for names the effect
// declares, so with no enhanced shader loaded nothing is kept and nothing runs. Only active on the DX11/DX12 layer (bf2gfx11::active()).
//
// THREADING RULE (every producer that uses this file must follow it; written for the multithreaded DX12 renderer):
//   1. The game thread (and bf2-extract, bf2-job-*) only fills PLAIN CPU DATA that belongs to the frame and hands it over through a producer-side
//      store (for lights: bf2gfx11::lights::publish, a copy under a short mutex). It never calls a D3D function and never touches an ID3DXEffect.
//   2. All D3D work (CreateTexture, LockRect, SetTexture) happens on the thread that draws (bf2-render), inside enhancedTexturesBeginView(), which the
//      draw thread calls at the start of each view's draw (hook: rendererBeginScene in RendDX9/RendDX9Draw.cpp, one line).
//   3. One texture set per view size slot (up to kViews). Each BeginView re-selects the set of ITS view and SetTexture-s it on every attached effect, so
//      a draw list replayed inside that view sees the textures of that view, never the previous view's. A list must be replayed on the thread and
//      inside the view that BeginView prepared; a list replayed later in a different view needs another BeginView first. (UNVERIFIED: how DX12 replay
//      is going to be threaded; if lists play on worker threads at the same time, the effect parameter value is shared and needs the per-context copy
//      the DX MT design stage 2 plans. Then these textures should move into the per-context bindings. Not our code to change.)
//   4. Upload only when the producer frame number changed.
//   5. Attach/Detach and the draw thread's loop over attached effects share one mutex (shader reload may run on another thread).
//   6. Never hold that mutex (or any lock of ours) while a shader is looked up or built (getShader, findOrCreateShader), a texture is made or filled, or
//      a file is read. Those calls take locks of the engine and of the DX layer; holding ours around them could make two threads wait for each other.
// New producers (heat haze sources, flash lights, terrain height texture): add a name, a CPU-side store written by the game thread, and one more
// upload call inside enhancedTexturesBeginView. Do not add a D3D call anywhere else.
#pragma once

#include <memory>

struct ID3DXEffect;

namespace dice { namespace hfe { namespace geom {

void enhancedTexturesAttach(ID3DXEffect* effect);
void enhancedTexturesDetach(ID3DXEffect* effect);

// Ra effects (Ra::RaShader::begin, draw thread, between SetTechnique and Begin): gives `effect` the values of the current view when it does not hold them.
// They are ordinary effect parameters outside the Instance/Template/Global lists, so openbf2.mt.directParams does not touch them and the next BeginPass sends
// them. Cost: stock shaders one atomic read per begin; with overrides one lock, one hash lookup and one compare per begin, and up to seven Set calls when a value
// changed (every frame with many lights on, never with many lights off). Nothing per draw.
void enhancedTexturesApplyRa(ID3DXEffect* effect);
// openbf2.mt.drawContexts: with BF2_DX_CTXFRAMELATE a list of a frame can still be recorded on a worker when the draw thread already gives the shaders the values of the next frame. The roads and the
// trees of that list then got the camera, the shadows and the lamps of the next frame, and in the moment in which a map is changed for a larger one also a texture that was already freed.
// So a list takes the values of its own frame with it. ValuesNow, draw thread only: the newest values; the holder keeps them, and a reference on
// their textures, alive, and lets them go on the draw thread too. UseValues: the calling thread uses `values` (0 = the newest ones) until the next call; returns what it used before. BF2_DX_FRAMEVALUES=0 turns it off: always the newest.
std::shared_ptr<const void> enhancedTexturesValuesNow();
const void* enhancedTexturesUseValues(const void* values);
// Before Ra::EffectManager releases its effects (resetEffects, destructor).
void enhancedTexturesForgetRa();

// Draw thread only. `width`/`height` = size of the view that is about to be drawn (0 = unknown: the view with the newest data is used).
void enhancedTexturesBeginView(unsigned width, unsigned height);
// Draw thread only, inside the main view: the lens of a picture in picture scope gets its own values and its own light list, and LensEnd gives the main view back exactly what it had. Meanwhile
// ValuesNow answers with the values of the main view on every other thread, because a list of the main world can be opened there. Called by enhancedLensBegin and enhancedLensEnd.
void enhancedTexturesLensBegin(unsigned width, unsigned height);
void enhancedTexturesLensEnd();
// Draw thread only, right after enhancedLampShadowDraw. BeginView sends the light list before that draw, so the list says where the pictures of the frame BEFORE lay. This sends it again when
// they moved. Without it a wall read the picture of another side, or of another lamp, in each frame in which their order changed: fires that sway change it all the time.
void enhancedTexturesLampsDrawn();
// Draw thread only, inside the view. Smoke reads the sun map at places that differ from pixel to pixel (OBF2AirPattern in OpenBF2_SmokeLight.hlsli). With temporalAA they differ from frame to frame
// too, and the mean of the frames is smooth: x, y = 0..1, another pair in each frame. BeginView sets 0.5, 0.5.
void enhancedTexturesAirPattern(float x, float y, unsigned width, unsigned height);

} } }
