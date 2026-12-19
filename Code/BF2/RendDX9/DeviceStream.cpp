// [CHOSEN, not recovered] See DeviceStream.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ThunkAbi.h"
#include "DeviceStream.h"
#include "RendDX9Base.h"
#include "../Core/Mt/MtSwitches.h"
#include "../Core/Mt/MtThread.h"
#include "../../RendDX9Abi/Frontier.h"

#include <d3d9.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace dice {
namespace hfe {
namespace dx9rend {

namespace {

enum Op
{
    OpSetRenderState, OpSetSamplerState, OpSetTextureStageState, OpSetTexture, OpSetStreamSource,
    OpSetStreamSourceFreq, OpSetIndices, OpSetVertexDeclaration, OpSetFVF, OpSetVertexShader,
    OpSetPixelShader, OpDrawPrimitive, OpDrawIndexedPrimitive, OpSetRenderTarget, OpSetVertexShaderConstantF,
    OpSetVertexShaderConstantI, OpSetVertexShaderConstantB, OpSetPixelShaderConstantF, OpSetPixelShaderConstantI, OpSetPixelShaderConstantB,
    OpSetViewport, OpSetScissorRect, OpSetClipPlane, OpSetTransform, OpClear,
    OpBeginScene, OpEndScene, OpSetDepthStencilSurface, OpStretchRect, OpDrawPrimitiveUP,
    OpBuffer, OpQueryIssue, OpQueryPoll, OpFpu, OpSkip
};

// The ring. Every command is contiguous: one word (operation, size in bytes << 8), then its values. Positions count up for ever.
const unsigned int kRingBytes = 8u << 20;
const unsigned int kArenaBytes = 16u << 20;     // buffer contents of one frame
const unsigned int kPublishBytes = 1024u;       // the two threads share a cache line only this often

alignas(64) std::atomic<unsigned int> g_written(0);     // the device thread may read up to here
alignas(64) std::atomic<unsigned int> g_read(0);        // everything before this has been made
alignas(64) std::atomic<bool>         g_active(false);  // between Begin and End
std::atomic<bool>                     g_sleeping(false);
std::atomic<bool>                     g_quit(false);
unsigned char*                        g_ring = 0;
std::mutex                            g_mutex;
std::condition_variable               g_condition;
std::thread*                          g_thread = 0;

thread_local bool t_stream = false;

// Producer only.
unsigned int   g_write = 0, g_published = 0, g_readSeen = 0;
unsigned char* g_arena = 0;
unsigned int   g_arenaUsed = 0;

struct OpenLock { void* buffer; unsigned char* data; unsigned int offset, lockBytes, copyBytes, flags; bool index; };
OpenLock       g_openLocks[8];
unsigned int   g_openLockCount = 0;

// A query whose result the device thread asks for.
struct QueryMail { IDirect3DQuery9* query; std::atomic<int> state; unsigned long value; };     // state 0 nothing, 1 asked, 2 result
QueryMail      g_mail[16];

// [TEMP] counters of the log line.
struct Counters { long long commands, bytes, syncs, syncNs, fullNs, endNs, busyNs, lockBytes, locks, frames; };
Counters       g_count = {};
std::atomic<long long> g_busyNs(0);
std::atomic<unsigned int> g_otherThread(0), g_failed(0);
struct SyncName { const char* name; unsigned int count; };
SyncName       g_syncNames[12] = {};

inline unsigned int pack(const void* p) { return static_cast<unsigned int>(reinterpret_cast<std::uintptr_t>(p)); }
template <class T> inline T* unpack(unsigned int v) { return reinterpret_cast<T*>(static_cast<std::uintptr_t>(v)); }

inline void otherThread()
{
    if (g_active.load(std::memory_order_relaxed))
        g_otherThread.fetch_add(1, std::memory_order_relaxed);      // [TEMP] a second user of the device beside the stream
}

unsigned int* reserve(unsigned int op, unsigned int bytes)
{
    if (g_write - g_published > kPublishBytes)          // the commands before this one are complete
    {
        g_published = g_write;
        g_written.store(g_write, std::memory_order_release);
    }
    unsigned int at = g_write & (kRingBytes - 1u);
    const unsigned int skip = at + bytes > kRingBytes ? kRingBytes - at : 0u;
    if (g_write + skip + bytes - g_readSeen > kRingBytes)
    {
        const long long start = ::dice::hfe::mt::nowNs();
        g_published = g_write;
        g_written.store(g_write, std::memory_order_release);
        while (g_write + skip + bytes - (g_readSeen = g_read.load(std::memory_order_acquire)) > kRingBytes)
            ::dice::hfe::mt::cpuRelax();
        g_count.fullNs += ::dice::hfe::mt::nowNs() - start;
    }
    if (skip)
    {
        *reinterpret_cast<unsigned int*>(g_ring + at) = OpSkip | (skip << 8);
        g_write += skip;
        at = 0;
    }
    unsigned int* const command = reinterpret_cast<unsigned int*>(g_ring + at);
    command[0] = op | (bytes << 8);
    g_write += bytes;
    ++g_count.commands;
    return command;
}

void publish()
{
    g_published = g_write;
    g_written.store(g_write, std::memory_order_release);
}

void waitEmpty()
{
    publish();
    for (unsigned int spin = 0; g_read.load(std::memory_order_acquire) != g_write; ++spin)
    {
        if (spin < 200000)
            ::dice::hfe::mt::cpuRelax();
        else
            std::this_thread::yield();
    }
    g_readSeen = g_write;
}

void syncFor(const char* what)
{
    if (!t_stream)
    {
        otherThread();
        return;
    }
    const long long start = ::dice::hfe::mt::nowNs();
    waitEmpty();
    g_count.syncNs += ::dice::hfe::mt::nowNs() - start;
    ++g_count.syncs;
    for (SyncName& n : g_syncNames)                     // [TEMP]
        if (!n.name || n.name == what)
        {
            n.name = what;
            ++n.count;
            break;
        }
}

// The device as the rest of the code sees it.
class StreamDevice : public IDirect3DDevice9
{
public:
    IDirect3DDevice9*  m_real;
    IDirect3DSurface9* m_depthStencil;          // what SetDepthStencilSurface got last; the device holds the reference
    bool               m_depthStencilKnown;

    STDMETHOD(QueryInterface)(REFIID iid, void** object) override
    {
        if (iid == __uuidof(IDirect3DDevice9) || iid == __uuidof(IUnknown))
        {
            m_real->AddRef();
            *object = this;
            return S_OK;
        }
        syncFor("QueryInterface");
        return m_real->QueryInterface(iid, object);
    }
    STDMETHOD_(ULONG, AddRef)() override { return m_real->AddRef(); }
    STDMETHOD_(ULONG, Release)() override { return m_real->Release(); }

