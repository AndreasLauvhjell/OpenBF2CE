// Offline test of bf2rhi on D3D11: draws into textures and reads the pixels back. No window, no game.
#include "../../Code/BF2/Platform/Gfx11/rhi/RhiCommandStream.h"
#include "../../Code/BF2/Platform/Gfx11/rhi/RhiPipelineCache.h"
#include "../../Code/BF2/Platform/Gfx11/rhi/RhiUploadRing.h"
#include "../../Code/BF2/Platform/Gfx11/rhi/RhiValidate.h"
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

// Writes the commands of a list down as letters.
struct Trace final : CommandSink {
    std::string text;
    void beginPass(const PassTargets&) override { text += "B "; }
    void endPass() override { text += "E "; }
    void viewport(const Viewport&) override { text += "vp "; }
    void scissor(const Rect&) override { text += "sc "; }
    void clear(uint32_t, const float*, float, uint8_t) override { text += "cl "; }
    void pipeline(Pipeline*) override { text += "pso "; }
    void stencilReference(uint8_t) override { text += "sr "; }
    void blendFactor(const float*) override { text += "bf "; }
    void vertexBuffer(uint32_t, Buffer*, uint32_t, uint32_t) override { text += "vb "; }
    void indexBuffer(Buffer*, bool, uint32_t) override { text += "ib "; }
    void constants(Stage, uint32_t, const void*, uint32_t) override { text += "c "; }
    void texture(Stage, uint32_t, Texture*) override { text += "t "; }
    void sampler(Stage, uint32_t, Sampler*) override { text += "s "; }
    void draw(uint32_t, uint32_t) override { text += "D "; }
    void drawIndexed(uint32_t, uint32_t, int32_t) override { text += "DI "; }
    void updateBuffer(Buffer*, uint32_t, const void*, uint32_t, bool) override { text += "ub "; }
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override { text += "ut "; }
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override { text += "copy "; }
    void beginQuery(Query*) override { text += "bq "; }
    void endQuery(Query*) override { text += "eq "; }
};

bool broken(const CommandList& list, const char* rule)
{
    std::vector<std::string> messages;
    if (validate(list, messages)) return false;
    for (const std::string& m : messages)
        if (m.find(rule) != std::string::npos) return true;
    return false;
}

void ringTest()
{
    UploadRing ring;
    ring.init(1024, 256);
    uint32_t a = 9, b = 9, c = 9, d = 9;
    ring.beginFrame(0);
    expect(ring.allocate(100, a) && ring.allocate(300, b) && a == 0 && b == 256, "ring: aligned offsets");
    ring.beginFrame(1);
    expect(ring.allocate(256, c) && c == 768 && !ring.allocate(1, d), "ring: full while two frames are in flight");
    ring.beginFrame(2); // frame 0 is done
    expect(ring.allocate(512, d) && d == 0, "ring: the space of a finished frame is used again");
    expect(!ring.allocate(2000, d), "ring: too large");
}

} // namespace

