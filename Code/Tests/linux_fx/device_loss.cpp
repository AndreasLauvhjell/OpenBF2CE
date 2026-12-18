// TEST FIXTURE [CHOSEN, not recovered] Device-free D3DX9_25 loss/reset contract check.
// Goldens: d3dx9_25.dll 0x0050B527, GetTexture 0x005133FF, reset 0x00543CCE.
#include "../../BF2/Platform/Gfx/D3DX9Subset.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <stdexcept>

namespace {
[[noreturn]] void unexpected(const char* name) {
    std::fprintf(stderr, "Unexpected graphics call in loss fixture: %s\n", name); std::abort();
}
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
void hr(HRESULT value, const char* message) { check(SUCCEEDED(value), message); }
struct Device final : IDirect3DDevice9 {
    ULONG refs = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { unexpected("QueryInterface"); }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
#define BF2_D3D_METHOD(ret, name, args) ret STDMETHODCALLTYPE name args override { unexpected(#name); }
#include "state-device-methods.inc"
#undef BF2_D3D_METHOD
};
template<class I> struct TextureBase : I {
    ULONG refs = 1;
    D3DPOOL pool;
    D3DRESOURCETYPE type;
    unsigned descriptions = 0;
    TextureBase(D3DPOOL p, D3DRESOURCETYPE t) : pool(p), type(t) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { unexpected("QueryInterface"); }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { check(refs > 1, "Fixture texture remains caller-owned"); return --refs; }
    D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return type; }
#define UNUSED(ret, name, args) ret STDMETHODCALLTYPE name args override { unexpected(#name); }
    UNUSED(HRESULT, GetDevice, (IDirect3DDevice9**))
    UNUSED(HRESULT, SetPrivateData, (REFGUID,const void*,DWORD,DWORD))
    UNUSED(HRESULT, GetPrivateData, (REFGUID,void*,DWORD*))
    UNUSED(HRESULT, FreePrivateData, (REFGUID))
    UNUSED(DWORD, SetPriority, (DWORD))
    UNUSED(DWORD, GetPriority, ())
    UNUSED(void, PreLoad, ())
    UNUSED(DWORD, SetLOD, (DWORD))
    UNUSED(DWORD, GetLOD, ())
    UNUSED(DWORD, GetLevelCount, ())
    UNUSED(HRESULT, SetAutoGenFilterType, (D3DTEXTUREFILTERTYPE))
    UNUSED(D3DTEXTUREFILTERTYPE, GetAutoGenFilterType, ())
    UNUSED(void, GenerateMipSubLevels, ())
};
struct Texture final : TextureBase<IDirect3DTexture9> {
    explicit Texture(D3DPOOL p) : TextureBase(p, D3DRTYPE_TEXTURE) {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) override {
        check(level == 0 && desc, "Level-zero texture descriptor"); ++descriptions; *desc = {}; desc->Pool = pool; return S_OK;
    }
    UNUSED(HRESULT, GetSurfaceLevel, (UINT,IDirect3DSurface9**))
    UNUSED(HRESULT, LockRect, (UINT,D3DLOCKED_RECT*,const RECT*,DWORD))
    UNUSED(HRESULT, UnlockRect, (UINT))
};
struct Cube final : TextureBase<IDirect3DCubeTexture9> {
    Cube() : TextureBase(D3DPOOL_DEFAULT, D3DRTYPE_CUBETEXTURE) {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DSURFACE_DESC* desc) override {
        check(level == 0 && desc, "Level-zero cube descriptor"); ++descriptions; *desc = {}; desc->Pool = pool; return S_OK;
    }
    UNUSED(HRESULT, GetCubeMapSurface, (D3DCUBEMAP_FACES,UINT,IDirect3DSurface9**))
    UNUSED(HRESULT, LockRect, (D3DCUBEMAP_FACES,UINT,D3DLOCKED_RECT*,const RECT*,DWORD))
    UNUSED(HRESULT, UnlockRect, (D3DCUBEMAP_FACES,UINT))
};
struct Volume final : TextureBase<IDirect3DVolumeTexture9> {
    Volume() : TextureBase(D3DPOOL_DEFAULT, D3DRTYPE_VOLUMETEXTURE) {}
    HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT level, D3DVOLUME_DESC* desc) override {
        check(level == 0 && desc, "Level-zero volume descriptor"); ++descriptions; *desc = {}; desc->Pool = pool; return S_OK;
    }
    UNUSED(HRESULT, GetVolumeLevel, (UINT,IDirect3DVolume9**))
    UNUSED(HRESULT, LockBox, (UINT,D3DLOCKED_BOX*,const D3DBOX*,DWORD))
    UNUSED(HRESULT, UnlockBox, (UINT))
};
#undef UNUSED
const char source[] = R"fx(
texture Generic;
texture1D Line;
texture2D Image;
texture3D Space;
textureCUBE Environment;
texture2D Array[2];
texture2D Managed;
texture2D System;
texture2D Scratch;
shared texture2D SharedImage;
shared texture2D SharedArray[2];
shared float SharedNumber;
float Number;
technique Main { pass P { ZEnable = false; } }
)fx";
struct EffectOwner { ID3DXEffect* value = nullptr; ~EffectOwner() { if (value) value->Release(); } };
void create(Device& device, ID3DXEffectPool* pool, EffectOwner& effect) {
    ID3DXBuffer* errors = nullptr;
    const HRESULT result = D3DXCreateEffect(&device, source, UINT(std::strlen(source)), nullptr,
        nullptr, 0, pool, &effect.value, &errors);
    if (errors) {
        std::fprintf(stderr, "%.*s\n", int(errors->GetBufferSize()), static_cast<const char*>(errors->GetBufferPointer()));
        errors->Release();
    }
    hr(result, "Create production state-only native effect");
}
D3DXHANDLE parameter(ID3DXEffect* effect, const char* name, int element = -1) {
    auto h = effect->GetParameterByName(nullptr, name); check(h != nullptr, "Parameter exists");
    if (element >= 0) h = effect->GetParameterElement(h, UINT(element));
    check(h != nullptr, "Parameter element exists"); return h;
}
void set(ID3DXEffect* effect, const char* name, IDirect3DBaseTexture9* value, int e = -1) {
    hr(effect->SetTexture(parameter(effect, name, e), value), "SetTexture");
}
void expect(ID3DXEffect* effect, const char* name, IDirect3DBaseTexture9* value, int e = -1) {
    IDirect3DBaseTexture9* actual = nullptr;
    hr(effect->GetTexture(parameter(effect, name, e), &actual), "GetTexture");
    const bool equal = actual == value; if (actual) actual->Release();
    check(equal, "Texture value matches original loss/reset contract");
}
}
int main(int argc, char** argv) try {
    check(argc == 2, "Scratch directory argument");
    std::filesystem::create_directories(argv[1]);
    check(!setenv("BF2_FX_NATIVE_CACHE", argv[1], 1), "Isolated effect cache");
    Device device;
    Texture defaults(D3DPOOL_DEFAULT), managed(D3DPOOL_MANAGED), system(D3DPOOL_SYSTEMMEM), scratch(D3DPOOL_SCRATCH);
    Cube cube; Volume volume;
    {
        EffectOwner effect; create(device, nullptr, effect);
        for (const char* name : {"Generic", "Line", "Image"}) set(effect.value, name, &defaults);
        set(effect.value, "Space", &volume); set(effect.value, "Environment", &cube);
        set(effect.value, "Array", &defaults, 0); set(effect.value, "Array", &managed, 1);
        set(effect.value, "Managed", &managed); set(effect.value, "System", &system); set(effect.value, "Scratch", &scratch);
        hr(effect.value->SetFloat(parameter(effect.value, "Number"), 42.0f), "Set numeric parameter");
        hr(effect.value->OnLostDevice(), "Lose device");
        check(defaults.refs == 1 && volume.refs == 1 && cube.refs == 1, "All DEFAULT owners released");
        check(defaults.descriptions == 4 && volume.descriptions == 1 && cube.descriptions == 1, "Every populated texture type inspected");
        for (const char* name : {"Generic", "Line", "Image", "Space", "Environment"}) expect(effect.value, name, nullptr);
        expect(effect.value, "Array", nullptr, 0); expect(effect.value, "Array", &managed, 1);
        expect(effect.value, "Managed", &managed); expect(effect.value, "System", &system); expect(effect.value, "Scratch", &scratch);
        float number = 0; hr(effect.value->GetFloat(parameter(effect.value, "Number"), &number), "Get numeric parameter");
        check(number == 42.0f, "Numeric parameter unchanged");
        hr(effect.value->OnLostDevice(), "Repeated loss"); hr(effect.value->OnResetDevice(), "Reset device");
        expect(effect.value, "Image", nullptr);
        set(effect.value, "Image", &defaults); expect(effect.value, "Image", &defaults);
        hr(effect.value->OnLostDevice(), "Release reapplied texture");
    }
    {
        ID3DXEffectPool* pool = nullptr; hr(D3DXCreateEffectPool(&pool), "Create shared pool");
        EffectOwner first, second; create(device, pool, first); create(device, pool, second);
        set(first.value, "SharedImage", &defaults);
        set(first.value, "SharedArray", &defaults, 0); set(first.value, "SharedArray", &managed, 1);
        expect(second.value, "SharedImage", &defaults);
        // The original clears only the notified effect's local object record.
        hr(first.value->OnLostDevice(), "Lose first pooled effect");
        expect(first.value, "SharedImage", nullptr); expect(second.value, "SharedImage", &defaults);
        expect(first.value, "SharedArray", nullptr, 0); expect(second.value, "SharedArray", &defaults, 0);
        hr(second.value->SetFloat(parameter(second.value, "SharedNumber"), 7.0f), "Change unrelated shared value");
        expect(first.value, "SharedImage", nullptr);
        // A same-value setter on the unlost peer does not repair the lost effect in D3DX9_25.
        set(second.value, "SharedImage", &defaults); expect(first.value, "SharedImage", nullptr);
        hr(second.value->OnLostDevice(), "Lose second pooled effect");
        check(defaults.refs == 1, "Pool and both mirrors release DEFAULT owners");
        hr(first.value->OnResetDevice(), "Reset first pooled effect"); hr(second.value->OnResetDevice(), "Reset second pooled effect");
        expect(first.value, "SharedImage", nullptr); expect(second.value, "SharedImage", nullptr);
        expect(first.value, "SharedArray", &managed, 1); expect(second.value, "SharedArray", &managed, 1);
        set(second.value, "SharedImage", &defaults); expect(first.value, "SharedImage", &defaults);
        set(second.value, "SharedImage", nullptr); expect(first.value, "SharedImage", nullptr);
        first.value->Release(); first.value = nullptr; second.value->Release(); second.value = nullptr;
        pool->Release();
    }
    check(device.refs == 1 && defaults.refs == 1 && managed.refs == 1 && system.refs == 1 && scratch.refs == 1,
          "All caller-owned references balanced");
    std::puts("PASS: native effect loss clears DEFAULT values, preserves other pools, and reset restores nothing");
    return 0;
} catch (const std::exception& error) {
    std::fprintf(stderr, "FAIL: %s\n", error.what()); return 1;
}