    STDMETHOD(SetRenderState)(D3DRENDERSTATETYPE a0, DWORD a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetRenderState(a0, a1); }
        unsigned int* const c = reserve(OpSetRenderState, 12);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1);
        return D3D_OK;
    }
    STDMETHOD(SetSamplerState)(DWORD a0, D3DSAMPLERSTATETYPE a1, DWORD a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetSamplerState(a0, a1, a2); }
        unsigned int* const c = reserve(OpSetSamplerState, 16);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1); c[3] = static_cast<unsigned int>(a2);
        return D3D_OK;
    }
    STDMETHOD(SetTextureStageState)(DWORD a0, D3DTEXTURESTAGESTATETYPE a1, DWORD a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetTextureStageState(a0, a1, a2); }
        unsigned int* const c = reserve(OpSetTextureStageState, 16);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1); c[3] = static_cast<unsigned int>(a2);
        return D3D_OK;
    }
    STDMETHOD(SetTexture)(DWORD a0, IDirect3DBaseTexture9* a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetTexture(a0, a1); }
        unsigned int* const c = reserve(OpSetTexture, 12);
        c[1] = static_cast<unsigned int>(a0); c[2] = pack(a1);
        return D3D_OK;
    }
    STDMETHOD(SetStreamSource)(UINT a0, IDirect3DVertexBuffer9* a1, UINT a2, UINT a3) override
    {
        if (!t_stream) { otherThread(); return m_real->SetStreamSource(a0, a1, a2, a3); }
        unsigned int* const c = reserve(OpSetStreamSource, 20);
        c[1] = static_cast<unsigned int>(a0); c[2] = pack(a1); c[3] = static_cast<unsigned int>(a2); c[4] = static_cast<unsigned int>(a3);
        return D3D_OK;
    }
    STDMETHOD(SetStreamSourceFreq)(UINT a0, UINT a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetStreamSourceFreq(a0, a1); }
        unsigned int* const c = reserve(OpSetStreamSourceFreq, 12);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1);
        return D3D_OK;
    }
    STDMETHOD(SetIndices)(IDirect3DIndexBuffer9* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetIndices(a0); }
        unsigned int* const c = reserve(OpSetIndices, 8);
        c[1] = pack(a0);
        return D3D_OK;
    }
    STDMETHOD(SetVertexDeclaration)(IDirect3DVertexDeclaration9* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetVertexDeclaration(a0); }
        unsigned int* const c = reserve(OpSetVertexDeclaration, 8);
        c[1] = pack(a0);
        return D3D_OK;
    }
    STDMETHOD(SetFVF)(DWORD a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetFVF(a0); }
        unsigned int* const c = reserve(OpSetFVF, 8);
        c[1] = static_cast<unsigned int>(a0);
        return D3D_OK;
    }
    STDMETHOD(SetVertexShader)(IDirect3DVertexShader9* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetVertexShader(a0); }
        unsigned int* const c = reserve(OpSetVertexShader, 8);
        c[1] = pack(a0);
        return D3D_OK;
    }
    STDMETHOD(SetPixelShader)(IDirect3DPixelShader9* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetPixelShader(a0); }
        unsigned int* const c = reserve(OpSetPixelShader, 8);
        c[1] = pack(a0);
        return D3D_OK;
    }
    STDMETHOD(DrawPrimitive)(D3DPRIMITIVETYPE a0, UINT a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->DrawPrimitive(a0, a1, a2); }
        unsigned int* const c = reserve(OpDrawPrimitive, 16);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1); c[3] = static_cast<unsigned int>(a2);
        return D3D_OK;
    }
    STDMETHOD(DrawIndexedPrimitive)(D3DPRIMITIVETYPE a0, INT a1, UINT a2, UINT a3, UINT a4, UINT a5) override
    {
        if (!t_stream) { otherThread(); return m_real->DrawIndexedPrimitive(a0, a1, a2, a3, a4, a5); }
        unsigned int* const c = reserve(OpDrawIndexedPrimitive, 28);
        c[1] = static_cast<unsigned int>(a0); c[2] = static_cast<unsigned int>(a1); c[3] = static_cast<unsigned int>(a2); c[4] = static_cast<unsigned int>(a3); c[5] = static_cast<unsigned int>(a4); c[6] = static_cast<unsigned int>(a5);
        return D3D_OK;
    }
    STDMETHOD(SetRenderTarget)(DWORD a0, IDirect3DSurface9* a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetRenderTarget(a0, a1); }
        unsigned int* const c = reserve(OpSetRenderTarget, 12);
        c[1] = static_cast<unsigned int>(a0); c[2] = pack(a1);
        return D3D_OK;
    }
    STDMETHOD(SetVertexShaderConstantF)(UINT a0, CONST float* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetVertexShaderConstantF(a0, a1, a2); }
        const unsigned int bytes = a2 * 16u;
        unsigned int* const c = reserve(OpSetVertexShaderConstantF, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetVertexShaderConstantI)(UINT a0, CONST int* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetVertexShaderConstantI(a0, a1, a2); }
        const unsigned int bytes = a2 * 16u;
        unsigned int* const c = reserve(OpSetVertexShaderConstantI, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetVertexShaderConstantB)(UINT a0, CONST BOOL* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetVertexShaderConstantB(a0, a1, a2); }
        const unsigned int bytes = a2 * 4u;
        unsigned int* const c = reserve(OpSetVertexShaderConstantB, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetPixelShaderConstantF)(UINT a0, CONST float* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetPixelShaderConstantF(a0, a1, a2); }
        const unsigned int bytes = a2 * 16u;
        unsigned int* const c = reserve(OpSetPixelShaderConstantF, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetPixelShaderConstantI)(UINT a0, CONST int* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetPixelShaderConstantI(a0, a1, a2); }
        const unsigned int bytes = a2 * 16u;
        unsigned int* const c = reserve(OpSetPixelShaderConstantI, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetPixelShaderConstantB)(UINT a0, CONST BOOL* a1, UINT a2) override
    {
        if (!t_stream) { otherThread(); return m_real->SetPixelShaderConstantB(a0, a1, a2); }
        const unsigned int bytes = a2 * 4u;
        unsigned int* const c = reserve(OpSetPixelShaderConstantB, 12u + bytes);
        c[1] = a0; c[2] = a2;
        std::memcpy(c + 3, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetViewport)(CONST D3DVIEWPORT9* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetViewport(a0); }
        const unsigned int bytes = sizeof(D3DVIEWPORT9);
        unsigned int* const c = reserve(OpSetViewport, 4u + bytes);
        
        std::memcpy(c + 1, a0, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetScissorRect)(CONST RECT* a0) override
    {
        if (!t_stream) { otherThread(); return m_real->SetScissorRect(a0); }
        const unsigned int bytes = sizeof(RECT);
        unsigned int* const c = reserve(OpSetScissorRect, 4u + bytes);
        
        std::memcpy(c + 1, a0, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetClipPlane)(DWORD a0, CONST float* a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetClipPlane(a0, a1); }
        const unsigned int bytes = 16u;
        unsigned int* const c = reserve(OpSetClipPlane, 8u + bytes);
        c[1] = a0;
        std::memcpy(c + 2, a1, bytes);
        return D3D_OK;
    }
    STDMETHOD(SetTransform)(D3DTRANSFORMSTATETYPE a0, CONST D3DMATRIX* a1) override
    {
        if (!t_stream) { otherThread(); return m_real->SetTransform(a0, a1); }
        const unsigned int bytes = sizeof(D3DMATRIX);
        unsigned int* const c = reserve(OpSetTransform, 8u + bytes);
        c[1] = static_cast<unsigned int>(a0);
        std::memcpy(c + 2, a1, bytes);
        return D3D_OK;
    }

    STDMETHOD(Clear)(DWORD count, CONST D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override
    {
        if (!t_stream) { otherThread(); return m_real->Clear(count, rects, flags, color, z, stencil); }
        unsigned int* const c = reserve(OpClear, 24u + count * static_cast<unsigned int>(sizeof(D3DRECT)));
        c[1] = count; c[2] = flags; c[3] = color; std::memcpy(c + 4, &z, 4); c[5] = stencil;
        if (count)
            std::memcpy(c + 6, rects, count * sizeof(D3DRECT));
        return D3D_OK;
    }
    STDMETHOD(BeginScene)() override
    {
        if (!t_stream) { otherThread(); return m_real->BeginScene(); }
        reserve(OpBeginScene, 4);
        return D3D_OK;
    }
    STDMETHOD(EndScene)() override
    {
        if (!t_stream) { otherThread(); return m_real->EndScene(); }
        reserve(OpEndScene, 4);
        return D3D_OK;
    }
    STDMETHOD(SetDepthStencilSurface)(IDirect3DSurface9* surface) override
    {
        m_depthStencil = surface;
        m_depthStencilKnown = true;
        if (!t_stream) { otherThread(); return m_real->SetDepthStencilSurface(surface); }
        reserve(OpSetDepthStencilSurface, 8)[1] = pack(surface);
        return D3D_OK;
    }
    STDMETHOD(GetDepthStencilSurface)(IDirect3DSurface9** surface) override
    {
        if (t_stream && m_depthStencilKnown)
        {
            *surface = m_depthStencil;
            if (!m_depthStencil)
                return D3DERR_NOTFOUND;
            m_depthStencil->AddRef();
            return D3D_OK;
        }
        syncFor("GetDepthStencilSurface");
        const HRESULT result = m_real->GetDepthStencilSurface(surface);
        m_depthStencil = SUCCEEDED(result) ? *surface : 0;
        m_depthStencilKnown = true;
        return result;
    }
    STDMETHOD(StretchRect)(IDirect3DSurface9* source, CONST RECT* from, IDirect3DSurface9* target, CONST RECT* to, D3DTEXTUREFILTERTYPE filter) override
    {
        if (!t_stream) { otherThread(); return m_real->StretchRect(source, from, target, to, filter); }
        unsigned int* const c = reserve(OpStretchRect, 4u * 6u + 2u * static_cast<unsigned int>(sizeof(RECT)));
        c[1] = pack(source); c[2] = pack(target); c[3] = static_cast<unsigned int>(filter); c[4] = from ? 1u : 0u; c[5] = to ? 1u : 0u;
        if (from) std::memcpy(c + 6, from, sizeof(RECT));
        if (to) std::memcpy(c + 10, to, sizeof(RECT));
        return D3D_OK;
    }
    STDMETHOD(DrawPrimitiveUP)(D3DPRIMITIVETYPE type, UINT count, CONST void* data, UINT stride) override
    {
        if (!t_stream) { otherThread(); return m_real->DrawPrimitiveUP(type, count, data, stride); }
        unsigned int vertices = 0;
        switch (type)
        {
        case D3DPT_POINTLIST:     vertices = count; break;
        case D3DPT_LINELIST:      vertices = count * 2u; break;
        case D3DPT_LINESTRIP:     vertices = count + 1u; break;
        case D3DPT_TRIANGLELIST:  vertices = count * 3u; break;
        default:                  vertices = count + 2u; break;
        }
        const unsigned int bytes = (vertices * stride + 3u) & ~3u;
        if (bytes > 64u * 1024u)
        {
            syncFor("DrawPrimitiveUP");
            return m_real->DrawPrimitiveUP(type, count, data, stride);
        }
        unsigned int* const c = reserve(OpDrawPrimitiveUP, 16u + bytes);
        c[1] = static_cast<unsigned int>(type); c[2] = count; c[3] = stride;
        std::memcpy(c + 4, data, vertices * stride);
        return D3D_OK;
    }
    STDMETHOD(Reset)(D3DPRESENT_PARAMETERS* parameters) override
    {
        syncFor("Reset");
        m_depthStencilKnown = false;
        return m_real->Reset(parameters);
    }

    // Everything else waits for the stream and goes straight to Direct3D.
    STDMETHOD_(HRESULT, TestCooperativeLevel)() override { syncFor("TestCooperativeLevel"); return m_real->TestCooperativeLevel(); }
    STDMETHOD_(UINT, GetAvailableTextureMem)() override { syncFor("GetAvailableTextureMem"); return m_real->GetAvailableTextureMem(); }
    STDMETHOD_(HRESULT, EvictManagedResources)() override { syncFor("EvictManagedResources"); return m_real->EvictManagedResources(); }
    STDMETHOD_(HRESULT, GetDirect3D)(IDirect3D9** a0) override { syncFor("GetDirect3D"); return m_real->GetDirect3D(a0); }
    STDMETHOD_(HRESULT, GetDeviceCaps)(D3DCAPS9* a0) override { syncFor("GetDeviceCaps"); return m_real->GetDeviceCaps(a0); }
    STDMETHOD_(HRESULT, GetDisplayMode)(UINT a0, D3DDISPLAYMODE* a1) override { syncFor("GetDisplayMode"); return m_real->GetDisplayMode(a0, a1); }
    STDMETHOD_(HRESULT, GetCreationParameters)(D3DDEVICE_CREATION_PARAMETERS * a0) override { syncFor("GetCreationParameters"); return m_real->GetCreationParameters(a0); }
    STDMETHOD_(HRESULT, SetCursorProperties)(UINT a0, UINT a1, IDirect3DSurface9* a2) override { syncFor("SetCursorProperties"); return m_real->SetCursorProperties(a0, a1, a2); }
    STDMETHOD_(void, SetCursorPosition)(int a0, int a1, DWORD a2) override { syncFor("SetCursorPosition"); m_real->SetCursorPosition(a0, a1, a2); }
    STDMETHOD_(BOOL, ShowCursor)(BOOL a0) override { syncFor("ShowCursor"); return m_real->ShowCursor(a0); }
    STDMETHOD_(HRESULT, CreateAdditionalSwapChain)(D3DPRESENT_PARAMETERS* a0, IDirect3DSwapChain9** a1) override { syncFor("CreateAdditionalSwapChain"); return m_real->CreateAdditionalSwapChain(a0, a1); }
    STDMETHOD_(HRESULT, GetSwapChain)(UINT a0, IDirect3DSwapChain9** a1) override { syncFor("GetSwapChain"); return m_real->GetSwapChain(a0, a1); }
    STDMETHOD_(UINT, GetNumberOfSwapChains)() override { syncFor("GetNumberOfSwapChains"); return m_real->GetNumberOfSwapChains(); }
    STDMETHOD_(HRESULT, Present)(CONST RECT* a0, CONST RECT* a1, HWND a2, CONST RGNDATA* a3) override { syncFor("Present"); return m_real->Present(a0, a1, a2, a3); }
    STDMETHOD_(HRESULT, GetBackBuffer)(UINT a0, UINT a1, D3DBACKBUFFER_TYPE a2, IDirect3DSurface9** a3) override { syncFor("GetBackBuffer"); return m_real->GetBackBuffer(a0, a1, a2, a3); }
    STDMETHOD_(HRESULT, GetRasterStatus)(UINT a0, D3DRASTER_STATUS* a1) override { syncFor("GetRasterStatus"); return m_real->GetRasterStatus(a0, a1); }
    STDMETHOD_(HRESULT, SetDialogBoxMode)(BOOL a0) override { syncFor("SetDialogBoxMode"); return m_real->SetDialogBoxMode(a0); }
    STDMETHOD_(void, SetGammaRamp)(UINT a0, DWORD a1, CONST D3DGAMMARAMP* a2) override { syncFor("SetGammaRamp"); m_real->SetGammaRamp(a0, a1, a2); }
    STDMETHOD_(void, GetGammaRamp)(UINT a0, D3DGAMMARAMP* a1) override { syncFor("GetGammaRamp"); m_real->GetGammaRamp(a0, a1); }
    STDMETHOD_(HRESULT, CreateTexture)(UINT a0, UINT a1, UINT a2, DWORD a3, D3DFORMAT a4, D3DPOOL a5, IDirect3DTexture9** a6, HANDLE* a7) override { syncFor("CreateTexture"); return m_real->CreateTexture(a0, a1, a2, a3, a4, a5, a6, a7); }
    STDMETHOD_(HRESULT, CreateVolumeTexture)(UINT a0, UINT a1, UINT a2, UINT a3, DWORD a4, D3DFORMAT a5, D3DPOOL a6, IDirect3DVolumeTexture9** a7, HANDLE* a8) override { syncFor("CreateVolumeTexture"); return m_real->CreateVolumeTexture(a0, a1, a2, a3, a4, a5, a6, a7, a8); }
    STDMETHOD_(HRESULT, CreateCubeTexture)(UINT a0, UINT a1, DWORD a2, D3DFORMAT a3, D3DPOOL a4, IDirect3DCubeTexture9** a5, HANDLE* a6) override { syncFor("CreateCubeTexture"); return m_real->CreateCubeTexture(a0, a1, a2, a3, a4, a5, a6); }
    STDMETHOD_(HRESULT, CreateVertexBuffer)(UINT a0, DWORD a1, DWORD a2, D3DPOOL a3, IDirect3DVertexBuffer9** a4, HANDLE* a5) override { syncFor("CreateVertexBuffer"); return m_real->CreateVertexBuffer(a0, a1, a2, a3, a4, a5); }
    STDMETHOD_(HRESULT, CreateIndexBuffer)(UINT a0, DWORD a1, D3DFORMAT a2, D3DPOOL a3, IDirect3DIndexBuffer9** a4, HANDLE* a5) override { syncFor("CreateIndexBuffer"); return m_real->CreateIndexBuffer(a0, a1, a2, a3, a4, a5); }
    STDMETHOD_(HRESULT, CreateRenderTarget)(UINT a0, UINT a1, D3DFORMAT a2, D3DMULTISAMPLE_TYPE a3, DWORD a4, BOOL a5, IDirect3DSurface9** a6, HANDLE* a7) override { syncFor("CreateRenderTarget"); return m_real->CreateRenderTarget(a0, a1, a2, a3, a4, a5, a6, a7); }
    STDMETHOD_(HRESULT, CreateDepthStencilSurface)(UINT a0, UINT a1, D3DFORMAT a2, D3DMULTISAMPLE_TYPE a3, DWORD a4, BOOL a5, IDirect3DSurface9** a6, HANDLE* a7) override { syncFor("CreateDepthStencilSurface"); return m_real->CreateDepthStencilSurface(a0, a1, a2, a3, a4, a5, a6, a7); }
    STDMETHOD_(HRESULT, UpdateSurface)(IDirect3DSurface9* a0, CONST RECT* a1, IDirect3DSurface9* a2, CONST POINT* a3) override { syncFor("UpdateSurface"); return m_real->UpdateSurface(a0, a1, a2, a3); }
    STDMETHOD_(HRESULT, UpdateTexture)(IDirect3DBaseTexture9* a0, IDirect3DBaseTexture9* a1) override { syncFor("UpdateTexture"); return m_real->UpdateTexture(a0, a1); }
    STDMETHOD_(HRESULT, GetRenderTargetData)(IDirect3DSurface9* a0, IDirect3DSurface9* a1) override { syncFor("GetRenderTargetData"); return m_real->GetRenderTargetData(a0, a1); }
    STDMETHOD_(HRESULT, GetFrontBufferData)(UINT a0, IDirect3DSurface9* a1) override { syncFor("GetFrontBufferData"); return m_real->GetFrontBufferData(a0, a1); }
    STDMETHOD_(HRESULT, ColorFill)(IDirect3DSurface9* a0, CONST RECT* a1, D3DCOLOR a2) override { syncFor("ColorFill"); return m_real->ColorFill(a0, a1, a2); }
    STDMETHOD_(HRESULT, CreateOffscreenPlainSurface)(UINT a0, UINT a1, D3DFORMAT a2, D3DPOOL a3, IDirect3DSurface9** a4, HANDLE* a5) override { syncFor("CreateOffscreenPlainSurface"); return m_real->CreateOffscreenPlainSurface(a0, a1, a2, a3, a4, a5); }
    STDMETHOD_(HRESULT, GetRenderTarget)(DWORD a0, IDirect3DSurface9** a1) override { syncFor("GetRenderTarget"); return m_real->GetRenderTarget(a0, a1); }
    STDMETHOD_(HRESULT, GetTransform)(D3DTRANSFORMSTATETYPE a0, D3DMATRIX* a1) override { syncFor("GetTransform"); return m_real->GetTransform(a0, a1); }
    STDMETHOD_(HRESULT, MultiplyTransform)(D3DTRANSFORMSTATETYPE a0, CONST D3DMATRIX* a1) override { syncFor("MultiplyTransform"); return m_real->MultiplyTransform(a0, a1); }
    STDMETHOD_(HRESULT, GetViewport)(D3DVIEWPORT9* a0) override { syncFor("GetViewport"); return m_real->GetViewport(a0); }
    STDMETHOD_(HRESULT, SetMaterial)(CONST D3DMATERIAL9* a0) override { syncFor("SetMaterial"); return m_real->SetMaterial(a0); }
    STDMETHOD_(HRESULT, GetMaterial)(D3DMATERIAL9* a0) override { syncFor("GetMaterial"); return m_real->GetMaterial(a0); }
    STDMETHOD_(HRESULT, SetLight)(DWORD a0, CONST D3DLIGHT9* a1) override { syncFor("SetLight"); return m_real->SetLight(a0, a1); }
    STDMETHOD_(HRESULT, GetLight)(DWORD a0, D3DLIGHT9* a1) override { syncFor("GetLight"); return m_real->GetLight(a0, a1); }
    STDMETHOD_(HRESULT, LightEnable)(DWORD a0, BOOL a1) override { syncFor("LightEnable"); return m_real->LightEnable(a0, a1); }
    STDMETHOD_(HRESULT, GetLightEnable)(DWORD a0, BOOL* a1) override { syncFor("GetLightEnable"); return m_real->GetLightEnable(a0, a1); }
    STDMETHOD_(HRESULT, GetClipPlane)(DWORD a0, float* a1) override { syncFor("GetClipPlane"); return m_real->GetClipPlane(a0, a1); }
    STDMETHOD_(HRESULT, GetRenderState)(D3DRENDERSTATETYPE a0, DWORD* a1) override { syncFor("GetRenderState"); return m_real->GetRenderState(a0, a1); }
    STDMETHOD_(HRESULT, CreateStateBlock)(D3DSTATEBLOCKTYPE a0, IDirect3DStateBlock9** a1) override { syncFor("CreateStateBlock"); return m_real->CreateStateBlock(a0, a1); }
    STDMETHOD_(HRESULT, BeginStateBlock)() override { syncFor("BeginStateBlock"); return m_real->BeginStateBlock(); }
    STDMETHOD_(HRESULT, EndStateBlock)(IDirect3DStateBlock9** a0) override { syncFor("EndStateBlock"); return m_real->EndStateBlock(a0); }
    STDMETHOD_(HRESULT, SetClipStatus)(CONST D3DCLIPSTATUS9* a0) override { syncFor("SetClipStatus"); return m_real->SetClipStatus(a0); }
    STDMETHOD_(HRESULT, GetClipStatus)(D3DCLIPSTATUS9* a0) override { syncFor("GetClipStatus"); return m_real->GetClipStatus(a0); }
    STDMETHOD_(HRESULT, GetTexture)(DWORD a0, IDirect3DBaseTexture9** a1) override { syncFor("GetTexture"); return m_real->GetTexture(a0, a1); }
    STDMETHOD_(HRESULT, GetTextureStageState)(DWORD a0, D3DTEXTURESTAGESTATETYPE a1, DWORD* a2) override { syncFor("GetTextureStageState"); return m_real->GetTextureStageState(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetSamplerState)(DWORD a0, D3DSAMPLERSTATETYPE a1, DWORD* a2) override { syncFor("GetSamplerState"); return m_real->GetSamplerState(a0, a1, a2); }
    STDMETHOD_(HRESULT, ValidateDevice)(DWORD* a0) override { syncFor("ValidateDevice"); return m_real->ValidateDevice(a0); }
    STDMETHOD_(HRESULT, SetPaletteEntries)(UINT a0, CONST PALETTEENTRY* a1) override { syncFor("SetPaletteEntries"); return m_real->SetPaletteEntries(a0, a1); }
    STDMETHOD_(HRESULT, GetPaletteEntries)(UINT a0, PALETTEENTRY* a1) override { syncFor("GetPaletteEntries"); return m_real->GetPaletteEntries(a0, a1); }
    STDMETHOD_(HRESULT, SetCurrentTexturePalette)(UINT a0) override { syncFor("SetCurrentTexturePalette"); return m_real->SetCurrentTexturePalette(a0); }
    STDMETHOD_(HRESULT, GetCurrentTexturePalette)(UINT * a0) override { syncFor("GetCurrentTexturePalette"); return m_real->GetCurrentTexturePalette(a0); }
    STDMETHOD_(HRESULT, GetScissorRect)(RECT* a0) override { syncFor("GetScissorRect"); return m_real->GetScissorRect(a0); }
    STDMETHOD_(HRESULT, SetSoftwareVertexProcessing)(BOOL a0) override { syncFor("SetSoftwareVertexProcessing"); return m_real->SetSoftwareVertexProcessing(a0); }
    STDMETHOD_(BOOL, GetSoftwareVertexProcessing)() override { syncFor("GetSoftwareVertexProcessing"); return m_real->GetSoftwareVertexProcessing(); }
    STDMETHOD_(HRESULT, SetNPatchMode)(float a0) override { syncFor("SetNPatchMode"); return m_real->SetNPatchMode(a0); }
    STDMETHOD_(float, GetNPatchMode)() override { syncFor("GetNPatchMode"); return m_real->GetNPatchMode(); }
    STDMETHOD_(HRESULT, DrawIndexedPrimitiveUP)(D3DPRIMITIVETYPE a0, UINT a1, UINT a2, UINT a3, CONST void* a4, D3DFORMAT a5, CONST void* a6, UINT a7) override { syncFor("DrawIndexedPrimitiveUP"); return m_real->DrawIndexedPrimitiveUP(a0, a1, a2, a3, a4, a5, a6, a7); }
    STDMETHOD_(HRESULT, ProcessVertices)(UINT a0, UINT a1, UINT a2, IDirect3DVertexBuffer9* a3, IDirect3DVertexDeclaration9* a4, DWORD a5) override { syncFor("ProcessVertices"); return m_real->ProcessVertices(a0, a1, a2, a3, a4, a5); }
    STDMETHOD_(HRESULT, CreateVertexDeclaration)(CONST D3DVERTEXELEMENT9* a0, IDirect3DVertexDeclaration9** a1) override { syncFor("CreateVertexDeclaration"); return m_real->CreateVertexDeclaration(a0, a1); }
    STDMETHOD_(HRESULT, GetVertexDeclaration)(IDirect3DVertexDeclaration9** a0) override { syncFor("GetVertexDeclaration"); return m_real->GetVertexDeclaration(a0); }
    STDMETHOD_(HRESULT, GetFVF)(DWORD* a0) override { syncFor("GetFVF"); return m_real->GetFVF(a0); }
    STDMETHOD_(HRESULT, CreateVertexShader)(CONST DWORD* a0, IDirect3DVertexShader9** a1) override { syncFor("CreateVertexShader"); return m_real->CreateVertexShader(a0, a1); }
    STDMETHOD_(HRESULT, GetVertexShader)(IDirect3DVertexShader9** a0) override { syncFor("GetVertexShader"); return m_real->GetVertexShader(a0); }
    STDMETHOD_(HRESULT, GetVertexShaderConstantF)(UINT a0, float* a1, UINT a2) override { syncFor("GetVertexShaderConstantF"); return m_real->GetVertexShaderConstantF(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetVertexShaderConstantI)(UINT a0, int* a1, UINT a2) override { syncFor("GetVertexShaderConstantI"); return m_real->GetVertexShaderConstantI(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetVertexShaderConstantB)(UINT a0, BOOL* a1, UINT a2) override { syncFor("GetVertexShaderConstantB"); return m_real->GetVertexShaderConstantB(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetStreamSource)(UINT a0, IDirect3DVertexBuffer9** a1, UINT* a2, UINT* a3) override { syncFor("GetStreamSource"); return m_real->GetStreamSource(a0, a1, a2, a3); }
    STDMETHOD_(HRESULT, GetStreamSourceFreq)(UINT a0, UINT* a1) override { syncFor("GetStreamSourceFreq"); return m_real->GetStreamSourceFreq(a0, a1); }
    STDMETHOD_(HRESULT, GetIndices)(IDirect3DIndexBuffer9** a0) override { syncFor("GetIndices"); return m_real->GetIndices(a0); }
    STDMETHOD_(HRESULT, CreatePixelShader)(CONST DWORD* a0, IDirect3DPixelShader9** a1) override { syncFor("CreatePixelShader"); return m_real->CreatePixelShader(a0, a1); }
    STDMETHOD_(HRESULT, GetPixelShader)(IDirect3DPixelShader9** a0) override { syncFor("GetPixelShader"); return m_real->GetPixelShader(a0); }
    STDMETHOD_(HRESULT, GetPixelShaderConstantF)(UINT a0, float* a1, UINT a2) override { syncFor("GetPixelShaderConstantF"); return m_real->GetPixelShaderConstantF(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetPixelShaderConstantI)(UINT a0, int* a1, UINT a2) override { syncFor("GetPixelShaderConstantI"); return m_real->GetPixelShaderConstantI(a0, a1, a2); }
    STDMETHOD_(HRESULT, GetPixelShaderConstantB)(UINT a0, BOOL* a1, UINT a2) override { syncFor("GetPixelShaderConstantB"); return m_real->GetPixelShaderConstantB(a0, a1, a2); }
    STDMETHOD_(HRESULT, DrawRectPatch)(UINT a0, CONST float* a1, CONST D3DRECTPATCH_INFO* a2) override { syncFor("DrawRectPatch"); return m_real->DrawRectPatch(a0, a1, a2); }
    STDMETHOD_(HRESULT, DrawTriPatch)(UINT a0, CONST float* a1, CONST D3DTRIPATCH_INFO* a2) override { syncFor("DrawTriPatch"); return m_real->DrawTriPatch(a0, a1, a2); }
    STDMETHOD_(HRESULT, DeletePatch)(UINT a0) override { syncFor("DeletePatch"); return m_real->DeletePatch(a0); }
    STDMETHOD_(HRESULT, CreateQuery)(D3DQUERYTYPE a0, IDirect3DQuery9** a1) override { syncFor("CreateQuery"); return m_real->CreateQuery(a0, a1); }

    // Device thread: makes the calls from `at` up to `end`.
    void run(unsigned int at, unsigned int end)
    {
        unsigned int done = at;
        while (at != end)
        {
            const unsigned int* const c = reinterpret_cast<const unsigned int*>(g_ring + (at & (kRingBytes - 1u)));
            switch (c[0] & 0xFFu)
            {
        case OpSetRenderState: m_real->SetRenderState(static_cast<D3DRENDERSTATETYPE>(c[1]), static_cast<DWORD>(c[2])); break;
        case OpSetSamplerState: m_real->SetSamplerState(static_cast<DWORD>(c[1]), static_cast<D3DSAMPLERSTATETYPE>(c[2]), static_cast<DWORD>(c[3])); break;
        case OpSetTextureStageState: m_real->SetTextureStageState(static_cast<DWORD>(c[1]), static_cast<D3DTEXTURESTAGESTATETYPE>(c[2]), static_cast<DWORD>(c[3])); break;
        case OpSetTexture: m_real->SetTexture(static_cast<DWORD>(c[1]), unpack<IDirect3DBaseTexture9>(c[2])); break;
        case OpSetStreamSource: m_real->SetStreamSource(static_cast<UINT>(c[1]), unpack<IDirect3DVertexBuffer9>(c[2]), static_cast<UINT>(c[3]), static_cast<UINT>(c[4])); break;
        case OpSetStreamSourceFreq: m_real->SetStreamSourceFreq(static_cast<UINT>(c[1]), static_cast<UINT>(c[2])); break;
        case OpSetIndices: m_real->SetIndices(unpack<IDirect3DIndexBuffer9>(c[1])); break;
        case OpSetVertexDeclaration: m_real->SetVertexDeclaration(unpack<IDirect3DVertexDeclaration9>(c[1])); break;
        case OpSetFVF: m_real->SetFVF(static_cast<DWORD>(c[1])); break;
        case OpSetVertexShader: m_real->SetVertexShader(unpack<IDirect3DVertexShader9>(c[1])); break;
        case OpSetPixelShader: m_real->SetPixelShader(unpack<IDirect3DPixelShader9>(c[1])); break;
        case OpDrawPrimitive: m_real->DrawPrimitive(static_cast<D3DPRIMITIVETYPE>(c[1]), static_cast<UINT>(c[2]), static_cast<UINT>(c[3])); break;
        case OpDrawIndexedPrimitive: m_real->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(c[1]), static_cast<INT>(c[2]), static_cast<UINT>(c[3]), static_cast<UINT>(c[4]), static_cast<UINT>(c[5]), static_cast<UINT>(c[6])); break;
        case OpSetRenderTarget: m_real->SetRenderTarget(static_cast<DWORD>(c[1]), unpack<IDirect3DSurface9>(c[2])); break;
        case OpSetVertexShaderConstantF: m_real->SetVertexShaderConstantF(c[1], reinterpret_cast<const float*>(c + 3), c[2]); break;
        case OpSetVertexShaderConstantI: m_real->SetVertexShaderConstantI(c[1], reinterpret_cast<const int*>(c + 3), c[2]); break;
        case OpSetVertexShaderConstantB: m_real->SetVertexShaderConstantB(c[1], reinterpret_cast<const BOOL*>(c + 3), c[2]); break;
        case OpSetPixelShaderConstantF: m_real->SetPixelShaderConstantF(c[1], reinterpret_cast<const float*>(c + 3), c[2]); break;
        case OpSetPixelShaderConstantI: m_real->SetPixelShaderConstantI(c[1], reinterpret_cast<const int*>(c + 3), c[2]); break;
        case OpSetPixelShaderConstantB: m_real->SetPixelShaderConstantB(c[1], reinterpret_cast<const BOOL*>(c + 3), c[2]); break;
        case OpSetViewport: m_real->SetViewport(reinterpret_cast<const D3DVIEWPORT9*>(c + 1)); break;
        case OpSetScissorRect: m_real->SetScissorRect(reinterpret_cast<const RECT*>(c + 1)); break;
        case OpSetClipPlane: m_real->SetClipPlane(c[1], reinterpret_cast<const float*>(c + 2)); break;
        case OpSetTransform: m_real->SetTransform(static_cast<D3DTRANSFORMSTATETYPE>(c[1]), reinterpret_cast<const D3DMATRIX*>(c + 2)); break;
            case OpClear:
            {
                float z;
                std::memcpy(&z, c + 4, 4);
                m_real->Clear(c[1], c[1] ? reinterpret_cast<const D3DRECT*>(c + 6) : 0, c[2], c[3], z, c[5]);
                break;
            }
            case OpBeginScene: if (FAILED(m_real->BeginScene())) g_failed.fetch_add(1); break;
            case OpEndScene: if (FAILED(m_real->EndScene())) g_failed.fetch_add(1); break;
            case OpSetDepthStencilSurface: m_real->SetDepthStencilSurface(unpack<IDirect3DSurface9>(c[1])); break;
            case OpStretchRect:
                m_real->StretchRect(unpack<IDirect3DSurface9>(c[1]), c[4] ? reinterpret_cast<const RECT*>(c + 6) : 0,
                                    unpack<IDirect3DSurface9>(c[2]), c[5] ? reinterpret_cast<const RECT*>(c + 10) : 0,
                                    static_cast<D3DTEXTUREFILTERTYPE>(c[3]));
                break;
            case OpDrawPrimitiveUP: m_real->DrawPrimitiveUP(static_cast<D3DPRIMITIVETYPE>(c[1]), c[2], c + 4, c[3]); break;
            case OpBuffer:      // index, buffer, data, offset, lock bytes, copy bytes, flags
            {
                void* target = 0;
                if (c[1])
                {
                    IDirect3DIndexBuffer9* const buffer = unpack<IDirect3DIndexBuffer9>(c[2]);
                    if (SUCCEEDED(buffer->Lock(c[4], c[5], &target, c[7])) && target)
                    {
                        std::memcpy(target, unpack<const void>(c[3]), c[6]);
                        buffer->Unlock();
                    }
                    else
                        g_failed.fetch_add(1);
                }
                else
                {
                    IDirect3DVertexBuffer9* const buffer = unpack<IDirect3DVertexBuffer9>(c[2]);
                    if (SUCCEEDED(buffer->Lock(c[4], c[5], &target, c[7])) && target)
                    {
                        std::memcpy(target, unpack<const void>(c[3]), c[6]);
                        buffer->Unlock();
                    }
                    else
                        g_failed.fetch_add(1);
                }
                break;
            }
            case OpQueryIssue: unpack<IDirect3DQuery9>(c[1])->Issue(c[2]); break;
            case OpQueryPoll:
            {
                QueryMail& mail = g_mail[c[1]];
                unsigned long value = 0;
                const HRESULT result = mail.query->GetData(c[2] ? &value : 0, c[2], c[3]);
                mail.value = value;
                mail.state.store(result == D3D_OK ? 2 : 0, std::memory_order_release);
                break;
            }
            case OpFpu: ::dice::hfe::mt::applyFpuControl(c[1], ::dice::hfe::mt::state().fpuMask.load()); break;
            default: break;     // OpSkip
            }
            at += c[0] >> 8;
            if (at - done > 64u * 1024u)
                g_read.store(done = at, std::memory_order_release);
        }
        g_read.store(end, std::memory_order_release);
    }
};

StreamDevice* g_device = 0;

void deviceThread()
{
    ::dice::hfe::mt::enterEngineThread("bf2-device");
    unsigned int at = g_read.load();
    long long idleSince = 0;
    for (;;)
    {
        const unsigned int end = g_written.load(std::memory_order_acquire);
        if (end != at)
        {
            const long long start = ::dice::hfe::mt::nowNs();
            g_device->run(at, end);
            at = end;
            g_busyNs.fetch_add(::dice::hfe::mt::nowNs() - start, std::memory_order_relaxed);
            idleSince = 0;
            continue;
        }
        if (g_quit.load())
            return;
        for (unsigned int i = 0; i < 16u && g_written.load(std::memory_order_relaxed) == at; ++i)
            ::dice::hfe::mt::cpuRelax();
        if (g_active.load(std::memory_order_relaxed))
        {
            idleSince = 0;
            continue;
        }
        // Between two frames. A sleeping thread needs 50 to 100 us to wake, so look for a while first.
        const long long now = ::dice::hfe::mt::nowNs();
        if (!idleSince)
            idleSince = now;
        if (now - idleSince < 1000000)
            continue;
        std::unique_lock<std::mutex> lock(g_mutex);
        g_sleeping.store(true);
        g_condition.wait_for(lock, std::chrono::milliseconds(50), [at]() { return g_active.load() || g_quit.load() || g_written.load() != at; });
        g_sleeping.store(false);
        idleSince = 0;
    }
}

void wakeDeviceThread()
{
    if (g_sleeping.load())
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_condition.notify_all();
    }
}

void report()       // [TEMP]
{
    if (++g_count.frames < 2000)
        return;
    const double f = static_cast<double>(g_count.frames);
    char names[400] = "";
    std::size_t used = 0;
    for (SyncName& n : g_syncNames)
        if (n.name && n.count && used < sizeof(names) - 60u)
        {
            used += static_cast<std::size_t>(std::snprintf(names + used, sizeof(names) - used, " %s %.2f", n.name, n.count / f));
            n.count = 0;
        }
    ::renddx9abi::logf("[deviceStream] per frame: calls %.0f, KB %.0f, device thread %.3f ms, wait at end %.3f ms, syncs %.2f (%.3f ms:%s), ring full %.3f ms, locks %.1f (%.0f KB); failed %u, device calls from other threads meanwhile %u",
        g_count.commands / f, g_count.bytes / f / 1024.0, g_busyNs.exchange(0) / f / 1e6, g_count.endNs / f / 1e6, g_count.syncs / f, g_count.syncNs / f / 1e6, names,
        g_count.fullNs / f / 1e6, g_count.locks / f, g_count.lockBytes / f / 1024.0, g_failed.load(), g_otherThread.load());
    g_count = Counters();
}

void* streamLock(void* buffer, bool index, unsigned int offset, unsigned int lockBytes, unsigned int copyBytes, unsigned int flags)
{
    if (!t_stream)
    {
        otherThread();
        return 0;
    }
    if (!(flags & (D3DLOCK_DISCARD | D3DLOCK_NOOVERWRITE)) || (flags & D3DLOCK_READONLY) || g_openLockCount == 8u || copyBytes > kArenaBytes)
    {
        syncFor(index ? "index buffer lock" : "vertex buffer lock");
        return 0;
    }
    const unsigned int bytes = (copyBytes + 15u) & ~15u;
    if (g_arenaUsed + bytes > kArenaBytes)
    {
        syncFor("arena full");
        if (g_openLockCount)
            return 0;
        g_arenaUsed = 0;
    }
    OpenLock& lock = g_openLocks[g_openLockCount++];
    lock.buffer = buffer;
    lock.data = g_arena + g_arenaUsed;
    lock.offset = offset;
    lock.lockBytes = lockBytes;
    lock.copyBytes = copyBytes;
    lock.flags = flags;
    lock.index = index;
    g_arenaUsed += bytes;
    ++g_count.locks;
    g_count.lockBytes += copyBytes;
    return lock.data;
}

} // anonymous namespace

IDirect3DDevice9* deviceStreamWrap(IDirect3DDevice9* device)
{
    if (!device || sizeof(void*) != 4u)         // the ring holds pointers in one word
        return device;
    if (!g_device)
        g_device = new StreamDevice;
    g_device->m_real = device;
    g_device->m_depthStencil = 0;
    g_device->m_depthStencilKnown = false;
    return g_device;
}

bool deviceStreamBegin()
{
    if (!g_device || t_stream || !::dice::hfe::mt::value(::dice::hfe::mt::DeviceThread))
        return false;
    if (!g_thread)
    {
        g_ring = new unsigned char[kRingBytes];
        g_arena = new unsigned char[kArenaBytes];
        g_quit.store(false);
        g_thread = new std::thread(&deviceThread);
    }
    g_arenaUsed = 0;
    g_openLockCount = 0;
    g_active.store(true);
    wakeDeviceThread();
    t_stream = true;
#if defined(_WIN32) && defined(_M_IX86)
    static unsigned int s_word = 0;             // the engine changes the control word; Direct3D runs with that of the draw thread
    const unsigned int word = ::dice::hfe::mt::currentFpuControl();
    if (word != s_word)
        reserve(OpFpu, 8)[1] = s_word = word;
#endif
    g_count.bytes -= g_write;
    return true;
}

void deviceStreamEnd()
{
    if (!t_stream)
        return;
    g_count.bytes += g_write;
    const long long start = ::dice::hfe::mt::nowNs();
    waitEmpty();
    t_stream = false;
    g_active.store(false);
    g_count.endNs += ::dice::hfe::mt::nowNs() - start;
    report();
}

void deviceStreamSync()
{
    if (t_stream)
        syncFor("direct resource work");
}

void deviceStreamShutdown()
{
    if (!g_thread)
        return;
#if defined(_WIN32)
    if (::WaitForSingleObject(g_thread->native_handle(), 0) == WAIT_OBJECT_0)       // process exit: the loader has ended it
    {
        g_thread->detach();
        g_thread = 0;
        return;
    }
#endif
    g_quit.store(true);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_condition.notify_all();
    }
    g_thread->join();
    delete g_thread;
    g_thread = 0;
    delete[] g_ring;
    delete[] g_arena;
    g_ring = g_arena = 0;
}

void* deviceStreamLock(IDirect3DVertexBuffer9* buffer, unsigned int offset, unsigned int lockBytes, unsigned int copyBytes, unsigned int flags)
{
    return streamLock(buffer, false, offset, lockBytes, copyBytes, flags);
}

void* deviceStreamLock(IDirect3DIndexBuffer9* buffer, unsigned int offset, unsigned int lockBytes, unsigned int copyBytes, unsigned int flags)
{
    return streamLock(buffer, true, offset, lockBytes, copyBytes, flags);
}

bool deviceStreamUnlock(void* buffer)
{
    if (!t_stream)
        return false;
    for (unsigned int i = g_openLockCount; i-- != 0u;)
    {
        const OpenLock lock = g_openLocks[i];
        if (lock.buffer != buffer)
            continue;
        for (unsigned int k = i + 1u; k < g_openLockCount; ++k)
            g_openLocks[k - 1u] = g_openLocks[k];
        --g_openLockCount;
        unsigned int* const c = reserve(OpBuffer, 32);
        c[1] = lock.index ? 1u : 0u; c[2] = pack(buffer); c[3] = pack(lock.data); c[4] = lock.offset;
        c[5] = lock.lockBytes; c[6] = lock.copyBytes; c[7] = lock.flags;
        return true;
    }
    syncFor("buffer unlock");
    return false;
}

long deviceQueryIssue(IDirect3DQuery9* query, unsigned long flags)
{
    if (!t_stream)
        return query->Issue(flags);
    unsigned int* const c = reserve(OpQueryIssue, 12);
    c[1] = pack(query); c[2] = flags;
    return S_OK;
}

long deviceQueryGetData(IDirect3DQuery9* query, void* data, unsigned long size, unsigned long flags)
{
    if (!t_stream)
        return query->GetData(data, size, flags);
    QueryMail* mail = 0;
    for (QueryMail& m : g_mail)
        if (m.query == query) { mail = &m; break; }
    if (!mail)
        for (QueryMail& m : g_mail)
            if (!m.query || m.state.load(std::memory_order_acquire) != 1) { mail = &m; m.query = query; m.state.store(0); break; }
    if (!mail || size > sizeof(mail->value))
    {
        syncFor("query");
        return query->GetData(data, size, flags);
    }
    const int state = mail->state.load(std::memory_order_acquire);
    if (state == 2)
    {
        if (size)
            std::memcpy(data, &mail->value, size);
        mail->state.store(0, std::memory_order_relaxed);
        return D3D_OK;
    }
    if (state == 0)
    {
        mail->state.store(1, std::memory_order_relaxed);
        unsigned int* const c = reserve(OpQueryPoll, 16);
        c[1] = static_cast<unsigned int>(mail - g_mail); c[2] = size; c[3] = flags;
    }
    publish();
    return S_FALSE;
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
