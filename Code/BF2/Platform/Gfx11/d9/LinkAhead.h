// [CHOSEN, not recovered] DX11/DX12 renderer: pixel shaders made ready before their first draw.
//
// A pixel shader is compiled a second time for the vertex shader and the alpha test and fog it is drawn with
// (Sm5Link.h). Without this file that happens inside the first draw and stops the frame. Here the passes of an effect
// name the pairs as soon as the effect is created, and threads of the lowest priority do the work.
// - Which alpha test and fog a pixel function is drawn with is learned: links.txt in the shader store holds one line per
//   function and combination, written at the first such draw on this computer. A pass that sets the alpha test or fog itself
//   gets only the combinations it can have; a function that was never drawn gets the usual ones of BF2.
// - Shaders of a pipeline that this computer has made before (rhi/RhiPipelineAhead.h) come first.
// - A draw that comes before its shader is ready compiles it as before (or waits, if a thread has started it).
// - BF2_SHADER_THREADS=0 turns this off together with the threads of the warm-up.
#pragma once
#include "../fx/Sm5Compiler.h"
#include <functional>

namespace bf2rhi { class PipelineAhead; }

namespace bf2gfx11 {

// Threads for shader compiling: BF2_SHADER_THREADS (0 = none), else a quarter of the logical processors, 1 to 6. The variable allows up to 16.
// 0 also when the layer has no shader store.
unsigned shaderThreads();

// A draw with this combination was made. Any thread.
void noteLink(const PixelSource& source, const PostProcess& post);

// The links every pass of `effect` will need, compiled into the shader store on the calling thread. `sources` finds the
// source of a pixel shader by its byte code. Returns the number of links.
unsigned linkEffect(const bf2fx::Description& effect, const Sm5Backend& sources);

// The same for an effect that will be drawn: the threads of this file do it, and takeLinked answers from memory.
void linkAhead(const bf2fx::Description& effect);
// True when the link is ready; `code` is a copy. False: the caller compiles it, a queued job for it is dropped.
bool takeLinked(const std::shared_ptr<const PixelSource>& source, const std::string& layout, const PostProcess& post,
                bf2fx::Bytes& code);
// The link that a draw had to make itself after takeLinked said no, with its time. For the log.
void noteLateLink(const PixelSource& source, const PostProcess& post, unsigned ms);
// Shaders that a draw had to wait for since the last call. Any thread.
struct LateLinks { unsigned count, ms, longestMs; };
LateLinks takeLateLinks();
// Level change: forgets everything that is queued or ready.
void linkAheadReset();
// Ends the threads after the shader they work on. The next linkAhead starts new ones. The device calls it when it goes away.
void linkAheadStop();
// BF2_DX12_PIPEAHEAD: called on the threads of this file with the byte code of a vertex shader and of a pixel shader linked to it, as soon as both are there.
// `ahead` is told about a level change and named in the log. Two empty values after linkAheadStop, before `ahead` goes away.
void setPipelineAhead(bf2rhi::PipelineAhead* ahead, std::function<void(const bf2fx::Bytes& vertex, const bf2fx::Bytes& pixel)> prepare);
// BF2_DX12_PIPEAHEAD: the first frame of a level waits here until the known pipelines are made, at most `mostMs`. Several threads make them; the draws of that frame would make them one after another.
// Returns the time it took in ms.
unsigned linkAheadFinish(unsigned mostMs);
// Links and pairs that still wait for a thread. For the log.
unsigned linkAheadWaiting();
// While on, linkAhead does nothing: the warm-up creates effects that are not drawn.
void linkAheadPause(bool on);

// The text form of vertex shader outputs; equal text means that the same linked pixel shader fits.
std::string layoutText(const std::vector<Varying>& outputs);

} // namespace bf2gfx11
