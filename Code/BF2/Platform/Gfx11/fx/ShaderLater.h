// [CHOSEN, not recovered] DX11/DX12 renderer: a short first start (BF2_SHADER_QUICK=3).
//
// The optimiser of the HLSL compiler takes about 85 % of the time of a large pixel shader (13 s against 2 s for the enhanced static mesh shader). With an empty shader store the
// game therefore starts with shaders that the optimiser never saw; the graphics driver optimises them itself. What was left out is noted here and made while the game
// runs, by a few threads of idle priority. The next level or the next start finds the optimised shader in the store.
// - A shader that waits is a file in the store ("<name>.dxbc.todo": stage, entry, text), so a game that ends early goes on with the rest the next time.
// - BF2_SHADER_LATER=N: the number of threads, 0 to 4 (default 2). 0 only notes the shaders. Use 0 for FPS measurements.
// - While shader model 6 draws (zip realistic_sm6) and no pair of it failed, no thread starts: the shaders of model 5 are then only read for their constants and textures.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace bf2gfx11 {

// Notes a shader: `path` is the file its optimised form will get, `text` compiles on its own at `entry`. Any thread. A shader that is noted already costs a look into a set.
// `quick`: the byte code that is used until then.
void shaderLaterAdd(const std::string& path, const std::string& entry, uint32_t stage, const std::string& text, const std::vector<uint8_t>& quick);
// Told on the threads of this file when the optimised form is in the store: the checksums of the quick one and of the optimised one (bytes 4 to 19 of a DXBC container). Not told any more after setShaderBetter(nullptr).
void setShaderBetter(std::function<void(const uint64_t quick[2], const uint64_t full[2])> told);
// Starts the threads when something waits, also from an earlier game. Any thread, more than once is allowed.
void shaderLaterStart();
// The threads end after the shader they work on. Does not wait for them.
void shaderLaterStop();

// Sm5Compiler.cpp: the optimised form of `text`, written to `path`. False with the compiler log.
// `bytecode`: what the store holds now.
bool compileForStore(const std::string& path, const std::string& text, const std::string& entry, uint32_t stage, std::vector<uint8_t>& bytecode, std::string& error);

} // namespace bf2gfx11
