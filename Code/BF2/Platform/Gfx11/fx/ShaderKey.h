// [CHOSEN, not recovered] DX11/DX12 renderer: which text of an effect one shader depends on.
//
// BF2's permutations are one effect text with other #defines. Many of them differ only in a function that a given
// shader never calls, so the compiler makes the same byte code again and again (measured on a full warm-up: 2700
// compiles, 719 different results). shaderKeyText returns the part of the text that can change the result; the
// shader store (Sm5Compiler.cpp) uses it as the name of the result.
#pragma once
#include <string>

namespace bf2gfx11 {

// `source` is preprocessed HLSL (only #define, #line and #pragma lines are left). The result holds
// - every global variable, because an unused one still takes its place in the constant buffer,
// - the functions, structs, typedefs, static variables, textures and samplers that `entry` or a global refers to, directly or not,
// - the preprocessor lines, without #line.
// White space and comments count as one blank. A name counts as a reference wherever it stands, so the result can hold
// more than needed, never less. It compiles to the same byte code as `source` (checked for all shaders of the game and the
// enhanced set), only its messages name other lines.
// `shared`: so many characters at the start of `source` are the same for several shaders. The thread remembers what it found there, so the second one
// is much faster. The result is the same.
std::string shaderKeyText(const std::string& source, const std::string& entry, size_t shared = 0);

} // namespace bf2gfx11
