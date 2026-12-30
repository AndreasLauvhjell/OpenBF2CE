// [CHOSEN, not recovered] DX12 renderer: the shaders of the zip realistic_sm6 as shader model 6.
//
// Shader model 5 stays the source of truth. Every shader is still compiled by d3dcompiler_47, and its byte code still decides which constants, textures and samplers it has, how the stages fit
// together and where everything is bound. Beside it a "twin" is made: the same text, compiled by DXC. The twin gets the registers of the shader model 5 form, so nothing changes in the root
// signature, the descriptor tables or the constant blocks. The reflection of both is compared before a twin is used. When anything differs, this pair of shaders stays on shader model 5.
//
// Direct3D 12 takes no pipeline with one shader of each kind, so twins are made for pairs, and only for pairs that are drawn. rhi/RhiSixTwin.h asks for them on threads of its own while the game
// draws with shader model 5, and changes over when they are ready.
//
// Compiled twins lie in the shader store and in the shader pack of the mod under names of their own.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace bf2gfx11 {

// Geom/EnhancedShaderRedirect.cpp says once whether the mounted zip is one for shader model 6 ("// shader model 6" in OpenBF2_Tier.fxh).
void sm6SetZip(bool six);
// d9/D9Device.cpp says once what the card and Windows give: 66 = 6.6; below 60 (Direct3D 11 too): no shader model 6.
void sm6SetCard(int model);
// True: the zip asks for shader model 6, openbf2.gfx.sm6 is 1 and dxcompiler.dll is there. Any thread, each frame; the first call after the zip is known loads the compiler.
bool sm6Wanted();

// The twins of two shaders. `psDxbc` may be empty (a pipeline that only writes depth). `model`: the highest shader model of the card, for example 66; 6.6 and not more is used. A worker thread, several
// at once: a large shader takes seconds. False: this pair stays on shader model 5. The reason stands in the log, once for each shader.
// wantNumbers: the pixel shader should read its textures by number (rhi/RhiTextureNumbers.h). byNumber says whether it does; one that cannot keeps its registers. False for a pair without a pixel shader.
bool sm6Pair(const std::vector<uint8_t>& vsDxbc, const std::vector<uint8_t>& psDxbc, int model, bool wantNumbers, std::vector<uint8_t>& vsDxil, std::vector<uint8_t>& psDxil, bool& byNumber);

// Steady shaders (rhi/RhiSteady.h). Which constants of block b0 of a pixel shader (model 5) are the same for all draws of a view and usually do not change while a level is played.
struct Sm6Stretch { uint32_t offset, size; };        // bytes
std::vector<Sm6Stretch> sm6SteadyParts(const std::vector<uint8_t>& psDxbc);
// The pair as sm6Pair gives it, with values written into the pixel shader: values[i] = offset in b0 and the bits of the float there. byNumber must be what sm6Pair said for this pair.
bool sm6SteadyPair(const std::vector<uint8_t>& vsDxbc, const std::vector<uint8_t>& psDxbc, int model, bool byNumber, const std::vector<std::pair<uint32_t, uint32_t>>& values, std::vector<uint8_t>& vsDxil, std::vector<uint8_t>& psDxil);

// For Sm5Compiler.cpp: the text behind a byte code. False from sm6Notes: nobody will ask, so nothing is kept. `tail` stands behind the text of the effect. modern: the text needs no rewriting but the
// name of its colour output (Ps1Translate.h). Any thread.
bool sm6Notes();
bool sm6Noted(const bf2fx::Bytes& dxbc);
void sm6Note(const bf2fx::Bytes& dxbc, uint32_t stage, const std::shared_ptr<const std::string>& text, const std::string& tail, const std::string& entry, bool modern);

// For Sm5Compiler.cpp: a compute shader (written for cs_5_0, entry point `entry`) as shader model 6. Needs sm6Wanted(). The text is compiled with OBF2_SM6 defined, for parts that are quicker there.
bool sm6Compute(const std::string& text, const std::string& entry, bool strict, std::vector<uint8_t>& dxil, std::string& error);

struct Sm6Counts { unsigned noted, compiled, stored, failed; };
Sm6Counts sm6Counts();

} // namespace bf2gfx11
