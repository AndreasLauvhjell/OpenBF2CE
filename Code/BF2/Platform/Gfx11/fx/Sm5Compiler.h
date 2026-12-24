// [CHOSEN, not recovered] DX11 renderer: compiles the shader jobs of the engine-independent effect builder
// (Platform/Gfx/Effect/FxBuild.h) to shader model 5 with d3dcompiler_47.
#pragma once
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/Effect/FxParser.h"
#include "Sm5Link.h"
#include <map>
#include <memory>
#include <mutex>

namespace bf2gfx11 {

// Shader model 5 stage profile for a D3D9 profile name (vs_1_1 ... ps_3_0).
const char* sm5Profile(uint32_t stage);

// Folder for compiled byte code, so that a shader is compiled once per machine. Empty (the default) turns the
// cache off. Call before the first compile.
void setShaderCache(const std::string& folder);
// True when a folder is set.
bool hasShaderCache();
const std::string& shaderCacheFolder();

// Since the start of the process: compiler runs, shaders answered by the store, times a thread waited for another one
// that compiled the same shader, and differences found by BF2_SHADER_SHARE=2.
struct CompileCounts { unsigned compiled, stored, waited, differences; };
CompileCounts compileCounts();

// Compiles `source` (effect text plus wrapper) at `entry`. Returns false with the compiler log. Any thread; two threads
// never compile the same shader at the same time. `quick` leaves the optimiser of the compiler out when the store does not
// have the shader yet (BF2_SHADER_QUICK).
bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error, bool quick = false);

// Constant buffer bytes of a shader this backend reflected, from the runtime's register values.
// Shader::uniforms holds one entry per variable: kind = FX type (1 bool, 2 int, 3 float), index = byte offset in
// the buffer, count = bytes, constant = first register in Registers::f.
std::vector<uint8_t> packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers);
// Same, into `out` (its capacity is reused; the draw path packs once per draw).
void packConstantBuffer(const bf2fx::Shader& shader, const std::vector<float>& registers, std::vector<uint8_t>& out);
// BF2_DX_FRAMEMEM: the size packConstantBuffer produces (0: the shader reads the device registers) and a pack straight into caller memory of that size.
uint32_t constantBufferSize(const bf2fx::Shader& shader);
void packConstantBufferInto(const bf2fx::Shader& shader, const std::vector<float>& registers, uint8_t* out);

// The declarations of an effect text (functions without bodies, structures): what linkPixelShader reads. One for all pixel shaders of a text; the parsed text used to be kept once
// per pixel shader, 160 to 350 KB each with the enhanced shaders.
struct TextDeclarations {
    std::mutex lock;
    std::shared_ptr<const bf2fx::src::Effect> effect;   // made at the first link, under `lock`
};

// Everything needed to compile a pixel shader again for another vertex shader or post process.
struct PixelSource {
    std::shared_ptr<const std::string> text; // the effect text; null for an asm block
    bf2fx::ShaderJob job;
    std::shared_ptr<TextDeclarations> declarations = std::make_shared<TextDeclarations>();
};
// Any thread.
bool linkPixelShader(const PixelSource& source, const std::vector<Varying>& varyings, const PostProcess& post,
                     bf2fx::Bytes& linked, std::string& error);

// First bytes of a compiled effect of this layer (what CompileEffect returns and the .cfx files hold); the preprocessed text follows.
extern const char kEffectEnvelope[8];

// ShaderBackend for bf2fx::build. asm vertex shaders are not translated yet and report an error.
class Sm5Backend : public bf2fx::ShaderBackend {
public:
    bool compile(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                 std::string& error) override;
    bool reflect(bf2fx::Shader& shader, const std::vector<bf2fx::SamplerSlot>& samplers,
                 std::string& error) override;

    // Recompiles the pixel shader `pixel` (a blob this backend made) so that its inputs match `vertex`.
    bool link(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel, bf2fx::Bytes& linked, std::string& error);
    std::shared_ptr<const PixelSource> source(const bf2fx::Bytes& pixel) const;

private:
    bool compileJob(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                    std::string& error);
    std::map<bf2fx::Bytes, std::shared_ptr<const PixelSource>> pixels_;
    std::shared_ptr<const std::string> text_;
    std::shared_ptr<TextDeclarations> declarations_;   // of text_
    std::shared_ptr<bf2fx::src::Effect> parsed_; // shared by the pixel shaders of text_
};

} // namespace bf2gfx11
