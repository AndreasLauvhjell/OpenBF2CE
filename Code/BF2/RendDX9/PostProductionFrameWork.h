// Renderer-owned postprocessing state, TV submission and tinnitus frame history.
#ifndef BF2_RENDDX9_POSTPRODUCTIONFRAMEWORK_H
#define BF2_RENDDX9_POSTPRODUCTIONFRAMEWORK_H
#include <string>

namespace dice { namespace hfe { namespace dx9rend {
struct EngineTexture;

float postProductionGetTVInterference();
void postProductionSetTVInterference(float value);
float postProductionGetTVGranularity();
void postProductionSetTVGranularity(float value);
float postProductionGetTVAmbient();
void postProductionSetTVAmbient(float value);
void postProductionGetTVColor(float rgb[3]);
void postProductionSetTVColor(const float rgb[3]);
bool postProductionGetTVEnabled();
void postProductionSetTVEnabled(bool enabled);

/// mainPicture: the picture of a frame, not one that is drawn for a texture (renderScene). dx12-enhanced: only the main picture can have a smaller world.
void postProductionPrepare(bool mainPicture = true);
// [CHOSEN, not recovered] openbf2.mt.frameRest. HandOver: the state of this frame for the overlapped draw; HandBack: the draw
// uses the published owner again. Game thread, while no draw reads post-processing state.
void postProductionHandOver();
void postProductionHandBack();
void postProductionPass();
void postProductionFinish();
// renderScene's post-production steps: the owner's glow byte (+0x24) from the flags and the glow
// pass after the sky (sub_1004EF80).
void postProductionSetGlowEnabled(unsigned char enabled);
void postProductionSceneGlowPass();

// The mode selector (dword_1023F3D8): create and destroy in DX9RendModule::init / close, the
// per-frame preset choice (sub_1004DF30) and the first-frame step after beginScene (sub_1004DF10).
void* postProductionModeSelectorCreate();
void postProductionModeSelectorDestroy(void* selector);
void postProductionModeSelectorUpdate(void* selector);
void postProductionModeSelectorFrameStart(void* selector);

// Renderer storage remains private to BF2Render.cpp. Selection does not change
// the retained scene target; setTarget updates both ownership and selection only
// when the requested texture differs from the retained one.
bool rendererPostMultisampleActive();
EngineTexture* rendererPostSceneTexture();
/// dx12-enhanced: always the full-size one, also while the world is drawn smaller.
EngineTexture* rendererPostFullSceneTexture();
/// ... puts another one in its place and returns the old one. No reference is counted: the caller hands one over and gets one back. Draw thread, before the scene target is selected.
EngineTexture* rendererPostReplaceFullSceneTexture(EngineTexture* texture);
EngineTexture* rendererPostHistoryTexture(unsigned index);
double rendererPostTime();
void rendererPostSelectBackBuffer();
void rendererPostSetTarget(EngineTexture* texture);
void rendererPostResolveScene();
// [CHOSEN, not recovered] dx12-enhanced: a full-size copy of the scene target for a pass that reads the picture and writes it. Leaves the scene target selected;
// the caller selects its own target again afterwards. Draw thread, post-processing active.
EngineTexture* postProductionEnhancedSceneCopy();
/// dx12-enhanced: a pass that reads the picture and writes ALL of it (every pixel, all four channels) needs no copy: passes that follow each other take turns between the scene
/// target and its copy. Source returns the newest picture and selects the other texture as target, without a depth buffer. The caller draws, says Done and selects its own target
/// again. Without Done nothing has happened. After the last pass of a group call Settle, then the newest picture is in the scene target for whatever comes next.
EngineTexture* postProductionPassSource();
void postProductionPassSelect();            // the target of this pass again, after a draw into another one
void postProductionPassDone();
bool postProductionPictureElsewhere();      // true: Settle has something to do
void postProductionPictureSettle();

bool postProductionGetGlowEnabled();
void postProductionSetConsoleGlowEnabled(bool enabled);
float postProductionGetGlowStrength();
void postProductionSetGlowStrength(float value);
bool postProductionGetFakeHDREnabled();
void postProductionSetFakeHDREnabled(bool enabled);
float postProductionGetLightBlurStrength();
void postProductionSetLightBlurStrength(float value);
float postProductionGetTearGasStrength();
void postProductionSetTearGasStrength(float value);
void postProductionGetAmbientIlluminationRange(float range[4]);
void postProductionSetAmbientIlluminationRange(const float range[4]);
void postProductionSetNightVisionGradient(const std::string& name);

// The environment snapshot is shared by explicit night mode and the night-vision selector.
unsigned int rendererGetNightMode();
void rendererSetNightMode(unsigned int mode);
void rendererSetFakeHDRBlendingTimeLight(double value);
void rendererSetFakeHDRBlendingTimeDark(double value);
void rendererSetFakeHDRBlendingFactor(float value);
const std::string& rendererGetWatermarkFilename();
void rendererSetWatermarkFilename(const std::string& name);
void postProductionGetFogState(float state[4]);
void postProductionSetFogState(const float state[4]);
void postProductionGetWaterFogColorA255(float rgb[3]);
void postProductionSetWaterFogColorB255(const float rgb[3]);
void postProductionSetWaterFogColorA255(const float rgb[3]);
void postProductionGetWaterFogRangeA(float range[4]);
void postProductionSetWaterFogRangeB(const float range[4]);
void postProductionSetWaterFogRangeA(const float range[4]);
bool postProductionGetNightVisionEnabled();
void postProductionSetNightVisionEnabled(bool enabled);

} } }
#endif
