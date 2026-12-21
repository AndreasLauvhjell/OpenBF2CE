// Golden test of the D3D9 shaped layer: every case runs the same calls on the real Direct3D 9 runtime and on the
// layer (D3D11), then compares the pixels. Usage: d9test [out dir for images of failures]
#include <windows.h>
#include <d3d9.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "../../Code/BF2/Platform/Gfx11/d9/D9.h"
#include "../../Code/BF2/Platform/Gfx11/d9/D9Device.h"
#include "../../Code/BF2/Platform/Gfx11/d9/D9Asm.h"
#include "d9testd3dx.h"

namespace {

const UINT kSize = 64;
std::string g_out = ".";
int g_failures = 0;
int g_compared = 0, g_changed = 0;

struct Backend {
    bool ours = false;
    IDirect3D9* d3d = nullptr;
    IDirect3DDevice9* device = nullptr;
    IDirect3DSurface9* target = nullptr;
    IDirect3DSurface9* depth = nullptr;
    IDirect3DSurface9* system = nullptr;

    IDirect3DVertexShader9* vertexShader(const char* source, const char* entry)
    {
        IDirect3DVertexShader9* out = nullptr;
        const std::vector<DWORD> code = compile(source, entry, ours ? "vs_5_0" : "vs_2_0", false);
        if (!code.empty()) device->CreateVertexShader(code.data(), &out);
        return out;
    }
    IDirect3DPixelShader9* pixelShader(const char* source, const char* entry)
    {
        IDirect3DPixelShader9* out = nullptr;
        const std::vector<DWORD> code = compile(source, entry, ours ? "ps_5_0" : "ps_2_0", true);
        if (!code.empty()) device->CreatePixelShader(code.data(), &out);
        return out;
    }

private:
    std::vector<DWORD> compile(const char* source, const char* entry, const char* profile, bool pixel)
    {
        ID3DBlob* blob = nullptr;
        ID3DBlob* errors = nullptr;
        const UINT flags = ours || pixel || true ? D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY : 0;
        if (FAILED(D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr, entry, profile, flags, 0, &blob,
                              &errors))) {
            std::printf("compile %s: %s\n", entry, errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
            return {};
        }
        std::vector<DWORD> code(blob->GetBufferSize() / 4);
        std::memcpy(code.data(), blob->GetBufferPointer(), code.size() * 4);
        blob->Release();
        if (ours) {
            const bf2fx::Bytes bytes(reinterpret_cast<uint8_t*>(code.data()),
                                     reinterpret_cast<uint8_t*>(code.data()) + code.size() * 4);
            std::shared_ptr<bf2gfx11::PixelSource> kept;
            if (pixel) {
                kept = std::make_shared<bf2gfx11::PixelSource>();
                kept->text = std::make_shared<std::string>(source);
                kept->job.stage = bf2fx::PixelShader;
                kept->job.profile = "ps_2_0";
                kept->job.function = kept->job.entry = entry;
            }
            bf2d9::registerCompiled(bytes, kept);
        }
        return code;
    }
};

// BF2_D9TEST_12=1 runs the layer on Direct3D 12; BF2_D9TEST_GBV=1 adds GPU based validation there.
bool useD3D12() { return std::getenv("BF2_D9TEST_12") != nullptr; }

bool create(Backend& b, bool ours, HWND window)
{
    b.ours = ours;
    if (ours) b.d3d = bf2d9::createDirect3D9(true, useD3D12(), std::getenv("BF2_D9TEST_GBV") != nullptr);
    else {
        const HMODULE dll = LoadLibraryA("d3d9.dll");
        typedef IDirect3D9*(WINAPI * Create)(UINT);
        b.d3d = reinterpret_cast<Create>(GetProcAddress(dll, "Direct3DCreate9"))(D3D_SDK_VERSION);
    }
    D3DPRESENT_PARAMETERS p = {};
    p.Windowed = TRUE;
    p.SwapEffect = D3DSWAPEFFECT_DISCARD;
    p.BackBufferWidth = p.BackBufferHeight = kSize;
    p.BackBufferFormat = D3DFMT_X8R8G8B8;
    p.hDeviceWindow = window;
    // our device without a window has no swap chain
    if (FAILED(b.d3d->CreateDevice(0, D3DDEVTYPE_HAL, ours ? nullptr : window,
                                   D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &p, &b.device))) {
        if (!ours) return false;
        return false;
    }
    return SUCCEEDED(b.device->CreateRenderTarget(kSize, kSize, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                                  &b.target, nullptr)) &&
           SUCCEEDED(b.device->CreateDepthStencilSurface(kSize, kSize, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                                         &b.depth, nullptr)) &&
           SUCCEEDED(b.device->CreateOffscreenPlainSurface(kSize, kSize, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                           &b.system, nullptr));
}

// Brings the device back to the state of a new one, for the next case.
void reset(Backend& b, IDirect3DStateBlock9* initial)
{
    initial->Apply();
    b.device->SetRenderTarget(0, b.target);
    b.device->SetDepthStencilSurface(b.depth);
    b.device->SetRenderState(D3DRS_ZENABLE, FALSE);
    b.device->SetRenderState(D3DRS_LIGHTING, FALSE);
    b.device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
}

std::vector<uint32_t> read(Backend& b)
{
    std::vector<uint32_t> out(kSize * kSize);
    if (FAILED(b.device->GetRenderTargetData(b.target, b.system))) return out;
    D3DLOCKED_RECT r;
    if (FAILED(b.system->LockRect(&r, nullptr, D3DLOCK_READONLY))) return out;
    for (UINT y = 0; y < kSize; ++y)
        std::memcpy(&out[y * kSize], static_cast<uint8_t*>(r.pBits) + y * r.Pitch, kSize * 4);
    b.system->UnlockRect();
    return out;
}

void writeImage(const std::string& name, const std::vector<uint32_t>& a, const std::vector<uint32_t>& b)
{
    // both pictures side by side, four times enlarged
    const int w = kSize * 2 * 4 + 4, h = kSize * 4;
    std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4, 0x80);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const bool right = x >= static_cast<int>(kSize) * 4 + 4;
            const int sx = (right ? x - (kSize * 4 + 4) : x) / 4;
            if (!right && x >= static_cast<int>(kSize) * 4) continue;
            const uint32_t v = (right ? b : a)[(y / 4) * kSize + sx];
            std::memcpy(&pixels[(static_cast<size_t>(y) * w + x) * 4], &v, 4);
        }
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof file + sizeof info;
    file.bfSize = static_cast<DWORD>(file.bfOffBits + pixels.size());
    info.biSize = sizeof info;
    info.biWidth = w;
    info.biHeight = -h;
    info.biPlanes = 1;
    info.biBitCount = 32;
    FILE* f = nullptr;
    fopen_s(&f, (g_out + "\\" + name + ".bmp").c_str(), "wb");
    if (!f) return;
    fwrite(&file, sizeof file, 1, f);
    fwrite(&info, sizeof info, 1, f);
    fwrite(pixels.data(), 1, pixels.size(), f);
    fclose(f);
}

int difference(uint32_t a, uint32_t b)
{
    int out = 0;
    for (int shift = 0; shift < 32; shift += 8)
        out = std::max(out, std::abs(static_cast<int>((a >> shift) & 255) - static_cast<int>((b >> shift) & 255)));
    return out;
}

