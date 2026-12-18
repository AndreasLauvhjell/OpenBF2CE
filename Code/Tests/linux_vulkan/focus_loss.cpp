// TEST FIXTURE [CHOSEN, not recovered] Generated forwarding wrappers over synthetic D3D9 devices.
// Exercises the full-screen deactivation/reset contract without SDL, DXVK or a display.
#include "FakeObjects.h"
#include "focus_host_fixture.h"
#include "../../BF2/Platform/Gfx/D3D9Forward/ForwardRuntime.h"
#include <cstdio>

extern "C" void* bf2fwd_adopt_IDirect3DDevice9(void*);

namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; \
} } while (0)

struct Device;
struct Chain final : bf2fake::Fake_IDirect3DSwapChain9 {
    Device* owner;
    D3DPRESENT_PARAMETERS params{};
    unsigned presents = 0;
    HRESULT presentResult = D3D_OK;
    Chain(Device* device, bool windowed) : owner(device) { params.Windowed = windowed; }
    HRESULT STDMETHODCALLTYPE GetDevice(real::IDirect3DDevice9** out) override;
    HRESULT STDMETHODCALLTYPE GetPresentParameters(real::D3DPRESENT_PARAMETERS* out) override
    { *out = params; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE Present(const RECT*, const RECT*, HWND, const RGNDATA*, DWORD) override
    { ++presents; return presentResult; }
};

struct Device final : bf2fake::Fake_IDirect3DDevice9 {
    Chain* chain;
    unsigned presents = 0, resets = 0, cooperativeTests = 0;
    HRESULT resetResult = D3D_OK, presentResult = D3D_OK, cooperativeResult = D3D_OK;
    explicit Device(bool windowed) : chain(new Chain(this, windowed)) {}
    ~Device() override { chain->Release(); }
    HRESULT STDMETHODCALLTYPE GetSwapChain(UINT index, real::IDirect3DSwapChain9** out) override
    {
        if (index || !out) return D3DERR_INVALIDCALL;
        chain->AddRef(); *out = chain; return D3D_OK;
    }
    HRESULT STDMETHODCALLTYPE Reset(real::D3DPRESENT_PARAMETERS* params) override
    {
        ++resets;
        if (SUCCEEDED(resetResult)) chain->params = *params;
        return resetResult;
    }
    HRESULT STDMETHODCALLTYPE Present(const RECT*, const RECT*, HWND, const RGNDATA*) override
    { ++presents; return presentResult; }
    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override
    { ++cooperativeTests; return cooperativeResult; }
};

HRESULT Chain::GetDevice(real::IDirect3DDevice9** out)
{ owner->AddRef(); *out = owner; return D3D_OK; }

struct Fixture {
    Device* native;
    sub::IDirect3DDevice9* device;
    sub::IDirect3DSwapChain9* chain = nullptr;
    D3DPRESENT_PARAMETERS params{};
    explicit Fixture(bool windowed) : native(new Device(windowed)),
        device(static_cast<sub::IDirect3DDevice9*>(bf2fwd_adopt_IDirect3DDevice9(native)))
    {
        params.Windowed = windowed;
        CHECK(device->GetSwapChain(0, &chain) == D3D_OK);
    }
    ~Fixture() { chain->Release(); device->Release(); }
    void present(HRESULT expected)
    {
        CHECK(device->Present(nullptr, nullptr, nullptr, nullptr) == expected);
        CHECK(chain->Present(nullptr, nullptr, nullptr, nullptr, 0) == expected);
        CHECK(native->refs() == 1); // GetDevice's borrowed reference is balanced on both paths.
    }
};

void fullScreenLoss()
{
    bf2focusfixture::setActivation(10, true);
    Fixture f(false);
    f.present(D3D_OK);
    bf2focusfixture::setActivation(11, false);
    f.present(D3DERR_DEVICELOST);
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICELOST);
    CHECK(f.device->Reset(&f.params) == D3DERR_DEVICELOST && f.native->resets == 0);
    CHECK(f.native->presents == 1 && f.native->chain->presents == 1);
    CHECK(f.native->cooperativeTests == 0);

