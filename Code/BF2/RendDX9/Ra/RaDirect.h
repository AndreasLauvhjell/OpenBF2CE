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

#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

class RaShader;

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
};

/// The bindings of one technique, parallel to the shader's template and instance parameter sets.
struct RaTechniqueBindings
{
    std::vector<RaDirectBinding> templates[5];
    std::vector<RaDirectBinding> instances[5];
};

/// The bindings of `shader` with its active technique, made on first use. Call it outside Begin/End.
/// Clears what is remembered about the effect's own values.
RaTechniqueBindings* raDirectBindings(RaShader* shader);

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