// BF2_D9TEST_KEEP=<folder> stores every picture of the layer; BF2_D9TEST_SAME=<folder> requires the same bytes.
void keepOrCompare(const std::string& name, const std::vector<uint32_t>& picture)
{
    const size_t bytes = picture.size() * 4;
    if (const char* folder = std::getenv("BF2_D9TEST_KEEP")) {
        FILE* f = nullptr;
        fopen_s(&f, (std::string(folder) + "\\" + name + ".raw").c_str(), "wb");
        if (f) { fwrite(picture.data(), 1, bytes, f); fclose(f); }
    }
    if (const char* folder = std::getenv("BF2_D9TEST_SAME")) {
        FILE* f = nullptr;
        fopen_s(&f, (std::string(folder) + "\\" + name + ".raw").c_str(), "rb");
        std::vector<uint32_t> old(picture.size());
        const bool read = f && fread(old.data(), 1, bytes, f) == bytes;
        if (f) fclose(f);
        ++g_compared;
        if (!read || old != picture) {
            std::printf("CHANGED %s\n", name.c_str());
            ++g_changed;
        }
    }
}

typedef std::function<void(Backend&)> Case;

// `allowed` is the number of pixels that may differ by more than `tolerance`.
void run(Backend& real, Backend& ours, IDirect3DStateBlock9* realState, IDirect3DStateBlock9* ourState,
         const char* name, const Case& scene, int tolerance = 2, int allowed = 0)
{
    reset(real, realState);
    reset(ours, ourState);
    real.device->BeginScene();
    scene(real);
    real.device->EndScene();
    const unsigned stubs = bf2d9::stubCount();
    ours.device->BeginScene();
    scene(ours);
    ours.device->EndScene();
    const std::vector<uint32_t> a = read(real), b = read(ours);
    keepOrCompare(name, b);
    int count = 0, worst = 0, first = -1;
    for (UINT i = 0; i < kSize * kSize; ++i) {
        const int d = difference(a[i], b[i]);
        worst = std::max(worst, d);
        if (d > tolerance) {
            if (first < 0) first = i;
            ++count;
        }
    }
    const auto messages = bf2d9::debugMessages(ours.device);
    const bool pass = count <= allowed && bf2d9::stubCount() == stubs && messages.empty();
    std::printf("%s %-28s differing %4d worst %3d", pass ? "PASS" : "FAIL", name, count, worst);
    if (first >= 0)
        std::printf("  at (%d,%d) d3d9 %08X ours %08X", first % kSize, first / kSize, a[first], b[first]);
    std::printf("\n");
    for (size_t i = 0; i < messages.size() && i < 4; ++i) std::printf("      %s\n", messages[i].c_str());
    if (!pass) {
        ++g_failures;
        writeImage(name, a, b);
    }
}

// ------------------------------------------------------------------------------------------------ scenes

struct Flat { float x, y, z, rhw; DWORD color; };
struct Textured { float x, y, z, rhw; DWORD color; float u, v; };
struct World { float x, y, z; DWORD color; float u, v; };

const DWORD kFlat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
const DWORD kTextured = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
const DWORD kWorld = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

void clear(Backend& b, DWORD color = 0xFF203040)
{
    b.device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, color, 1.0f, 0);
}

void triangle(Backend& b, float z, DWORD c0, DWORD c1, DWORD c2)
{
    const Flat v[3] = { { 5.3f, 4.1f, z, 1, c0 }, { 60.2f, 11.7f, z, 1, c1 }, { 14.9f, 58.4f, z, 1, c2 } };
    b.device->SetFVF(kFlat);
    b.device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(Flat));
}

void quad(Backend& b, float x0, float y0, float x1, float y1, DWORD color = 0xFFFFFFFF, float u1 = 1, float v1 = 1)
{
    const Textured v[4] = { { x0, y0, 0.5f, 1, color, 0, 0 }, { x1, y0, 0.5f, 1, color, u1, 0 },
                            { x0, y1, 0.5f, 1, color, 0, v1 }, { x1, y1, 0.5f, 1, color, u1, v1 } };
    b.device->SetFVF(kTextured);
    b.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Textured));
}

IDirect3DTexture9* texture(Backend& b, D3DFORMAT format, UINT size, const std::function<void(uint8_t*, int, UINT)>& fill,
                           UINT levels = 1)
{
    IDirect3DTexture9* t = nullptr;
    if (FAILED(b.device->CreateTexture(size, size, levels, 0, format, D3DPOOL_MANAGED, &t, nullptr))) return nullptr;
    for (UINT level = 0; level < t->GetLevelCount(); ++level) {
        D3DLOCKED_RECT r;
        t->LockRect(level, &r, nullptr, 0);
        fill(static_cast<uint8_t*>(r.pBits), r.Pitch, std::max(1u, size >> level));
        t->UnlockRect(level);
    }
    return t;
}

void checker(uint8_t* bits, int pitch, UINT size)
{
    for (UINT y = 0; y < size; ++y)
        for (UINT x = 0; x < size; ++x) {
            const DWORD c = ((x ^ y) & 1) ? 0xFFE0C010 : ((x * 255 / size) << 16) | ((y * 255 / size) << 8) | 0x80000040;
            std::memcpy(bits + y * pitch + x * 4, &c, 4);
        }
}

void pointSampling(Backend& b, DWORD stage = 0)
{
    b.device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    b.device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    b.device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
}

