// [CHOSEN, not recovered] DX12 renderer: textures by number ("bindless"). The contract between the renderer (d3d12/RhiD3D12.cpp) and who writes the shaders. No graphics API here.
//
// Each texture has a number, its place in one table that holds all of them. A pixel shader that reads "by number" gets the numbers of its 16 texture slots with each draw, packed in 8 root constants,
// and does not use t0-t15. So the draws of one pipeline differ only in small values, and the card can take many of them from one command (openbf2.gfx.bindless 2).
//
//   slot of the shader   as before: the register t# that the form for shader model 5 has. All 16 pixel slots go by number, those of the engine (sun map, bounce light, smoke) too
//   samplers             as before: s0-s15
//   constants            as before: b0-b3. The vertex shader does not change at all, its textures too
//   0                    the empty texture: a slot without a texture, or a slot that the shader does not read
//   one draw             has one number for each slot, so NonUniformResourceIndex is not needed
//
// The text is valid for ps_5_1 and ps_6_0 or later.
#pragma once
#include <cstdint>
#include <string>

namespace bf2rhi {

enum : uint32_t { TextureNumbers = 32768, TextureNumberSlots = 16, TextureNumberWords = TextureNumberSlots / 2 };

// The declarations. Put them in front of the shader text.
inline std::string textureNumberText()
{
    const std::string size = std::to_string(static_cast<uint32_t>(TextureNumbers));
    return "cbuffer bf2_TextureNumbers : register(b0, space1) { uint4 bf2_numbersA; uint4 bf2_numbersB; };\n"
           "Texture2D<float4> bf2_table2D[" + size + "] : register(t0, space1);\n"
           "TextureCube<float4> bf2_tableCube[" + size + "] : register(t0, space2);\n"
           "Texture3D<float4> bf2_table3D[" + size + "] : register(t0, space3);\n";
}

// The number of the texture in slot t<slot>, for example bf2_table2D[<this>].Sample(...).
inline std::string textureNumber(uint32_t slot)
{
    const std::string word = std::string(slot < 8 ? "bf2_numbersA." : "bf2_numbersB.") + "xyzw"[(slot / 2) & 3];
    return slot & 1 ? "(" + word + " >> 16)" : "(" + word + " & 0xFFFF)";
}

} // namespace bf2rhi
