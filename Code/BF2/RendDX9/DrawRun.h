// [CHOSEN, not recovered] Draw runs (BF2_DX_DRAWRUN=1|2, off by default, DX11/DX12 renderer only; needs BF2_DX_FAST=1).
//
// The terrain is about two hundred draws per frame that differ in a few shader values, one or two textures, the vertex buffer and the index range. While a thread
// records such a pass into a DrawList, the calls for them (parameter values, stream, index buffer, indexed draw) go into one call of the list as small records.
// When the list plays, the first and the last draw of the sequence take the normal path; the draws between them are handed to the layer as changes to the draw
// before (Platform/Gfx11/DrawRunApi.h), without setters, CommitChanges, StateManager and draw packets. What a record cannot say ends the sequence: it is played
// the normal way and the next draw starts a new one. The effect and the StateManager hold the same values at the end as without runs.
//
// Code that draws at once (the HUD batches of QuadDrawer) uses the second group of functions: open after a normal draw, then one call per draw.
//
// BF2_DX_DRAWRUN=2: every draw takes the normal path and its packet is compared with the record ("[DRAWRUN check]" must show 0 differences).
#ifndef BF2_RENDDX9_DRAWRUN_H
#define BF2_RENDDX9_DRAWRUN_H

#include <cstddef>

namespace dice {
namespace hfe {
namespace dx9rend {

class DrawList;

/// Who uses runs: recorded lists and HUD batches, or the mesh queues (Ra/RaDrawRun.h). BF2_DX_DRAWRUNPARTS: a sum, 1 = lists and HUD, 2 = meshes (default 3).
enum DrawRunPart { DrawRunLists, DrawRunMeshes, DrawRunParts };

/// 0 off, 1 on, 2 checked. Always 0 when Direct3D 9 renders.
int drawRunMode(DrawRunPart part = DrawRunLists);

/// [TEMP] BF2_DX_DRAWRUNLOG=1: every ten seconds how many draws went out as changes and why the others did not. RETIRE-WHEN: the switch is on by default.
enum DrawRunWhy { DrawRunShort, DrawRunNoEffect, DrawRunPass, DrawRunPacket, DrawRunParameter, DrawRunState, DrawRunLayer, DrawRunWhyCount };
/// Counts a text with the reason above, for the list of details in the log. `what` and `name` are joined.
void drawRunDetail(const char* what, const char* name);
void drawRunNote(DrawRunPart part, DrawRunWhy why);
void drawRunCount(DrawRunPart part, unsigned int sequences, unsigned int draws, unsigned int changes);

/// The recorded calls. Each answers false when the call has to be recorded as before (runs are off).
/// Float values: `floats` is what the effect takes from `data` (order of SetFloatArray), `bytes` what the normal setter reads; `count` is the argument of setValue. `columns`: `data` has rows of four floats and the effect takes the first `columns` of each (0: no gaps).
bool drawRunFloats(DrawList& list, void* parameter, const void* data, std::size_t bytes, unsigned int floats, unsigned int count, unsigned int columns);
/// A setFloat call of a scalar parameter.
bool drawRunFloat(DrawList& list, void* parameter, float value);
/// A texture parameter; `texture` is the engine wrapper, kept as a pointer like in every recorded call.
bool drawRunTexture(DrawList& list, void* parameter, const void* texture, unsigned int count);
bool drawRunStream(DrawList& list, void* vertexBuffer, unsigned int stream);
bool drawRunIndices(DrawList& list, void* indexBuffer);
bool drawRunDraw(DrawList& list, unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);

/// Right after a normal rendererDrawPrimitive with the effect pass still open: may up to `draws` draws that follow be changes to it? One run at a time per thread.
bool drawRunOpen(unsigned int draws);
enum DrawRunAnswer
{
    DrawRunNormal,      ///< the run has ended (its values are in the effect): draw the normal way
    DrawRunDone,        ///< drawn
    DrawRunCheck        ///< BF2_DX_DRAWRUN=2: draw the normal way, then call drawRunCompare
};
/// One rendererDrawPrimitive of an open run that changes at most these textures: `parameters` are ShaderParameters of the open effect, `textures` engine wrappers (not null).
DrawRunAnswer drawRunPlain(void* const* parameters, const void* const* textures, unsigned int count, unsigned int primCount, unsigned int type, unsigned int startVertex);
void drawRunCompare();
/// Ends an open run before anything else is set or drawn: the effect gets the values of the last draw.
void drawRunClose();

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_RENDDX9_DRAWRUN_H