void cases(Backend& real, Backend& ours, IDirect3DStateBlock9* rs, IDirect3DStateBlock9* os)
{
    auto test = [&](const char* name, const Case& scene, int tolerance = 2, int allowed = 0) {
        run(real, ours, rs, os, name, scene, tolerance, allowed);
    };

    test("clear", [](Backend& b) { clear(b); });
    test("flat-triangle", [](Backend& b) { clear(b); triangle(b, 0.5f, 0xFFFF0000, 0xFF00FF00, 0xFF0000FF); });
    test("textured-quad-1to1", [](Backend& b) {
        clear(b);
        IDirect3DTexture9* t = texture(b, D3DFMT_A8R8G8B8, 32, checker);
        b.device->SetTexture(0, t);
        pointSampling(b);
        quad(b, 7.5f, 9.5f, 39.5f, 41.5f); // texel to pixel with the D3D9 half pixel offset
        b.device->SetTexture(0, nullptr);
        t->Release();
    });
    test("textured-quad-linear", [](Backend& b) {
        clear(b);
        IDirect3DTexture9* t = texture(b, D3DFMT_A8R8G8B8, 16, checker);
        b.device->SetTexture(0, t);
        b.device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        b.device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        quad(b, 1.0f, 2.0f, 61.0f, 59.0f, 0xFFC0FF80, 2.5f, 1.5f);
        b.device->SetTexture(0, nullptr);
        t->Release();
    }, 3);
    test("formats-l8-a8l8-dxt1", [](Backend& b) {
        clear(b);
        IDirect3DTexture9* l8 = texture(b, D3DFMT_L8, 8, [](uint8_t* p, int pitch, UINT size) {
            for (UINT y = 0; y < size; ++y)
                for (UINT x = 0; x < size; ++x) p[y * pitch + x] = static_cast<uint8_t>(x * 30 + y);
        });
        IDirect3DTexture9* a8l8 = texture(b, D3DFMT_A8L8, 8, [](uint8_t* p, int pitch, UINT size) {
            for (UINT y = 0; y < size; ++y)
                for (UINT x = 0; x < size; ++x) {
                    p[y * pitch + x * 2] = static_cast<uint8_t>(x * 30);
                    p[y * pitch + x * 2 + 1] = static_cast<uint8_t>(y * 30);
                }
        });
        IDirect3DTexture9* dxt = texture(b, D3DFMT_DXT1, 8, [](uint8_t* p, int pitch, UINT size) {
            for (UINT y = 0; y < size / 4; ++y)
                for (UINT x = 0; x < size / 4; ++x) {
                    const uint8_t block[8] = { 0x00, 0xF8, 0xE0, 0x07, 0x1B, 0xE4, 0x55, 0xAA };
                    std::memcpy(p + y * pitch + x * 8, block, 8);
                }
        });
        b.device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        b.device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        b.device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        b.device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        pointSampling(b);
        b.device->SetTexture(0, l8);
        quad(b, 0.5f, 0.5f, 32.5f, 32.5f);
        b.device->SetTexture(0, a8l8);
        quad(b, 32.5f, 0.5f, 64.5f, 32.5f);
        b.device->SetTexture(0, dxt);
        quad(b, 0.5f, 32.5f, 32.5f, 64.5f);
        b.device->SetTexture(0, nullptr);
        l8->Release(); a8l8->Release(); dxt->Release();
    }, 3);
    test("alpha-test-and-blend", [](Backend& b) {
        clear(b);
        b.device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        b.device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
        b.device->SetRenderState(D3DRS_ALPHAREF, 100);
        b.device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        b.device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        b.device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        triangle(b, 0.5f, 0xFFFF0000, 0x0000FF00, 0x800000FF);
    }, 3, 8);
    test("depth-and-stencil", [](Backend& b) {
        clear(b);
        b.device->SetRenderState(D3DRS_ZENABLE, TRUE);
        b.device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
        b.device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
        b.device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
        b.device->SetRenderState(D3DRS_STENCILREF, 1);
        triangle(b, 0.4f, 0xFFFF0000, 0xFFFF0000, 0xFFFF0000);
        b.device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
        b.device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
        quad(b, 0, 0, 40, 64, 0xFF00FF00);
        b.device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        quad(b, 20, 20, 64, 44, 0xFF0000FF); // z 0.5, behind the triangle
    });
    test("cull-and-scissor", [](Backend& b) {
        clear(b);
        b.device->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
        const RECT r = { 10, 8, 50, 40 };
        b.device->SetScissorRect(&r);
        b.device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        triangle(b, 0.5f, 0xFFFF0000, 0xFFFF0000, 0xFFFF0000); // clockwise: visible
        b.device->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
        quad(b, 0, 0, 64, 64, 0xFF00FF00); // the strip starts clockwise: culled
    });
    test("viewport-clear", [](Backend& b) {
        clear(b);
        const D3DVIEWPORT9 v = { 8, 12, 30, 20, 0, 1 };
        b.device->SetViewport(&v);
        b.device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFFAA5500, 1.0f, 0);
        const D3DRECT area = { 20, 20, 60, 60 };
        b.device->Clear(1, &area, D3DCLEAR_TARGET, 0xFF00AA55, 1.0f, 0);
    });
    test("world-vertices-indexed", [](Backend& b) {
        clear(b);
        const World v[4] = { { -0.7f, 0.6f, 0.2f, 0xFFFF0000, 0, 0 }, { 0.8f, 0.5f, 0.5f, 0xFF00FF00, 1, 0 },
                             { -0.6f, -0.8f, 0.5f, 0xFF0000FF, 0, 1 }, { 0.7f, -0.6f, 0.8f, 0xFFFFFFFF, 1, 1 } };
        const WORD i[6] = { 0, 1, 2, 2, 1, 3 };
        IDirect3DVertexBuffer9* vb = nullptr;
        IDirect3DIndexBuffer9* ib = nullptr;
        b.device->CreateVertexBuffer(sizeof v, D3DUSAGE_WRITEONLY, kWorld, D3DPOOL_MANAGED, &vb, nullptr);
        b.device->CreateIndexBuffer(sizeof i, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, nullptr);
        void* p = nullptr;
        vb->Lock(0, 0, &p, 0);
        std::memcpy(p, v, sizeof v);
        vb->Unlock();
        ib->Lock(0, 0, &p, 0);
        std::memcpy(p, i, sizeof i);
        ib->Unlock();
        D3DMATRIX turn = {};
        turn._11 = turn._22 = 0.9f; turn._12 = 0.3f; turn._21 = -0.3f; turn._33 = turn._44 = 1; turn._41 = 0.1f;
        b.device->SetTransform(D3DTS_WORLDMATRIX(0), &turn);
        b.device->SetFVF(kWorld);
        b.device->SetStreamSource(0, vb, 0, sizeof(World));
        b.device->SetIndices(ib);
        b.device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2);
        b.device->SetStreamSource(0, nullptr, 0, 0);
        b.device->SetIndices(nullptr);
        vb->Release();
        ib->Release();
    });
    test("triangle-fan", [](Backend& b) {
        clear(b);
        const Flat v[5] = { { 32, 32, 0.5f, 1, 0xFFFFFFFF }, { 8, 8, 0.5f, 1, 0xFFFF0000 },
                            { 56, 10, 0.5f, 1, 0xFF00FF00 }, { 50, 56, 0.5f, 1, 0xFF0000FF },
                            { 10, 50, 0.5f, 1, 0xFFFFFF00 } };
        b.device->SetFVF(kFlat);
        b.device->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 3, v, sizeof(Flat));
    });
    test("shaders-constants-fog-alpha", [](Backend& b) {
        static const char* kSource =
            "float4x4 wvp : register(c0); float4 tint : register(c8);\n"
            "struct V { float4 p : POSITION; float4 c : COLOR0; float2 t : TEXCOORD0; float f : FOG; };\n"
            "float4 offset : register(c4);\n"
            "V vs(float3 p : POSITION, float4 c : COLOR0, float2 t : TEXCOORD0) { V o;\n"
            "  o.p = mul(float4(p, 1), wvp) + offset; o.c = c; o.t = t * 3; o.f = 1 - t.x * 0.8; return o; }\n"
            "float4 ps(float4 c : COLOR0, float2 t : TEXCOORD0) : COLOR {\n"
            "  return float4(c.rgb * tint.rgb + frac(t.x) * 0.25, t.y / 3); }\n";
        clear(b);
        IDirect3DVertexShader9* vs = b.vertexShader(kSource, "vs");
        IDirect3DPixelShader9* ps = b.pixelShader(kSource, "ps");
        if (!vs || !ps) { std::printf("      no shader (%s)\n", b.ours ? "ours" : "d3d9"); return; }
        const float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
        const float offset[4] = { 0.05f, -0.05f, 0, 0 }, tint[4] = { 0.9f, 0.7f, 0.5f, 1 };
        b.device->SetVertexShaderConstantF(0, identity, 4);
        b.device->SetVertexShaderConstantF(4, offset, 1);
        b.device->SetPixelShaderConstantF(8, tint, 1);
        b.device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        b.device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
        b.device->SetRenderState(D3DRS_ALPHAREF, 40);
        b.device->SetRenderState(D3DRS_FOGENABLE, TRUE);
        b.device->SetRenderState(D3DRS_FOGCOLOR, 0xFF8090A0);
        const World v[4] = { { -0.9f, 0.9f, 0.5f, 0xFFFF8040, 0, 0 }, { 0.9f, 0.9f, 0.5f, 0xFF40FF80, 1, 0 },
                             { -0.9f, -0.9f, 0.5f, 0xFF8040FF, 0, 1 }, { 0.9f, -0.9f, 0.5f, 0xFFFFFFFF, 1, 1 } };
        b.device->SetFVF(kWorld);
        b.device->SetVertexShader(vs);
        b.device->SetPixelShader(ps);
        b.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(World));
        b.device->SetVertexShader(nullptr);
        b.device->SetPixelShader(nullptr);
        vs->Release();
        ps->Release();
    }, 3, 40);
    test("render-to-texture-stretchrect", [](Backend& b) {
        IDirect3DTexture9* t = nullptr;
        IDirect3DSurface9* s = nullptr;
        b.device->CreateTexture(32, 32, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, nullptr);
        t->GetSurfaceLevel(0, &s);
        b.device->SetRenderTarget(0, s);
        b.device->SetDepthStencilSurface(nullptr);
        b.device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF102030, 1, 0);
        triangle(b, 0.5f, 0xFFFF0000, 0xFF00FF00, 0xFF0000FF);
        b.device->SetRenderTarget(0, b.target);
        b.device->SetDepthStencilSurface(b.depth);
        clear(b);
        b.device->SetTexture(0, t);
        pointSampling(b);
        quad(b, 1.5f, 1.5f, 33.5f, 33.5f);
        b.device->SetTexture(0, nullptr);
        const RECT to = { 34, 34, 62, 62 };
        b.device->StretchRect(s, nullptr, b.target, &to, D3DTEXF_LINEAR);
        const RECT from = { 0, 0, 16, 16 }, same = { 40, 4, 56, 20 };
        b.device->StretchRect(s, &from, b.target, &same, D3DTEXF_POINT);
        s->Release();
        t->Release();
    }, 4, 8);
}

