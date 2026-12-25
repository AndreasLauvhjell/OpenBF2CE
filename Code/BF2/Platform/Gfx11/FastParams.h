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

// BF2_DX_DRAWRUN (RendDX9/DrawRun.cpp): where the parameters of the open pass end up, so a draw can be recorded as a change to the draw before.
struct RunLayout {
    unsigned long long pass = 0;                // names the pass plan (never used twice): answers of runParameter may be kept per plan
    unsigned bytes[2] = { 0, 0 };               // the constant blocks of the vertex and the pixel shader
    const void* shader[2] = { nullptr, nullptr };   // the device shaders of the pass (IUnknown)
};
struct RunParameter {
    enum { kMaxPlaces = 12, kMaxStages = 4 };
    bool texture = false;
    unsigned places = 0, stages = 0;            // both 0: the open pass does not read the parameter
    struct Place { unsigned pixel, byteOffset, from, floats; } place[kMaxPlaces] = {};   // floats [from, from + floats) of the value (order of SetFloatArray) go to this offset
    unsigned stage[kMaxStages] = {};            // device texture stages
};
struct RunWord { unsigned short from; unsigned short pixel; unsigned byteOffset; };   // float `from` of the value goes to this offset of the vertex (0) or pixel (1) constant block

class Api {
public:
    // The effect side of a parameter that the fast path can write: a numeric float parameter (scalar, vector or array of them), not a struct member,
    // not shared through an effect pool. Null: use the normal setters. The token lives as long as the effect.
    virtual void* bind(const void* d3dxHandle) = 0;
    // Writes `count` floats in the order of SetFloatArray (the components of the parameter, element after element). False: nothing was written,
    // use the normal setter (contexts record, the value does not fit, the fast path is off).
    virtual bool setFloats(void* token, const float* values, unsigned count) = 0;
    // The pass that is open now, when its constants go straight from the parameters into the constant blocks and nothing of it is computed per commit. False: no draw runs.
    virtual bool runLayout(RunLayout& out) = 0;
    // Where a parameter of this effect goes in the open pass (after runLayout answered true). False: the parameter needs the normal path.
    virtual bool runParameter(const void* d3dxHandle, RunParameter& out) = 0;
    // The same for a numeric parameter of any shape (matrices, bone arrays, light structs), word by word, ordered by block and offset. `rows`: the setter brings 16 floats per matrix or 4 per
    // vector of an array (SetMatrix, SetMatrixArray, SetVectorArray); else the packed order of SetFloatArray and SetValue. Gives the number of words (0: the pass does not read it), -1: normal path.
    virtual int runWords(const void* d3dxHandle, bool rows, RunWord* out, unsigned most) = 0;
    // BF2_DX_CTXSPLIT: true when what this thread sets on the effect is seen by no other thread (a drawing context with its own copy of the values, or the draw thread beside such contexts).
    virtual bool ownValues() const = 0;
    // A number that travels with the values this thread sets: a caller that gives an effect a whole set of values (Geom/EnhancedTextures.cpp) leaves its number here and finds it again in each copy
    // of the effect that has these values, so it need not give them to every copy in every frame. 0 = not known, the caller has to set everything. Only with ownValues().
    virtual unsigned valueMark() const = 0;
    virtual void setValueMark(unsigned mark) = 0;       // after the values. Later sets have larger numbers
protected:
    ~Api() {}
};

} // namespace bf2fastparams