    bf2focusfixture::setActivation(11, true);
    f.present(D3DERR_DEVICELOST); // Activation alone cannot clear the loss.
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
    f.native->resetResult = D3DERR_INVALIDCALL;
    CHECK(f.device->Reset(&f.params) == D3DERR_INVALIDCALL);
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
    f.native->resetResult = D3D_OK;
    CHECK(f.device->Reset(&f.params) == D3D_OK && f.native->resets == 2);
    for (int i = 0; i != 8; ++i) {
        CHECK(f.device->TestCooperativeLevel() == D3D_OK);
        f.present(D3D_OK);
    }
    CHECK(f.native->resets == 2);

    // Cooperative-level polling can observe the next loss before any Present.
    bf2focusfixture::setActivation(12, false);
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICELOST);
    bf2focusfixture::setActivation(12, true);
    CHECK(f.device->Reset(&f.params) == D3D_OK);
    f.present(D3D_OK);
}

void startup()
{
    bf2focusfixture::setActivation(20, true);
    {
        Fixture f(false);
        // Full-screen entry flickers focused -> lost -> gained before the first frame.
        bf2focusfixture::setActivation(21, true);
        CHECK(f.chain->Present(nullptr, nullptr, nullptr, nullptr, 0) == D3DERR_DEVICELOST);
        CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
        CHECK(f.device->Reset(&f.params) == D3D_OK);
        for (int i = 0; i != 8; ++i) {
            CHECK(f.device->TestCooperativeLevel() == D3D_OK);
            f.present(D3D_OK);
        }
        CHECK(f.native->resets == 1);
    }
    // Losses before creation are already included in the device's baseline.
    bf2focusfixture::setActivation(30, false);
    {
        Fixture f(false);
        CHECK(f.device->Reset(&f.params) == D3D_OK); // Initial reset while the launcher has focus.
        CHECK(f.device->TestCooperativeLevel() == D3D_OK);
        f.present(D3D_OK);
        bf2focusfixture::setActivation(30, true); // Gain does not increment the host count.
        f.present(D3D_OK);
        CHECK(f.device->TestCooperativeLevel() == D3D_OK && f.native->resets == 1);
    }
    bf2focusfixture::setActivation(40, true);
    {
        Fixture f(false);
        bf2focusfixture::setActivation(41, false);
        // Reset itself can be the first observer of a deactivation.
        CHECK(f.device->Reset(&f.params) == D3DERR_DEVICELOST && f.native->resets == 0);
        bf2focusfixture::setActivation(41, true);
        CHECK(f.device->Reset(&f.params) == D3D_OK);
        f.present(D3D_OK);
    }
}

void windowedAndBackendResults()
{
    bf2focusfixture::setActivation(50, true);
    Fixture f(true);
    bf2focusfixture::setActivation(51, false);
    f.present(D3D_OK);
    CHECK(f.device->TestCooperativeLevel() == D3D_OK);
    CHECK(f.device->Reset(&f.params) == D3D_OK);
    bf2focusfixture::setActivation(52, false);
    f.present(D3D_OK);
    bf2focusfixture::setActivation(52, true);
    f.params.Windowed = FALSE;
    CHECK(f.device->Reset(&f.params) == D3D_OK);
    f.present(D3D_OK); // Windowed losses do not carry into the new full-screen mode.
    bf2focusfixture::setActivation(53, true);
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
    f.params.Windowed = TRUE;
    CHECK(f.device->Reset(&f.params) == D3D_OK);
    bf2focusfixture::setActivation(54, false);
    f.present(D3D_OK);
    f.native->cooperativeResult = D3DERR_DEVICELOST;
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICELOST);
    f.native->cooperativeResult = D3DERR_DEVICENOTRESET;
    CHECK(f.device->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
    f.native->presentResult = f.native->chain->presentResult = D3DERR_INVALIDCALL;
    f.present(D3DERR_INVALIDCALL); // Unlatched calls preserve the backend's result.
}
}

int main()
{
    fullScreenLoss();
    startup();
    windowedAndBackendResults();
    CHECK(bf2fwd::Registry::Get().map.empty());
    CHECK(bf2fake::Alive().empty());
    std::fprintf(stderr, "Linux focus-loss checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