// ------------------------------------------------------------------------------------------------ effects

// The D3D9 side is d3dx9_43, ours is the layer's effect facade.
HRESULT createEffect(Backend& b, const void* source, UINT size, ID3DXEffect** out)
{
    typedef HRESULT(WINAPI * Create)(IDirect3DDevice9*, LPCVOID, UINT, const D3DXMACRO*, ID3DXInclude*, DWORD,
                                     ID3DXEffectPool*, ID3DXEffect**, ID3DXBuffer**);
    static const Create real = reinterpret_cast<Create>(
        GetProcAddress(LoadLibraryA("d3dx9_43.dll"), "D3DXCreateEffect"));
    ID3DXBuffer* errors = nullptr;
    const HRESULT hr = (b.ours ? &bf2d9_D3DXCreateEffect : real)(b.device, source, size, nullptr, nullptr, 0, nullptr,
                                                                 out, &errors);
    if (errors) {
        if (FAILED(hr)) std::printf("      effect: %s\n", static_cast<const char*>(errors->GetBufferPointer()));
        errors->Release();
    }
    return hr;
}

const char* kEffect =
    "float4x4 wvp; float4 tint; float scale; float3 shift[3]; bool brighten; int steps;\n"
    "struct Light { float3 color; float strength; }; Light light;\n"
    "float4 fixedColor = { 0.2, 0.6, 0.4, 1 };\n"
    "texture tex0;\n"
    "sampler s0 = sampler_state { Texture = (tex0); MinFilter = Point; MagFilter = Point; MipFilter = None;\n"
    "  AddressU = Mirror; AddressV = Clamp; };\n"
    "struct V { float4 p : POSITION; float4 c : COLOR0; float2 t : TEXCOORD0; };\n"
    "V vs(float3 p : POSITION, float4 c : COLOR0, float2 t : TEXCOORD0) { V o;\n"
    "  o.p = mul(float4(p * scale + shift[1], 1), wvp); o.c = c; o.t = t * 2; return o; }\n"
    "float4 ps(float4 c : COLOR0, float2 t : TEXCOORD0) : COLOR {\n"
    "  float4 r = tex2D(s0, t) * tint * c;\n"
    "  if (brighten) r.rgb += light.color * light.strength;\n"
    "  return r + steps * 0.05; }\n"
    "float4 flat() : COLOR { return fixedColor; }\n"
    "technique Textured {\n"
    "  pass first { VertexShader = compile vs_2_0 vs(); PixelShader = compile ps_2_0 ps();\n"
    "    ZEnable = false; CullMode = None; AlphaBlendEnable = false; }\n"
    "  pass second { VertexShader = compile vs_2_0 vs(); PixelShader = compile ps_2_0 flat();\n"
    "    AlphaBlendEnable = true; SrcBlend = One; DestBlend = One; }\n"
    "}\n"
    "technique Legacy { pass p { VertexShader = compile vs_2_0 vs(); CullMode = None; ZEnable = false;\n"
    "  AlphaBlendEnable = false; Texture[0] = (tex0); MinFilter[0] = Point; MagFilter[0] = Point;\n"
    "  PixelShaderConstant[0] = <fixedColor>;\n"
    "  PixelShader = asm { ps_1_1\n tex t0\n mul r0, t0, c0\n add r0.rgb, r0, v0\n }; } }\n";

void effectScene(Backend& b, const char* technique, bool compiledBlob)
{
    clear(b);
    ID3DXEffect* effect = nullptr;
    if (compiledBlob && b.ours) {
        // the engine's route: compile to a blob, then create the effect from it
        ID3DXEffectCompiler* compiler = nullptr;
        ID3DXBuffer* blob = nullptr;
        if (SUCCEEDED(bf2d9_D3DXCreateEffectCompiler(kEffect, static_cast<UINT>(std::strlen(kEffect)), nullptr,
                                                     nullptr, 0, &compiler, nullptr)) &&
            SUCCEEDED(compiler->CompileEffect(0, &blob, nullptr)))
            createEffect(b, blob->GetBufferPointer(), blob->GetBufferSize(), &effect);
        if (blob) blob->Release();
        if (compiler) compiler->Release();
    } else {
        createEffect(b, kEffect, static_cast<UINT>(std::strlen(kEffect)), &effect);
    }
    if (!effect) { std::printf("      no effect (%s)\n", b.ours ? "ours" : "d3d9"); clear(b, 0xFFFF00FF); return; }

    IDirect3DTexture9* t = texture(b, D3DFMT_A8R8G8B8, 8, checker);
    D3DXMATRIX turn = {};
    turn._11 = turn._22 = 0.9f; turn._12 = 0.3f; turn._21 = -0.3f; turn._33 = turn._44 = 1; turn._41 = 0.1f;
    const D3DXVECTOR4 tint(0.9f, 0.7f, 0.5f, 1);
    const float shift[9] = { 9, 9, 9, 0.1f, -0.1f, 0, 9, 9, 9 };
    const float light[4] = { 0.5f, 0.1f, 0.2f, 0.5f };
    effect->SetMatrix("wvp", &turn);
    effect->SetVector("tint", &tint);
    effect->SetFloat("scale", 0.8f);
    effect->SetFloatArray("shift", shift, 9);
    effect->SetBool("brighten", TRUE);
    effect->SetInt("steps", 1);
    effect->SetValue("light", light, sizeof light);
    effect->SetTexture("tex0", t);
    effect->SetTechnique(technique);

    const World v[4] = { { -0.9f, 0.9f, 0.5f, 0xFFFF8040, 0, 0 }, { 0.9f, 0.9f, 0.5f, 0xFF40FF80, 1, 0 },
                         { -0.9f, -0.9f, 0.5f, 0xFF8040FF, 0, 1 }, { 0.9f, -0.9f, 0.5f, 0xFFFFFFFF, 1, 1 } };
    b.device->SetFVF(kWorld);
    UINT passes = 0;
    effect->Begin(&passes, 0);
    for (UINT i = 0; i < passes; ++i) {
        effect->BeginPass(i);
        b.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(World));
        // a value changed inside the pass reaches the next draw
        const D3DXVECTOR4 later(0.3f, 0.9f, 0.9f, 1);
        effect->SetVector("tint", &later);
        effect->SetFloat("scale", 0.4f);
        effect->CommitChanges();
        b.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(World));
        effect->EndPass();
        effect->SetVector("tint", &tint);
        effect->SetFloat("scale", 0.8f);
    }
    effect->End();
    // End restores the states: this triangle is drawn with the state from before Begin
    b.device->SetVertexShader(nullptr);
    b.device->SetPixelShader(nullptr);
    b.device->SetTexture(0, nullptr);
    triangle(b, 0.5f, 0x80FF0000, 0x8000FF00, 0x800000FF);
    effect->Release();
    t->Release();
}

