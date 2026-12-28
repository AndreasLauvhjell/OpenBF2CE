// [CHOSEN, not recovered] Shader model 6 through DXC (dxcompiler.dll), next to the shader model 5 path of d3dcompiler_47. Direct3D 12 only: Direct3D 11 cannot take DXIL.
//
// This file only turns HLSL into DXIL and reads what is in it. The effects of the game are SM1 to SM3 text, which d3dcompiler takes in its compatibility mode. DXC has no such mode: Sm51Text.h
// rewrites the text first. Sm6Twin.h joins the two and is what the renderer uses.
// dxcompiler.dll and dxil.dll are loaded at run time from the folder of the game program and from nowhere else. Without them the game runs on shader model 5.
#pragma once
#include "ShaderFacts.h"
#include <cstdint>
#include <string>
#include <vector>

namespace bf2gfx11 {

enum class Sm6Stage : uint8_t { Vertex, Pixel, Compute, Mesh, Amplification, Library };

// True when dxcompiler.dll and dxil.dll (it signs the result; Direct3D refuses it unsigned) are there. Loads them at the first call. False: the reason stands in the log, once.
bool sm6Compiler();
// The version of the compiler for names in the shader store. Empty without a compiler.
const std::string& sm6CompilerVersion();

// Profile text for a stage, for example "ps_6_6". `minor` is brought into 0..8, and for mesh and amplification shaders to at least 5.
const char* sm6Profile(Sm6Stage stage, int minor);

// Compiles `source` at `entry` to a signed DXIL container. `defines` are "NAME" or "NAME=VALUE". strict: the rules of IEEE, as D3DCOMPILE_IEEE_STRICTNESS. Matrices lie as in the shader model 5
// path (columns). Returns false with the compiler log in `error`. Any thread, several at once.
bool compileSm6(const std::string& source, const std::string& entry, Sm6Stage stage, int minor, const std::vector<std::string>& defines, bool strict, std::vector<uint8_t>& dxil, std::string& error);

// Registers, constants and signatures of a DXIL container. Any thread.
bool sm6Facts(const std::vector<uint8_t>& dxil, ShaderFacts& facts);

} // namespace bf2gfx11
