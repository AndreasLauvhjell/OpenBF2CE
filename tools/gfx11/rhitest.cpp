// Offline test of bf2rhi on D3D11: draws into textures and reads the pixels back. No window, no game.
#include "../../Code/BF2/Platform/Gfx11/rhi/Rhi.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>
#include <thread>

using namespace bf2rhi;

namespace {

int failures = 0;

void expect(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

const char* kShader =
    "cbuffer C : register(b0) { float4 tint; float4 offset; };\n"
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
    "V vs(float3 p : POSITION, float2 uv : TEXCOORD0) { V o; o.p = float4(p.xy + offset.xy, p.z, 1); o.uv = uv;"
    " return o; }\n"
    "float4 ps(V i) : SV_Target { return t.Sample(s, i.uv) * tint; }\n";

std::vector<uint8_t> compile(const char* entry, const char* profile)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* log = nullptr;
    if (FAILED(D3DCompile(kShader, std::strlen(kShader), "t", nullptr, nullptr, entry, profile, 0, 0, &code, &log)))
        return {};
    const uint8_t* p = static_cast<const uint8_t*>(code->GetBufferPointer());
    return std::vector<uint8_t>(p, p + code->GetBufferSize());
}

uint32_t pixel(const std::vector<uint8_t>& image, uint32_t width, uint32_t x, uint32_t y)
{
    uint32_t v = 0;
    std::memcpy(&v, &image[(y * width + x) * 4], 4);
    return v;
}

} // namespace

int main(int argc, char** argv)
{
    DeviceDesc desc;
    desc.debugLayer = true;
    desc.software = argc > 1 && std::strcmp(argv[1], "warp") == 0;
    std::string error;
    std::unique_ptr<Device> device = createD3D11Device(desc, error);
    if (!device) {
        std::printf("FAIL device: %s\n", error.c_str());
        return 1;
    }
    std::printf("adapter: %s\n", device->adapterName().c_str());

    const std::vector<uint8_t> vsCode = compile("vs", "vs_5_0"), psCode = compile("ps", "ps_5_0");
    ShaderRef vs = device->createShader(Stage::Vertex, vsCode.data(), vsCode.size());
    ShaderRef ps = device->createShader(Stage::Pixel, psCode.data(), psCode.size());

    const float vertices[] = { // x y z u v: a quad over the whole target, clockwise
        -1, 1, 0.5f, 0, 0,  1, 1, 0.5f, 1, 0,  -1, -1, 0.5f, 0, 1,  1, -1, 0.5f, 1, 1 };
    const uint16_t indices[] = { 0, 1, 2, 2, 1, 3 };
    BufferRef vb = device->createBuffer(BufferKind::Vertex, sizeof vertices, false, vertices);
    BufferRef ib = device->createBuffer(BufferKind::Index, sizeof indices, false, indices);

    TextureDesc td;
    td.width = td.height = 2;
    td.format = Format::BGRA8;
    TextureRef checker = device->createTexture(td);
    const uint32_t texels[] = { 0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFFFFFFFF };

    TextureDesc rd;
    rd.width = rd.height = 64;
    rd.format = Format::BGRA8;
    rd.renderTarget = true;
    TextureRef target = device->createTexture(rd);
    TextureRef second = device->createTexture(rd);
    TextureDesc dd = rd;
    dd.renderTarget = false;
    dd.depthStencil = true;
    dd.format = Format::D24S8;
    TextureRef depth = device->createTexture(dd);
    SamplerRef sampler = device->createSampler(SamplerState());

    PipelineDesc pd;
    pd.vertex = vs;
    pd.pixel = ps;
    pd.elements = { { "POSITION", 0, 0, 0, Format::Float3 }, { "TEXCOORD", 0, 0, 12, Format::Float2 } };
    PipelineRef opaque = device->createPipeline(pd);
    PipelineDesc add = pd;
    add.depth.write = false;
    add.blend.enable = true;
    add.blend.src = add.blend.dst = Blend::One;
    PipelineRef additive = device->createPipeline(add);
    expect(vs && ps && vb && ib && checker && target && depth && sampler && opaque && additive, "create objects");

    auto record = [&](CommandList& list, const TextureRef& to, const PipelineRef& pipeline, float shiftX,
                      const float* tint, bool clearFirst) {
        const float black[4] = { 0, 0, 0, 0 };
        const float constants[8] = { tint[0], tint[1], tint[2], tint[3], shiftX, 0, 0, 0 };
        list.setRenderTargets(&to, nullptr, nullptr, 1, depth);
        list.setViewport({ 0, 0, 64, 64, 0, 1 });
        if (clearFirst) list.clear(ClearColor | ClearDepth | ClearStencil, black, 1.0f, 0);
        list.setPipeline(pipeline);
        list.setVertexBuffer(0, vb, 0, 20);
        list.setIndexBuffer(ib, false, 0);
        list.setConstants(Stage::Vertex, 0, constants, sizeof constants);
        list.setConstants(Stage::Pixel, 0, constants, sizeof constants);
        list.setTexture(Stage::Pixel, 0, checker);
        list.setSampler(Stage::Pixel, 0, sampler);
        list.drawIndexed(6, 0, 0);
    };

    CommandList upload;
    Region all;
    all.width = all.height = 2;
    upload.updateTexture(checker, all, texels, 8, 0, sizeof texels);
    device->submit(upload);

    const float white[4] = { 1, 1, 1, 1 }, dim[4] = { 0.25f, 0.25f, 0.25f, 1 };
    CommandList first;
    record(first, target, opaque, 0.0f, white, true);
    device->submit(first);
    std::vector<uint8_t> image;
    expect(device->readTexture(target, 0, 0, image), "read back");
    expect(pixel(image, 64, 10, 10) == 0xFFFF0000 && pixel(image, 64, 50, 10) == 0xFF00FF00 &&
           pixel(image, 64, 10, 50) == 0xFF0000FF && pixel(image, 64, 50, 50) == 0xFFFFFFFF, "textured quad");

    // two lists recorded at the same time, submitted in a chosen order
    CommandList a, b;
    std::thread ta([&] { record(a, second, opaque, 0.0f, dim, true); });
    std::thread tb([&] { record(b, second, additive, 1.0f, dim, false); });
    ta.join();
    tb.join();
    device->submit(a);
    device->submit(b);
    device->readTexture(second, 0, 0, image);
    const uint32_t left = pixel(image, 64, 10, 10), right = pixel(image, 64, 50, 10);
    expect((left & 0x00FF0000) >> 16 == 64, "lists recorded on two threads: first list only on the left");
    // on the right the second list adds the left half of the texture (red) to what the first list drew (green)
    expect((right & 0x00FF0000) >> 16 == 64 && (right & 0x0000FF00) >> 8 == 64, "second list blends on the right");

    CommandList copy;
    Region none;
    copy.copyTexture(second, none, target, none);
    device->submit(copy);
    std::vector<uint8_t> copied, source;
    device->readTexture(second, 0, 0, copied);
    device->readTexture(target, 0, 0, source);
    expect(copied == source, "texture copy");

    const std::vector<std::string> messages = device->debugMessages();
    for (const std::string& m : messages) std::printf("  debug layer: %s\n", m.c_str());
    expect(messages.empty(), "no debug layer messages");
    expect(device->lastError().empty(), "no errors");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