void effectCases(Backend& real, Backend& ours, IDirect3DStateBlock9* rs, IDirect3DStateBlock9* os)
{
    auto test = [&](const char* name, const Case& scene) { run(real, ours, rs, os, name, scene, 3, 40); };
    test("effect-two-passes-commit", [](Backend& b) { effectScene(b, "Textured", false); });
    test("effect-from-compiled-blob", [](Backend& b) { effectScene(b, "Textured", true); });
    test("effect-asm-ps11-states", [](Backend& b) { effectScene(b, "Legacy", false); });
}

// ------------------------------------------------------------------------------------------------ D3DX helpers

// The D3DX helpers: the real d3dx9_43 on the D3D9 device, our portable code on the layer.
// d3dx9_43 for the D3D9 side, the portable code (Platform/Gfx/Metal/D3DX*.cpp) for ours.
template<class F> F d3dx(const char* name)
{
    static const HMODULE dll = LoadLibraryA("d3dx9_43.dll");
    return reinterpret_cast<F>(GetProcAddress(dll, name));
}
template<class F> F d3dx(const Backend& b, const char* name)
{
    if (!b.ours) return d3dx<F>(name);
    for (const auto& entry : portableD3dx())
        if (std::strcmp(entry.first, name) == 0) return reinterpret_cast<F>(entry.second);
    std::printf("      no portable %s\n", name);
    std::abort();
}
std::vector<uint8_t> tga(UINT size)
{
    std::vector<uint8_t> out(18 + size * size * 4);
    out[2] = 2;
    out[12] = static_cast<uint8_t>(size);
    out[14] = static_cast<uint8_t>(size);
    out[16] = 32;
    out[17] = 0x28;
    checker(out.data() + 18, size * 4, size);
    return out;
}

void d3dxCases(Backend& real, Backend& ours, IDirect3DStateBlock9* rs, IDirect3DStateBlock9* os)
{
    auto test = [&](const char* name, const Case& scene, int tolerance = 3, int allowed = 8) {
        run(real, ours, rs, os, name, scene, tolerance, allowed);
    };
    for (const DWORD format : { DWORD(D3DFMT_A8R8G8B8), DWORD(D3DFMT_DXT5) }) {
        const std::string name = format == D3DFMT_DXT5 ? "d3dx-texture-from-file-dxt5" : "d3dx-texture-from-file-argb";
        test(name.c_str(), [format](Backend& b) {
            typedef HRESULT(WINAPI * Load)(IDirect3DDevice9*, LPCVOID, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT,
                                           D3DPOOL, DWORD, DWORD, D3DCOLOR, void*, PALETTEENTRY*, IDirect3DTexture9**);
            clear(b);
            const std::vector<uint8_t> file = tga(32);
            IDirect3DTexture9* t = nullptr;
            const HRESULT hr = d3dx<Load>(b, "D3DXCreateTextureFromFileInMemoryEx")(
                b.device, file.data(), static_cast<UINT>(file.size()), 0, 0, 0, 0, D3DFORMAT(format), D3DPOOL_MANAGED,
                UINT(-1), UINT(-1), 0, nullptr, nullptr, &t);
            if (FAILED(hr)) { std::printf("      load %08lX (%s)\n", hr, b.ours ? "ours" : "d3d9"); return; }
            b.device->SetTexture(0, t);
            b.device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            b.device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            b.device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
            quad(b, 0.5f, 0.5f, 32.5f, 32.5f);
            quad(b, 32.5f, 0.5f, 40.5f, 8.5f); // a mip level
            quad(b, 0.5f, 32.5f, 64.5f, 64.5f);
            b.device->SetTexture(0, nullptr);
            t->Release();
        });
    }
    test("d3dx-surface-copy-and-filter", [](Backend& b) {
        typedef HRESULT(WINAPI * Copy)(IDirect3DSurface9*, const PALETTEENTRY*, const RECT*, IDirect3DSurface9*,
                                       const PALETTEENTRY*, const RECT*, DWORD, D3DCOLOR);
        typedef HRESULT(WINAPI * Filter)(IDirect3DBaseTexture9*, const PALETTEENTRY*, UINT, DWORD);
        clear(b);
        IDirect3DTexture9* from = texture(b, D3DFMT_A8R8G8B8, 32, checker);
        IDirect3DTexture9* to = nullptr;
        b.device->CreateTexture(16, 16, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &to, nullptr);
        IDirect3DSurface9 *a = nullptr, *c = nullptr;
        from->GetSurfaceLevel(0, &a);
        to->GetSurfaceLevel(0, &c);
        d3dx<Copy>(b, "D3DXLoadSurfaceFromSurface")(c, nullptr, nullptr, a, nullptr, nullptr, UINT(-1), 0);
        d3dx<Filter>(b, "D3DXFilterTexture")(to, nullptr, 0, UINT(-1));
        b.device->SetTexture(0, to);
        pointSampling(b);
        b.device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
        quad(b, 0.5f, 0.5f, 16.5f, 16.5f);
        quad(b, 20.5f, 0.5f, 28.5f, 8.5f);
        b.device->SetTexture(0, nullptr);
        // onto the render target
        const RECT area = { 16, 32, 48, 64 };
        d3dx<Copy>(b, "D3DXLoadSurfaceFromSurface")(b.target, nullptr, &area, a, nullptr, nullptr, D3DX_FILTER_NONE, 0);
        a->Release(); c->Release(); from->Release(); to->Release();
    });
    test("d3dx-mesh-and-line", [](Backend& b) {
        typedef HRESULT(WINAPI * Sphere)(IDirect3DDevice9*, float, UINT, UINT, ID3DXMesh**, ID3DXBuffer**);
        typedef HRESULT(WINAPI * Line)(IDirect3DDevice9*, ID3DXLine**);
        clear(b);
        ID3DXMesh* mesh = nullptr;
        if (SUCCEEDED(d3dx<Sphere>(b, "D3DXCreateSphere")(b.device, 0.7f, 12, 9, &mesh, nullptr))) {
            b.device->SetRenderState(D3DRS_FILLMODE, D3DFILL_WIREFRAME);
            mesh->DrawSubset(0);
            b.device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
            mesh->Release();
        } else std::printf("      no mesh (%s)\n", b.ours ? "ours" : "d3d9");
        ID3DXLine* line = nullptr;
        if (SUCCEEDED(d3dx<Line>(b, "D3DXCreateLine")(b.device, &line))) {
            const D3DXVECTOR2 points[3] = { { 2.0f, 60.0f }, { 30.0f, 4.0f }, { 61.0f, 50.0f } };
            const HRESULT begun = line->Begin();
            const HRESULT drawn = line->Draw(points, 3, 0xFF00FFFF);
            const HRESULT ended = line->End();
            if (FAILED(begun) || FAILED(drawn) || FAILED(ended))
                std::printf("      line %08lX %08lX %08lX (%s)\n", begun, drawn, ended, b.ours ? "ours" : "d3d9");
            line->Release();
        } else std::printf("      no line (%s)\n", b.ours ? "ours" : "d3d9");
    }, 3, 40);
}

