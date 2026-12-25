// [CHOSEN, not recovered] BF2_DX_DRAWRUN: the side of the DX11/DX12 layer that takes draws as CHANGES to the draw before.
//
// A terrain pass is about a hundred draws that differ in two or three shader values, one texture, the vertex buffer and the index range. Each of them used to
// go through the parameter setters, CommitChanges, the StateManager and a full draw packet. With a draw run the first draw of the sequence takes that road; the
// draws that follow are written into its packet as records (new constant block, texture, stream, index range), and the translate thread draws them one after
// the other from the state of the packet. Nothing is reordered or joined: the GPU gets the same draws with the same values.
//
// The caller (RendDX9/DrawRun.cpp) knows the parameters, this side knows packets, buffers and lifetimes. One thread uses one recorder at a time: the draw thread
// the device itself, a drawing context its own.
#pragma once

struct IDirect3DDevice9;
struct IDirect3DBaseTexture9;
struct IDirect3DVertexBuffer9;
struct IDirect3DIndexBuffer9;

namespace bf2drawrun {

enum { kMaxTextures = 16, kMaxStreams = 4 };

// What one draw changes against the draw before it. A null block, no texture, no stream and no index buffer: only the index range is new.
struct Draw {
    const unsigned char* block[2] = { nullptr, nullptr };   // vertex, pixel: a whole constant block in memory from runMemory
    unsigned textures = 0;
    struct Texture { unsigned stage; IDirect3DBaseTexture9* texture; } texture[kMaxTextures] = {};
    unsigned streams = 0;
    struct Stream { unsigned stream; IDirect3DVertexBuffer9* buffer; unsigned offset, stride; } stream[kMaxStreams] = {};
    IDirect3DIndexBuffer9* indices = nullptr;
    bool indexed = true;                                    // false: DrawPrimitive, `start` is the first vertex. The same for all draws of a run
    unsigned type = 0, primitives = 0, start = 0;
    int base = 0;
};

class Recorder {
public:
    // Right after a DrawIndexedPrimitive or DrawPrimitive on this thread: true when the draws that follow may be recorded as changes to it. Gives the constant blocks of that draw
    // (vertex, pixel; size 0 = the shader has none). `shader`: the vertex and pixel shader (IUnknown) that draw must have used. `draws`: how many may follow at most.
    // `check`: BF2_DX_DRAWRUN=2, records are compared and not drawn.
    virtual bool runOpen(unsigned draws, bool check, const void* const shader[2], const unsigned char* block[2], unsigned size[2]) = 0;
    // Memory for a constant block that lives as long as the packet (the job arena). `vertex`: a block for the vertex shader.
    virtual unsigned char* runMemory(unsigned bytes, bool vertex) = 0;
    // Records one draw. False: nothing was recorded, take the normal path (the run is full, a vertex buffer needs a conversion first, another primitive type, a buffer or texture was written since the first draw ...).
    virtual bool runDraw(const Draw& draw) = 0;
    // check only: the normal path has drawn the same draw; compares its packet with what the records say.
    virtual bool runCompare() = 0;      // false: they differ
protected:
    ~Recorder() {}
};

} // namespace bf2drawrun

namespace bf2gfx11 {
// The recorder of the calling thread for the renderer's device: its drawing context, else the device. Null when Direct3D 9 renders.
bf2drawrun::Recorder* drawRunRecorder(IDirect3DDevice9* device);
} // namespace bf2gfx11