int main(int argc, char** argv)
{
    DeviceDesc desc;
    desc.debugLayer = true;
    bool d3d12 = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "warp") == 0) desc.software = true;
        if (std::strcmp(argv[i], "12") == 0) d3d12 = true;
        if (std::strcmp(argv[i], "gbv") == 0) desc.gpuValidation = true;
    }
    std::string error;
    std::unique_ptr<Device> device = d3d12 ? createD3D12Device(desc, error) : createD3D11Device(desc, error);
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
    rd.usage |= UsageRenderTarget;
    TextureRef target = device->createTexture(rd);
    TextureRef second = device->createTexture(rd);
    TextureDesc dd = rd;
    dd.usage = UsageSampled | UsageDepthStencil;
    dd.format = Format::D24S8;
    TextureRef depth = device->createTexture(dd);
    SamplerRef sampler = device->createSampler(SamplerState());

    PipelineDesc pd;
    pd.vertex = vs;
    pd.pixel = ps;
    pd.colorFormats[0] = Format::BGRA8;
    pd.depthFormat = Format::D24S8;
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
        PassDesc pass;
        pass.colorCount = 1;
        pass.color[0].texture = to;
        pass.depth = depth;
        list.beginPass(pass);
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

    // declared bindings of the shaders
    expect(vs->bindings.constants == 1 && ps->bindings.constants == 1 && ps->bindings.textures == 1 &&
           ps->bindings.samplers == 1 && vs->bindings.textures == 0, "shader reflection");

    // one pipeline per distinct description, also from several threads
    PipelineCache cache;
    PipelineRef got[4];
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i)
        threads.emplace_back([&, i] {
            for (int n = 0; n < 200; ++n) got[i] = cache.get(*device, i < 2 ? pd : add);
        });
    for (std::thread& t : threads) t.join();
    expect(got[0] && got[0] == got[1] && got[2] == got[3] && got[0] != got[2] && cache.size() == 2,
           "pipeline cache: same description, same object");
    PipelineDesc other = pd;
    other.colorFormats[0] = Format::RGBA16F;
    expect(PipelineCache::key(other) != PipelineCache::key(pd), "pipeline cache: the target format counts");
    cache.clear();
    expect(cache.size() == 0 && got[0], "pipeline cache: a handle outlives the cache");

    // handles
    expect(target->id != second->id && vs->id != ps->id && target->id != 0, "objects have their own ids");
    std::weak_ptr<Texture> watch;
    {
        CommandList holder;
        {
            TextureRef temporary = device->createTexture(rd);
            watch = temporary;
            PassDesc pass;
            pass.colorCount = 1;
            pass.color[0].texture = temporary;
            holder.beginPass(pass);
        }
        expect(!watch.expired(), "a command list keeps what it uses alive");
    }
    expect(watch.expired(), "and releases it with itself");

    // recording
    PassDesc pass;
    pass.colorCount = 1;
    pass.color[0].texture = target;
    pass.color[0].load = LoadOp::Clear;
    pass.color[0].clear[0] = 1.0f;
    pass.color[0].clear[3] = 1.0f;
    CommandList order;
    order.beginPass(pass);
    order.draw(3, 0);
    order.copyTexture(second, none, target, none); // ends the pass by itself
    expect(!order.inPass(), "a copy ends the pass");
    order.beginPass(pass);
    Trace trace;
    expect(replay(order, trace) && trace.text == "B D E copy B E ", "replay order, open pass closed");

    CommandList cleared;
    cleared.beginPass(pass);
    device->submit(cleared);
    device->readTexture(target, 0, 0, image);
    expect(pixel(image, 64, 5, 5) == 0xFFFF0000, "load operation clear");
    device->debugMessages();

    // the rules D3D12 needs
    CommandList ok;
    record(ok, target, opaque, 0.0f, white, true);
    std::vector<std::string> none_;
    expect(validate(ok, none_), "validator: a good list passes");
    CommandList outside;
    outside.setPipeline(opaque);
    outside.draw(3, 0);
    expect(broken(outside, "outside a pass"), "validator: draw outside a pass");
    CommandList formats;
    PassDesc floating;
    floating.colorCount = 1;
    TextureDesc fd = rd;
    fd.format = Format::RGBA16F;
    floating.color[0].texture = device->createTexture(fd);
    formats.beginPass(floating);
    formats.setPipeline(opaque);
    formats.draw(3, 0);
    expect(broken(formats, "colour formats differ"), "validator: pipeline and pass formats");
    CommandList bare;
    bare.beginPass(pass);
    bare.setPipeline(opaque);
    bare.draw(3, 0);
    expect(broken(bare, "constants not set"), "validator: missing constants");
    CommandList loop;
    loop.beginPass(pass);
    loop.setTexture(Stage::Pixel, 0, target);
    loop.setPipeline(opaque);
    loop.draw(3, 0);
    expect(broken(loop, "bound for sampling"), "validator: sampling a target");
    CommandList plain;
    plain.beginPass(pass);
    plain.setPipeline(opaque);
    plain.drawIndexed(3, 0, 0);
    expect(broken(plain, "without an index buffer"), "validator: indexed draw without indices");

    ringTest();

    // more constant data than the upload ring holds: it starts over and nothing is lost
    CommandList many;
    record(many, target, opaque, 0.0f, white, true);
    std::vector<float> big(4096, 0.0f);
    big[0] = big[1] = big[2] = big[3] = 1.0f;
    for (int i = 0; i < 100; ++i) {
        many.setConstants(Stage::Pixel, 0, big.data(), static_cast<uint32_t>(big.size() * 4));
        many.drawIndexed(6, 0, 0);
    }
    device->submit(many);
    device->readTexture(target, 0, 0, image);
    expect(pixel(image, 64, 10, 10) == 0xFFFF0000 && pixel(image, 64, 50, 50) == 0xFFFFFFFF, "upload ring wraps");

    std::vector<std::string> messages = device->debugMessages();
    // the debug layer's own messages only: the broken lists above were never submitted
    for (const std::string& m : messages) std::printf("  debug layer: %s\n", m.c_str());
    expect(messages.empty(), "no debug layer messages");
    expect(device->lastError().empty(), "no errors");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