// ------------------------------------------------------------------------------------------------ image files

typedef HRESULT(WINAPI* FromMemory)(IDirect3DDevice9*, LPCVOID, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                    DWORD, DWORD, D3DCOLOR, void*, PALETTEENTRY*, IDirect3DTexture9**);

// One image file per format, written by d3dx9_43 from the D3D9 device.
std::vector<uint8_t> imageFile(Backend& real, D3DXIMAGE_FILEFORMAT format)
{
    typedef HRESULT(WINAPI* Save)(LPCSTR, D3DXIMAGE_FILEFORMAT, IDirect3DBaseTexture9*, const PALETTEENTRY*);
    char path[MAX_PATH];
    GetTempPathA(sizeof path, path);
    std::strcat(path, "d9test-image.bin");
    IDirect3DTexture9* t = texture(real, D3DFMT_A8R8G8B8, 32, checker);
    std::vector<uint8_t> out;
    if (SUCCEEDED(d3dx<Save>("D3DXSaveTextureToFileA")(path, format, t, nullptr))) {
        FILE* f = std::fopen(path, "rb");
        int c;
        while (f && (c = std::fgetc(f)) != EOF) out.push_back(static_cast<uint8_t>(c));
        if (f) std::fclose(f);
    }
    t->Release();
    DeleteFileA(path);
    return out;
}

void showTexture(Backend& b, IDirect3DTexture9* t)
{
    b.device->SetTexture(0, t);
    b.device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    b.device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    b.device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    quad(b, 0.5f, 0.5f, 32.5f, 32.5f);
    quad(b, 40.5f, 0.5f, 48.5f, 8.5f);
    quad(b, 0.5f, 34.5f, 24.5f, 58.5f);
    b.device->SetTexture(0, nullptr);
}

void imageCases(Backend& real, Backend& ours, IDirect3DStateBlock9* rs, IDirect3DStateBlock9* os)
{
    const struct { const char* name; D3DXIMAGE_FILEFORMAT format; int tolerance; } files[] = {
        { "d3dx-load-dds", D3DXIFF_DDS, 2 }, { "d3dx-load-tga", D3DXIFF_TGA, 2 }, { "d3dx-load-bmp", D3DXIFF_BMP, 2 },
        { "d3dx-load-png", D3DXIFF_PNG, 2 }, { "d3dx-load-jpg", D3DXIFF_JPG, 6 } };
    for (const auto& file : files) {
        const std::vector<uint8_t> bytes = imageFile(real, file.format);
        if (bytes.empty()) { std::printf("      no file for %s\n", file.name); ++g_failures; continue; }
        run(real, ours, rs, os, file.name, [&bytes](Backend& b) {
            clear(b);
            IDirect3DTexture9* t = nullptr;
            const HRESULT hr = d3dx<FromMemory>(b, "D3DXCreateTextureFromFileInMemoryEx")(
                b.device, bytes.data(), static_cast<UINT>(bytes.size()), UINT(-1), UINT(-1), UINT(-1), 0,
                D3DFMT_UNKNOWN, D3DPOOL_MANAGED, UINT(-1), UINT(-1), 0, nullptr, nullptr, &t);
            if (FAILED(hr)) { std::printf("      load %08lX (%s)\n", hr, b.ours ? "ours" : "d3d9"); return; }
            D3DSURFACE_DESC d;
            t->GetLevelDesc(0, &d);
            std::printf("      %s: %ux%u format %u levels %u\n", b.ours ? "ours" : "d3d9", d.Width, d.Height,
                        unsigned(d.Format), unsigned(t->GetLevelCount()));
            showTexture(b, t);
            t->Release();
        }, file.tolerance, 8);
    }
    // the same image resized to each filter
    const std::vector<uint8_t> source = imageFile(real, D3DXIFF_TGA);
    const struct { const char* name; DWORD filter; } filters[] = {
        { "d3dx-resize-point", D3DX_FILTER_POINT }, { "d3dx-resize-linear", D3DX_FILTER_LINEAR },
        { "d3dx-resize-triangle", D3DX_FILTER_TRIANGLE }, { "d3dx-resize-box", D3DX_FILTER_BOX },
        { "d3dx-resize-default", DWORD(-1) } };
    for (const auto& f : filters) {
        run(real, ours, rs, os, f.name, [&source, &f](Backend& b) {
            clear(b);
            IDirect3DTexture9* t = nullptr;
            if (FAILED(d3dx<FromMemory>(b, "D3DXCreateTextureFromFileInMemoryEx")(
                    b.device, source.data(), static_cast<UINT>(source.size()), 24, 24, 0, 0, D3DFMT_A8R8G8B8,
                    D3DPOOL_MANAGED, f.filter, f.filter, 0, nullptr, nullptr, &t)))
                return;
            showTexture(b, t);
            t->Release();
        }, 3, 40);
    }
    // the solid shapes, with computed normals shown as colours
    for (const char* shape : { "D3DXCreateBox", "D3DXCreateCylinder", "D3DXCreatePolygon", "D3DXCreateTorus",
                               "D3DXCreateSphere" }) {
        const std::string name = std::string("d3dx-shape-") + (shape + 10);
        run(real, ours, rs, os, name.c_str(), [shape](Backend& b) {
            typedef HRESULT(WINAPI * Box)(IDirect3DDevice9*, float, float, float, ID3DXMesh**, ID3DXBuffer**);
            typedef HRESULT(WINAPI * Cylinder)(IDirect3DDevice9*, float, float, float, UINT, UINT, ID3DXMesh**, ID3DXBuffer**);
            typedef HRESULT(WINAPI * Polygon_)(IDirect3DDevice9*, float, UINT, ID3DXMesh**, ID3DXBuffer**);
            typedef HRESULT(WINAPI * Torus)(IDirect3DDevice9*, float, float, UINT, UINT, ID3DXMesh**, ID3DXBuffer**);
            typedef HRESULT(WINAPI * Sphere)(IDirect3DDevice9*, float, UINT, UINT, ID3DXMesh**, ID3DXBuffer**);
            clear(b);
            ID3DXMesh* mesh = nullptr;
            const std::string n = shape;
            if (n == "D3DXCreateBox") d3dx<Box>(b, shape)(b.device, 0.9f, 0.7f, 0.5f, &mesh, nullptr);
            else if (n == "D3DXCreateCylinder") d3dx<Cylinder>(b, shape)(b.device, 0.6f, 0.3f, 0.8f, 10, 3, &mesh, nullptr);
            else if (n == "D3DXCreatePolygon") d3dx<Polygon_>(b, shape)(b.device, 0.6f, 7, &mesh, nullptr);
            else if (n == "D3DXCreateTorus") d3dx<Torus>(b, shape)(b.device, 0.2f, 0.6f, 8, 14, &mesh, nullptr);
            else d3dx<Sphere>(b, shape)(b.device, 0.7f, 10, 8, &mesh, nullptr);
            if (!mesh) { std::printf("      no mesh (%s)\n", b.ours ? "ours" : "d3d9"); return; }
            std::printf("      %s: %lu faces %lu vertices fvf %lu\n", b.ours ? "ours" : "d3d9", mesh->GetNumFaces(),
                        mesh->GetNumVertices(), mesh->GetFVF());
            D3DMATRIX tilt = {};
            tilt._11 = 0.8f; tilt._13 = 0.3f; tilt._22 = 0.9f; tilt._23 = 0.25f;
            tilt._31 = -0.45f; tilt._32 = 0.35f; tilt._33 = 0.3f; tilt._43 = 0.5f; tilt._44 = 1.0f;
            b.device->SetTransform(D3DTS_WORLD, &tilt);
            b.device->SetRenderState(D3DRS_LIGHTING, FALSE);
            b.device->SetRenderState(D3DRS_FILLMODE, D3DFILL_WIREFRAME);
            mesh->DrawSubset(0);
            b.device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
            D3DMATRIX one = {};
            one._11 = one._22 = one._33 = one._44 = 1.0f;
            b.device->SetTransform(D3DTS_WORLD, &one);
            mesh->Release();
        }, 3, 60);
    }
}

