// [CHOSEN, not recovered] Draw runs of the mesh queues (BF2_DX_DRAWRUN=1|2, off by default, DX11/DX12 renderer only; needs BF2_DX_FAST=1 and openbf2.mt.directParams).
//
// The entries of a mesh queue stand sorted by shader. Entry after entry then differs in the object's matrices, its light values, a few textures, the buffers and the
// index range, but each one walked through the effect setters, CommitChanges, the StateManager and a full draw packet. With a run, the first entry of a shader takes
// that road. For the entries that follow, the same parameter holders are applied, but their values go into a copy of the constant blocks of the draw before
// (Platform/Gfx11/DrawRunApi.h), at places that are asked once per parameter and pass. The effect and the StateManager keep the values of the first entry, except
// for the texture stages (set at the end) and the buffers (they wait in the StateManager as always).
//
// An entry that needs more than that ends the run and takes the normal path: another vertex declaration, a parameter that feeds a render state, an integer or
// a Boolean that changed, clip planes. The entry after it can start a new run.
//
// BF2_DX_DRAWRUN=2: every entry takes the normal path too and its packet is compared with the record ("[DRAWRUN check]" must show 0 differences).
#ifndef BF2_RENDDX9_RA_RADRAWRUN_H
#define BF2_RENDDX9_RA_RADRAWRUN_H

#include "../DrawRun.h"

#include <vector>

struct IDirect3DBaseTexture9;

namespace dice {
namespace hfe {
namespace dx9rend {
namespace Ra {

struct RaDirectBinding;
struct RaTechniqueBindings;

/// Where the values of a parameter go in the constant blocks of one pass. Kept in the binding, which belongs to one thread.
struct RaRunTarget
{
    /// Floats from[first] ... from[first + count - 1] of the value go to `count` words after each other; `straight`: they stand after each other in the value too.
    struct Range { unsigned int pixel, byteOffset, count, first; bool straight; };

    unsigned long long          pass;           // the pass plan the ranges were made for
    unsigned int                written;        // the run that wrote this parameter last
    bool                        rows;           // the layout of the setter they were made for
    bool                        usable;
    std::vector<Range>          ranges;
    std::vector<unsigned short> from;
    unsigned long long          stagePass;      // the same for a texture that stays with the effect: the pass plan its stages were asked for
    unsigned int                stageCount;
    unsigned int                stage[4];
    bool                        stagesKnown;
    RaRunTarget() : pass(0), written(0), rows(false), usable(false), stagePass(0), stageCount(0), stagesKnown(false) {}
};

/// How a setter brings its floats.
enum RaRunLayout
{
    RaRunPacked,        ///< component after component (SetVector, SetFloatArray, SetFloat, SetValue)
    RaRunRows,          ///< 16 per matrix, 4 per vector of an array
    RaRunMisfit         ///< not the shape of the parameter: only an unchanged value stays in the run
};

/// True while this thread records an entry: the setters of RaDirect.cpp then call the three functions below and nothing else.
bool raRunRecording();
void raRunFloats(RaDirectBinding* binding, RaRunLayout layout, const float* values, unsigned int count);
/// Integers, Booleans and textures that only the effect knows: they have to be what the effect holds.
void raRunUnchanged(RaDirectBinding* binding, const void* data, unsigned int bytes);
void raRunTexture(unsigned int stage, IDirect3DBaseTexture9* texture);
/// A texture that stays with the effect. The effect names its stages for the open pass; after the run the effect and the state manager still hold what the first entry had.
void raRunEffectTexture(RaDirectBinding* binding, IDirect3DBaseTexture9* texture);

/// RaShader::beginPass: a pass that took no runs is not asked again before this.
void raDrawRunNewPass();
/// Right after a normal draw with the only pass of the technique open: can entries that follow be changes to it? One run at a time per thread.
bool raDrawRunOpen(RaTechniqueBindings* bindings, unsigned int entries);
/// Between these two the parameter sets of one entry are applied. raDrawRunEnd gives the answer for the entry; DrawRunNormal has ended the run.
/// No primitives: the values are kept for the entry after it and nothing is drawn.
void raDrawRunBegin();
DrawRunAnswer raDrawRunEnd(unsigned int primitives, unsigned int type, int baseVertex, unsigned int startIndex);
/// After DrawRunCheck and the normal draw of the same entry.
void raDrawRunCompare();
/// Ends an open run before the pass ends or anything else is drawn.
void raDrawRunClose();

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_RA_RADRAWRUN_H
