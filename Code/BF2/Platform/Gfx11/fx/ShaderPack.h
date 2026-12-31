// [CHOSEN, not recovered] DX11/DX12 renderer: the compiled shaders of a mod in one file, made once by whoever builds the mod.
//
// The game came with its shaders as text, and every computer compiled them itself. With the shaders of 2005 that took seconds; the enhanced ones take a computer
// with six processors more than ten minutes. A mod can now bring the result: <mod>/openbf2-shaders.pack. It holds what the shader store
// (Sm5Compiler.h) would hold after a complete first start, under the same names. A name is made from the text of the shader, so:
//   - it does not matter for which graphics card or on which computer the pack was made (the layer always names a Radeon, Direct3D::GetAdapterIdentifier), and DX11
//     and DX12 use the same one
//   - the text of some shaders depends on the terrain quality, the lighting quality and antialiasing (ShaderManager.cpp, EffectManager.cpp).
//     The maker of the pack goes through all of them (EffectManager::packVariants), whatever its own settings are
//   - a shader that was changed after the pack was made has another name, is not found, and is compiled as without a pack
//   - an old pack is never wrong, only slower
//
// BF2_SHADER_PACK=0          no pack is read
// BF2_SHADER_PACK=<file>     this one is read in place of the one of the mod
// BF2_SHADER_PACKMAKE=1      makes the pack of the mod at the end of the next level load: every effect the game knows is built or taken from the store, and
//                            all shaders that were used go into the file. The store itself keeps shaders of earlier versions, a pack does not. While
//                            the level is played the file is written again when shaders were used that it does not have. A second level in the same
//                            game adds its shaders: play one day map and one night map.
// BF2_SHADER_PACKMAKE=2      the same, and what the pack of the mod already holds stays in it. For the shaders of another start of the game.
// BF2_SHADER_PACKMAKE=3      as 1, but only for the terrain quality, lighting quality and antialiasing of this game: up to six times faster. For a computer with the same
//                            settings; with others the player compiles what differs.
//
// The file: Header, blocks, entries, block table. A block is about 2 MB of shaders, sorted by size, so that much alike ones stand together; a small LZ77 coder
// with the whole block as its window makes the file about a tenth. A block has a check sum; a damaged one counts as not there.
#pragma once
#include "../../Gfx/Effect/EffectData.h"
#include <cstdint>
#include <functional>
#include <string>

namespace bf2gfx11 {

// Opens the pack of a mod, unless one is open. `modFolder` is the folder as the game names it, e.g. "mods/bf2". Main thread, before a level loads.
// Returns a line for the log, or nothing when there is nothing to say.
std::string openModShaderPack(const std::string& modFolder);
// Opens one file. False with a reason when it is not a pack. An earlier one is closed. For openModShaderPack and tests.
bool openShaderPack(const std::string& path, std::string& error);

// The entry of the store with this file name (32 hexadecimal digits and ".dxbc" or ".dxbc.bad"). Any thread.
bool readPacked(const char* fileName, bf2fx::Bytes& data);
// The lines of a list that the pack holds: links.txt, effects.txt, used.txt, built.txt, pipelines.txt (rhi/RhiPipelineAhead.h). Any thread.
void packedLines(const char* list, const std::function<void(const std::string&)>& take);

// BF2_SHADER_PACKMAKE is 1, 2 or 3.
bool makesShaderPack();
// It is 3.
bool packsOwnSettingsOnly();
// Every shader that is taken from the store or compiled comes here while a pack is made, and "built " with a line for built.txt. Any thread.
void notePacked(const std::string& fileName);
// True when this process has called notePacked with that name.
bool notedPacked(const std::string& fileName);
// The number of names that came to notePacked after the last writeShaderPack.
size_t notedSincePack();
// Writes the pack of the mod that openModShaderPack named. Returns one line for the log.
std::string writeShaderPack();
// The same with a path. `store` is the folder of the shader store.
std::string writeShaderPack(const std::string& path, const std::string& store);

// The coder, for tests.
void packBytes(const bf2fx::Bytes& in, bf2fx::Bytes& out);
bool unpackBytes(const uint8_t* in, size_t size, uint8_t* out, size_t outSize);

} // namespace bf2gfx11