// ------------------------------------------------------------------------------------------------ assembly

// The lens filter of RendDX9/PipScope.cpp, with c2 moved to a register: ps_2_0 allows one constant register per
// instruction, so D3DXAssembleShader refuses the text as it is in PipScope.cpp (X5213).
const char kLensFilterShader[] =
    "ps_2_0\n"
    "def c4, 0.299, 0.587, 0.114, 0.0\n"
    "def c5, 0.0, 1.0, 0.5, 2.0\n"
    "dcl t0.xy\n"
    "dcl_2d s0\n"
    "sub r0.xy, t0, c3\n"
    "mul r1.xy, r0, c3.z\n"
    "dp2add r1.z, r1, r1, c5.x\n"
    "mul r2.xy, r0, r1.z\n"
    "mul r2.xy, r2, c2.w\n"
    "add r3.xy, t0, r2\n"
    "sub r4.xy, t0, r2\n"
    "texld r5, t0, s0\n"
    "texld r6, r3, s0\n"
    "texld r7, r4, s0\n"
    "mov r5.x, r6.x\n"
    "mov r5.z, r7.z\n"
    "dp3 r8.x, r5, c4\n"
    "lrp r5.xyz, c2.x, r5, r8.x\n"
    "sub r5.xyz, r5, c5.z\n"
    "mov r10, c2\n"
    "mad r5.xyz, r5, r10.y, c5.z\n"
    "lrp r11.xyz, c1.w, c1, r5\n"
    "mov r5.xyz, r11\n"
    "mul r9.x, r1.z, r1.z\n"
    "mad r9.x, -r9.x, r10.z, c5.y\n"
    "mul r5.xyz, r5, r9.x\n"
    "mul r5.xyz, r5, c0\n"
    "mov r5.w, c5.y\n"
    "mov oC0, r5\n";

// Assembles with d3dx9_43 for Direct3D 9 and with the layer's translator for ours.
std::vector<DWORD> assemble(Backend& b, const char* source)
{
    if (b.ours) {
        bf2fx::Bytes code;
        std::string error;
        if (!bf2d9::assembleShader(source, code, error)) {
            std::printf("      assemble: %s\n", error.c_str());
            return {};
        }
        std::vector<DWORD> out(code.size() / 4);
        std::memcpy(out.data(), code.data(), out.size() * 4);
        return out;
    }
    typedef HRESULT(WINAPI * Assemble)(LPCSTR, UINT, const D3DXMACRO*, ID3DXInclude*, DWORD, ID3DXBuffer**, ID3DXBuffer**);
    ID3DXBuffer* code = nullptr;
    ID3DXBuffer* errors = nullptr;
    if (FAILED(d3dx<Assemble>("D3DXAssembleShader")(source, static_cast<UINT>(std::strlen(source)), nullptr, nullptr, 0,
                                                    &code, &errors))) {
        std::printf("      d3dx9 assemble: %s\n", errors ? static_cast<const char*>(errors->GetBufferPointer()) : "?");
        return {};
    }
    std::vector<DWORD> out(code->GetBufferSize() / 4);
    std::memcpy(out.data(), code->GetBufferPointer(), out.size() * 4);
    code->Release();
    return out;
}

void asmScene(Backend& b, const char* pixel)
{
    clear(b);
    const std::vector<DWORD> vsCode = assemble(b, "vs.1.1\n dcl_position0 v0\n dcl_texcoord0 v1\n mov oPos, v0\n mov oT0, v1\n");
    const std::vector<DWORD> psCode = assemble(b, pixel);
    IDirect3DVertexShader9* vs = nullptr;
    IDirect3DPixelShader9* ps = nullptr;
    if (!vsCode.empty()) b.device->CreateVertexShader(vsCode.data(), &vs);
    if (!psCode.empty()) b.device->CreatePixelShader(psCode.data(), &ps);
    if (!vs || !ps) { std::printf("      no shader (%s)\n", b.ours ? "ours" : "d3d9"); clear(b, 0xFFFF00FF); return; }
    IDirect3DTexture9* t = texture(b, D3DFMT_A8R8G8B8, 32, checker);
    b.device->SetTexture(0, t);
    b.device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); // the filter samples between texels
    b.device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    const float c[5][4] = { { 1.0f, 0.9f, 0.8f, 1 }, { 0.2f, 0.4f, 0.6f, 0.25f }, { 0.5f, 1.2f, 0.8f, 0.05f },
                            { 0.5f, 0.5f, 2.0f, 0 }, { 0, 0, 0, 0 } };
    b.device->SetPixelShaderConstantF(0, c[0], 4);
    const float v[4][5] = { { -0.9f, 0.9f, 0.5f, 0, 0 }, { 0.9f, 0.9f, 0.5f, 1, 0 }, { -0.9f, -0.9f, 0.5f, 0, 1 },
                            { 0.9f, -0.9f, 0.5f, 1, 1 } };
    b.device->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
    b.device->SetVertexShader(vs);
    b.device->SetPixelShader(ps);
    b.device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof v[0]);
    b.device->SetVertexShader(nullptr);
    b.device->SetPixelShader(nullptr);
    b.device->SetTexture(0, nullptr);
    t->Release(); vs->Release(); ps->Release();
}

