// [CHOSEN, not recovered] openbf2.mt.directParams: the parameters of a Ra shader go straight to the state manager.
//
// Retail gives every parameter to the D3DX effect and lets CommitChanges find out which registers it feeds, once per draw.
// Here the first use of a technique asks D3DX once, with a state manager that only writes down what it is told, which
// registers and texture stages each parameter reaches. From then on the value is written there and D3DX is not asked.
// A parameter that feeds anything else (a render state, a preshader, an integer register) keeps the effect, but is only
// set and committed when its value has changed. The register map is also what a D3D11 constant buffer needs.

#ifndef RENDDX9_RA_RADIRECT_H
#define RENDDX9_RA_RADIRECT_H

#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "RaDrawRun.h"

#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

class RaShader;
struct RaBoundParameter;

} } } }
namespace bf2fastparams { class Api; }   // Platform/Gfx11/FastParams.h
namespace dice { namespace hfe { namespace dx9rend { namespace Ra {

/// One contiguous range of float registers fed by one parameter.
struct RaRegisterRun
{
    bool                        pixel;
    bool                        straight;       // source floats are consecutive from source[0]
    unsigned int                first;          // register
    unsigned int                count;          // registers
    std::vector<unsigned short> source;         // per component: index in the setter's layout, 0xFFFF writes 0
};

struct RaDirectBinding
{
    enum Kind { Effect, Registers, Stages, Unused };

    Kind                        kind;
    ID3DXEffect*                effect;
    D3DXHANDLE                  handle;
    D3DXPARAMETER_DESC          desc;
    std::vector<RaRegisterRun>  runs;
    unsigned int                floatsNeeded;   // floats a setter has to bring to fill every run
    std::vector<unsigned int>   stages;
    bool                        lastValid;      // Effect only: `last` is what the effect holds
    std::vector<unsigned char>  last;
    bf2fastparams::Api*         fast;           // BF2_DX_RADIRECT: the facade's fast setter for this parameter (null: normal setters)
    void*                       fastToken;
    RaRunTarget                 run;            // BF2_DX_DRAWRUN: where the value goes in the constant blocks of the open pass
};

/// One step of the flat list a parameter set is applied with: one register range, or one parameter that goes the long way.
/// The x86 build is not optimised, so the common holders are read here in one loop and not through their own calls.
struct RaFastStep
{
    enum From { Payload, Pointer, Splat, RawTexture, Holder };      // where the value is, seen from the holder
    enum Shape { Straight, Transposed, Gathered };

    void*                 table;        // the holder's binder table this step was made for
    unsigned int          holder;       // byte offset of the holder in its parameter block
    unsigned char         from;
    unsigned char         shape;
    unsigned char         pixel;
    unsigned int          reg;          // register, or the texture stage
    unsigned int          count;        // registers
    unsigned int          first;        // first source float
    const unsigned short* source;       // Gathered
    RaDirectBinding*      binding;
};

/// One of the five vectors of a set, with its flat list. The list is made at the first apply.
struct RaDirectSet
{
    std::vector<RaDirectBinding> bindings;
    std::vector<RaFastStep>      steps;
    bool                         ready;
    RaDirectSet() : ready(false) {}
};

/// The bindings of one technique, parallel to the shader's template and instance parameter sets.
struct RaTechniqueBindings
{
    RaDirectSet templates[5];
    RaDirectSet instances[5];
    ID3DXEffect*         effect;
    bf2fastparams::Api*  api;           // BF2_DX_DRAWRUN: null with D3DX
    bool                 registers;     // a parameter goes to registers of the state manager: no draw runs
    RaTechniqueBindings() : effect(0), api(0), registers(false) {}
};

/// Applies one set to the state manager. `offsets` is the registry of the block: holder offsets by parameter index.
void raDirectApply(RaDirectSet& set, unsigned char* block, const std::vector<RaBoundParameter>& parameters, const std::vector<int>& offsets);

/// The state manager's copy of one register file (StateManager.cpp).
struct ConstantMirror
{
    float               (*data)[4];
    unsigned char*       dirty;
    const unsigned char* sent;
    unsigned int*        minReg;
    unsigned int*        maxReg;
};

/// The bindings of `shader` with its active technique, made on first use. Call it outside Begin/End.
/// Clears what is remembered about the effect's own values.
RaTechniqueBindings* raDirectBindings(RaShader* shader);

/// The pixel shader (IDirect3DPixelShader9, owned by the effect) of the first pass of the ID3DXEffect's current technique. The shared state manager gets no
/// call, so a thread that records a draw list may use it. Call it outside Begin/End.
void* raDirectPixelShader(void* d3dxEffect);

/// While a pass with bindings is active the pre-draw commit is needed only after an Effect parameter has changed.
void raDirectPassActive(bool active);
/// For the pre-draw apply: whether the active Ra effect has to be committed now.
bool raDirectCommitNeeded();

// The typed setters of the parameter holders. A null effect means that `handle` is an RaDirectBinding.
int raSetVector(void* effect, void* handle, const float* value);
int raSetFloats(void* effect, void* handle, const float* values, unsigned int count);       // SetFloatArray
int raSetFloat(void* effect, void* handle, float value);
int raSetInt(void* effect, void* handle, int value);
int raSetBool(void* effect, void* handle, int value);
int raSetTexture(void* effect, void* handle, IDirect3DBaseTexture9* texture);
int raSetValue(void* effect, void* handle, const void* data, unsigned int bytes);
int raSetMatrix(void* effect, void* handle, const float* matrix);
int raSetMatrixArray(void* effect, void* handle, const float* matrices, unsigned int count);
int raSetMatrixPointers(void* effect, void* handle, const float* const* matrices, unsigned int count);
int raSetVectorArray(void* effect, void* handle, const float* vectors, unsigned int count);

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // RENDDX9_RA_RADIRECT_H
