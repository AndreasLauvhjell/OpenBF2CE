// [CHOSEN, not recovered] BF2_DX_RADIRECT: a private interface of the DX11/DX12 effect facade for the Ra shaders' parameter setters (RaDirect.cpp).
// D3DX itself never answers it (QueryInterface gives E_NOINTERFACE), so the D3D9 path is the same code as before.
//
// A setter that RaDirect could not send to registers (the common case under DX11/DX12: the facade sends no float registers through the state
// manager, so the parameters stay with the effect) used to reach the effect through SetVector / SetFloat / SetFloatArray: a handle lookup,
// a shared-pool pull and push, a shape check and a conversion per component, for every changed value of every object. This interface binds a
// parameter once and then writes its float words straight into the effect's value store.
#pragma once

namespace bf2fastparams {

// IID of the interface, asked with IUnknown::QueryInterface of the effect.
static const unsigned char kIid[16] = { 0x5b, 0x3d, 0x9a, 0x41, 0x6e, 0x07, 0x4c, 0x12, 0x9f, 0x85, 0x2a, 0xd1, 0x77, 0x0c, 0xe4, 0x63 };

class Api {
public:
    // The effect side of a parameter that the fast path can write: a numeric float parameter (scalar, vector or array of them), not a struct member,
    // not shared through an effect pool. Null: use the normal setters. The token lives as long as the effect.
    virtual void* bind(const void* d3dxHandle) = 0;
    // Writes `count` floats in the order of SetFloatArray (the components of the parameter, element after element). False: nothing was written,
    // use the normal setter (contexts record, the value does not fit, the fast path is off).
    virtual bool setFloats(void* token, const float* values, unsigned count) = 0;
protected:
    ~Api() {}
};

} // namespace bf2fastparams