void asmCases(Backend& real, Backend& ours, IDirect3DStateBlock9* rs, IDirect3DStateBlock9* os)
{
    run(real, ours, rs, os, "asm-ps20-lens-filter", [](Backend& b) { asmScene(b, kLensFilterShader); }, 3, 40);
    run(real, ours, rs, os, "asm-ps11-def", [](Backend& b) {
        asmScene(b, "ps.1.1\n def c0, 1, 1, 1, 0.5\n mov r0, c0\n");
    });
}

// ------------------------------------------------------------------------------------------------ window

// A device with a window, as the game makes it: present, resize with Reset, present again.
void windowCase(HWND window)
{
    IDirect3D9* d3d = bf2d9::createDirect3D9(true, useD3D12(), std::getenv("BF2_D9TEST_GBV") != nullptr);
    D3DPRESENT_PARAMETERS p = {};
    p.Windowed = TRUE;
    p.SwapEffect = D3DSWAPEFFECT_DISCARD;
    p.BackBufferFormat = D3DFMT_X8R8G8B8;
    p.BackBufferWidth = 160;
    p.BackBufferHeight = 120;
    p.EnableAutoDepthStencil = TRUE;
    p.AutoDepthStencilFormat = D3DFMT_D24S8;
    p.hDeviceWindow = window;
    IDirect3DDevice9* device = nullptr;
    bool ok = SUCCEEDED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &device));
    for (int round = 0; ok && round < 2; ++round) {
        for (int frame = 0; ok && frame < 3; ++frame) {
            device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF336699, 1.0f, 0);
            ok = SUCCEEDED(device->Present(nullptr, nullptr, nullptr, nullptr));
        }
        IDirect3DSurface9* back = nullptr;
        ok = ok && SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back));
        if (back) back->Release();
        p.BackBufferWidth = 320;
        p.BackBufferHeight = 200;
        if (round == 0) ok = ok && SUCCEEDED(device->Reset(&p));
    }
    const std::vector<std::string> messages = device ? bf2d9::debugMessages(device) : std::vector<std::string>();
    ok = ok && messages.empty();
    std::printf("%s window-present-reset\n", ok ? "PASS" : "FAIL");
    for (size_t i = 0; i < messages.size() && i < 4; ++i) std::printf("      %s\n", messages[i].c_str());
    if (!ok) ++g_failures;
    if (device) device->Release();
    d3d->Release();
}

// The engine asks a texture for its base interfaces.
// The .mfx metadata files: no technique, the length handed over with the terminating NUL. The engine reads its
// shader bit names from the compiler object, so creating it must succeed while CompileEffect fails.
void metadataCase(Backend& b)
{
    static const char kMetadata[] = "string GenerateStructs[] =\n{\n\t\"reqVertexElement\"\n};\n"
                                    "string Permutations[][] =\n{\n\t{ \"hasnormalmap\", \"\" },\n};\n";
    ID3DXEffectCompiler* compiler = nullptr;
    ID3DXBuffer* blob = nullptr;
    const HRESULT created = b.ours ? bf2d9_D3DXCreateEffectCompiler(kMetadata, sizeof kMetadata, nullptr, nullptr, 0,
                                                                    &compiler, nullptr)
                                   : E_FAIL;
    const bool refuses = compiler && FAILED(compiler->CompileEffect(0, &blob, nullptr));
    const bool ok = b.ours && SUCCEEDED(created) && refuses;
    std::printf("%s effect-compiler-metadata\n", ok ? "PASS" : "FAIL");
    if (!ok) ++g_failures;
    if (blob) blob->Release();
    if (compiler) compiler->Release();
}

void interfaceCase(Backend& b)
{
    IDirect3DTexture9* t = nullptr;
    IDirect3DCubeTexture9* c = nullptr;
    IDirect3DVertexBuffer9* v = nullptr;
    bool ok = SUCCEEDED(b.device->CreateTexture(16, 16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t, nullptr)) &&
              SUCCEEDED(b.device->CreateCubeTexture(16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &c, nullptr)) &&
              SUCCEEDED(b.device->CreateVertexBuffer(64, 0, 0, D3DPOOL_MANAGED, &v, nullptr));
    IDirect3DBaseTexture9* base = nullptr;
    IDirect3DBaseTexture9* cubeBase = nullptr;
    IDirect3DResource9* resource = nullptr;
    IDirect3DResource9* bufferResource = nullptr;
    ok = ok && SUCCEEDED(t->QueryInterface(__uuidof(IDirect3DBaseTexture9), reinterpret_cast<void**>(&base))) &&
         SUCCEEDED(c->QueryInterface(__uuidof(IDirect3DBaseTexture9), reinterpret_cast<void**>(&cubeBase))) &&
         SUCCEEDED(t->QueryInterface(__uuidof(IDirect3DResource9), reinterpret_cast<void**>(&resource))) &&
         SUCCEEDED(v->QueryInterface(__uuidof(IDirect3DResource9), reinterpret_cast<void**>(&bufferResource)));
    std::printf("%s query-interface-base\n", ok ? "PASS" : "FAIL");
    if (!ok) ++g_failures;
    for (IUnknown* u : { static_cast<IUnknown*>(t), static_cast<IUnknown*>(c), static_cast<IUnknown*>(v),
                         static_cast<IUnknown*>(base), static_cast<IUnknown*>(cubeBase),
                         static_cast<IUnknown*>(resource), static_cast<IUnknown*>(bufferResource) })
        if (u) u->Release();
}

} // namespace

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1) g_out = argv[1];
    // a second run of the test with the same folder takes every shader from the cache
    if (argc > 2) bf2gfx11::setShaderCache(argv[2]);
    HWND window = CreateWindowA("STATIC", "d9test", WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, nullptr, nullptr,
                                GetModuleHandleA(nullptr), nullptr);
    Backend real, ours;
    if (!create(real, false, window)) { std::printf("no Direct3D 9 device\n"); return 2; }
    if (!create(ours, true, window)) { std::printf("no layer device\n"); return 2; }
    IDirect3DStateBlock9* realState = nullptr;
    IDirect3DStateBlock9* ourState = nullptr;
    real.device->CreateStateBlock(D3DSBT_ALL, &realState);
    ours.device->CreateStateBlock(D3DSBT_ALL, &ourState);
    cases(real, ours, realState, ourState);
    effectCases(real, ours, realState, ourState);
    d3dxCases(real, ours, realState, ourState);
    imageCases(real, ours, realState, ourState);
    asmCases(real, ours, realState, ourState);
    // a window of its own: the Direct3D 9 reference device still presents to the first one, and a flip model swap
    // chain (D3D12) cannot share a window with it
    interfaceCase(ours);
    metadataCase(ours);
    HWND second = CreateWindowA("STATIC", "d9test2", WS_OVERLAPPEDWINDOW, 0, 0, 200, 200, nullptr, nullptr,
                                GetModuleHandleA(nullptr), nullptr);
    windowCase(second);
    if (g_compared) std::printf("%d picture(s) compared with the reference, %d changed\n", g_compared, g_changed);
    std::printf("%d failure(s), %u unimplemented call(s)\n", g_failures, bf2d9::stubCount());
    return g_failures ? 1 : 0;
}
