// [CHOSEN, not recovered] DX11 renderer: compiles the shader jobs of the engine-independent effect builder
// (Platform/Gfx/Effect/FxBuild.h) to shader model 5 with d3dcompiler_47.
#pragma once
#include "../../Gfx/Effect/FxBuild.h"
#include "../../Gfx/Effect/FxParser.h"
#include "Sm5Link.h"
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace bf2gfx11 {

// Shader model 5 stage profile for a D3D9 profile name (vs_1_1 ... ps_3_0).
const char* sm5Profile(uint32_t stage);

// Folder for compiled byte code, so that a shader is compiled once per machine. Empty (the default) turns the
// cache off. Call before the first compile. `older` is a store that is only read: what it has is copied when it is needed.
void setShaderCache(const std::string& folder, const std::string& older = std::string());
// True when a folder is set.
bool hasShaderCache();
const std::string& shaderCacheFolder();
// The lines of a list in the store (links.txt, effects.txt, used.txt, built.txt), first those of the pack of the mod (ShaderPack.h).
void storeLines(const char* list, const std::function<void(const std::string&)>& take);

// The effects whose shaders are all in the store or the pack, by the preprocessed text (built.txt). A warm-up has no work with such an effect. Any thread.
bool effectBuilt(const std::string& text);
void noteEffectBuilt(const std::string& text);

// Since the start of the process: compiler runs, shaders answered by the store, times a thread waited for another one
// that compiled the same shader, and differences found by BF2_SHADER_SHARE=2.
struct CompileCounts { unsigned compiled, stored, waited, differences; };
CompileCounts compileCounts();

// The calling thread gets the exception ShaderBusy when it needs a shader that another thread compiles at that moment, instead of
// waiting for it. For a thread that has other work (the warm-up).
struct ShaderBusy {};
void shaderDoNotWait(bool on);

// Compiles `source` (effect text plus wrapper) at `entry`. Returns false with the compiler log. Any thread; two threads
// never compile the same shader at the same time. `how`, for a shader that the store does not have yet (BF2_SHADER_QUICK):
enum CompileHow : unsigned {
    CompileFull = 0,        // with the optimiser of the compiler
    CompileQuick = 1,       // without it, or with it when the shader does not compile without
    CompileLater = 2,       // CompileQuick: the optimised form is made afterwards (ShaderLater.h)
    CompileOrLeave = 4,     // CompileQuick: without it or not at all
};
bool compileSm5(const std::string& source, const std::string& entry, uint32_t stage,
                bf2fx::Bytes& bytecode, std::string& error, unsigned how = CompileFull, size_t shared = 0);   // shared: ShaderKey.h

// BF2_DX12_COMPUTE: a cs_5_0 compute shader (no compatibility mode, no cache). Returns false with the compiler log.
bool compileComputeSm5(const std::string& source, const std::string& entry, bf2fx::Bytes& bytecode, std::string& error);

// The same for larger compute shaders: macros, included files, and the store and the shader pack, so that it is compiled once. `include` gives the text for a name in an #include line; false = there is
// none (the compile then fails). The store knows a shader by its text after the preprocessor, so names must not hold machine paths. Not compiled strictly unless `strict`. Any thread; two threads
// never compile the same one at the same time. A large shader can take seconds: call it at level load, not in a draw.
struct ComputeSource {
    std::string text, entry = "main";
    std::vector<std::pair<std::string, std::string>> defines;
    std::function<bool(const std::string& name, std::string& text)> include;
    bool strict = false;
};
bool compileComputeStored(const ComputeSource& source, bf2fx::Bytes& bytecode, std::string& error);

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
                     bf2fx::Bytes& linked, std::string& error, bool onlyComplete = false, bool inPlay = false);
// inPlay: a draw needs it now or soon. Unless BF2_SHADER_QUICK is 0 or 2, a shader that the store does not have is then made without the optimiser, and the optimised one later.
// onlyComplete: false, without a compile, when an input of the pixel function is missing in `varyings`.

// [CHOSEN, not recovered] BF2_DX_INSTANCE: a vertex shader variant for instanced draws. The effect source of the vertex shader is compiled again with a second entry "bf2_vs_inst"
// (same parameters plus SV_InstanceID) that assigns the global uniforms which differ between the draws of a group from a constant array (cbuffer OBF2Inst : register(b3), float4
// bf2_inst[]), then calls the original entry. `diffRows` = rows (16 bytes) of $Globals whose bytes differ between the draws. Only float scalars, vectors and plain matrices can be
// assigned; anything else (struct, array, int, bool) makes it fail with a reason, and the draws stay plain. `rows` = the rows stored per instance (whole rows of every affected
// variable), in the order of the array; maxInstances = how many instances fit one draw (array size / rows.size()).
struct InstanceVariant {
    bf2fx::Bytes code;
    std::vector<uint32_t> rows;
    uint32_t maxInstances = 0;
};
bool buildInstancedVertex(const PixelSource& source, const bf2fx::Bytes& original, const std::vector<uint32_t>& diffRows, InstanceVariant& out, std::string& error);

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
    // BF2_DX_INSTANCE: the effect source of a vertex shader this backend compiled (kept only when the switch is on); null for others.
    std::shared_ptr<const PixelSource> vertexSource(const bf2fx::Bytes& vertex) const;

private:
    bool linkInstead(const std::shared_ptr<const PixelSource>& source, bf2fx::Bytes& bytecode);
    bool compileJob(const bf2fx::ShaderJob& job, const std::string& shaderText, bf2fx::Bytes& bytecode,
                    std::string& error);
    std::map<bf2fx::Bytes, std::shared_ptr<const PixelSource>> pixels_;
    std::map<bf2fx::Bytes, std::shared_ptr<const PixelSource>> vertexes_;   // BF2_DX_INSTANCE
    bf2fx::Bytes lastVertex_;                          // the vertex shader made last: in an effect it stands before the pixel shader of its pass
    std::shared_ptr<const std::string> text_;
    std::shared_ptr<TextDeclarations> declarations_;   // of text_
    std::shared_ptr<bf2fx::src::Effect> parsed_; // shared by the pixel shaders of text_
};

} // namespace bf2gfx11
