// [CHOSEN, not recovered] Rewrites shader text for a compiler without the Direct3D 9 compatibility mode of d3dcompiler_47: DXC (Sm6Twin.cpp), or ps_5_1. Offline test: tools/gfx11/fxsm6.cpp.
//
// Why: DXC has no compatibility mode, and a table of all textures ("bindless") needs ps_5_1 at least, and D3DCompile refuses ps_5_1 together with D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY. Without that flag it refuses tex2D, a sampler
// that is texture and sampler in one, writes to global variables, and COLOR as an output. This file changes those four things in the text and nothing else, so the .fx files stay as they are.
//
//   sampler X;  ... tex2D(X, uv)         ->  Texture2D bf2_tX; SamplerState bf2_sX;  ... bf2_tex2D(bf2_tX, bf2_sX, uv)
//   float4 f(sampler2D map, float2 uv)   ->  float4 f(Texture2D bf2_tmap, SamplerState bf2_smap, float2 uv)
//   a global that some function writes   ->  a static copy with the constant as its start value
//   float4 f(...) : COLOR                ->  : SV_Target0, also in the struct that an entry returns; DEPTH -> SV_Depth
//
// Plain text in and out, no Windows types, so it is tested without the game.
#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace bf2gfx11 {

struct Sm51Options {
    // The text is for a vertex shader: its output POSITION becomes SV_Position, all else keeps its name.
    bool vertex = false;
    // Sampler name -> register s#, the Direct3D 9 stage. The texture gets t# with the same number. A sampler that is not listed gets its registers from the compiler.
    std::map<std::string, uint32_t> registers;
    // Sampler name -> register t#, for a texture that has another number than its sampler.
    std::map<std::string, uint32_t> textures;
    // Constants that are read as 0. They keep their place in the constant buffer. For those that the other form of the shader does not need, so that nobody sets them.
    std::set<std::string> zero;
    // Steady shaders (rhi/RhiSteady.h): constant (float4 or an array of float4) -> its floats as HLSL literals, one after the other, "" = read it from the constant buffer as before. The constant keeps
    // its place. One that a function writes, or that is read with an index that is no plain number, stays as it is: a copy with a variable index would be slower than the constant.
    std::map<std::string, std::vector<std::string>> steady;
    // Sampler name -> HLSL expression (uint) with the number of its texture. The texture is then read from bf2_table2D, bf2_tableCube or bf2_table3D and has no register of its own. The expression must
    // be valid in every function and have one value for the whole draw. The names are those of rhi/RhiTextureNumbers.h.
    std::map<std::string, std::string> tableIndex;
    // Text put in front of the shader: the declarations that tableIndex needs, with the tables.
    std::string declarations;
};

// text = effect text as D3DCompile gets it today (preprocessed, without sampler_state and techniques), with every wrapper, but WITHOUT the helper text of Sm5Compiler.cpp for pow and tex1D: this
// function adds its own. Returns false with a reason; out is then not usable and the caller keeps the normal ps_5_0 shader.
bool sm51PixelText(const std::string& text, const Sm51Options& options, std::string& out, std::string& error);

} // namespace bf2gfx11
