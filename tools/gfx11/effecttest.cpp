// Offline test: an effect goes through the effect builder with the SM5 backend and the effect runtime, and the
// constants the runtime hands out arrive in the constant buffer. Usage: effecttest
#include "../../Code/BF2/Platform/Gfx11/fx/Sm5Compiler.h"
#include "../../Code/BF2/Platform/Gfx/Effect/Runtime.h"
#include <cstdio>
#include <cstring>

namespace {

const char* kEffect =
    "float4x4 world; float4 tint; float scale; float3 offsets[3]; bool flag; int count;\n"
    "struct Light { float3 pos; float radius; }; Light light;\n"
    "texture tex0; sampler s0 = sampler_state { Texture = (tex0); MinFilter = Linear; };\n"
    "float4 vs(float4 p : POSITION) : POSITION { return mul(p, world) * scale + float4(offsets[1], 0); }\n"
    "float4 ps(float2 uv : TEXCOORD0) : COLOR { float4 c = tex2D(s0, uv) * tint;\n"
    "  if (flag) c.rgb += light.pos * light.radius; return c + count; }\n"
    "technique T { pass P { VertexShader = compile vs_2_0 vs(); PixelShader = compile ps_2_0 ps(); } }\n";

int failures = 0;
void expect(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

struct Recorder : bf2fx::Callbacks {
    const bf2fx::Shader* shaders[2] = {};
    std::vector<uint8_t> buffers[2];
    int samplerSlot = -1;
    bool textured = false;
    void state(uint32_t, uint32_t, const bf2fx::Value&) override {}
    void shader(uint32_t stage, const bf2fx::Shader* s) override { shaders[stage == bf2fx::PixelShader] = s; }
    void constants(const bf2fx::Shader& s, const bf2fx::Registers& r) override
    {
        buffers[s.stage == bf2fx::PixelShader] = bf2gfx11::packConstantBuffer(s, r.f);
    }
    void sampler(uint32_t, uint32_t slot, const bf2fx::Value&, const std::shared_ptr<void>& texture) override
    {
        samplerSlot = static_cast<int>(slot);
        textured = texture != nullptr;
    }
    bool validate(const bf2fx::Pass&, const bf2fx::Description&) override { return true; }

    float at(int stage, const char* name, int component) const
    {
        for (const bf2fx::Uniform& u : shaders[stage]->uniforms) {
            if (u.name != name) continue;
            float v;
            std::memcpy(&v, buffers[stage].data() + u.index + component * 4, 4);
            return v;
        }
        return -12345.0f;
    }
};

} // namespace

int main()
{
    bf2gfx11::Sm5Backend backend;
    bf2fx::Description description;
    bf2fx::BuildReport report;
    std::string error;
    if (!bf2fx::build(kEffect, backend, description, error, &report)) {
        std::printf("FAIL build: %s\n", error.c_str());
        return 1;
    }
    bf2fx::Runtime runtime(description);
    expect(runtime.valid(), "build and load");

    float world[16];
    for (int i = 0; i < 16; ++i) world[i] = float(i + 1);
    const float offsets[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    const float light[4] = { 0.5f, 0.25f, 0.125f, 2.0f };
    expect(runtime.setMatrix(runtime.getParameterByName("world"), world), "set matrix");
    runtime.setFloat(runtime.getParameterByName("scale"), 3.0f);
    runtime.setVector(runtime.getParameterByName("tint"), { 0.1f, 0.2f, 0.3f, 0.4f });
    runtime.setFloatArray(runtime.getParameterByName("offsets"), offsets, 9);
    runtime.setBool(runtime.getParameterByName("flag"), true);
    runtime.setInt(runtime.getParameterByName("count"), 7);
    runtime.setValue(runtime.getParameterByName("light"), light, sizeof light);
    runtime.setTexture(runtime.getParameterByName("tex0"), std::make_shared<int>(1));

    Recorder r;
    expect(runtime.applyPass(0, 0, r), "apply pass");
    expect(r.shaders[0] && r.shaders[1], "both shaders");
    // column-major by default: the first register is the first column
    expect(r.at(0, "world", 0) == 1 && r.at(0, "world", 1) == 5 && r.at(0, "world", 4) == 2, "matrix layout");
    expect(r.at(0, "scale", 0) == 3, "float");
    expect(r.at(0, "offsets", 4) == 4 && r.at(0, "offsets", 8) == 7, "float3 array");
    expect(r.at(1, "tint", 3) == 0.4f, "vector");
    expect(r.at(1, "light", 3) == 2.0f && r.at(1, "light", 1) == 0.25f, "struct");
    int32_t bits[2] = {};
    const float a = r.at(1, "flag", 0), b = r.at(1, "count", 0);
    std::memcpy(&bits[0], &a, 4);
    std::memcpy(&bits[1], &b, 4);
    expect(bits[0] == 1 && bits[1] == 7, "bool and int");
    expect(r.samplerSlot == 0 && r.textured, "sampler and texture");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
