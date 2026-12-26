#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// Named mesh render queues and shared per-frame draw statistics.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/ThunkAbi.h"
#include "AtomicRef.h"      // render 4: locked reference counts
#include "ObjectPassJobs.h" // openbf2.mt.objectJobs
#include "DrawList.h"       // openbf2.mt.terrainList
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/ModuleCommon.h"
#include "../../RendDX9Abi/BfMemory.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"
#include "RendDX9Base.h"
#include "Texture.h"
#include "QueueProfiler.h"
#if defined(BF2_GFX_DX11)
#include "EnhancedTiming.h"
#include "../Platform/Gfx11/SectionCounters.h"   // [TEMP] BF2_STAGETIMES per-section counts
#include "../Platform/Gfx11/rhi/SlowFrame.h"   // BF2_DX_SLOWFRAME: the sections of drawStage
#include "../Platform/Gfx11/Switch.h"   // setDrawLabel ([TEMP] BF2_DX_DRAWSTATS)
#endif
#include "Ra/RaDirect.h"
#include "Ra/RaShader.h"
#include "../RendMisc/IRenderer.h"
#include "../GeomMisc/DebugMeshCommon.h"   // geom::debugmesh::equalVector, PE 0x10037DC0
#include "../Geom/MeshTemplate.h"           // geom::RaMaterialParameters, openbf2.mt.packetMaterials
#include "../Platform/X87Compat.h"         // [CHOSEN, not recovered] x87 conversion results
#include "../Core/StringUtil.h"             // formatString (PE 0x10074AB0), the profiler reports

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <set>
#include <limits>
#include <map>
#include <unordered_map>   // [CHOSEN, not recovered] Q2: packet bookkeeping lookups (lookup only, order never used)
#include <unordered_set>
#include <memory>
#include <mutex>
#include <atomic>
#include <stdexcept>
#include <thread>
#include <stddef.h>
#include <stdlib.h>
#include "DrawListContexts.h"   // Q2: playList, playListWait
#if !defined(_WIN32)
#include <strings.h>
#endif
#include <new>
#include "../Core/PerfCache.h"
#include "../Geom/MeshDetail.h"     // openbf2.gfx.autoLod [CHOSEN, not recovered]
#include "../Core/Mt/MtSwitches.h"   // openbf2.mt.packet
#include "../Core/Mt/MtThread.h"     // cpuRelax
#include "../Core/Mt/JobPool.h"      // openbf2.mt.objectJobs
#include "../Core/Mt/RenderThread.h"   // shutdown before the image unloads

namespace dice {
namespace hfe {
namespace geom { void terrainStatsTake(unsigned long long& patches, unsigned long long& ranges); }   // Geom/QuadPatch.cpp
namespace dx9rend {

// dword_1023E408 / dword_1023DE08 / dword_1023DDBC / dword_1023F3D8.
// The last pointer owns the post-production mode selector, constructed in BF2Render.cpp.
// RendDX9Init.cpp, dword_1023B970 - declared per-TU here exactly as the Geom files declare it; the
// queue add reaches the Renderer's +0x6C statistics slot through it.
extern void* g_rendererBase;

void* g_renderQueues       = 0;

// BF2Render.cpp - the renderer's +0xAC, declared per-TU as Geom/StaticMesh.cpp declares it.
bool rendererIsExpansionPack();
void* g_renderEntryPool      = 0;
// [CHOSEN, not recovered] render 6 (frame ring), row 2: every per-frame structure the game thread fills and the render thread drains
// exists twice. A thread works on one side: the game thread on the side of the frame it builds, the render thread on the side of the frame
// it draws, set from the posted call. Off (side 0 everywhere) for every other mode, so the retail single-sided behaviour stays.
void* g_renderEntryPoolSide1 = 0;
// openbf2.mt.lensRing: the lens of a PiP scope is a second view of the frame. Its queues, pools and packets are the sides 2 and 3
// (the ring side of the frame plus 2).
void* g_renderEntryPoolLens[2] = { 0, 0 };
thread_local unsigned int t_ringSide = 0;
thread_local int t_ringArena = -1;
thread_local bool t_drawWorker = false;   // Q2: a drawing context worker is playing: QueueProfiler::begin/end do nothing
inline void* renderEntryPoolOf(unsigned int view)
{
    void* const pool = view == 0 ? 0 : view == 1 ? g_renderEntryPoolSide1 : g_renderEntryPoolLens[view - 2];
    return pool ? pool : g_renderEntryPool;
}
void* g_raShaderConstants  = 0;
void* g_renderTargetSystem = 0;

// The material-cap defaults sub_1004A270 seeds (dword_1023EE18/1023EEB8/1023ED3C/1023ED40/
// 1023ED44/1023ED48). The gate is DeviceCaps query 14 (D3DDECLTYPE_DEC3N -> D3DDTCAPS_DEC3N 0x80,
// sub_100013A0 / sub_100011D0 vs caps +0xEC). raDeclarationBuilderConstruct makes that test and
// overwrites these initial values during renderer initialization; they start in the supported arm's
// values here. [CHOSEN, not recovered]
unsigned int g_materialCapA        = 14;      // dword_1023EE18
unsigned int g_materialCapB        = 14;      // dword_1023EEB8
float        g_materialCapScale    = 1.0f;    // dword_1023ED3C
float        g_materialCapBias     = 0.0f;    // dword_1023ED40
float        g_materialCapC        = 0.0f;    // dword_1023ED44; writer seeds 0x38000100
float        g_materialCapD        = 0.0f;    // dword_1023ED48

namespace {


// RaShaderConstants - 0xAFC bytes, wrapper sub_1003ACA0 and ctor sub_10038BF0.

// This is deliberately an explicit PE-layout carrier.  The object is a collection of small
// polymorphic constant records rather than a C++ aggregate suitable for a modern compiler: each
// record's first dword points at one of eight tiny binder tables and the five texture records at
// +0x268..+0x288 own raw IDirect3DBaseTexture9 references.  Keeping the carrier as dwords also
// preserves the large +0x4CC..+0xACB span that the shipped constructor intentionally leaves alone.

// [CHOSEN, not recovered] (issue #7) The x64 block keeps the retail word order but gives every word
// that holds a pointer an 8-byte, 8-aligned slot; every other word keeps its 4 bytes. A record is
// therefore {vptr; payload at self + sizeof(void*)} on both builds and its value words stay
// contiguous. kRaConstantLayout maps each retail word onto its native byte offset; on x86 the
// mapping is the identity and the block is the retail dword carrier. Every access below names the
// retail offset and goes through raBytes / raField / raSpan.

const unsigned int kRaConstantWords     = 0xAFC / 4;
const unsigned int kRaPointerSize       = sizeof(void*);
const unsigned int kRaTextureArrayWord  = 0x2C8 / 4;   // the 128 IDirect3DBaseTexture9* the
const unsigned int kRaTextureArrayCount = 128;         // destructor releases (words 178..305)

// The other retail words that hold a pointer, as the constructor, the destructor and the binders
// use them.
constexpr unsigned short kRaPointerWords[] =
{
    0, 1,           // +0x000 DeviceLostResetListener vptr, +0x004 &g_raConstantOffsets
    3, 4, 5,        // +0x00C the buffer the destructor frees, and the two words it zeroes with it
    34,             // +0x088 the device
    38, 39, 40,     // +0x098..+0x0A0 the three IUnknown references the destructor releases
    // every record's binder-table pointer
    23, 36, 41, 46, 51, 56, 61, 66, 70, 74, 77, 79, 84, 89, 91, 93, 95, 97, 102, 104, 106, 108,
    110, 112, 117, 119, 121, 123, 125, 129, 132, 136, 139, 143, 146, 150, 152, 154, 156, 158, 160,
    162, 164, 169, 174, 176,
    // the texture records' payloads: EngineTexture* and IDirect3DBaseTexture9*
    78, 105, 107, 109, 175, 177, 155, 157, 159, 161, 163,
    // the transformed-Vec3 records' source record and transform function
    130, 131, 137, 138, 144, 145
};

// The native byte offset of every retail word and whether it holds a pointer. A pointer word
// starts on a pointer boundary and takes sizeof(void*) bytes; every other word takes 4.
struct RaConstantLayout
{
    unsigned short offset[kRaConstantWords];
    bool           pointer[kRaConstantWords];
    unsigned int   size;

    constexpr RaConstantLayout() : offset(), pointer(), size(0)
    {
        for (unsigned int i = 0; i != sizeof(kRaPointerWords) / sizeof(kRaPointerWords[0]); ++i)
            pointer[kRaPointerWords[i]] = true;
        for (unsigned int i = 0; i != kRaTextureArrayCount; ++i)
            pointer[kRaTextureArrayWord + i] = true;

        unsigned int at = 0;
        for (unsigned int word = 0; word != kRaConstantWords; ++word)
        {
            if (pointer[word])
                at = (at + kRaPointerSize - 1u) & ~(kRaPointerSize - 1u);
            offset[word] = static_cast<unsigned short>(at);
            at += pointer[word] ? kRaPointerSize : 4u;
        }
        size = (at + kRaPointerSize - 1u) & ~(kRaPointerSize - 1u);
    }
};

constexpr RaConstantLayout kRaConstantLayout;

constexpr bool raLayoutIsRetail()
{
    for (unsigned int word = 0; word != kRaConstantWords; ++word)
        if (kRaConstantLayout.offset[word] != word * 4u)
            return false;
    return kRaConstantLayout.size == 0xAFC;
}

#if defined(_M_IX86)
static_assert(raLayoutIsRetail(), "the x86 block is the retail dword carrier");
#endif
static_assert(kRaConstantLayout.size == Ra::kRaShaderConstantsSize,
              "Ra/RaShader.h publishes the block size in-place storage provides");

struct RaShaderConstants
{
#if defined(_M_IX86)
    unsigned int words[0xAFC / 4];
#else
    alignas(8) unsigned char bytes[Ra::kRaShaderConstantsSize];
#endif
};

#if defined(_M_IX86)
static_assert(sizeof(RaShaderConstants) == 0xAFC,
              "sub_1003ACA0 allocates exactly 0xAFC bytes");
#endif
static_assert(sizeof(RaShaderConstants) == Ra::kRaShaderConstantsSize, "native block size");

#if !defined(_M_IX86)
// A retail offset that names no word of the block, or a word read as the wrong kind: stop rather
// than guess where it lives in the native layout.
[[noreturn]] void raConstantsBadOffset(const void* block, unsigned int retailByteOffset)
{
    RD9_FRONTIER_AT("dice::hfe::dx9rend::RaShaderConstants - retail offset (slot) is not a word "
                    "of the 0xAFC-byte block, or not a word of the kind accessed",
                    block, retailByteOffset);
    ::abort();
}
#endif

// The native address of a retail byte offset within the block; block + offset on x86.
unsigned char* raBytes(void* block, unsigned int retailByteOffset)
{
#if defined(_M_IX86)
    return static_cast<unsigned char*>(block) + retailByteOffset;
#else
    if ((retailByteOffset & 3u) != 0 || retailByteOffset >= 0xAFCu)
        raConstantsBadOffset(block, retailByteOffset);
    return static_cast<unsigned char*>(block) + kRaConstantLayout.offset[retailByteOffset / 4u];
#endif
}

// The word at a retail byte offset: a pointer word when T is pointer-sized, else a 4-byte value
// word. x64 checks the kind against the layout.
template <typename T>
T& raField(void* block, unsigned int retailByteOffset)
{
#if !defined(_M_IX86)
    if (retailByteOffset < 0xAFCu && (retailByteOffset & 3u) == 0
        && kRaConstantLayout.pointer[retailByteOffset / 4u] != (sizeof(T) == kRaPointerSize))
        raConstantsBadOffset(block, retailByteOffset);
#endif
    return *reinterpret_cast<T*>(raBytes(block, retailByteOffset));
}

// `bytes` of consecutive value words from a retail byte offset, e.g. a record's payload.
unsigned char* raSpan(void* block, unsigned int retailByteOffset, unsigned int bytes)
{
    unsigned char* const first = raBytes(block, retailByteOffset);
#if defined(_M_IX86)
    (void)bytes;
#else
    for (unsigned int at = 0; at < bytes; at += 4u)
    {
        const unsigned int word = retailByteOffset + at;
        if (raBytes(block, word) != first + at || kRaConstantLayout.pointer[word / 4u])
            raConstantsBadOffset(block, word);
    }
#endif
    return first;
}

inline unsigned int& raValue(RaShaderConstants* constants, unsigned int word)
{
    return raField<unsigned int>(constants, word * 4u);
}

inline void*& raPointer(RaShaderConstants* constants, unsigned int word)
{
    return raField<void*>(constants, word * 4u);
}

// A record's payload, the words after its binder-table pointer.
inline unsigned char* raRecordPayload(void* self)
{
    return static_cast<unsigned char*>(self) + sizeof(void*);
}

// These outer record binders are ordinary __thiscall members; the effect and the D3DX handle arrive
// as the two stack arguments RaShader::applyParameterVector passes to every holder's slot 0.
int RD9_THUNK raBindVec4(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return Ra::raSetVector(effect, handle, reinterpret_cast<const float*>(raRecordPayload(self)));
}

int RD9_THUNK raBindTexture(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    IDirect3DBaseTexture9* const texture = *reinterpret_cast<IDirect3DBaseTexture9**>(
        raRecordPayload(self));
    return Ra::raSetTexture(effect, handle, texture);
}

int RD9_THUNK raBindFloat(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const FLOAT value = *reinterpret_cast<const FLOAT*>(raRecordPayload(self));
    return Ra::raSetFloat(effect, handle, value);
}

int RD9_THUNK raBindVec3(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return Ra::raSetFloats(effect, handle, reinterpret_cast<const float*>(
            raRecordPayload(self)), 3);
}

int RD9_THUNK raBindVec2(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return Ra::raSetFloats(effect, handle, reinterpret_cast<const float*>(
            raRecordPayload(self)), 2);
}

typedef float* (__fastcall* TransformVec3Fn)(float*, const float*);

// The transformed-Vec3 record: its binder table, another Vec3 record of this block and the
// transform its payload goes through.
struct RaTransformedVec3Record
{
    void*           vptr;        // +0x00
    unsigned char*  source;      // +0x04
    TransformVec3Fn transform;   // +0x08
};

#if defined(_M_IX86)
static_assert(offsetof(RaTransformedVec3Record, source) == 4
                  && offsetof(RaTransformedVec3Record, transform) == 8,
              "the binder reads the source at +0x04 and the transform at +0x08");
#endif

// PE 0x1003A050.
int RD9_THUNK raBindTransformedVec3(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const RaTransformedVec3Record* const record = static_cast<const RaTransformedVec3Record*>(self);
    const float* const source = reinterpret_cast<const float*>(raRecordPayload(record->source));
    float transformed[3];
    const float* const value = record->transform(transformed, source);
    return Ra::raSetFloats(effect, handle, value, 3);
}

int RD9_THUNK raBindInt(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const INT value = *reinterpret_cast<const INT*>(raRecordPayload(self));
    return Ra::raSetInt(effect, handle, value);
}

int RD9_THUNK raBindEngineTexture(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    EngineTexture* const texture = *reinterpret_cast<EngineTexture**>(raRecordPayload(self));
    if (!texture)
        return 0;
    return Ra::raSetTexture(effect, handle, texture->baseTexture);
}

float* __fastcall raScaleHalf(float* out, const float* value)
{
    out[0] = value[0] * 0.5f;
    out[1] = value[1] * 0.5f;
    out[2] = value[2] * 0.5f;
    return out;
}

float* __fastcall raScaleQuarter(float* out, const float* value)
{
    out[0] = value[0] * 0.25f;
    out[1] = value[1] * 0.25f;
    out[2] = value[2] * 0.25f;
    return out;
}

void* RD9_THUNK raDeleteVec4Record(void* self RD9_THUNK_EDX, unsigned int flags);
void* RD9_THUNK raDeleteFloatRecord(void* self RD9_THUNK_EDX, unsigned int flags);
void* RD9_THUNK raDeleteVec3Record(void* self RD9_THUNK_EDX, unsigned int flags);
void* RD9_THUNK raDeleteVec2Record(void* self RD9_THUNK_EDX, unsigned int flags);
void* RD9_THUNK raDeleteIntRecord(void* self RD9_THUNK_EDX, unsigned int flags);

// off_101E1480..off_101E14BC.  The raw/smart texture binders have no deleting-destructor slot;
// the owning RaShaderConstants destructor releases their payloads itself.
void* const kRaVec4Vtable[2] = {
    reinterpret_cast<void*>(&raBindVec4), reinterpret_cast<void*>(&raDeleteVec4Record)
};
void* const kRaTextureVtable[1] = {
    reinterpret_cast<void*>(&raBindTexture)
};
void* const kRaFloatVtable[2] = {
    reinterpret_cast<void*>(&raBindFloat), reinterpret_cast<void*>(&raDeleteFloatRecord)
};
void* const kRaVec3Vtable[2] = {
    reinterpret_cast<void*>(&raBindVec3), reinterpret_cast<void*>(&raDeleteVec3Record)
};
void* const kRaVec2Vtable[2] = {
    reinterpret_cast<void*>(&raBindVec2), reinterpret_cast<void*>(&raDeleteVec2Record)
};
void* const kRaTransformedVec3Vtable[1] = {
    reinterpret_cast<void*>(&raBindTransformedVec3)
};
void* const kRaIntVtable[2] = {
    reinterpret_cast<void*>(&raBindInt), reinterpret_cast<void*>(&raDeleteIntRecord)
};
void* const kRaEngineTextureVtable[1] = {
    reinterpret_cast<void*>(&raBindEngineTexture)
};

void* deleteRaRecord(void* self, unsigned int flags, void* const* vtable)
{
    *static_cast<void* const**>(self) = vtable;
    if (flags & 1)
        ::renddx9abi::engineFree(self);
    return self;
}

void* RD9_THUNK raDeleteVec4Record(void* self RD9_THUNK_EDX, unsigned int flags)
{
    return deleteRaRecord(self, flags, kRaVec4Vtable);
}

void* RD9_THUNK raDeleteFloatRecord(void* self RD9_THUNK_EDX, unsigned int flags)
{
    return deleteRaRecord(self, flags, kRaFloatVtable);
}

void* RD9_THUNK raDeleteVec3Record(void* self RD9_THUNK_EDX, unsigned int flags)
{
    return deleteRaRecord(self, flags, kRaVec3Vtable);
}

void* RD9_THUNK raDeleteVec2Record(void* self RD9_THUNK_EDX, unsigned int flags)
{
    return deleteRaRecord(self, flags, kRaVec2Vtable);
}

void* RD9_THUNK raDeleteIntRecord(void* self RD9_THUNK_EDX, unsigned int flags)
{
    return deleteRaRecord(self, flags, kRaIntVtable);
}

// A binder table as the pointer word that records it.
inline void* raTable(void* const* table)
{
    return const_cast<void**>(table);
}

inline unsigned int floatWord(float f)
{
    unsigned int value;
    ::memcpy(&value, &f, sizeof(value));
    return value;
}

// `holderOffset` is the record's retail offset; its payload is the word after the binder table.
void setTextureRecord(RaShaderConstants* constants, unsigned int holderOffset,
                      IDirect3DBaseTexture9* texture)
{
    IDirect3DBaseTexture9** const field =
        &raField<IDirect3DBaseTexture9*>(constants, holderOffset + 4);
    if (*field == texture)
        return;
    if (*field)
        (*field)->Release();
    *field = texture;
    if (texture)
        texture->AddRef();
}

void setEngineTextureRecord(RaShaderConstants* constants, unsigned int holderOffset,
                            EngineTexture* texture)
{
    EngineTexture** const field = &raField<EngineTexture*>(constants, holderOffset + 4);
    if (*field == texture)
        return;
    if (*field && !::renddx9ref::refDec((*field)->refCount))
    {
        textureDtor(*field);
        ::renddx9abi::engineFree(*field);
    }
    *field = texture;
    if (texture)
        textureAddRef(texture);
}

// PE 0x1003AAB0.
void RD9_THUNK raConstantsOnDeviceLost(void* self RD9_THUNK_EDX)
{
    RaShaderConstants* const constants = static_cast<RaShaderConstants*>(self);
    setTextureRecord(constants, 0x268, 0);
    setTextureRecord(constants, 0x270, 0);
    setTextureRecord(constants, 0x278, 0);
    setTextureRecord(constants, 0x280, 0);
    setTextureRecord(constants, 0x288, 0);
}

void RD9_THUNK raConstantsNullListener(void* RD9_THUNK_EDX)
{
}

void* const kRaConstantsDeviceListenerVtable[3] = {
    reinterpret_cast<void*>(&raConstantsOnDeviceLost),
    reinterpret_cast<void*>(&raConstantsNullListener),
    reinterpret_cast<void*>(&raConstantsNullListener)
};

// dword_1023DDD0 and unk_1023DDC0: parallel vectors of names and byte offsets.  The ctor fills
// them only when the offset vector is empty; duplicates are intentional (the water constants are
// registered once in the short common prefix and again in the complete water group).
std::vector<std::string> g_raConstantNames;
std::vector<int>          g_raConstantOffsets;

// The ctor is their only direct PE xref; their purpose remains
// [UNRESOLVED], so retain address-derived names rather than assigning invented semantics.
int g_raStateDD9C = 0;
int g_raStateDDA0 = 0;
int g_raStateDDA4 = 0;
int g_raStateDDA8 = 0;
int g_raStateDDAC = 0;
int g_raStateDDB0 = 0;
int g_raStateDDB4 = 0;
int g_raStateDDB8 = 0;

// `offset` is the record's retail byte offset; the registry holds its native offset.
struct RaConstantMetadata
{
    const char*  name;
    unsigned int offset;
};

constexpr RaConstantMetadata kRaConstantMetadata[] =
{
    { "FogColor",                    184 },
    { "FogRange",                    164 },
    { "GlobalTime",                  144 },
    { "HemiMap",                     308 },
    { "HemiMapConstants",            316 },
    { "TreeSkyColor",                336 },
    { "WorldSpaceCamPos",             92 },
    { "AmbientIlluminationRange",    204 },
    { "AmbientIlluminationColor",    224 },
    { "WaterFogColor",               264 },
    { "WaterFogRange",               244 },
    { "CameraToWater",               468 },
    { "WaterTransparency",           484 },
    { "WaterReflectivity",           492 },
    { "TerrainSunColor",             280 },
    { "StaticSkyColor",              500 },
    { "StaticSkyColor_1X",           516 },
    { "StaticSpecularColor",         528 },
    { "StaticSpecularColor_1X",      544 },
    { "SinglePointColor",            556 },
    { "SinglePointColor_1X",         572 },
    { "DynamicPointColor",           584 },
    { "NightTimeMode",               600 },
    { "NightOccludedSkyIntensity",   608 },
    { "RoadFadeOut",                 296 },
    { "NormalizationCube",           696 },
    { "SpecLUT64SpecularColor",      704 },
    { "uvLevelAddX",                 356 },
    { "uvLevelMulX",                 364 },
    { "uvLevelAddY",                 372 },
    { "uvLevelMulY",                 380 },
    { "WaterCycleTime",              408 },
    { "WaterScroll",                 388 },
    { "WaterMap",                    416 },
    { "WaterHeight",                 440 },
    { "WaterColor",                  448 },
    { "CameraToWater",               468 },
    { "WaterClipDir",                476 },
    { "WaterTransparency",           484 },
    { "WaterReflectivity",           492 },
    { "WaterMapFrame0",              424 },
    { "WaterMapFrame1",              432 },
    { "ShadowMap",                   616 },
    { "ShadowOccluderMap",           624 },
    { "MultipleShadowMap",           632 },
    { "AccumulationMap",             640 },
    { "ClampMap",                    648 },
    { "AccumulationMapProjScale",    656 },
    { "AccumulationMapProjOffset",   676 }
};

constexpr bool raMetadataNamesRecords()
{
    for (unsigned int i = 0; i != sizeof(kRaConstantMetadata) / sizeof(kRaConstantMetadata[0]); ++i)
    {
        const unsigned int offset = kRaConstantMetadata[i].offset;
        if ((offset & 3u) != 0 || offset >= 0xAFCu || !kRaConstantLayout.pointer[offset / 4u])
            return false;
    }
    return true;
}

static_assert(raMetadataNamesRecords(),
              "every registered name is a record of the block (its binder-table word)");

// The registry entry for a record's retail offset: the same offset on x86, the native one on x64.
inline int raRegistryOffset(unsigned int retailByteOffset)
{
#if defined(_M_IX86)
    return static_cast<int>(retailByteOffset);
#else
    return static_cast<int>(kRaConstantLayout.offset[retailByteOffset / 4u]);
#endif
}

void initializeRaConstantRegistry()
{
    if (!g_raConstantOffsets.empty())
        return;

    for (unsigned int i = 0; i != sizeof(kRaConstantMetadata) / sizeof(kRaConstantMetadata[0]); ++i)
    {
        const std::string name(kRaConstantMetadata[i].name);
        g_raConstantNames.push_back(name);
        g_raConstantOffsets.push_back(raRegistryOffset(kRaConstantMetadata[i].offset));
    }
}

// PE 0x10038780 (listing read). The constructor's call: two RGB triples and their companion triples at
// retail offsets +0xACC (0.5), +0xAD8 (0), +0xAE4 (1.0) and +0xAF0 (0), as words 691..702.
void raShaderConstantsSetDefaultTriples(RaShaderConstants* c)
{
    raValue(c, 691) = raValue(c, 692) = raValue(c, 693) = floatWord(0.5f);
    raValue(c, 694) = raValue(c, 695) = raValue(c, 696) = 0;
    raValue(c, 697) = raValue(c, 698) = raValue(c, 699) = floatWord(1.0f);
    raValue(c, 700) = raValue(c, 701) = raValue(c, 702) = 0;
}

// Every store names its retail word index (word = retail offset / 4).
RaShaderConstants* constructRaShaderConstants(void* storage, IDirect3DDevice9* device)
{
    RaShaderConstants* const c = static_cast<RaShaderConstants*>(storage);

    // +0x00..+0x58: DeviceLostResetListener, registry carrier and the view matrix.
    raPointer(c, 0) = raTable(kRaConstantsDeviceListenerVtable);
    raPointer(c, 1) = &g_raConstantOffsets;
    raPointer(c, 3) = raPointer(c, 4) = raPointer(c, 5) = 0;
    raValue(c, 6) = 4;
    for (unsigned int i = 7; i <= 22; ++i)
        raValue(c, i) = 0;
    raValue(c, 7) = raValue(c, 12) = raValue(c, 17) = raValue(c, 22) = floatWord(1.0f);

    raPointer(c, 23) = raTable(kRaVec4Vtable);
    raValue(c, 24) = raValue(c, 25) = raValue(c, 26) = raValue(c, 27) = raValue(c, 28) =
        floatWord(1.0f);
    raValue(c, 29) = raValue(c, 30) = floatWord(0.1f);
    raValue(c, 31) = raValue(c, 32) = raValue(c, 33) = 0;
    raPointer(c, 34) = device;
    raValue(c, 35) = floatWord(45.0f);

    raPointer(c, 36) = raTable(kRaFloatVtable); raValue(c, 37) = 0;
    raPointer(c, 38) = raPointer(c, 39) = raPointer(c, 40) = 0;

    const unsigned int vec4Records[] = { 41, 46, 51, 56, 61, 79, 84, 97, 112, 164, 169 };
    for (unsigned int i = 0; i != sizeof(vec4Records) / sizeof(vec4Records[0]); ++i)
    {
        const unsigned int at = vec4Records[i];
        raPointer(c, at) = raTable(kRaVec4Vtable);
        raValue(c, at + 1) = raValue(c, at + 2) = raValue(c, at + 3) = raValue(c, at + 4) =
            floatWord(1.0f);
    }

    const unsigned int vec3ZeroRecords[] = { 66, 70, 125, 132 };
    for (unsigned int i = 0; i != sizeof(vec3ZeroRecords) / sizeof(vec3ZeroRecords[0]); ++i)
    {
        const unsigned int at = vec3ZeroRecords[i];
        raPointer(c, at) = raTable(kRaVec3Vtable);
        raValue(c, at + 1) = raValue(c, at + 2) = raValue(c, at + 3) = 0;
    }
    raPointer(c, 74) = raTable(kRaVec2Vtable); raValue(c, 75) = raValue(c, 76) = 0;

    const unsigned int smartTextureRecords[] = { 77, 104, 106, 108, 174, 176 };
    for (unsigned int i = 0; i != sizeof(smartTextureRecords) / sizeof(smartTextureRecords[0]); ++i)
    {
        const unsigned int at = smartTextureRecords[i];
        raPointer(c, at) = raTable(kRaEngineTextureVtable);
        raPointer(c, at + 1) = 0;
    }

    const unsigned int floatRecords[] = { 89, 91, 93, 95, 102, 110, 117, 119, 121, 123, 152 };
    for (unsigned int i = 0; i != sizeof(floatRecords) / sizeof(floatRecords[0]); ++i)
    {
        const unsigned int at = floatRecords[i];
        raPointer(c, at) = raTable(kRaFloatVtable);
        raValue(c, at + 1) = 0;
    }

    raPointer(c, 129) = raTable(kRaTransformedVec3Vtable);
    raField<unsigned char*>(c, 130 * 4) = raBytes(c, 125 * 4);
    raField<TransformVec3Fn>(c, 131 * 4) = &raScaleHalf;
    raPointer(c, 136) = raTable(kRaTransformedVec3Vtable);
    raField<unsigned char*>(c, 137 * 4) = raBytes(c, 132 * 4);
    raField<TransformVec3Fn>(c, 138 * 4) = &raScaleHalf;

    raPointer(c, 139) = raTable(kRaVec3Vtable);
    raValue(c, 140) = raValue(c, 141) = floatWord(1.0f);
    raValue(c, 142) = floatWord(0.8f);
    raPointer(c, 143) = raTable(kRaTransformedVec3Vtable);
    raField<unsigned char*>(c, 144 * 4) = raBytes(c, 139 * 4);
    raField<TransformVec3Fn>(c, 145 * 4) = &raScaleQuarter;

    raPointer(c, 146) = raTable(kRaVec3Vtable);
    raValue(c, 147) = raValue(c, 148) = raValue(c, 149) = floatWord(1.0f);
    raPointer(c, 150) = raTable(kRaIntVtable); raValue(c, 151) = 0;

    const unsigned int textureRecords[] = { 154, 156, 158, 160, 162 };
    for (unsigned int i = 0; i != sizeof(textureRecords) / sizeof(textureRecords[0]); ++i)
    {
        const unsigned int at = textureRecords[i];
        raPointer(c, at) = raTable(kRaTextureVtable);
        raPointer(c, at + 1) = 0;
    }

    raValue(c, 306) = floatWord(128.0f);
    for (unsigned int i = 691; i != 703; ++i)
        raValue(c, i) = 0;

    initializeRaConstantRegistry();

    g_raStateDD9C = -1;
    g_raStateDDA0 = -1;
    g_raStateDDA4 = -1;
    g_raStateDDA8 = -1;
    g_raStateDDAC = 0;
    g_raStateDDB0 = 0;
    g_raStateDDB4 = 0;
    g_raStateDDB8 = 0;

    raShaderConstantsSetDefaultTriples(c);

    // The ctor zeroes exactly this 0x200-byte COM-texture array (128 pointers), not the untouched
    // tail around it.
    ::memset(raBytes(c, kRaTextureArrayWord * 4), 0,
             kRaTextureArrayCount * sizeof(IDirect3DBaseTexture9*));

    registerDeviceLostResetListener(c, 3);

    // These final stores intentionally override three earlier Vec4 defaults after registration.
    raValue(c, 52) = floatWord(1000.0f);
    raValue(c, 53) = floatWord(1024.0f);
    raValue(c, 54) = floatWord(1.0f);
    raValue(c, 55) = 0;
    raValue(c, 57) = raValue(c, 58) = raValue(c, 59) = 0;
    raValue(c, 60) = floatWord(1.0f);
    return c;
}

void releaseEngineTextureRecord(RaShaderConstants* constants, unsigned int recordWord)
{
    raPointer(constants, recordWord) = raTable(kRaEngineTextureVtable);
    EngineTexture* const texture = static_cast<EngineTexture*>(
        raPointer(constants, recordWord + 1));
    if (texture && !::renddx9ref::refDec(texture->refCount))
    {
        textureDtor(texture);
        ::renddx9abi::engineFree(texture);
    }
}

void releaseRawTextureRecord(RaShaderConstants* constants, unsigned int recordWord)
{
    raPointer(constants, recordWord) = raTable(kRaTextureVtable);
    IDirect3DBaseTexture9* const texture = static_cast<IDirect3DBaseTexture9*>(
        raPointer(constants, recordWord + 1));
    if (texture)
        texture->Release();
}

void restoreRaRecord(RaShaderConstants* constants, unsigned int recordWord,
                     void* const* vtable)
{
    raPointer(constants, recordWord) = raTable(vtable);
}

// PE 0x100388E0
void destroyRaShaderConstantsObject(RaShaderConstants* constants)
{
    // sub_100388E0 is a real aggregate destructor: restore the primary listener vptr, unregister,
    // then unwind every non-trivial embedded record in reverse construction order.
    raPointer(constants, 0) = raTable(kRaConstantsDeviceListenerVtable);
    unregisterDeviceLostResetListener(constants);

    IDirect3DBaseTexture9** array = reinterpret_cast<IDirect3DBaseTexture9**>(
        raBytes(constants, kRaTextureArrayWord * 4));                  // +0x2C8
    for (unsigned int i = 0; i != kRaTextureArrayCount; ++i)
        if (array[i])
            array[i]->Release();

    for (unsigned int i = 38; i <= 40; ++i)
    {
        IUnknown* const value = static_cast<IUnknown*>(raPointer(constants, i));
        if (value)
            value->Release();
    }

    releaseEngineTextureRecord(constants, 176);
    releaseEngineTextureRecord(constants, 174);
    restoreRaRecord(constants, 169, kRaVec4Vtable);
    restoreRaRecord(constants, 164, kRaVec4Vtable);
    releaseRawTextureRecord(constants, 162);
    releaseRawTextureRecord(constants, 160);
    releaseRawTextureRecord(constants, 158);
    releaseRawTextureRecord(constants, 156);
    releaseRawTextureRecord(constants, 154);
    restoreRaRecord(constants, 152, kRaFloatVtable);
    restoreRaRecord(constants, 150, kRaIntVtable);
    restoreRaRecord(constants, 146, kRaVec3Vtable);
    restoreRaRecord(constants, 139, kRaVec3Vtable);
    restoreRaRecord(constants, 132, kRaVec3Vtable);
    restoreRaRecord(constants, 125, kRaVec3Vtable);
    restoreRaRecord(constants, 123, kRaFloatVtable);
    restoreRaRecord(constants, 121, kRaFloatVtable);
    restoreRaRecord(constants, 119, kRaFloatVtable);
    restoreRaRecord(constants, 117, kRaFloatVtable);
    restoreRaRecord(constants, 112, kRaVec4Vtable);
    restoreRaRecord(constants, 110, kRaFloatVtable);
    releaseEngineTextureRecord(constants, 108);
    releaseEngineTextureRecord(constants, 106);
    releaseEngineTextureRecord(constants, 104);
    restoreRaRecord(constants, 102, kRaFloatVtable);
    restoreRaRecord(constants, 97, kRaVec4Vtable);
    restoreRaRecord(constants, 95, kRaFloatVtable);
    restoreRaRecord(constants, 93, kRaFloatVtable);
    restoreRaRecord(constants, 91, kRaFloatVtable);
    restoreRaRecord(constants, 89, kRaFloatVtable);
    restoreRaRecord(constants, 84, kRaVec4Vtable);
    restoreRaRecord(constants, 79, kRaVec4Vtable);
    releaseEngineTextureRecord(constants, 77);
    restoreRaRecord(constants, 74, kRaVec2Vtable);
    restoreRaRecord(constants, 70, kRaVec3Vtable);
    restoreRaRecord(constants, 66, kRaVec3Vtable);
    restoreRaRecord(constants, 61, kRaVec4Vtable);
    restoreRaRecord(constants, 56, kRaVec4Vtable);
    restoreRaRecord(constants, 51, kRaVec4Vtable);
    restoreRaRecord(constants, 46, kRaVec4Vtable);
    restoreRaRecord(constants, 41, kRaVec4Vtable);
    restoreRaRecord(constants, 36, kRaFloatVtable);
    restoreRaRecord(constants, 23, kRaVec4Vtable);

    if (raPointer(constants, 3))
        ::renddx9abi::engineFree(raPointer(constants, 3));
    raPointer(constants, 3) = raPointer(constants, 4) = raPointer(constants, 5) = 0;
}


} // anonymous namespace

// The clamp every setter below runs through (PE 0x1000ED40): the high bound is tested first and an
// unordered value comes back as the low bound.
static float raConstantsClamp(float value, float low, float high)
{
    if (value >= high)
        value = high;
    if (!(value >= low))
        value = low;
    return value;
}

// The Vec3 stored in three consecutive words of the block.
static Vec3 raConstantsVec3(RaShaderConstants* c, unsigned int word)
{
    const unsigned int bits[3] = { raValue(c, word), raValue(c, word + 1), raValue(c, word + 2) };
    Vec3 result;
    ::memcpy(&result, bits, sizeof(result));
    return result;
}

// The clamped triple a setter stores when it differs from the current one (PE 0x10037DC0 equality).
static bool raConstantsStoreTriple(RaShaderConstants* c, unsigned int word, float x, float y, float z)
{
    const Vec3 clamped = { x, y, z };
    if (geom::debugmesh::equalVector(raConstantsVec3(c, word), clamped))
        return false;
    raValue(c, word) = floatWord(x);
    raValue(c, word + 1) = floatWord(y);
    raValue(c, word + 2) = floatWord(z);
    return true;
}

// The two plain Vec3 slots after the camera-position record: +0x70 (constructor: 1.0, 0.1, 0.1)
// and +0x7C (constructor: 0, 0, 0). Neither is a registered record, and no recovered body reads
// them. [INFERRED] names; the roles of both triples are [UNRESOLVED].
//
// PE 0x10037F10. Unreachable in 1.50: no code or data references.
void raShaderConstantsSetVec3At70(RaShaderConstants* c, const Vec3& value)
{
    raField<float>(c, 0x70) = value.x;
    raField<float>(c, 0x74) = value.y;
    raField<float>(c, 0x78) = value.z;
}

// PE 0x10037F30. Unreachable in 1.50: no code or data references.
void raShaderConstantsSetVec3At7C(RaShaderConstants* c, const Vec3& value)
{
    raField<float>(c, 0x7C) = value.x;
    raField<float>(c, 0x80) = value.y;
    raField<float>(c, 0x84) = value.z;
}

// The element of the std::vector at +0x08, whose first/last/end words (+0x0C/+0x10/+0x14) the
// destructor frees and zeroes. [CHOSEN, not recovered] type and names: only the two unreachable
// bodies below (PE 0x10038830, 0x10039F70) and the vector code they call (PE 0x1003AB00,
// 0x1003A7F0, 0x1003A2C0, all reached only from 0x10039F70) touch the vector, and every one of them
// copies an element as three consecutive Vec3 copies of 0x24 bytes. Nothing ever fills it in 1.50.
struct RaConstantsTriple
{
    Vec3 first;
    Vec3 second;
    Vec3 third;
};

#if defined(_M_IX86)
static_assert(sizeof(RaConstantsTriple) == 0x24, "the element stride the size division uses");
#endif

// The vector's size: 0 without storage, else (last - first) / 0x24, signed (PE 0x1003A030 inlined).
static int raConstantsTripleCount(RaShaderConstants* c)
{
    const RaConstantsTriple* const first = static_cast<const RaConstantsTriple*>(raPointer(c, 3));
    if (!first)
        return 0;
    return static_cast<int>(static_cast<const RaConstantsTriple*>(raPointer(c, 4)) - first);
}

// `resize(newSize, value)` on the carrier words for a newSize above the current size (PE 0x1003AB00
// -> _Insert_n 0x1003A7F0 at end()): the shipped VC7.1 growth (capacity plus half, at least the new
// size), the old elements, then the copies of `value`. [CHOSEN, not recovered] The block is a dword
// carrier (see above), so the std::vector operation is spelled out on its three pointer words with
// the engine allocator the destructor's free pairs with.
static void raConstantsTriplesGrow(RaShaderConstants* c, unsigned int newSize,
                                   const RaConstantsTriple& value)
{
    const unsigned int kMaxSize = 0x071C71C7u;                // max_size() for 0x24-byte elements
    RaConstantsTriple* const first = static_cast<RaConstantsTriple*>(raPointer(c, 3));
    RaConstantsTriple* const last = static_cast<RaConstantsTriple*>(raPointer(c, 4));
    RaConstantsTriple* const end = static_cast<RaConstantsTriple*>(raPointer(c, 5));
    const unsigned int size = first ? static_cast<unsigned int>(last - first) : 0u;
    const unsigned int capacity = first ? static_cast<unsigned int>(end - first) : 0u;
    const unsigned int count = newSize - size;
    if (count == 0)
        return;
    if (kMaxSize - size < count)
        throw std::length_error("vector<T> too long");
    if (capacity >= size + count)
    {
        for (unsigned int i = 0; i != count; ++i)
            last[i] = value;
        raPointer(c, 4) = last + count;
        return;
    }

    unsigned int grown = kMaxSize - capacity / 2u < capacity ? 0u : capacity + capacity / 2u;
    if (grown < size + count)
        grown = size + count;
    RaConstantsTriple* const storage = static_cast<RaConstantsTriple*>(
        ::renddx9abi::engineAlloc(grown * static_cast<unsigned int>(sizeof(RaConstantsTriple))));
    for (unsigned int i = 0; i != size; ++i)
        storage[i] = first[i];
    for (unsigned int i = 0; i != count; ++i)
        storage[size + i] = value;
    if (first)
        ::renddx9abi::engineFree(first);
    raPointer(c, 5) = storage + grown;
    raPointer(c, 4) = storage + size + count;
    raPointer(c, 3) = storage;
}

// PE 0x10038830. Unreachable in 1.50: no code or data references. The element at `index`, or a
// zeroed function-local record (0x1023DDE0, guard 0x1023DE04) when the signed index is not below
// the size; a negative index is not rejected. [INFERRED] name.
const RaConstantsTriple& raShaderConstantsTripleAt(RaShaderConstants* c, int index)
{
    static const RaConstantsTriple s_none = RaConstantsTriple();
    if (index < raConstantsTripleCount(c))
        return static_cast<const RaConstantsTriple*>(raPointer(c, 3))[index];
    return s_none;
}

// PE 0x10039F70. Unreachable in 1.50: no code or data references. Stores `value` at `index`,
// first growing the vector to index + 1 zeroed elements when the signed index is not below the
// size. [INFERRED] name.
void raShaderConstantsSetTriple(RaShaderConstants* c, int index, const RaConstantsTriple& value)
{
    if (index >= raConstantsTripleCount(c))
        raConstantsTriplesGrow(c, static_cast<unsigned int>(index + 1), RaConstantsTriple());
    static_cast<RaConstantsTriple*>(raPointer(c, 3))[index] = value;
}

// PE 0x10038170. Unreachable in 1.50: no code or data references. Stores the device at +0x88 and
// creates each lookup texture that is still missing, all A8R8G8B8 in the managed pool:
// - +0x98 and +0x9C: 8x8, one level, D3DUSAGE_AUTOGENMIPMAP, filled white. The fill writes
//   Pitch * 2 dwords from the first row, which is all eight rows only for a 32-byte pitch.
// - +0xA0: the same texture filled with 0x40 dwords of 0xFF8080FF (the flat normal).
// - the 128 textures at +0x2C8: 512x1 with a full mip chain; texel j of texture i is
//   clamp(pow(j / 512, i * i / 16384 * lookupScale), 0, 1) * 255, truncated, in all four channels,
//   where lookupScale is the float at +0x4C8. raShaderConstantsSpecularLookupTexture picks them.
// No HRESULT is tested: a failed create leaves its slot null and the lock goes through it.
// [INFERRED] name.
void raShaderConstantsCreateLookupTextures(RaShaderConstants* c, IDirect3DDevice9* device)
{
    const DWORD kAutoGenMipMap = 0x400;                      // D3DUSAGE_AUTOGENMIPMAP
    raPointer(c, 34) = device;
    D3DLOCKED_RECT locked;

    IDirect3DTexture9*& white = raField<IDirect3DTexture9*>(c, 0x98);
    if (!white)
    {
        device->CreateTexture(8, 8, 1, kAutoGenMipMap, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &white, 0);
        white->LockRect(0, &locked, 0, 0);
        unsigned int* const bits = static_cast<unsigned int*>(locked.pBits);
        const unsigned int dwords = static_cast<unsigned int>(locked.Pitch) * 2u;
        for (unsigned int i = 0; i != dwords; ++i)
            bits[i] = 0xFFFFFFFFu;
        white->UnlockRect(0);
    }

    IDirect3DTexture9*& white2 = raField<IDirect3DTexture9*>(c, 0x9C);
    if (!white2)
    {
        static_cast<IDirect3DDevice9*>(raPointer(c, 34))->CreateTexture(
            8, 8, 1, kAutoGenMipMap, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &white2, 0);
        white2->LockRect(0, &locked, 0, 0);
        unsigned int* const bits = static_cast<unsigned int*>(locked.pBits);
        const unsigned int dwords = static_cast<unsigned int>(locked.Pitch) * 2u;
        for (unsigned int i = 0; i != dwords; ++i)
            bits[i] = 0xFFFFFFFFu;
        white2->UnlockRect(0);
    }

    IDirect3DTexture9*& flatNormal = raField<IDirect3DTexture9*>(c, 0xA0);
    if (!flatNormal)
    {
        static_cast<IDirect3DDevice9*>(raPointer(c, 34))->CreateTexture(
            8, 8, 1, kAutoGenMipMap, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &flatNormal, 0);
        flatNormal->LockRect(0, &locked, 0, 0);
        unsigned int* const bits = static_cast<unsigned int*>(locked.pBits);
        for (unsigned int i = 0; i != 0x40; ++i)
            bits[i] = 0xFF8080FFu;
        flatNormal->UnlockRect(0);
    }

    IDirect3DBaseTexture9** const array = reinterpret_cast<IDirect3DBaseTexture9**>(
        raBytes(c, kRaTextureArrayWord * 4));
    for (int i = 0; i < 0x80; ++i)
    {
        if (array[i])
            continue;
        float scale;
        {
            const unsigned int bits = raValue(c, 306);
            ::memcpy(&scale, &bits, sizeof(scale));
        }
        // i * i and the 1/16384 scale are exact; the product with the scale rounds once to float.
        const float exponent = static_cast<float>(i * i) * (1.0f / 16384.0f) * scale;
        IDirect3DTexture9** const slot = reinterpret_cast<IDirect3DTexture9**>(&array[i]);
        static_cast<IDirect3DDevice9*>(raPointer(c, 34))->CreateTexture(
            0x200, 1, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, slot, 0);
        D3DLOCKED_RECT row;
        (*slot)->LockRect(0, &row, 0, 0);
        unsigned int* const texels = static_cast<unsigned int*>(row.pBits);
        for (int j = 0; j < 0x200; ++j)
        {
            // _CIpow on the exact j / 512, the result stored as the float argument of the clamp;
            // FMUL rounds the product with 255 before _ftol2 truncates it.
            const float power = static_cast<float>(
                std::pow(static_cast<double>(j) * (1.0 / 512.0), static_cast<double>(exponent)));
            const float clamped = raConstantsClamp(power, 0.0f, 1.0f);
            const unsigned int level = static_cast<unsigned int>(
                bf2x87::lowUInt32(bf2x87::mul(clamped, 255.0f))) & 0xFFu;
            texels[j] = level * 0x01010101u;
        }
        (*slot)->UnlockRect(0);
    }
}

// The RaShaderConstants tail setters. Each is called only by its one-value wrapper, and the wrappers
// have no callers in 1.50. [INFERRED] names; the roles of the stored triples are [UNRESOLVED].
//
// PE 0x100383F0: clamps to 0..1 and stores at +0xACC.
void raShaderConstantsSetTripleACC(RaShaderConstants* c, float x, float y, float z)
{
    x = raConstantsClamp(x, 0.0f, 1.0f);
    y = raConstantsClamp(y, 0.0f, 1.0f);
    z = raConstantsClamp(z, 0.0f, 1.0f);
    raConstantsStoreTriple(c, 691, x, y, z);
}

// PE 0x10038460: the same value for all three components.
void raShaderConstantsSetTripleACC(RaShaderConstants* c, float value)
{
    raShaderConstantsSetTripleACC(c, value, value, value);
}

// PE 0x10038480: clamps to -0.5..0.5 and stores at +0xAD8; when the triple changed, the companion
// triple at +0xAE4 receives sign - value per component (sign is -1 below zero, else +1).
void raShaderConstantsSetTripleAD8WithCompanion(RaShaderConstants* c, float x, float y, float z)
{
    x = raConstantsClamp(x, -0.5f, 0.5f);
    y = raConstantsClamp(y, -0.5f, 0.5f);
    z = raConstantsClamp(z, -0.5f, 0.5f);
    if (!raConstantsStoreTriple(c, 694, x, y, z))
        return;
    raValue(c, 697) = floatWord((x < 0.0f ? -1.0f : 1.0f) - x);
    raValue(c, 698) = floatWord((y < 0.0f ? -1.0f : 1.0f) - y);
    raValue(c, 699) = floatWord((z < 0.0f ? -1.0f : 1.0f) - z);
}

// PE 0x10038580: the same value for all three components.
void raShaderConstantsSetTripleAD8WithCompanion(RaShaderConstants* c, float value)
{
    raShaderConstantsSetTripleAD8WithCompanion(c, value, value, value);
}

// PE 0x100385A0: clamps to -1..1 and stores at +0xAD8.
void raShaderConstantsSetTripleAD8(RaShaderConstants* c, float x, float y, float z)
{
    x = raConstantsClamp(x, -1.0f, 1.0f);
    y = raConstantsClamp(y, -1.0f, 1.0f);
    z = raConstantsClamp(z, -1.0f, 1.0f);
    raConstantsStoreTriple(c, 694, x, y, z);
}

// PE 0x10038620: the same value for all three components.
void raShaderConstantsSetTripleAD8(RaShaderConstants* c, float value)
{
    raShaderConstantsSetTripleAD8(c, value, value, value);
}

// PE 0x10038640: clamps to -1..1 and stores at +0xAE4.
void raShaderConstantsSetTripleAE4(RaShaderConstants* c, float x, float y, float z)
{
    x = raConstantsClamp(x, -1.0f, 1.0f);
    y = raConstantsClamp(y, -1.0f, 1.0f);
    z = raConstantsClamp(z, -1.0f, 1.0f);
    raConstantsStoreTriple(c, 697, x, y, z);
}

// PE 0x100386C0: the same value for all three components.
void raShaderConstantsSetTripleAE4(RaShaderConstants* c, float value)
{
    raShaderConstantsSetTripleAE4(c, value, value, value);
}

// PE 0x100386E0: clamps to -1..1 and stores at +0xAF0.
void raShaderConstantsSetTripleAF0(RaShaderConstants* c, float x, float y, float z)
{
    x = raConstantsClamp(x, -1.0f, 1.0f);
    y = raConstantsClamp(y, -1.0f, 1.0f);
    z = raConstantsClamp(z, -1.0f, 1.0f);
    raConstantsStoreTriple(c, 700, x, y, z);
}

// PE 0x10038760: the same value for all three components.
void raShaderConstantsSetTripleAF0(RaShaderConstants* c, float value)
{
    raShaderConstantsSetTripleAF0(c, value, value, value);
}

// PE 0x10038370. Unreachable in 1.50: no code or data references. The specular lookup texture for
// `value`: the index is sqrt(value / lookupScale * 16384) + 0.5 truncated and clamped to 0..127, where
// lookupScale is the float at +0x4C8 (128.0 from the constructor); the answer is the 128-entry
// texture array's element at that index.
IDirect3DBaseTexture9* raShaderConstantsSpecularLookupTexture(RaShaderConstants* c, float value)
{
    float scale;
    {
        const unsigned int bits = raValue(c, 306);
        ::memcpy(&scale, &bits, sizeof(scale));
    }
#if !defined(_MSC_VER)
    // [CHOSEN, not recovered] Preserve the x87 extended-precision chain (divide, scale, root, bias).
    bf2x87::Real index = bf2x87::div(bf2x87::wide(value), bf2x87::wide(scale));
    index = bf2x87::mul(index, bf2x87::wide(16384.0f));
    index = bf2x87::squareRoot(index);
    index = bf2x87::add(index, bf2x87::wide(0.5f));
    int slot = bf2x87::toIntTruncate(index);
#else
    int slot = static_cast<int>(std::sqrt(value / scale * 16384.0f) + 0.5f);
#endif
    if (slot < 0)
        slot = 0;
    else if (slot > 0x7F)
        slot = 0x7F;
    IDirect3DBaseTexture9** const array = reinterpret_cast<IDirect3DBaseTexture9**>(
        raBytes(c, kRaTextureArrayWord * 4));
    return array[slot];
}

// PE 0x10047F20. Counter/timing fields not written by the constructor remain untouched.
QueueProfiler::QueueProfiler(const std::string& title)
    : name(title), count124(0), count1BC(0), milliseconds1C0(1000.0f)
    , flag1C4(1), flag1C5(0), flag1C6(1), scale1C8(1.0f)
    , vertexShader(0), pixelShader(0)
{
    g_queueProfilers.push_back(this);
    id = g_nextQueueProfilerId;
    for (unsigned int i = 0; i != 16; ++i) words178[i] = 0;
    ++g_nextQueueProfilerId;
    for (unsigned int i = 0; i != 16; ++i) words128[i] = 0;
    reset();
}

// PE 0x10032E40 (listing read). The shipped destructor walks the four resource groups from the last to the
// first, erases each key set and frees its head node (a set that is then empty), and destroys the name.
// It does not remove the object from the registry, so the registry keeps a dangling entry.
QueueProfiler::~QueueProfiler()
{
}

// PE 0x10046F00.
void QueueProfiler::reset()
{
    count120 = 0;
    for (unsigned int i = 0; i != 16; ++i)
    {
        words60[i] = 0;
        wordsA0[i] = 0;
        wordsE0[i] = ~0u;
    }
    for (unsigned int i = 0; i != 4; ++i)
    {
        resources[i].sum = 0.0f;
        resources[i].peak = 0;
    }
}

// [TEMP] BF2_STAGETIMES=1: where the draw thread's frame goes, by engine stage, the same for every renderer (D3D9, DX11, DX12) so the tables can be subtracted.
// RETIRE-WHEN the gap to D3D9 is explained. Stages = the QueueProfiler brackets (one per render queue kind); the frame totals come from Renderer::drawStage and
// Renderer::presentTail. Only the thread that runs drawStage is timed. Printed every 600 frames to stderr as "[TEMP stage]".
namespace {
struct StageAcc { std::string name; long long ticks; unsigned long long calls; };
std::vector<StageAcc> g_stageAcc;
std::unordered_map<const void*, size_t> g_stageIndex;
unsigned long g_stageThread = 0;
long long g_stageStart = 0;
long long g_stageFrameStart = 0, g_stageLastFrameStart = 0, g_stageDrawTicks = 0, g_stageTailTicks = 0, g_stageIntervalTicks = 0, g_stageNamedTicks = 0;
unsigned g_stageFrames = 0;
long long g_stageFenceTicks = 0; unsigned long long g_stageFencePolls = 0, g_stageFenceWaits = 0;
size_t g_stageCur = static_cast<size_t>(-1);
struct MarkAcc { std::string name; long long ticks; long long named; unsigned long long calls; };   // drawStage sections: ticks = all, named = the part inside queue stages
std::vector<MarkAcc> g_markAcc;
size_t g_markCur = static_cast<size_t>(-1);
long long g_markStart = 0, g_markNamed0 = 0;
bool stageOn() { static const bool on = std::getenv("BF2_STAGETIMES") != nullptr; return on; }
long long stageNow() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
void stageReport()
{
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    const double ms = 1000.0 / static_cast<double>(hz.QuadPart) / g_stageFrames;
    std::vector<StageAcc> sorted(g_stageAcc);
    std::sort(sorted.begin(), sorted.end(), [](const StageAcc& a, const StageAcc& b) { return a.ticks > b.ticks; });
    const double draw = g_stageDrawTicks * ms, tail = g_stageTailTicks * ms, interval = g_stageIntervalTicks * ms, named = g_stageNamedTicks * ms;
    std::fprintf(stderr, "[TEMP stage] %u frames: draw thread frame-to-frame %.3f ms = drawStage %.3f (queue stages %.3f, rest %.3f) + presentTail %.3f + idle/other %.3f\n",
                 g_stageFrames, interval, draw, named, draw - named, tail, interval - draw - tail);
    for (size_t i = 0; i < sorted.size() && i < 16; ++i)
        std::fprintf(stderr, "[TEMP stage]   %-36s %8.3f ms/frame  %8.1f calls/frame\n", sorted[i].name.c_str(), sorted[i].ticks * ms, sorted[i].calls / static_cast<double>(g_stageFrames));
    std::fflush(stderr);
    for (StageAcc& a : g_stageAcc) { a.ticks = 0; a.calls = 0; }
    {
        std::vector<MarkAcc> marks(g_markAcc);
        std::sort(marks.begin(), marks.end(), [](const MarkAcc& a, const MarkAcc& b) { return a.ticks - a.named > b.ticks - b.named; });
        for (size_t i = 0; i < marks.size() && i < 12; ++i)
            std::fprintf(stderr, "[TEMP stage]   section %-34s %8.3f ms/frame outside queues (%.3f with queue stages inside)\n", marks[i].name.c_str(), (marks[i].ticks - marks[i].named) * ms, marks[i].ticks * ms);
        for (MarkAcc& m : g_markAcc) { m.ticks = 0; m.named = 0; m.calls = 0; }
        {   // the terrain patches per frame (the design of an indirect terrain draw needs them)
            unsigned long long patches = 0, ranges = 0;
            geom::terrainStatsTake(patches, ranges);
            std::fprintf(stderr, "[TEMP stage]   terrain: %.1f patches, %.1f index-range draws per frame\n", patches / static_cast<double>(g_stageFrames), ranges / static_cast<double>(g_stageFrames));
        }
#if defined(BF2_GFX_DX11)
        // Device calls per frame in each section (0 on real D3D9: only the layer counts). [TEMP] counts only, no clock.
        bf2d9::SectionData& counts = bf2d9::sectionData();
        for (size_t i = 0; i < g_markAcc.size() && i < bf2d9::SectionMax; ++i)
        {
            const unsigned long long* v = counts.v[i];
            if (v[bf2d9::ScDraw] || v[bf2d9::ScBegin] || v[bf2d9::ScLock] || v[bf2d9::ScTarget] || v[bf2d9::ScStretch])
                std::fprintf(stderr, "[TEMP stage]   counts %-34s per frame: %7.1f draws %6.1f begins %6.1f passes %6.1f commits %6.1f locks %5.1f target changes %5.1f StretchRect\n", g_markAcc[i].name.c_str(),
                    v[bf2d9::ScDraw] / static_cast<double>(g_stageFrames), v[bf2d9::ScBegin] / static_cast<double>(g_stageFrames), v[bf2d9::ScPass] / static_cast<double>(g_stageFrames),
                    v[bf2d9::ScCommit] / static_cast<double>(g_stageFrames), v[bf2d9::ScLock] / static_cast<double>(g_stageFrames), v[bf2d9::ScTarget] / static_cast<double>(g_stageFrames),
                    v[bf2d9::ScStretch] / static_cast<double>(g_stageFrames));
        }
        std::memset(&counts, 0, sizeof counts);
#endif
    }
    std::fprintf(stderr, "[TEMP stage]   fence ring wait (inside presentTail)    %8.3f ms/frame  %8.2f polls/frame  %5.2f waits that needed a poll/frame\n", g_stageFenceTicks * ms, g_stageFencePolls / static_cast<double>(g_stageFrames), g_stageFenceWaits / static_cast<double>(g_stageFrames));
    g_stageFenceTicks = 0; g_stageFencePolls = 0; g_stageFenceWaits = 0;
    g_stageDrawTicks = g_stageTailTicks = g_stageIntervalTicks = g_stageNamedTicks = 0;
    g_stageFrames = 0;
}
}
void drawSamplerStart(unsigned long threadId);   // [TEMP] DrawSampler.cpp, BF2_DX_SAMPLER
void stageTimeEnter(const void* key, const char* name)
{
    if (!stageOn() || GetCurrentThreadId() != g_stageThread) return;
    const long long now = stageNow();
    if (g_stageCur != static_cast<size_t>(-1)) { g_stageAcc[g_stageCur].ticks += now - g_stageStart; g_stageNamedTicks += now - g_stageStart; }
    auto found = g_stageIndex.find(key);
    if (found == g_stageIndex.end()) { g_stageAcc.push_back({ name, 0, 0 }); found = g_stageIndex.emplace(key, g_stageAcc.size() - 1).first; }
    g_stageCur = found->second;
    ++g_stageAcc[g_stageCur].calls;
    g_stageStart = now;
}
void stageMark(const char* name)
{
    enhancedTimingPart(name, true);      // openbf2.gfx.enhanced.timing
#if defined(BF2_GFX_DX11)
    if (name) bf2rhi::slowframe::section(name);
#endif
    if (!stageOn() || GetCurrentThreadId() != g_stageThread) return;
    const long long now = stageNow();
    if (g_markCur != static_cast<size_t>(-1)) {
        g_markAcc[g_markCur].ticks += now - g_markStart;
        g_markAcc[g_markCur].named += g_stageNamedTicks - g_markNamed0;
        g_markCur = static_cast<size_t>(-1);
    }
#if defined(BF2_GFX_DX11)
    bf2d9::sectionIndex() = -1;
#endif
    if (!name) return;
    size_t i = 0;
    while (i < g_markAcc.size() && g_markAcc[i].name != name) ++i;
    if (i == g_markAcc.size()) g_markAcc.push_back({ name, 0, 0, 0 });
    g_markCur = i;
#if defined(BF2_GFX_DX11)
    if (i < bf2d9::SectionMax) bf2d9::sectionIndex() = static_cast<int>(i);
#endif
    ++g_markAcc[i].calls;
    g_markStart = now;
    g_markNamed0 = g_stageNamedTicks;
}
void stageTimeLeave()
{
    if (!stageOn() || g_stageCur == static_cast<size_t>(-1) || GetCurrentThreadId() != g_stageThread) return;
    const long long now = stageNow();
    g_stageAcc[g_stageCur].ticks += now - g_stageStart;
    g_stageNamedTicks += now - g_stageStart;
    g_stageCur = static_cast<size_t>(-1);
}
void stageFrameEnter()
{
    if (!stageOn()) { drawSamplerStart(GetCurrentThreadId()); return; }   // the sampler works without the stage timers
    g_stageThread = GetCurrentThreadId();   // the thread that runs drawStage
    drawSamplerStart(g_stageThread);   // [TEMP] BF2_DX_SAMPLER
    g_stageFrameStart = stageNow();
    if (g_stageLastFrameStart) g_stageIntervalTicks += g_stageFrameStart - g_stageLastFrameStart;
    g_stageLastFrameStart = g_stageFrameStart;
}
void stageFrameLeave()
{
#if defined(BF2_GFX_DX11)
    bf2rhi::slowframe::section("draw thread: outside drawStage");
#endif
    if (!stageOn() || GetCurrentThreadId() != g_stageThread) return;
    stageMark(0);
    stageTimeLeave();
    g_stageDrawTicks += stageNow() - g_stageFrameStart;
    if (++g_stageFrames >= 600) stageReport();
}
void stageFenceNote(long long ticks, unsigned polls) { if (!stageOn() || GetCurrentThreadId() != g_stageThread) return; g_stageFenceTicks += ticks; g_stageFencePolls += polls; if (polls) ++g_stageFenceWaits; }
long long stageFenceNow() { return stageOn() ? stageNow() : 0; }
void stageTailEnter() { if (stageOn() && GetCurrentThreadId() == g_stageThread) g_stageStart = stageNow(); }
void stageTailLeave() { if (stageOn() && GetCurrentThreadId() == g_stageThread) g_stageTailTicks += stageNow() - g_stageStart; }

// PE 0x10046EE0 / 0x10046EF0.
void QueueProfiler::begin() { if (t_drawWorker) return; g_currentQueueProfiler = this;
    stageTimeEnter(this, name.c_str());   // [TEMP] BF2_STAGETIMES
    enhancedTimingPart(name.c_str(), false);      // openbf2.gfx.enhanced.timing
#if defined(BF2_GFX_DX11)
    ::bf2gfx11::setDrawLabel(name.c_str());   // [TEMP] BF2_DX_DRAWSTATS: the layer counts draws per kind
#endif
}
void QueueProfiler::end() { if (t_drawWorker) return; g_currentQueueProfiler = g_defaultQueueProfiler;
    stageTimeLeave();   // [TEMP] BF2_STAGETIMES
    enhancedTimingPart(0, false);
#if defined(BF2_GFX_DX11)
    ::bf2gfx11::setDrawLabel(0);
#endif
}

// PE 0x10046E50; the index is unchecked.
unsigned int QueueProfiler::counter(unsigned int index) const { return untouched20[index]; }

// 0x10238438: one {short name, column heading} pair per counter. counterName answers the first;
// the two reports below head their columns with the second.
static const char* const kQueueProfilerCounterNames[16][2] =
{
    { "cnt", "draw" },    { "prim", "prim" },   { "vert", "vertex" }, { "vc", "vertC" },
    { "vcc", "vertCC" },  { "pc", "pixC" },     { "pcc", "pixCC" },   { "rs", "rndSta" },
    { "tex", "texture" }, { "ss", "smplSta" },  { "vb", "vertBuf" },  { "ib", "inxBuf" },
    { "vd", "vertDcl" },  { "vbl", "vbLock" },  { "ibl", "ibLock" },  { "fpv", "fedPVec" }
};

// PE 0x10046E30, the first pointer of each pair at 0x10238438.
const char* QueueProfiler::counterName(unsigned int index) const
{
    return kQueueProfilerCounterNames[index][0];
}

// The heading row both reports put above each table: every counter's column heading, "%8s ",
// then "shaderName".
static std::string queueProfilerHeadingRow()
{
    std::string heading;
    for (unsigned int i = 0; i != 16; ++i)
        heading += ::dice::hfe::formatString("%8s ", kQueueProfilerCounterNames[i][1]);
    heading += "shaderName\n";
    return heading;
}

// PE 0x10046F90. Unreachable in 1.50: no code or data references. The current frame's counters
// (+0x20) of every registered profiler as three tables: the totals, the totals per draw call
// (counter 0) and the totals scaled by the frames per second (+0x1B8), each row ending with the
// profiler's name. A profiler with no draw call this frame gets no row. The registry end is re-read
// on every step. The hidden result pointer arrives in ecx (whole-program calling convention).
// [INFERRED] name.
std::string queueProfilersFrameReport()
{
    const std::string heading = queueProfilerHeadingRow();
    std::string report;

    report += ::dice::hfe::formatString("\nFrame: Total\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->untouched20[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString("%8d ", static_cast<int>(profiler->untouched20[i]));
        report += profiler->name + "\n";
    }

    report += ::dice::hfe::formatString("\nFrame: Per draw\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->untouched20[0] == 0)
            continue;
        // Both counters convert exactly as unsigned; the quotient rounds to the double argument.
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString(
                "%8.2f ", static_cast<double>(profiler->untouched20[i])
                              / static_cast<double>(profiler->untouched20[0]));
        report += profiler->name + "\n";
    }

    report += ::dice::hfe::formatString("\nFrame: Per second\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->untouched20[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
        {
            // fild (unsigned), fmul by the float, fistp under a chop control word.
#if !defined(_MSC_VER) || defined(BF2X87_CLIENT_FLOAT)
            // [CHOSEN, not recovered] Keep the x87 extended product ahead of the truncation.
            const int perSecond = bf2x87::toIntTruncate(bf2x87::mul(
                bf2x87::wide(profiler->untouched20[i]), bf2x87::wide(profiler->framesPerSecond)));
#else
            const int perSecond = static_cast<int>(
                static_cast<double>(profiler->untouched20[i]) * profiler->framesPerSecond);
#endif
            report += ::dice::hfe::formatString("%8d ", perSecond);
        }
        report += profiler->name + "\n";
    }
    return report;
}

// PE 0x100473B0. Unreachable in 1.50: no code or data references. The accumulated statistics:
// first the "Total" profiler's average and peak megabytes of vertex-buffer (resource group 1),
// index-buffer (2), texture (0) and all memory (the three sums added, the peaks added as unsigned),
// the averages over its frame count (+0x120); then four tables over every registered profiler with
// accumulated draw calls (+0x60 counter 0): the accumulated counters over the frame count, the
// same per draw call, the maxima (+0xA0) and the minima (+0xE0). The hidden result pointer arrives
// in ecx. [INFERRED] name.
std::string queueProfilersAccumulatedReport()
{
    const double kMegabyte = 1.0 / 1048576.0;                // 0x35800000, exact
    std::string report;
    const QueueProfiler* const total = g_totalQueueProfiler;
    const double frames = static_cast<double>(total->count120);
    const QueueProfiler::ResourceGroup* const groups = total->resources;

    report += ::dice::hfe::formatString("%-20s Avg: %6.2f Max: %6.2f\n", "VertexBufferMemory",
                                        static_cast<double>(groups[1].sum) / frames * kMegabyte,
                                        static_cast<double>(groups[1].peak) * kMegabyte);
    report += ::dice::hfe::formatString("%-20s Avg: %6.2f Max: %6.2f\n", "IndexBufferMemory",
                                        static_cast<double>(groups[2].sum) / frames * kMegabyte,
                                        static_cast<double>(groups[2].peak) * kMegabyte);
    report += ::dice::hfe::formatString("%-20s Avg: %6.2f Max: %6.2f\n", "TextureMemory",
                                        static_cast<double>(groups[0].sum) / frames * kMegabyte,
                                        static_cast<double>(groups[0].peak) * kMegabyte);
    const unsigned int peak = groups[2].peak + groups[1].peak + groups[0].peak;
    const double sum = static_cast<double>(groups[2].sum) + static_cast<double>(groups[1].sum)
                     + static_cast<double>(groups[0].sum);
    report += ::dice::hfe::formatString("%-20s Avg: %6.2f Max: %6.2f\n", "TotalMemory",
                                        sum / frames * kMegabyte,
                                        static_cast<double>(peak) * kMegabyte);

    const std::string heading = queueProfilerHeadingRow();

    report += ::dice::hfe::formatString("\nAccumulated: Average\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->words60[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString(
                "%8.1f ", static_cast<double>(profiler->words60[i])
                              / static_cast<double>(profiler->count120));
        report += profiler->name + "\n";
    }

    report += ::dice::hfe::formatString("\nAccumulated: Per draw\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->words60[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString(
                "%8.1f ", static_cast<double>(profiler->words60[i])
                              / static_cast<double>(profiler->words60[0]));
        report += profiler->name + "\n";
    }

    report += ::dice::hfe::formatString("\nAccumulated: Max\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->words60[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString("%8d ", static_cast<int>(profiler->wordsA0[i]));
        report += profiler->name + "\n";
    }

    report += ::dice::hfe::formatString("\nAccumulated: Min\n") + heading;
    for (std::vector<QueueProfiler*>::const_iterator it = g_activeQueueProfilers->begin();
         it != g_activeQueueProfilers->end(); ++it)
    {
        const QueueProfiler* const profiler = *it;
        if (profiler->words60[0] == 0)
            continue;
        for (unsigned int i = 0; i != 16; ++i)
            report += ::dice::hfe::formatString("%8d ", static_cast<int>(profiler->wordsE0[i]));
        report += profiler->name + "\n";
    }
    return report;
}

// The registry walks below skip slot 0 (the "Total" profiler), re-read the registry vector on every
// step and stop at its end. [INFERRED] names. All five are unreachable in 1.50: no code or data
// references.

// PE 0x10047B10 (value in cl): sets the selection byte (+0x1C5) of every profiler but the first.
void queueProfilersSelectAll(unsigned char selected)
{
    for (std::size_t index = 1; index < g_queueProfilers.size(); ++index)
        g_queueProfilers[index]->flag1C5 = selected;
}

// PE 0x10047BB0 (prefix in ecx, value in dl): sets the selection byte of every profiler whose name
// starts with the prefix, compared case-insensitively over the prefix length.
void queueProfilersSelectByPrefix(const std::string& prefix, unsigned char selected)
{
    for (std::size_t index = 1; index < g_queueProfilers.size(); ++index)
    {
#if defined(_WIN32)
        const int compared = ::_strnicmp(g_queueProfilers[index]->name.c_str(), prefix.c_str(), prefix.length());
#else
        const int compared = ::strncasecmp(g_queueProfilers[index]->name.c_str(), prefix.c_str(), prefix.length());
#endif
        if (compared == 0)
            g_queueProfilers[index]->flag1C5 = selected;
    }
}

// PE 0x10047C30 (needle in ecx, value in dl): sets the selection byte of every profiler whose name
// contains the needle.
void queueProfilersSelectByName(const std::string& needle, unsigned char selected)
{
    for (std::size_t index = 1; index < g_queueProfilers.size(); ++index)
    {
        if (g_queueProfilers[index]->name.find(needle.c_str(), 0, needle.length()) != std::string::npos)
            g_queueProfilers[index]->flag1C5 = selected;
    }
}

// PE 0x10047CA0 (value in cl): sets +0x1C4 on every selected profiler.
void queueProfilersSetEnabledOnSelected(unsigned char enabled)
{
    for (std::size_t index = 1; index < g_queueProfilers.size(); ++index)
    {
        if (g_queueProfilers[index]->flag1C5)
            g_queueProfilers[index]->flag1C4 = enabled;
    }
}

// PE 0x10047D40: sets +0x1C8 on every selected profiler.
void queueProfilersSetScaleOnSelected(float scale)
{
    for (std::size_t index = 1; index < g_queueProfilers.size(); ++index)
    {
        if (g_queueProfilers[index]->flag1C5)
            g_queueProfilers[index]->scale1C8 = scale;
    }
}

std::vector<QueueProfiler*> g_queueProfilers; // PE 0x1023E81C
std::vector<QueueProfiler*>* g_activeQueueProfilers = &g_queueProfilers; // PE 0x1023E82C
unsigned int g_nextQueueProfilerId = 0;       // PE 0x1023ED38
// PE 0x101CC920 / 0x101CC960; CRT entries 0x1023608C / 0x10236090 prove this order.
QueueProfiler g_queueProfilerTotal(std::string("Total"));
QueueProfiler g_queueProfilerOther(std::string("Other"));
QueueProfiler* g_totalQueueProfiler = &g_queueProfilerTotal;    // PE 0x1023EA98
QueueProfiler* g_defaultQueueProfiler = &g_queueProfilerOther;  // PE 0x1023EACC
QueueProfiler* g_currentQueueProfiler = &g_queueProfilerOther;  // PE 0x10238430

// [CHOSEN, not recovered] entries added after the packet extract get their object block copy in RenderQueue::add.
extern bool g_renderPacketActiveSide[4];   // render 6: one flag per ring side
void renderPacketLateEntry(RenderQueueEntry* entry);
bool renderPacketSkipUnbuilt(const RenderQueueEntry* entry);   // openbf2.mt.unbuiltBones
void renderPacketExtractWaitIfOwner();

namespace {

extern void* const kRenderQueueVtable[8];

// [CHOSEN, not recovered] openbf2.mt.queueList: per ring side, the queues that got an entry since the last packet sweep of that
// side. Each side is used by one thread at a time, as the entry lists are. Queues are destroyed only while no frame is drawn.
struct RenderQueue;
std::vector<RenderQueue*> g_filledQueues[4];
thread_local std::vector<LateQueueEntry>* t_lateEntries = 0;      // openbf2.mt.worldBeside: where add() puts entries instead of in the queue
bool g_queueRanksValid = false;      // false: flushWorldPass numbers its queues again

// Render queue with draw/sort modes, reusable entry storage, and a shared technique key.
// Transparent passes temporarily apply the six alpha-state overrides.

struct RenderQueue
{
    // PE 0x1003B330.
    explicit RenderQueue(const std::string& title)
        : vptr(kRenderQueueVtable), drawMode(0), sortMode(1), profiler(title)
        , enabled(1), name(title), transparentPass(0), sharedKey(0), worldRank(0)
    {
        for (unsigned int side = 0; side < 4; ++side)
        {
            listed[side] = false;
            oneShader[side] = 0;
            mixedShaders[side] = false;
        }
        arranged = false;
        g_queueRanksValid = false;
    }

    // PE 0x1003B2E0; member destruction releases name, entries, then profiler.
    ~RenderQueue()
    {
        vptr = kRenderQueueVtable;
        for (unsigned int side = 0; side < 4; ++side)
            if (listed[side])
                g_filledQueues[side].erase(std::remove(g_filledQueues[side].begin(), g_filledQueues[side].end(), this),
                                           g_filledQueues[side].end());
    }

    void* const*  vptr;              // +0x000
    unsigned int  field04;           // +0x004
    unsigned int  drawMode;          // +0x008  (ctor: 0)
    unsigned int  sortMode;          // +0x00C  (ctor: 1)
    QueueProfiler profiler;                // +0x010
    // [CHOSEN, not recovered] +0x278 in retail is one vector; render 6 keeps one per ring side (the queue is allocated with
    // sizeof(RenderQueue), nothing outside this file reads the member by offset).
    std::vector<RenderQueueEntry*> entriesSide[4];
    std::vector<RenderQueueEntry*>& entriesNow() { return entriesSide[t_ringSide & 3u]; }
    bool listed[4];                  // in g_filledQueues of the side
    unsigned int worldRank;          // openbf2.mt.queueList: 1 + the place in the order of flushWorldPass, 0 = not one of its queues
    /// Appends an entry and lists the queue for the packet sweep.
    void append(RenderQueueEntry* entry)
    {
        const unsigned int side = t_ringSide & 3u;
        if (!listed[side])
        {
            listed[side] = true;
            g_filledQueues[side].push_back(this);
        }
        if (entriesSide[side].empty())
        {
            oneShader[side] = entry->shader;
            mixedShaders[side] = false;
        }
        else if (entry->shader != oneShader[side])
            mixedShaders[side] = true;
        entriesSide[side].push_back(entry);
    }
    /// Calls `with` for every shader that this side's entries use; a shader may come more than once. A queue normally holds the entries of one shader, and then no entry is read.
    template <class Fn> void eachShader(Fn with)
    {
        const std::vector<RenderQueueEntry*>& entries = entriesNow();
        if (!mixedShaders[t_ringSide & 3u])
        {
            if (!entries.empty())
                with(oneShader[t_ringSide & 3u]);
            return;
        }
        for (std::size_t i = 0; i < entries.size(); ++i)
            with(entries[i]->shader);
    }
    const void* oneShader[4];        // the shader of the entries of each side, unless mixedShaders
    bool mixedShaders[4];
    bool arranged;                   // BF2_DX_CTXSPLIT: a part of another queue, its entries stand in drawing order already
    unsigned char enabled;           // +0x288
    unsigned char pad289[3];
    std::string  name;              // +0x28C
    unsigned char transparentPass;   // +0x2A8
    unsigned char pad2A9[3];
    unsigned int  sharedKey;         // +0x2AC

    void arrange();                             // the sort of flushWithArg
    void arrangeByMaterial();                   // BF2_DX_CTXSPLIT: arrange(), then the order in which the draw walk takes the entries
    void flushWithArg(unsigned char runDraws);  // +0x08
    void flush();                               // +0x0C
    void setSharedString(const std::string* value);   // +0x10
    void drawWalkNear();                        // +0x14
    void drawWalkDefault();                     // +0x18
    void add(RenderQueueEntry* entry);          // +0x04
};

void passJobsDeferAdd(RenderQueue* queue, RenderQueueEntry* entry);     // ObjectPassJobs.h, defined below

// Initializes queue modes, storage, and flags.

RenderQueue* renderQueueConstruct(void* storage, const char* queueName)
{
    return new (storage) RenderQueue(std::string(queueName));
}

inline unsigned int& queueSortMode(void* q)
{
    return static_cast<RenderQueue*>(q)->sortMode;
}


// Returns the per-entry camera distance used by queue sorting: the float the StaticMesh draw
// stores in the object block's +0x220 word.
inline float entryCameraDistance(const RenderQueueEntry* e)
{
    return *reinterpret_cast<const float*>(
        &static_cast<const Ra::RaObjectParameters*>(e->objectParameters)->tail220);
}

// [CHOSEN, not recovered] BF2_DX_OBJSTEP (z-fighting fix 3, off by default): at equal camera distance the order of two entries is fixed by the world position of the object
// (the world matrix translation in the object block), so the same object wins in every frame and on every thread. Same switch as the view-space push in StaticMesh.cpp.
inline bool entryObjectOrderOn()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_OBJSTEP"); return e && std::atol(e) > 0; }();
    return on;
}
inline bool entryObjectBefore(const RenderQueueEntry* a, const RenderQueueEntry* b)
{
    const float* const ta = &static_cast<const Ra::RaObjectParameters*>(a->objectParameters)->world.value[12];
    const float* const tb = &static_cast<const Ra::RaObjectParameters*>(b->objectParameters)->world.value[12];
    for (int i = 0; i < 3; ++i)
        if (ta[i] != tb[i]) return ta[i] < tb[i];
    return false;
}

// Sort mode 1: front to back.
struct RenderEntryNearerFirst
{
    bool operator()(RenderQueueEntry* a, RenderQueueEntry* b) const
    {
        const float da = entryCameraDistance(a), db = entryCameraDistance(b);
        if (da != db || !entryObjectOrderOn()) return da < db;
        return entryObjectBefore(a, b);
    }
};

// Sort mode 2: back to front for transparency, additive, and glow queues.
struct RenderEntryFartherFirst
{
    bool operator()(RenderQueueEntry* a, RenderQueueEntry* b) const
    {
        const float da = entryCameraDistance(a), db = entryCameraDistance(b);
        if (da != db || !entryObjectOrderOn()) return da > db;
        return entryObjectBefore(a, b);
    }
};

// [CHOSEN, not recovered] "queuegroup": inside one opaque shader queue, entries of the same technique and
// material are drawn next to each other. Distance still comes first in steps that double (under 16 m, 16-32 m,
// 32-64 m, ...), so near objects are still drawn before far ones. Only for the default draw walk (night maps):
// the walk of day maps (drawWalkNear) groups by material itself.
inline int entryDistanceBand(float distance)
{
    int bits;
    std::memcpy(&bits, &distance, sizeof(bits));
    const int octave = (bits >> 23) - 127;       // negative distances and NaN only change the group, not the set
    const int octaveClamped = octave < 3 ? 3 : octave;
    // [CHOSEN, not recovered] BF2_DX_BANDSHIFT=N (test switch, default 0 = the shipped octave bands): 2^N octaves per band, so more equal objects stand together; near objects still come before far ones.
    static const int shift = [] { const char* v = std::getenv("BF2_DX_BANDSHIFT"); const int n = v ? std::atoi(v) : 0; return n < 0 ? 0 : (n > 8 ? 8 : n); }();
    return octaveClamped >> shift;
}

struct RenderEntryGrouped
{
    bool operator()(RenderQueueEntry* a, RenderQueueEntry* b) const
    {
        const float da = entryCameraDistance(a);
        const float db = entryCameraDistance(b);
        const int bandA = entryDistanceBand(da);
        const int bandB = entryDistanceBand(db);
        if (bandA != bandB)
            return bandA < bandB;
        if (a->techniqueKey != b->techniqueKey)
            return a->techniqueKey < b->techniqueKey;
        if (a->material != b->material)
            return a->material < b->material;
        if (da == db && entryObjectOrderOn()) return entryObjectBefore(a, b);
        return da < db;
    }
};

// The material's +0x04 - StaticMeshMaterial::applyStreams(shader), bool in al - by slot, exactly as
// both walks dispatch it.
inline bool materialApplyStreams(void* material, Ra::RaShader* shader)
{
    typedef unsigned char (__thiscall* ApplyStreamsFn)(void*, void*);
    return reinterpret_cast<ApplyStreamsFn>((*static_cast<void***>(material))[1])(
        material, shader) != 0;
}

// A queue's own +0x04 (add), by slot, as the first-person walk's fallback dispatches it.
inline void queueAddThroughTable(void* queue, RenderQueueEntry* entry)
{
    typedef void (__thiscall* AddFn)(void*, RenderQueueEntry*);
    reinterpret_cast<AddFn>((*static_cast<void***>(queue))[1])(queue, entry);
}

// slot +0x08, sub_1003B1F0 (0xEF B) - flush.  The empty path IS the menu path: disabled, a null
// vector or a zero count return before anything is touched.  Without draws the vector is simply
// emptied.  With them: sort by mode, walk - the first-person walk only for drawMode 1 off the
// expansion pack, else the default one, both by vtable - then empty the vector.
// sub_1003BF30 is `vector<Entry*>::resize(0, 0)` on the vector at +0x278, NOT a "latch reset" as
// an earlier comment here said; on pointers that is exactly clear().
void RenderQueue::flushWithArg(unsigned char runDraws)
{
    if (!enabled)
        return;
    if (entriesNow().empty())                                           // a null vector or a zero count
        return;
    if (!runDraws)
    {
        entriesNow().clear();                                           // sub_1003BF30(0, 0)
        return;
    }

    profiler.begin();                                              // PE 0x10046EE0
    if (!arranged)
        arrange();

    typedef void (__thiscall* WalkFn)(void*);
    if (drawMode != 1u || rendererIsExpansionPack())              // renderer +0xAC
        reinterpret_cast<WalkFn>(vptr[0x18 / 4])(this);
    else
        reinterpret_cast<WalkFn>(vptr[0x14 / 4])(this);

    entriesNow().clear();                                               // sub_1003BF30(0, 0)
    QueueProfiler::end();                                          // PE 0x10046EF0
}

// The sort of flushWithArg, by the mode of the queue.
void RenderQueue::arrange()
{
    // The shader queues are the opaque ones; the fixed table queues (RSMT...) keep the retail order.
    if (sortMode == 1u && !transparentPass && ::dice::hfe::perfcache::on(::dice::hfe::perfcache::QueueGroup)
        && (drawMode != 1u || rendererIsExpansionPack()) && name.compare(0, 4, "RSMT") != 0)
    {
        std::sort(entriesNow().begin(), entriesNow().end(), RenderEntryGrouped());
    }
    else if (sortMode == 1u)
        std::sort(entriesNow().begin(), entriesNow().end(), RenderEntryNearerFirst());
    else if (sortMode == 2u)
        std::sort(entriesNow().begin(), entriesNow().end(), RenderEntryFartherFirst());
}

// [CHOSEN, not recovered] BF2_DX_CTXSPLIT: drawWalkNear takes all entries of the first material, then those of the next one that is left. With the entries in that order a queue can be cut
// anywhere, and its parts, walked one after the other, draw the same things in the same order. Draw thread only.
void RenderQueue::arrangeByMaterial()
{
    arrange();
    if (drawMode != 1u || rendererIsExpansionPack())
        return;                                                         // drawWalkDefault goes through the entries as they stand
    std::vector<RenderQueueEntry*>& entries = entriesNow();
    // A table of materials with open addressing; a place counts only when it carries the number of this call, so nothing is cleared.
    struct Place { const void* material; unsigned int group, call; };
    static std::vector<Place> s_places;
    static unsigned int s_call = 0;
    static std::vector<unsigned int> s_groupOf, s_start;
    static std::vector<RenderQueueEntry*> s_out;
    std::size_t size = 256;
    while (size < 2 * entries.size())
        size *= 2;
    if (s_places.size() < size || !++s_call)
    {
        s_places.assign((std::max)(size, s_places.size()), Place());
        s_call = 1;
    }
    const std::size_t mask = s_places.size() - 1;
    unsigned int next = 0;
    s_groupOf.resize(entries.size());
    s_start.assign(1, 0u);
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const void* const material = entries[i]->material;
        std::size_t at = (reinterpret_cast<std::uintptr_t>(material) >> 4) * 2654435761u >> 8 & mask;
        while (s_places[at].call == s_call && s_places[at].material != material)
            at = (at + 1) & mask;
        if (s_places[at].call != s_call)
        {
            s_places[at] = { material, next++, s_call };
            s_start.push_back(0u);
        }
        const unsigned int group = s_places[at].group;
        s_groupOf[i] = group;
        ++s_start[group + 1];
    }
    for (std::size_t g = 1; g < s_start.size(); ++g)
        s_start[g] += s_start[g - 1];
    s_out.resize(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
        s_out[s_start[s_groupOf[i]]++] = entries[i];
    std::copy(s_out.begin(), s_out.end(), entries.begin());
}

// Draws entries while batching shader, technique, pass, and material changes.
// A failed stream bind skips the entry; transparent draws reapply alpha states.
// Ends only passes and effects successfully begun.
// PE 0x1003ADC0 (table 0x101E1848 slot +0x18).
void RenderQueue::drawWalkDefault()
{
    Ra::RaShader* shader     = 0;
    int           begunPass  = -1;
    int           activePass = -1;
    unsigned int  passCount  = 0;
    void*         lastMaterial = 0;
    unsigned int  lastKey    = 0;
    const bool    runs       = drawRunMode(DrawRunMeshes) != 0;    // [CHOSEN, not recovered] BF2_DX_DRAWRUN (Ra/RaDrawRun.h)
    bool          run        = false;

    for (unsigned int i = 0; ; ++i)
    {
        // Re-read every iteration: a draw may append to this queue.
        if (i >= static_cast<unsigned int>(entriesNow().size()))
            break;
        RenderQueueEntry* const e = entriesNow()[i];
        bool shaderChanged = false;

        if (sharedKey)
            e->techniqueKey = sharedKey;

        if (!(shader == e->shader && lastKey == e->techniqueKey))
        {
            if (shader)
            {
                if (run)
                {
                    Ra::raDrawRunClose();
                    run = false;
                }
                if (activePass != -1)
                {
                    shader->endPass();
                    activePass = -1;
                }
                if (begunPass != -1)
                {
                    shader->end();                                 // +0x0C
                    begunPass = -1;
                }
            }
            shader  = e->shader;
            lastKey = e->techniqueKey;
            shader->m_queueProfiler = &profiler;
            shaderChanged = true;
            passCount = shader->begin(e);                          // +0x08
            if (passCount)
                begunPass = 0;
        }

        if (passCount)
        {
            for (int pass = begunPass; pass < static_cast<int>(passCount); ++pass)
            {
                if (activePass != pass)
                {
                    if (activePass != -1)
                        shader->endPass();
                    shader->beginPass(static_cast<unsigned int>(pass));
                    activePass = pass;
                }

                bool draw;
                if (!shaderChanged && lastMaterial == e->material)
                {
                    draw = true;
                }
                else
                {
                    shaderChanged = false;
                    lastMaterial  = e->material;
                    draw = materialApplyStreams(e->material, shader);   // material +0x04
                }

                // openbf2.mt.unbuiltBones: its bones were left live by the extract; it is left out of this one frame.
                if (draw && !renderPacketSkipUnbuilt(e))
                {
                    const DrawRunAnswer answer = run ? shader->runDraw(e, e) : DrawRunNormal;
                    if (answer == DrawRunDone)
                        continue;
                    shader->applyTemplateParameters(e);            // +0x14
                    shader->applyInstanceParameters(e);            // +0x10
                    if (transparentPass)
                    {
                        stateManagerSetRenderState(15, 1);         // D3DRS_ALPHATESTENABLE
                        stateManagerSetRenderState(24, 0);         // D3DRS_ALPHAREF
                        stateManagerSetRenderState(25, 5);         // D3DRS_ALPHAFUNC = greaterequal
                        stateManagerSetRenderState(27, 1);         // D3DRS_ALPHABLENDENABLE
                        stateManagerSetRenderState(19, 5);         // D3DRS_SRCBLEND = srcalpha
                        stateManagerSetRenderState(20, 6);         // D3DRS_DESTBLEND = invsrcalpha
                    }
                    shader->draw(e);                               // +0x18
                    if (answer == DrawRunCheck)
                    {
                        if (!Ra::raDrawRunCompare())
                            drawRunDetail("check: difference with shader ", shader->m_name.c_str());
                    }
                    else if (runs)
                    {
                        // The entries that follow with this shader and technique.
                        unsigned int next = i + 1;
                        const unsigned int end = static_cast<unsigned int>(entriesNow().size());
                        while (next < end && next - i <= 64u && entriesNow()[next]->shader == shader && (sharedKey || entriesNow()[next]->techniqueKey == lastKey))
                            ++next;
                        run = passCount == 1 && shader->runOpen(e, e, next - i - 1);
                    }
                }
            }
            begunPass = 0;
        }
    }

    if (run)
        Ra::raDrawRunClose();
    if (shader)
    {
        if (activePass != -1)
            shader->endPass();
        if (begunPass != -1)
            shader->end();
    }
}

// Draws first-person entries with the first entry's shader and pass 0, grouped by material.
// Consumes drawn entries; failed stream bindings requeue entries on the default shader.
// PE 0x1003AFC0
void RenderQueue::drawWalkNear()
{
    if (!enabled)
        return;
    if (entriesNow().empty())
        return;

    // The element pointer is re-read after every call that can append: a fallback add below may
    // push onto this very queue and move its storage.
    RenderQueueEntry** items = &entriesNow()[0];
    Ra::RaShader* const shader = items[0]->shader;
    shader->m_queueProfiler = &profiler;
    if (!shader->begin(items[0]))                                  // +0x08
        return;
    shader->beginPass(0);
    const unsigned int count = static_cast<unsigned int>(entriesNow().size());
    const bool lean = ::dice::hfe::mt::value(::dice::hfe::mt::DrawLean) != 0;
    // [CHOSEN, not recovered] BF2_DX_DRAWRUN (Ra/RaDrawRun.h). While a run is open the effect keeps the template values of the entry that opened it: the entries whose template values the effect
    // and the run have are noted here, and the set of a new material is applied by the first entry that needs it.
    const bool runs = drawRunMode(DrawRunMeshes) != 0;
    bool run = false;
    unsigned int left = count;
    RenderQueueEntry* effectTemplates = 0;
    RenderQueueEntry* runTemplates = 0;

    for (unsigned int i = 0; i < count; )
    {
        items = &entriesNow()[0];
        void* const material = items[i]->material;
        const bool applied = materialApplyStreams(material, shader);   // material +0x04
        items = &entriesNow()[0];
        RenderQueueEntry* const templates = items[i];
        if (!run)
        {
            shader->applyTemplateParameters(templates);            // +0x14
            effectTemplates = templates;
        }

        for (unsigned int j = i; j < count; ++j)
        {
            if (lean)
            {
                // [CHOSEN, not recovered] openbf2.mt.drawLean: only a drawn entry can move the storage.
                RenderQueueEntry* const* at = items + j;
                RenderQueueEntry* const* const end = items + count;
                while (at != end && !(*at && (*at)->material == material))
                    ++at;
                j = static_cast<unsigned int>(at - items);
                if (j == count)
                    break;
            }
            else
                items = &entriesNow()[0];
            RenderQueueEntry* const e = items[j];
            if (e && e->material == material)
            {
                items[j] = 0;
                --left;
                if (!applied)
                {
#if defined(BF2_GFX_DX11)
                    // [CHOSEN, not recovered] open point R10 (openbf2.mt.drawContexts): the fallback adds the entry to the shared g_filledQueues / the "default" queue, which the draw thread
                    // sweeps and flushes. A worker that plays a list must not touch them; the entry (a draw with starving streams: content error) is dropped there, once logged.
                    if (::bf2gfx11::onContextThread())
                    {
                        static std::atomic<unsigned int> s_dropped(0);
                        static std::atomic<unsigned int> s_nextLine(1);
                        const unsigned int dropped = s_dropped.fetch_add(1) + 1;
                        unsigned int line = s_nextLine.load();
                        if (dropped >= line && s_nextLine.compare_exchange_strong(line, line * 10))      // the 1st, 10th, 100th ...
                            ::renddx9abi::logf("[ctx] %u draw(s) with starving streams dropped in context workers, this one in the shader %s (the fallback queue belongs to the draw thread)",
                                               dropped, e->shader ? e->shader->m_name.c_str() : "(none)");
                        items = &entriesNow()[0];
                        continue;
                    }
#endif
                    Ra::RaShader* const fallback = Ra::getShader(
                        static_cast<Ra::RaShaderTable*>(g_renderQueues),
                        std::string("default"), false);
                    queueAddThroughTable(fallback->queue(), e);    // its queue's +0x04
                }
                else if (!renderPacketSkipUnbuilt(e))         // openbf2.mt.unbuiltBones
                {
                    const DrawRunAnswer answer = run ? shader->runDraw(runTemplates == templates ? 0 : templates, e) : DrawRunNormal;
                    if (answer != DrawRunNormal)
                        runTemplates = templates;
                    if (answer != DrawRunDone)
                    {
                        if (effectTemplates != templates)
                        {
                            shader->applyTemplateParameters(templates);
                            effectTemplates = templates;
                        }
                        shader->applyInstanceParameters(e);        // +0x10
                        shader->draw(e);                           // +0x18
                        if (answer == DrawRunCheck)
                        {
                            if (!Ra::raDrawRunCompare())
                                drawRunDetail("check: difference with shader ", shader->m_name.c_str());
                        }
                        else if (runs)
                        {
                            run = shader->runOpen(templates, e, left);
                            runTemplates = templates;
                        }
                    }
                }
                items = &entriesNow()[0];
            }
        }

        items = &entriesNow()[0];
        while (!items[i])
        {
            if (++i >= count)
                goto done;
        }
    }
done:
    if (run)
        Ra::raDrawRunClose();
    shader->endPass();
    shader->end();                                                 // +0x0C
}


void RD9_THUNK rq_flushWithArg(void* self RD9_THUNK_EDX, unsigned char runDraws)
{
    static_cast<RenderQueue*>(self)->flushWithArg(runDraws);
}

// slot +0x0C, sub_1003ACF0 - flush(1) behind the reentrancy byte.
void RenderQueue::flush()
{
    transparentPass = 1;
    flushWithArg(1);
    transparentPass = 0;
}

void RD9_THUNK rq_flushNoArg(void* self RD9_THUNK_EDX)
{
    static_cast<RenderQueue*>(self)->flush();
}

// sub_1000D600 on the block the renderer's slot +0x6C returns (this + 0x108):
//     category = block[5]; ++block[category + 1]; ++block[4]
// - a per-category draw counter and the frame total.  Texture.cpp reaches the same block for its
// texture count; the category word is whatever the current pass set it to.
void renderStatsCountDraw()
{
    IRenderer* const renderer = static_cast<IRenderer*>(g_rendererBase);
    unsigned int* const stats = static_cast<unsigned int*>(renderer->getRenderStats());
    const unsigned int category = stats[5];
    ++stats[category + 1];
    ++stats[4];
}


// slot +0x04, sub_1003B170 - add an entry.  (it was a frontier while nothing
// recovered could enqueue).  Three steps, in shipped order: a disabled queue drops the entry on
// the floor; an entry with no shader is given the Ra table's "default" shader (getShader with
// skipFileCheck = false); the renderer's draw statistics are bumped; the entry is pushed.

// The push is sub_1003C120 - the inline "room left in the block" fast path, else _Insert_n(1) -
// on the entry vector at +0x278, i.e. push_back.

// PE 0x1003B170
void RenderQueue::add(RenderQueueEntry* entry)
{
    if (!enabled)
        return;

    // [CHOSEN, not recovered] openbf2.mt.objectJobs: the game thread adds the entry later, in the original order.
    if (passjobs::active())
    {
        passJobsDeferAdd(this, entry);
        return;
    }

    if (!entry->shader)
    {
        entry->shader = Ra::getShader(static_cast<Ra::RaShaderTable*>(g_renderQueues),
                                      std::string("default"), false);
    }

    // [CHOSEN, not recovered] An add by the thread that started an async extract would grow a vector the sweep is reading:
    // wait for the sweep first. Nothing in that window is known to add entries; this keeps it safe if something does.
    renderPacketExtractWaitIfOwner();

    if (g_renderPacketActiveSide[t_ringSide & 3u] && entry->objectParameters)
        renderPacketLateEntry(entry);

    if (t_lateEntries)      // the draw thread is flushing the queues now
    {
        const LateQueueEntry late = { this, entry };
        t_lateEntries->push_back(late);
        return;
    }
    renderStatsCountDraw();

    append(entry);
}

void RD9_THUNK rq_add(void* self RD9_THUNK_EDX, RenderQueueEntry* entry)
{
    static_cast<RenderQueue*>(self)->add(entry);
}

// slot +0x10, sub_1003ACD0 - hash the string it is handed (sub_1003ABB0) and keep the hash.
// Not a pointer park, as this comment once said: the default walk stamps the value into every
// entry's techniqueKey and RaShader::begin looks it up in the technique map, which is keyed by the
// same hash of each technique's name - so "draw_1p" selects a shader's draw_1p technique.  No
// null test on the string, as shipped.
void RenderQueue::setSharedString(const std::string* value)
{
    sharedKey = raHashString(*value);
}

void RD9_THUNK rq_setSharedString(void* self RD9_THUNK_EDX, const std::string* str)
{
    static_cast<RenderQueue*>(self)->setSharedString(str);
}

// PE 0x1003C410.
void* RD9_THUNK rq_slot00(void* self RD9_THUNK_EDX, unsigned int flags)
{
    static_cast<RenderQueue*>(self)->~RenderQueue();
    if (flags & 1u)
        ::renddx9abi::engineFree(self);
    return self;
}

void RD9_THUNK rq_drawWalkNear(void* self RD9_THUNK_EDX)
{
    static_cast<RenderQueue*>(self)->drawWalkNear();
}

void RD9_THUNK rq_drawWalkDefault(void* self RD9_THUNK_EDX)
{
    static_cast<RenderQueue*>(self)->drawWalkDefault();
}

extern void* const kRenderQueueVtable[8] =
{
    reinterpret_cast<void*>(&rq_slot00),          // +0x00
    reinterpret_cast<void*>(&rq_add),             // +0x04
    reinterpret_cast<void*>(&rq_flushWithArg),    // +0x08
    reinterpret_cast<void*>(&rq_flushNoArg),      // +0x0C
    reinterpret_cast<void*>(&rq_setSharedString), // +0x10
    reinterpret_cast<void*>(&rq_drawWalkNear),    // +0x14
    reinterpret_cast<void*>(&rq_drawWalkDefault), // +0x18
    0                                             // +0x1C  null in the shipped table too
};

// The file-scope "draw_1p" string (unk_1023E704, built once behind dword_1023E720's bit 0) the
// table hands to the eight first-person-family queues.
const std::string& sharedDraw1pString()
{
    static const std::string s("draw_1p");
    return s;
}


// The named render-queue table: Ra::RaShaderTable's members (the queue slots, the default shader -
// the +0x84 world-pass owner - the shader map and the +0x94/+0xA4 queue collections) with the
// queue-typed operations this file performs on them.

struct RenderQueueTable : Ra::RaShaderTable
{
    ~RenderQueueTable();
    RenderQueue* queue(unsigned int index) const { return static_cast<RenderQueue*>(slots[index]); }

    void flushWorldPass();
};

extern void* const kRenderQueueTableVtable[1];

// PE 0x10042030 / 0x10042055 / 0x10042080 / 0x100420B2. These objects use the
// existing manual tables, whose first slot remains a deleting thunk on native builds.
// [CHOSEN, not recovered] Typed call facade for that shared deleting-slot contract.
class QueueTableObject
{
public:
    virtual void* destroy(unsigned int flags) = 0;
};

void deleteQueueTableObject(void* object)
{
    static_cast<QueueTableObject*>(object)->destroy(1);
}

// PE 0x10042010. Queue ownership in the two vectors precedes shaders, then the fixed slots.
RenderQueueTable::~RenderQueueTable()
{
    vptr = kRenderQueueTableVtable;
    for (std::vector<void*>::iterator it = worldQueues.begin(); it != worldQueues.end(); ++it)
        if (*it)
            deleteQueueTableObject(*it);
    for (std::vector<void*>::iterator it = pointLightQueues.begin();
         it != pointLightQueues.end(); ++it)
        if (*it)
            deleteQueueTableObject(*it);
    while (!shaders.empty())
    {
        std::map<std::string, Ra::RaShader*>::iterator it = shaders.begin();
        if (it->second)
            deleteQueueTableObject(it->second);
        shaders.erase(it);
    }
    for (unsigned int i = 0; i != 32; ++i)
        if (slots[i])
            deleteQueueTableObject(slots[i]);
    // Native member destruction releases pointLightQueues, worldQueues, then the empty map.
}

// PE 0x10043BE0, table 0x101E1BFC; called by the global teardown at 0x10041A50.
void* RD9_THUNK rqt_destroy(void* self RD9_THUNK_EDX, unsigned int flags)
{
    static_cast<RenderQueueTable*>(self)->~RenderQueueTable();
    if (flags & 1)
        ::renddx9abi::engineFree(self);
    return self;
}

extern void* const kRenderQueueTableVtable[1] =
{
    reinterpret_cast<void*>(&rqt_destroy)         // +0x00  the destroy-with-flag slot
};

RenderQueue* makeQueue(const char* queueName)
{
    void* storage = ::renddx9abi::engineAlloc(sizeof(RenderQueue));
    if (!storage)
        return 0;
    return renderQueueConstruct(storage, queueName);
}

void giveSharedString(void* q)
{
    if (!q)
        return;
    static_cast<RenderQueue*>(q)->setSharedString(&sharedDraw1pString());
}

} // anonymous namespace


// Case-folded hash for technique names and shared queue keys.
// Non-ASCII characters retain signed-byte extension in the rolling arithmetic.

unsigned int raHashString(const std::string& s)
{
    unsigned int hash = 0;
    unsigned int a = 230498u;                                      // 0x38462
    unsigned int b = 39842u;                                       // 0x9BA2
    const char* const chars = s.c_str();
    const unsigned int length = static_cast<unsigned int>(s.size());   // a name, never 4 GB
    for (unsigned int i = 0; i < length; ++i)
    {
        int c = static_cast<signed char>(chars[i]);
        if (c >= 0x61 && c <= 0x7A)
            c -= 0x20;
        const unsigned int x = static_cast<unsigned int>(c) << ((a & 7u) - (b & 7u) + 16u);
        const unsigned int y = hash << ((b & 3u) - (a & 3u) + 15u);
        a -= 0x76DCBACCu;
        b += 0x57542289u;
        hash += i | ((x + y) >> 14);
    }
    return hash + (hash >> 16);
}

// Stores the hashed technique name in the entry's +0x13C key. PE 0x1003AC50.
void renderQueueEntrySetTechnique(RenderQueueEntry* entry, const std::string& name)
{
    entry->techniqueKey = raHashString(name);
}

// Cross-unit adapters to queue and shader-constant helpers.
// In-place constant construction does not allocate or publish the global constants object.
namespace Ra {

void* renderQueueCreateNamed(const std::string& name)
{
    return makeQueue(name.c_str());
}

void renderQueueSetDrawMode(void* queue, unsigned int mode)
{
    static_cast<RenderQueue*>(queue)->drawMode = mode;          // +0x08, no null test as shipped
}

void* raShaderConstantsConstructInPlace(void* storage, void* device)
{
    return constructRaShaderConstants(storage, static_cast<IDirect3DDevice9*>(device));
}

void raShaderConstantsDestroyInPlace(void* object)
{
    destroyRaShaderConstantsObject(static_cast<RaShaderConstants*>(object));
}

// dword_1023DDD0 - this file's RaShaderConstants parameter-name registry, the fourth of the five
// the Ra shader build (PE 0x1004B4E0) probes.  The shipped body reaches it as `mov ecx, offset
// unk_1023DDC0` and reads the names at `this+0x10`, because the image lays the Ra registry pairs
// out on a 0x20 stride; this rebuild's two vectors are separate globals, so the name vector is
// published on its own.  Read-only to the caller.
// for Ra/RaShader.cpp's parameter binding (RW-124).
const std::vector<std::string>& raShaderConstantsParameterNames()
{
    return g_raConstantNames;
}

} // namespace Ra

// The native address of a retail offset inside the published block (block + offset on x86).
static thread_local void* t_raConstantsImage = 0;
unsigned char* raShaderConstantsAt(unsigned int retailByteOffset)
{
    if (t_raConstantsImage)
        return raBytes(t_raConstantsImage, retailByteOffset);
    return raBytes(g_raShaderConstants, retailByteOffset);
}

// [CHOSEN, not recovered] The block the calling thread reads: its image while a recording thread plays a list, else the process-wide block.
void* raShaderConstantsRead()
{
    return t_raConstantsImage ? t_raConstantsImage : g_raShaderConstants;
}

// [CHOSEN, not recovered] RaConstantsImage, DrawList.h.
static std::vector<double> s_constantsCapture((sizeof(RaShaderConstants) + sizeof(double) - 1) / sizeof(double));
void RaConstantsImage::capture()
{
    std::memcpy(s_constantsCapture.data(), g_raShaderConstants, sizeof(RaShaderConstants));
}

RaConstantsImage::RaConstantsImage() : m_previous(t_raConstantsImage)
{
    // A plain copy: the textures of the block are not counted and may only be read.
    static thread_local std::vector<double> image((sizeof(RaShaderConstants) + sizeof(double) - 1) / sizeof(double));
    std::memcpy(image.data(), ::dice::hfe::mt::onGameThread() ? static_cast<const void*>(g_raShaderConstants) : s_constantsCapture.data(),
                sizeof(RaShaderConstants));
    t_raConstantsImage = image.data();
}

RaConstantsImage::~RaConstantsImage() { t_raConstantsImage = m_previous; }

RaConstantsImage::RaConstantsImage(const void* source) : m_previous(t_raConstantsImage)
{
    static thread_local std::vector<double> image((sizeof(RaShaderConstants) + sizeof(double) - 1) / sizeof(double));
    std::memcpy(image.data(), source, sizeof(RaShaderConstants));
    t_raConstantsImage = image.data();
}

void RaConstantsImage::snapshot(std::vector<double>& out)
{
    out.resize((sizeof(RaShaderConstants) + sizeof(double) - 1) / sizeof(double));
    std::memcpy(out.data(), g_raShaderConstants, sizeof(RaShaderConstants));
}

void RaConstantsImage::recordValue(DrawList& list, unsigned int retailByteOffset)
{
    struct Call
    {
        unsigned int offset; unsigned int bits;
        static void run(const void* p)
        {
            const Call& c = *static_cast<const Call*>(p);
            std::memcpy(raShaderConstantsAt(c.offset), &c.bits, sizeof(c.bits));
        }
    };
    Call call = { retailByteOffset, 0 };
    std::memcpy(&call.bits, raShaderConstantsAt(retailByteOffset), sizeof(call.bits));
    drawListAdd(list, call);
}

// [CHOSEN, not recovered] True for an address inside the published block (DrawList.h: the draw fills the block, so a recorded
// call keeps the address and reads the value when it is played).
bool raShaderConstantsContain(const void* address)
{
    const char* const first = reinterpret_cast<const char*>(g_raShaderConstants);
    const char* const at = static_cast<const char*>(address);
    return first && at >= first && at < first + sizeof(RaShaderConstants);
}

// The three RaShaderConstants accessors the Geom passes call. [INFERRED] names, from the parameters
// their callers bind. Each requires the published block.
// Address of the +0xF8 record value (DecalRenderer binds it as WaterFogRange). PE 0x10037EA0.
float* raShaderConstantsWaterFogRange()
{
    return reinterpret_cast<float*>(raShaderConstantsAt(0xF8));
}

// Copies the four +0xD0 words (AmbientIlluminationRange) into out. PE 0x100380E0.
void raShaderConstantsAmbientIlluminationRange(float out[4])
{
    const float* const src = reinterpret_cast<const float*>(raShaderConstantsAt(0xD0));
    out[0] = src[0];
    out[1] = src[1];
    out[2] = src[2];
    out[3] = src[3];
}

// Stores the road fade pair at +0x12C / +0x130. PE 0x10038810.
void raShaderConstantsSetRoadFade(float fadeStart, float fadeEnd)
{
    float* const dst = reinterpret_cast<float*>(raShaderConstantsAt(0x12C));
    dst[0] = fadeStart;
    dst[1] = fadeEnd;
}

// sub_1003ACA0 - allocate 0xAFC, construct with the D3D device, publish dword_1023DDBC.
void* createRaShaderConstants(IDirect3DDevice9* device)
{
    void* const storage = ::renddx9abi::engineAlloc(sizeof(RaShaderConstants));
    if (!storage)
    {
        g_raShaderConstants = 0;
        return 0;
    }

    RaShaderConstants* const constants = constructRaShaderConstants(storage, device);
    g_raShaderConstants = constants;
    return constants;
}

// sub_10027850 on one of the five in-object texture records.  LightManager publishes four of
// them (+0x268, +0x270, +0x278 and +0x288); device loss clears all five in shipped order.
void raShaderConstantsSetTexture(unsigned int holderOffset, IDirect3DBaseTexture9* texture)
{
    setTextureRecord(static_cast<RaShaderConstants*>(g_raShaderConstants), holderOffset, texture);
}

// sub_1015CBED..1015CC2E / 0x1015CD55..0x1015CD98 use the two smart EngineTexture records whose
// vptrs live at +0x2B8/+0x2C0 and whose owned pointers live four bytes later.
void raShaderConstantsSetEngineTexture(unsigned int holderOffset, EngineTexture* texture)
{
    if (DrawList* const list = drawListRecording())
    {
        struct Call { unsigned int holder; EngineTexture* texture; static void run(const void* p) { const Call& c = *static_cast<const Call*>(p); raShaderConstantsSetEngineTexture(c.holder, c.texture); } };
        const Call call = { holderOffset, texture };
        drawListAdd(*list, call);
        if (t_raConstantsImage)             // what follows in the recorded pass reads it
            *reinterpret_cast<EngineTexture**>(raShaderConstantsAt(holderOffset + 4)) = texture;
        return;
    }
    if (t_raConstantsImage)         // [CHOSEN, not recovered] a list played on a recording thread works on its image: the process-wide block belongs to the draw thread
    {
        *reinterpret_cast<EngineTexture**>(raShaderConstantsAt(holderOffset + 4)) = texture;
        return;
    }
    setEngineTextureRecord(
        static_cast<RaShaderConstants*>(g_raShaderConstants), holderOffset, texture);
}

// Renderer::renderFrame's AccumulationMap store (PE 0x100300A2..0x100300DD): the texture's D3D
// base object (EngineTexture +8) into the record at +0x280 (pointer at +0x284), with the
// reference rule of setTextureRecord.
void raShaderConstantsSetAccumulationMap(EngineTexture* texture)
{
    setTextureRecord(static_cast<RaShaderConstants*>(g_raShaderConstants), 0x280u,
                     texture->baseTexture);
}

// Renderer::renderFrame's projection-pair copies (PE 0x1003016E..0x100301C5): the scale into the
// Vec4 at +0x294, then the offset into the Vec4 at +0x2A8. The values are renderFrame's statics.
void raShaderConstantsSetAccumulationProjection(const float scale[4], const float offset[4])
{
    RaShaderConstants* const constants = static_cast<RaShaderConstants*>(g_raShaderConstants);
    ::memcpy(raSpan(constants, 0x294, 4u * sizeof(float)), scale, 4u * sizeof(float));
    ::memcpy(raSpan(constants, 0x2A8, 4u * sizeof(float)), offset, 4u * sizeof(float));
}

// The Hemi texture is an EngineTexture record (holder +0x134), not a
// raw D3D texture; its four constants are the Vec4 payload at +0x140.
void raShaderConstantsSetHemiMapTexture(EngineTexture* texture)
{
    setEngineTextureRecord(static_cast<RaShaderConstants*>(g_raShaderConstants), 0x134u, texture);
}

void raShaderConstantsSetHemiMapInfo(const float constants[4])
{
    ::memcpy(raSpan(g_raShaderConstants, 0x140, 4u * sizeof(float)),
             constants, 4u * sizeof(float));
}

// [CHOSEN, not recovered] Writes floats of the constant block. A recording thread puts the write on its list and, when it works
// with an image of the block (DrawList.h), writes the image too: the rest of the pass reads it.
static void setConstantFloats(unsigned int retailByteOffset, const float* values, unsigned int count)
{
    if (DrawList* const list = drawListRecording())
    {
        struct Call { unsigned int offset; unsigned int count; float values[4];
                      static void run(const void* p) { const Call& c = *static_cast<const Call*>(p); setConstantFloats(c.offset, c.values, c.count); } };
        Call call = { retailByteOffset, count, { 0.0f, 0.0f, 0.0f, 0.0f } };
        ::memcpy(call.values, values, count * sizeof(float));
        drawListAdd(*list, call);
        if (t_raConstantsImage)
            ::memcpy(raSpan(t_raConstantsImage, retailByteOffset, count * sizeof(float)), values, count * sizeof(float));
        return;
    }
    ::memcpy(raSpan(t_raConstantsImage ? t_raConstantsImage : g_raShaderConstants, retailByteOffset, count * sizeof(float)), values, count * sizeof(float));   // an image on a recording thread, see raShaderConstantsRead
}

// Updates shader fog color and persistent fixed-function fog state.
// RGB bytes truncate toward zero; packed alpha is always opaque.
void raShaderConstantsSetFogColor(const float rgbw[4])
{
    setConstantFloats(0xBC, rgbw, 4u);

    unsigned int packed =
        static_cast<unsigned int>(static_cast<int>(rgbw[0] * 255.0f)) | 0xFFFFFF00u;
    packed <<= 8;
    packed |= static_cast<unsigned int>(static_cast<int>(rgbw[1] * 255.0f)) & 0xFFu;
    packed <<= 8;
    packed |= static_cast<unsigned int>(static_cast<int>(rgbw[2] * 255.0f)) & 0xFFu;
    stateManagerSetRenderStatePersistent(34u, packed);        // D3DRS_FOGCOLOR
}

// sub_10037F60 - FogRange (+0xA8..+0xB4): the four calcFog coefficients, `w*xy + zw`.
void raShaderConstantsSetFogRange(const float range[4])
{
    setConstantFloats(0xA8, range, 4u);
}

// [CHOSEN, not recovered] dx12-enhanced: the two values that the setters above store, for a pass of our own that must know the fog.
void raShaderConstantsGetFog(float range[4], float rgbw[4])
{
    std::memcpy(range, raShaderConstantsAt(0xA8), 4u * sizeof(float));
    std::memcpy(rgbw, raShaderConstantsAt(0xBC), 4u * sizeof(float));
}

// sub_10038110 - WaterFogRange (+0xF8..+0x104).
void raShaderConstantsSetWaterFogRange(const float range[4])
{
    setConstantFloats(0xF8, range, 4u);
}

// sub_10038140 - WaterFogColor (+0x10C..+0x114), a Vec3 holder.
void raShaderConstantsSetWaterFogColor(const float rgb[3])
{
    setConstantFloats(0x10C, rgb, 3u);
}

// Terrain::setupWater (0x100DA210) stores four floats at +0x168, +0x170, +0x178 and +0x180: the
// value words of the float holders the constructor registers as uvLevelAddX (356), uvLevelMulX
// (364), uvLevelAddY (372) and uvLevelMulY (380) - the heightmap's world extent as a UV mapping.
void raShaderConstantsSetUvLevel(float addX, float mulX, float addY, float mulY)
{
    void* const block = g_raShaderConstants;
    raField<float>(block, 0x168) = addX;
    raField<float>(block, 0x170) = mulX;
    raField<float>(block, 0x178) = addY;
    raField<float>(block, 0x180) = mulY;
}

// The owned texture of an EngineTexture holder - the word after its vptr. Terrain::setupWater
// tests WaterMap (+0x1A0, the holder the constructor names at 416) before loading the water
// volume into it.
EngineTexture* raShaderConstantsGetEngineTexture(unsigned int holderOffset)
{
    return raField<EngineTexture*>(g_raShaderConstants, holderOffset + 4);
}

// sub_1003AD10 -> sub_100388E0.  RendDX9_shutdownD3DSubsystems calls this at 0x1000AE5D,
// after sub_1004A080/sub_10041A50 and before detaching/destroying the Ra::EffectManager.
void destroyRaShaderConstants()
{
    RaShaderConstants* const constants = static_cast<RaShaderConstants*>(g_raShaderConstants);
    if (!constants)
        return;
    destroyRaShaderConstantsObject(constants);
    ::renddx9abi::engineFree(constants);
}


// Reusable render-entry pool. Frame end resets the cursor; acquisition grows storage on demand.

// BF2Render.cpp's frame end zeroes `next` through the pool's first word, so it stays first.
struct RenderEntryPool
{
    unsigned int                   next;      // +0x00  entries handed out so far this frame
    std::vector<RenderQueueEntry*> entries;   // +0x04  every entry ever built
};

// PE 0x1003AC70: allocation of 0x14 bytes, zeroed members on success, the global set to the pool or null.
void createRenderEntryPool()
{
    void* const storage = ::renddx9abi::engineAlloc(sizeof(RenderEntryPool));   // sub_1003AC70(0x14)
    RenderEntryPool* pool = 0;
    if (storage)
    {
        pool = new (storage) RenderEntryPool;   // the vector, constructed empty
        pool->next = 0;
    }
    g_renderEntryPool = pool;
    // render 6 row 2: the second ring side's pool. Never read unless the ring is on.
    void* const storage1 = ::renddx9abi::engineAlloc(sizeof(RenderEntryPool));
    if (storage1)
    {
        RenderEntryPool* const pool1 = new (storage1) RenderEntryPool;
        pool1->next = 0;
        g_renderEntryPoolSide1 = pool1;
    }
    for (unsigned int i = 0; i < 2; ++i)
        if (void* const lensStorage = ::renddx9abi::engineAlloc(sizeof(RenderEntryPool)))
        {
            RenderEntryPool* const lensPool = new (lensStorage) RenderEntryPool;
            lensPool->next = 0;
            g_renderEntryPoolLens[i] = lensPool;
        }
}


namespace {
void destroyPoolEntries(RenderEntryPool& pool)
{
    for (std::vector<RenderQueueEntry*>::iterator it = pool.entries.begin(); it != pool.entries.end(); ++it)
    {
        RenderQueueEntry* const entry = *it;
        if (!entry)
            continue;
        ::renddx9abi::engineFree(entry->lightArray.lights.value);
        entry->lightArray.lights.value = 0;
        Ra::raLightArrayParametersDestroyInline(&entry->lightArray);
        entry->lighting.~RaLightingParameters();
        ::renddx9abi::engineFree(entry);
    }
}
void passJobsDestroyPools();        // the entry pools of the object pass jobs, defined below

// openbf2.mt.textureRefs [CHOSEN, not recovered]: the reference that an entry takes on its light map is counted here first.
// Direct3D 9 takes the device lock in AddRef and Release, and the object pass calls them for several threads at once. A thread
// keeps the references it gives up for the next entry that needs the same texture.
struct TextureSpares
{
    enum { Slots = 128, Most = 256 };
    struct Spare { IUnknown* texture; unsigned int count; };    // `count` references of the texture that no entry holds
    Spare spare[Slots];
};
const int kSpareTables = 24;                // the pool threads, the game thread, the draw and spare threads
TextureSpares g_textureSpares[kSpareTables];
std::atomic<int> g_textureSparesUsed(0);

TextureSpares* ownTextureSpares()
{
    static thread_local TextureSpares* own = 0;
    static thread_local bool asked = false;
    if (!asked)
    {
        asked = true;
        const int index = g_textureSparesUsed.fetch_add(1);
        own = index < kSpareTables ? &g_textureSpares[index] : 0;
    }
    return own;
}
} // anonymous namespace

/// The slot holds one reference of its texture. Any thread; the slot belongs to the caller.
void textureSlotAssign(void*& slot, IUnknown* incoming)
{
    IUnknown* const current = static_cast<IUnknown*>(slot);
    if (current == incoming)
        return;
    TextureSpares* const own = ::dice::hfe::mt::value(::dice::hfe::mt::TextureRefs) ? ownTextureSpares() : 0;
    if (!own)
    {
        if (current)
            current->Release();
        slot = incoming;
        if (incoming)
            incoming->AddRef();
        return;
    }
    slot = incoming;
    if (incoming)
    {
        TextureSpares::Spare& spare = own->spare[(reinterpret_cast<uintptr_t>(incoming) * 2654435761u >> 16) % TextureSpares::Slots];
        if (spare.texture == incoming && spare.count)
            --spare.count;
        else
            incoming->AddRef();
    }
    if (current)
    {
        TextureSpares::Spare& spare = own->spare[(reinterpret_cast<uintptr_t>(current) * 2654435761u >> 16) % TextureSpares::Slots];
        if (spare.texture != current)
        {
            for (; spare.count; --spare.count)
                spare.texture->Release();
            spare.texture = current;
        }
        if (spare.count < TextureSpares::Most)
            ++spare.count;
        else
            current->Release();
    }
}

/// Gives the kept references back, before a device reset and before the entries are destroyed. Game thread, while no job and
/// no draw runs. Other threads (openbf2.mt.deviceRestore 0) leave them: a job may run then.
void textureSlotsDropSpares()
{
    if (!::dice::hfe::mt::onGameThread())
        return;
    for (int i = 0; i < kSpareTables; ++i)
        for (int k = 0; k < TextureSpares::Slots; ++k)
        {
            TextureSpares::Spare& spare = g_textureSpares[i].spare[k];
            for (; spare.count; --spare.count)
                spare.texture->Release();
            spare.texture = 0;
        }
}

// PE 0x1000AE38..0x1000AE50 with the pool destructor 0x1000C5B0, inlined there: each built entry
// frees its light record (+0x128, freed without a destructor) and clears the pointer, republishes
// the light-array holder's vptr, destroys its lighting block (sub_10044120) and is freed; then the
// vector's storage and the pool. dword_1023DE08 keeps its value, as shipped.
void destroyRenderEntryPool()
{
    ::dice::hfe::mt::RenderThread::instance().shutdown();   // the render thread ends with the pool
    ::dice::hfe::mt::RenderThread::extract().shutdown();
    ::dice::hfe::mt::RenderThread::hud().shutdown();
    textureSlotsDropSpares();
    void* const pools[4] = { g_renderEntryPool, g_renderEntryPoolSide1, g_renderEntryPoolLens[0], g_renderEntryPoolLens[1] };
    for (unsigned int side = 0; side < 4; ++side)
    {
    RenderEntryPool* const pool = static_cast<RenderEntryPool*>(pools[side]);
    if (!pool)
        continue;
    destroyPoolEntries(*pool);
    pool->~RenderEntryPool();
    ::renddx9abi::engineFree(pool);
    }
    passJobsDestroyPools();
}


// PE 0x100D1460: the entry constructor.
// In shipped order: the two head words, the 0x110 lighting block, the object-parameters pointer,
// the 0x1C light-array block, the two tail words, and then a 0x44 RaLightRecord allocated on the
// engine heap and hung on lightArray.lights.value (dword 74 = +0x128).  An allocation failure
// leaves that pointer NULL rather than stopping, as shipped.
RenderQueueEntry* renderQueueEntryConstruct(void* storage)
{
    RenderQueueEntry* const e = static_cast<RenderQueueEntry*>(storage);
    e->material           = 0;
    e->materialParameters = 0;
    Ra::raLightingParametersConstruct(&e->lighting);
    e->objectParameters   = 0;
    Ra::raLightArrayParametersConstruct(&e->lightArray);
    e->shader             = 0;
    e->techniqueKey       = 0;
    e->detailStart        = 0;
    e->detailPrimitives   = 0;

    void* const record = ::renddx9abi::engineAlloc(sizeof(Ra::RaLightRecord));
    e->lightArray.lights.value = record ? Ra::raLightRecordConstruct(record) : 0;
    return e;
}


// sub_100D13E0, acquire the next entry.

// Acquires a pooled entry, resetting only lighting.tail10C and dword13C.
// Allocation failure is inserted into the pool and then dereferenced without a guard.

namespace {
RenderEntryPool* passJobsPool();     // the pool of this thread's pass job context, or null
// A new entry registers itself in the renderer's device-lost list, which has no lock of its own.
std::mutex& entryGrowthMutex()
{
    static std::mutex mutex;
    return mutex;
}

// [CHOSEN, not recovered] BF2_DX_LISTSPLIT=3: one thread records the terrain, whose water cells take entries, while another one records the plants, which take entries from the same pool. Without a
// lock both got the same entry: the shader of one with the material of the other (starving streams, the draw is lost), and one texture reference released by two threads.
// Held for a few instructions, except when the pool grows.
class EntryPoolLock
{
public:
    explicit EntryPoolLock(std::atomic<bool>* flag) : m_flag(flag)
    {
        for (unsigned int spin = 0; m_flag && m_flag->exchange(true, std::memory_order_acquire); ++spin)
        {
            if (spin < 2000)
                ::dice::hfe::mt::cpuRelax();
            else
                std::this_thread::yield();
        }
    }
    ~EntryPoolLock() { if (m_flag) m_flag->store(false, std::memory_order_release); }

private:
    EntryPoolLock(const EntryPoolLock&);
    EntryPoolLock& operator=(const EntryPoolLock&);
    std::atomic<bool>* m_flag;
};
std::atomic<bool> g_entryPoolBusy[4];       // one per ring side and view
} // anonymous namespace

RenderQueueEntry* renderEntryPoolAcquire()
{
    RenderEntryPool* pool = passJobsPool();         // a pass job has a pool of its own
    const EntryPoolLock poolLock(pool ? 0 : &g_entryPoolBusy[t_ringSide & 3u]);
    if (!pool)
        pool = static_cast<RenderEntryPool*>(
            renderEntryPoolOf(t_ringSide & 3u));

    const unsigned int size = static_cast<unsigned int>(pool->entries.size());
    if (pool->next >= size)
    {
        std::lock_guard<std::mutex> growthLock(entryGrowthMutex());
        void* const storage = ::renddx9abi::engineAlloc(sizeof(RenderQueueEntry));
        RenderQueueEntry* const fresh = storage ? renderQueueEntryConstruct(storage) : 0;
        pool->entries.push_back(fresh);
    }

    RenderQueueEntry** const entries = &pool->entries[0];
    RenderQueueEntry* const entry = entries[pool->next];
    entry->lighting.tail10C = 0;
    entry->techniqueKey     = 0;
    entry->lighting.overGrowthAmbient.value[3] = 1.0f;       // [CHOSEN, not recovered] openbf2.gfx.enhanced.lodFade: all pixels. Overgrowth writes its own four values
    entry->detailPrimitives = 0;
    ++pool->next;
    return entries[pool->next - 1];
}


// Routes transparency/first-person/delta passes to shared queues; ordinary opaque entries
// use their shader's own queue and require a non-null shader.

void renderQueueEnqueue(RenderQueueEntry* entry, bool transparent, bool firstPerson, bool deltaPass)
{
    const unsigned int index =
        (transparent ? 1u : 0u)
        | (((firstPerson ? 1u : 0u) | ((deltaPass ? 1u : 0u) << 1)) << 1);

    RenderQueue* queue;
    if ((index & ~4u) != 0u)
        queue = static_cast<RenderQueueTable*>(g_renderQueues)->queue(index);
    else
        queue = static_cast<RenderQueue*>(entry->shader->queue());

    geom::meshdetail::apply(entry);     // openbf2.gfx.autoLod
    queue->add(entry);     // through the queue's vtable slot +0x04 in the shipped code
}

// The StaticMesh draw's `mov ecx, [dword_1023E408+24h/28h]; call [[ecx]+4]` - a fixed table queue
// by index, through its add slot.
void renderQueueAddToSlot(unsigned int slotIndex, RenderQueueEntry* entry)
{
    geom::meshdetail::apply(entry);     // openbf2.gfx.autoLod
    static_cast<RenderQueueTable*>(g_renderQueues)->queue(slotIndex)->add(entry);
}


// sub_10042CA0 + sub_10042400 - allocate and build the queue table.

// PE 0x10041A50: the queue table's deleting slot +0x00 with flag 1, then dword_1023E408 = 0.
void destroyRenderQueues()
{
    if (g_renderQueues)
    {
        deleteQueueTableObject(g_renderQueues);
        g_renderQueues = 0;
    }
}

// PE 0x10042CA0 (also 0x10042400). The second address is the table constructor (listing read: the 25
// named queues and the shared string); the original allocation site is RaShaderServer.cpp:35.
void createRenderQueues()
{
    RenderQueueTable* t = static_cast<RenderQueueTable*>(
        ::renddx9abi::engineAlloc(sizeof(RenderQueueTable)));   // sub_10042CA0(0xB8)
    if (!t)
    {
        g_renderQueues = 0;
        return;
    }

    // The shader map (sub_10043020's nil node) and the two +0x94/+0xA4 collections are
    // constructed empty here.
    new (t) RenderQueueTable;
    t->vptr = kRenderQueueTableVtable;
    t->defaultShader = 0;
    t->byteB4 = 1;
    ::memset(t->slots, 0, sizeof(t->slots));

    t->slots[1]  = makeQueue("RSMTTransparency");
    t->slots[2]  = makeQueue("RSMT1Person");
    t->slots[3]  = makeQueue("RSMT1PersonTransparency");
    t->slots[5]  = makeQueue("RSMTDeltaTransparency");
    t->slots[6]  = makeQueue("RSMTDelta1Person");
    t->slots[7]  = makeQueue("RSMTDelta1PersonTransparency");
    t->slots[8]  = makeQueue("RSMTRoad");
    t->slots[10] = makeQueue("RSMTAdditive");
    if (t->slots[10]) queueSortMode(t->slots[10]) = 2;
    t->slots[9]  = makeQueue("RSMTWater");
    t->slots[31] = makeQueue("RSMTGlow");
    if (t->slots[31]) queueSortMode(t->slots[31]) = 2;
    t->slots[11] = makeQueue("RSMTZOnly");
    t->slots[14] = makeQueue("RSMTFogPass");
    if (t->slots[14]) queueSortMode(t->slots[14]) = 1;
    t->slots[15] = makeQueue("RSMTFogTransparentPass");
    if (t->slots[15]) queueSortMode(t->slots[15]) = 1;
    if (t->slots[3]) queueSortMode(t->slots[3]) = 2;
    if (t->slots[1]) queueSortMode(t->slots[1]) = 2;
    if (t->slots[7]) queueSortMode(t->slots[7]) = 2;
    if (t->slots[5]) queueSortMode(t->slots[5]) = 2;
    t->slots[16] = makeQueue("RSMTAux0");
    t->slots[17] = makeQueue("RSMTAux0Transparency");
    t->slots[18] = makeQueue("RSMTAux0Person");
    t->slots[19] = makeQueue("RSMTAux0PersonTransparency");
    t->slots[20] = makeQueue("RSMTAux1");
    t->slots[21] = makeQueue("RSMTAux1Transparency");
    t->slots[22] = makeQueue("RSMTAux1Person");
    t->slots[23] = makeQueue("RSMTAux1PersonTransparency");
    t->slots[24] = makeQueue("RSMTAux2");
    t->slots[25] = makeQueue("RSMTAux2Transparency");
    t->slots[26] = makeQueue("RSMTAux2Person");
    t->slots[27] = makeQueue("RSMTAux2PersonTransparency");

    // The "draw_1p" shared string, handed to the eight first-person-family queues in the shipped
    // order: 1Person, Aux0Person, Delta1Person, Aux1Person, 1PersonTransparency,
    // Aux0PersonTransparency, Delta1PersonTransparency, Aux1PersonTransparency.
    giveSharedString(t->slots[2]);
    giveSharedString(t->slots[18]);
    giveSharedString(t->slots[6]);
    giveSharedString(t->slots[22]);
    giveSharedString(t->slots[3]);
    giveSharedString(t->slots[19]);
    giveSharedString(t->slots[7]);
    giveSharedString(t->slots[23]);
    g_renderQueues = t;

    ::renddx9abi::logf("RenderQueues: table at 0x%08X - 22 queues built, all empty; the draw-call "
                       "stats block at 0x%08X", ::renddx9abi::addr(t),
                       ::renddx9abi::addr(g_renderEntryPool));
}

// [CHOSEN, not recovered] openbf2.mt.worldBeside, see RendDX9Base.h.
void renderQueuesCollectLate(std::vector<LateQueueEntry>* into) { t_lateEntries = into; }

// BF2_DX_CTXQUEUES: the context slots of the ranges of the world queues.
static const unsigned kRangeSlots[] = { 13, 14, 16, 17, 18, 19, 22, 23, 24, 25, 26, 27 };
static const std::size_t kUsualRanges = 6;  // more only for BF2_DX_CTXSPLIT with a small BF2_DX_CTXSTEALMIN
static const unsigned kMaxRanges = sizeof(kRangeSlots) / sizeof(kRangeSlots[0]);
static const unsigned kLateSlot = 20;       // renderQueuesFlushLate
static const unsigned kTransparentSlot = 21;    // flushTransparentOnContext (BF2Render.cpp)
static void waitForRanges() { for (unsigned slot : kRangeSlots) playListWait(slot); }

void renderQueuesAddLate(const std::vector<LateQueueEntry>& entries)
{
    waitForRanges();        // the ranges of the first flush are played and their queues empty
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        renderStatsCountDraw();
        static_cast<RenderQueue*>(entries[i].queue)->append(entries[i].entry);
    }
}

// BF2_DX_CTXQUEUES=2..12 (0 = off): how many ranges the opaque world queues are cut into.
static unsigned rangesWanted()
{
    static const unsigned wanted = [] { const char* e = std::getenv("BF2_DX_CTXQUEUES"); const unsigned n = e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u; return n > kMaxRanges ? kMaxRanges : n; }();
    return ::dice::hfe::mt::value(::dice::hfe::mt::DrawContexts) >= 3 ? wanted : 0u;
}
// BF2_DX_CTXQUEUESALL=1 (off by default): the last range and the late entries go to a context too, the draw thread records none of the opaque meshes.
static bool rangesAll()
{
    static const bool all = [] { const char* e = std::getenv("BF2_DX_CTXQUEUESALL"); return e && e[0] == '1'; }();
    return all;
}

// [CHOSEN, not recovered] BF2_DX_CTXSPLIT=1 (off by default; needs BF2_DX_CTXQUEUESALL=1 and BF2_DX_CTXEFFECT=1): one queue may be cut into parts for several contexts, and two contexts may
// draw with one shader (RaShader::begin). The number of ranges and their borders follow the entries alone. Seen 2026-12-24 on Karkand: one shader had 205 of the 255 entries, so one context
// recorded for 1 ms while the others were done after 0.2 ms, and the draw thread waited for it.
static bool rangesSplit()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXSPLIT"); const char* fx = std::getenv("BF2_DX_CTXEFFECT"); return e && e[0] == '1' && fx && fx[0] == '1'; }();
    return on && rangesAll();
}

// [CHOSEN, not recovered] BF2_DX_CTXWORLDLATE (off by default; needs BF2_DX_CTXSPLIT and BF2_DX_CTXFRAMELATE): 1 = the draw thread does not wait at the end of the frame for the contexts of the
// opaque world queues; 2 = nor for the one of the transparent queues. What such a context reads belongs to one side of the frame ring (entries, their copied blocks and bones), and the game
// thread waits for it before it fills that side again, one frame later (renderFrame). No context holds a queue that the draw thread uses: it gets parts, which belong to its slot.
unsigned int renderQueuesLateSlots()
{
    static const unsigned int mode = [] { const char* e = std::getenv("BF2_DX_CTXWORLDLATE"); return e ? static_cast<unsigned int>(std::strtoul(e, 0, 10)) : 0u; }();
    if (!mode || !rangesSplit() || rangesWanted() < 2)
        return 0;
    namespace mt = ::dice::hfe::mt;
    // The entries must own what they point at; the xpack light values are shared arrays.
    if (!mt::value(mt::QueueList) || !mt::value(mt::Packet) || !mt::value(mt::PacketMaterials) || !g_rendererBase || rendererIsExpansionPack())
        return 0;
    unsigned int slots = 1u << kLateSlot;
    for (unsigned slot : kRangeSlots)
        slots |= 1u << slot;
    return mode >= 2 ? slots | 1u << kTransparentSlot : slots;
}

// [CHOSEN, not recovered] BF2_DX_CTXBALANCE=1 (off by default; needs BF2_DX_CTXSPLIT): the ranges get the same recording time, not the same number of entries. Each world queue remembers what one
// of its entries took in the last frames. Seen 2026-12-25 on Karkand: seven ranges with as many entries took 0.15 to 0.21 ms, the eighth 0.42 ms, and the game thread waited 0.12 ms in every
// frame for that one (BF2_DX_CTXWORLDLATE). Only the places of the cuts move, never the order of the draws.
static bool rangesByTime()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXBALANCE"); return e && e[0] == '1'; }();
    return on;
}
// Nanoseconds for one entry, by RenderQueue::worldRank. A rank that means another queue after a level load has a wrong value for some frames, which only makes the ranges uneven.
struct EntryTimes
{
    static const unsigned int kCount = 1024;
    std::atomic<float> ns[kCount];
    EntryTimes() { for (std::atomic<float>& t : ns) t.store(2000.0f, std::memory_order_relaxed); }
    static std::atomic<float>& of(unsigned int rank) { static EntryTimes times; return times.ns[rank % kCount]; }
};
// The flush of one queue, or of a part of one, on a context. With `time` it is measured.
struct QueueFlushCall
{
    RenderQueue* queue;
    unsigned int side;
    std::atomic<float>* time;
    static void run(const void* p)
    {
        const QueueFlushCall& c = *static_cast<const QueueFlushCall*>(p);
        t_ringSide = c.side;
        const std::size_t count = c.time ? c.queue->entriesNow().size() : 0;    // the flush empties it
        if (!count)
        {
            c.queue->flushWithArg(1);
            return;
        }
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        c.queue->flushWithArg(1);
        const float now = static_cast<float>(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / static_cast<double>(count));
        const float before = c.time->load(std::memory_order_relaxed);
        // a thread that lost its processor in between must not count for much; two parts of one queue may write at the same time, and one of the two values is as good as the other
        const float value = before + ((std::min)(now, 4.0f * before) - before) * 0.125f;
        c.time->store((std::min)((std::max)(value, 100.0f), 200000.0f), std::memory_order_relaxed);
    }
};

// The parts of queues that the contexts of one range slot draw. Kept for the next frame; the draw thread fills them after the slot has finished.
struct QueueParts
{
    std::vector<RenderQueue*> queues;
    std::size_t used;
    QueueParts() : used(0) {}
    RenderQueue* next(const RenderQueue& from)
    {
        if (used == queues.size())
            queues.push_back(new RenderQueue("world part"));
        RenderQueue* const part = queues[used++];
        part->arranged = true;
        part->drawMode = from.drawMode;
        part->sortMode = from.sortMode;
        part->transparentPass = from.transparentPass;
        part->sharedKey = from.sharedKey;
        return part;
    }
    // BF2_DX_CTXWORLDLATE: all entries of a queue. The part takes the vector and sorts it when it is flushed, on the context; the queue is empty and free for the draw thread from here on.
    RenderQueue* takeAll(RenderQueue& from)
    {
        RenderQueue* const part = next(from);
        part->arranged = false;
        part->entriesNow().clear();
        part->entriesNow().swap(from.entriesNow());
        return part;
    }
    RenderQueue* take(RenderQueue& from, std::size_t first, std::size_t last)
    {
        RenderQueue* const part = next(from);
        const std::vector<RenderQueueEntry*>& entries = from.entriesNow();
        part->entriesNow().assign(entries.begin() + static_cast<std::ptrdiff_t>(first), entries.begin() + static_cast<std::ptrdiff_t>(last));
        return part;
    }
};

// [CHOSEN, not recovered] The late entries of the frame (openbf2.mt.worldBeside: the plants) after the world queues. Without ranges on contexts: added to their queues, which are flushed again.
// With them the queues are still being walked by the workers, so the entries go into a second queue of the same kind (one per queue, kept) and are flushed from there, in the same order; nobody
// waits. A shader that a worker uses at that moment is held by its use lock (RaShader::begin).
void renderQueuesFlushLate(const std::vector<LateQueueEntry>& entries)
{
    if (rangesWanted() < 2 || drawListRecording())
    {
        renderQueuesAddLate(entries);
        renderQueuesFlushWorldPass();
        return;
    }
    static std::unordered_map<const void*, RenderQueue*> s_second;
    static std::vector<std::pair<unsigned int, RenderQueue*> > s_order;
    static std::vector<LateQueueEntry> s_other;             // of a queue that the world pass does not number: through the queue itself
    s_order.clear();
    s_other.clear();
    if (playListsWorldLate())
        playListWait(kLateSlot);        // the context of the last frame may still walk the second queues
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    RenderQueue* const defaultQueue = table->defaultShader ? static_cast<RenderQueue*>(table->defaultShader->queue()) : 0;
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        RenderQueue* const queue = static_cast<RenderQueue*>(entries[i].queue);
        // BF2_DX_CTXSPLIT: no range holds the default queue itself, and a queue without a rank is in none; their entries go straight to them and nobody waits.
        if (rangesSplit() && (!queue->worldRank || !queue->enabled || queue == defaultQueue))
        {
            renderStatsCountDraw();
            queue->append(entries[i].entry);
            continue;
        }
        if (!queue->worldRank || !queue->enabled || queue == defaultQueue)
        {
            s_other.push_back(entries[i]);
            continue;
        }
        RenderQueue*& second = s_second[queue];
        if (!second) second = new RenderQueue(queue->name);
        std::vector<RenderQueueEntry*>& list = second->entriesNow();
        if (list.empty())
        {
            second->drawMode = queue->drawMode;
            second->sortMode = queue->sortMode;
            second->transparentPass = queue->transparentPass;
            second->sharedKey = queue->sharedKey;
            s_order.push_back(std::make_pair(queue->worldRank, second));
        }
        renderStatsCountDraw();
        list.push_back(entries[i].entry);
    }
    std::sort(s_order.begin(), s_order.end());
    struct QueueFlushCall { RenderQueue* queue; unsigned int side; static void run(const void* p) { const QueueFlushCall& c = *static_cast<const QueueFlushCall*>(p); t_ringSide = c.side; c.queue->flushWithArg(1); } };
    if (rangesAll() && !s_order.empty())
    {
        static DrawList s_list;
        playListWait(kLateSlot);
        s_list.clear();
        for (std::size_t i = 0; i < s_order.size(); ++i)
        {
            const QueueFlushCall call = { s_order[i].second, t_ringSide };
            drawListAdd(s_list, call);
        }
        playList(s_list, kLateSlot, true, 3);
        if (rangesSplit() && defaultQueue && !defaultQueue->entriesNow().empty()) defaultQueue->flushWithArg(1);
    }
    else
    {
        for (std::size_t i = 0; i < s_order.size(); ++i) s_order[i].second->flushWithArg(1);
        if (defaultQueue && !defaultQueue->entriesNow().empty()) defaultQueue->flushWithArg(1);     // entries with starving streams moved there (drawWalkNear)
    }
    if (!s_other.empty())
    {
        renderQueuesAddLate(s_other);
        renderQueuesFlushWorldPass();
    }
}

// The per-frame flush seam renderFrame uses: select the queue at the shipped table offset
// (+0x08 Transparency ... +0x80 Glow), then call its concrete owner method. flushArg < 0 selects
// flush(), otherwise flushWithArg(arg); no positional vtable dispatch escapes this owner TU.
void renderQueueFlush(unsigned int slotByteOffset, int flushArg)
{
    if (DrawList* const list = drawListRecording())
    {
        struct Call { unsigned int slot; int argument; static void run(const void* p) { const Call& c = *static_cast<const Call*>(p); renderQueueFlush(c.slot, c.argument); } };
        const Call call = { slotByteOffset, flushArg };
        drawListAdd(*list, call);
        return;
    }
    RenderQueueTable* t = static_cast<RenderQueueTable*>(g_renderQueues);
    if (!t)
        return;
    // The shipped offset names a 4-byte slot after the table's vptr: +0x04 is slots[0].
    RenderQueue* q = t->queue((slotByteOffset - 4u) / 4u);
    if (!q)
        return;
#if defined(BF2_GFX_DX11)
    // BF2_DX_CTXWORLDLATE=2: the context of the last frame may still flush the transparent queues (their other side, but the queue has state of its own).
    if ((playListsWorldLate() & 1u << kTransparentSlot) && !::bf2gfx11::onContextThread()
        && (slotByteOffset == 0x28 || slotByteOffset == 0x08 || slotByteOffset == 0x48 || slotByteOffset == 0x18 || slotByteOffset == 0x58 || slotByteOffset == 0x2C))
        playListWait(kTransparentSlot);
#endif
    if (flushArg < 0)
        q->flush();
    else
        q->flushWithArg(static_cast<unsigned char>(flushArg));
}

// PE 0x1004FCD0, 0x1004FCDA..0x1004FD06: the caller requires a live table and queue.
bool renderQueueHasEntries(unsigned int slotByteOffset)
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    RenderQueue* const queue = table->queue((slotByteOffset - 4u) / 4u);
    return queue->enabled && !queue->entriesNow().empty();
}

/// [CHOSEN, not recovered] The number of entries that a flush of this queue would draw now.
unsigned int renderQueueEntryCount(unsigned int slotByteOffset)
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    RenderQueue* const queue = table ? table->queue((slotByteOffset - 4u) / 4u) : 0;
    return queue && queue->enabled ? static_cast<unsigned int>(queue->entriesNow().size()) : 0u;
}

// [CHOSEN, not recovered] OpenBF2 picture-in-picture scope prototype (RendDX9/PipScope.cpp); no
// retail image has it and the issue discussion is still pending. The scope's world pass runs after
// the main world queues are drained but before the first-person queues are drawn, so the main
// pass's first-person entries are set aside while the scope pass culls and draws, and whatever the
// scope pass queued for the first-person layer is dropped before they are put back.
// The first-person family: the eight queues that share the "draw_1p" string above
// (RSMT1Person ... RSMTAux1PersonTransparency), named by their table slots.
namespace {
const unsigned int kFirstPersonQueueSlots[] = { 2u, 18u, 6u, 22u, 3u, 19u, 7u, 23u };
const unsigned int kFirstPersonQueueCount =
    sizeof(kFirstPersonQueueSlots) / sizeof(kFirstPersonQueueSlots[0]);
std::vector<RenderQueueEntry*> g_pipScopeFirstPersonStash[kFirstPersonQueueCount];
bool g_pipScopeFirstPersonStashed = false;
} // namespace

void renderQueuesStashFirstPerson()
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    if (!table || g_pipScopeFirstPersonStashed)
        return;
    for (unsigned int i = 0; i < kFirstPersonQueueCount; ++i)
    {
        RenderQueue* const queue = table->queue(kFirstPersonQueueSlots[i]);
        g_pipScopeFirstPersonStash[i].clear();
        if (queue)
            queue->entriesNow().swap(g_pipScopeFirstPersonStash[i]);
    }
    g_pipScopeFirstPersonStashed = true;
}

void renderQueuesRestoreFirstPerson()
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    if (!table || !g_pipScopeFirstPersonStashed)
        return;
    for (unsigned int i = 0; i < kFirstPersonQueueCount; ++i)
    {
        RenderQueue* const queue = table->queue(kFirstPersonQueueSlots[i]);
        if (!queue)
            continue;
        // The scope pass's own first-person entries are pooled render entries (the pool is reset
        // at the end of the frame), so dropping the pointers is all that is needed.
        queue->entriesNow().clear();
        queue->entriesNow().swap(g_pipScopeFirstPersonStash[i]);
    }
    g_pipScopeFirstPersonStashed = false;
}

// The two collections flush enabled, nonempty queues, then the default shader's queue.
// PE 0x1003AD80 (also 0x1003AD30). Listing read; the collection-walk helper 0x1003AD30 (enabled, non-empty queue, flush) is inlined here.
void RenderQueueTable::flushWorldPass()
{
    // The default shader's queue is flushed last. It is also one of the world queues: when it holds nothing now, no context touches it and the end of the pass need not wait for the contexts.
    RenderQueue* const defaultQueue = defaultShader ? static_cast<RenderQueue*>(defaultShader->queue()) : 0;   // +4
    const bool defaultUsed = defaultQueue && !defaultQueue->entriesNow().empty();
    std::vector<void*>* const collections[2] = { &worldQueues, &pointLightQueues };
    // [CHOSEN, not recovered] openbf2.mt.queueList: there are thousands of shader queues and a frame fills about a hundred. Take those
    // from the list and flush them in the order of the two collections.
    if (::dice::hfe::mt::value(::dice::hfe::mt::QueueList))
    {
        static std::vector<void*> s_ranked;                     // the queues as they were numbered last
        {
            const Ra::RaShaderTableLock tableLock;              // openbf2.mt.shaderTableLock: the collections may grow
            const std::size_t worldCount = worldQueues.size();
            if (s_ranked.size() != worldCount + pointLightQueues.size()
                || !std::equal(worldQueues.begin(), worldQueues.end(), s_ranked.begin())
                || !std::equal(pointLightQueues.begin(), pointLightQueues.end(), s_ranked.begin() + worldCount))
            {
                s_ranked.assign(worldQueues.begin(), worldQueues.end());
                s_ranked.insert(s_ranked.end(), pointLightQueues.begin(), pointLightQueues.end());
                g_queueRanksValid = false;
            }
        }
        if (!g_queueRanksValid)                                 // also after a queue was built at the address of a deleted one
        {
            for (std::size_t i = 0; i < s_ranked.size(); ++i)
                static_cast<RenderQueue*>(s_ranked[i])->worldRank = static_cast<unsigned int>(i + 1);
            g_queueRanksValid = true;
        }
        static std::vector<std::pair<unsigned int, RenderQueue*> > order;
        order.clear();
        const std::vector<RenderQueue*>& filled = g_filledQueues[t_ringSide & 3u];
        for (std::size_t i = 0; i < filled.size(); ++i)
            if (filled[i]->worldRank && filled[i]->enabled && !filled[i]->entriesNow().empty())
                order.push_back(std::make_pair(filled[i]->worldRank, filled[i]));
        std::sort(order.begin(), order.end());
        // [CHOSEN, not recovered] Q2 (openbf2.mt.drawContexts 3, BF2_DX_CTXQUEUES=2..6): the opaque world queues are cut at queue borders (one queue = one shader/effect) into ranges
        // with about the same number of entries. All but the last range are recorded on contexts (kRangeSlots), the last one by this thread; the layer keeps the order.
        // Not when the pass is recorded into a list. When the world pass runs beside the lists (openbf2.mt.worldBeside) the plants come later: renderQueuesAddLate waits for both slots before it
        // appends to queues that a context may still walk.
        const unsigned wantedRanges = rangesWanted();
        const bool allRanges = rangesAll();
        std::size_t waiting = 0;
        if (rangesSplit())
            for (std::size_t i = 0; i < order.size(); ++i) waiting += order[i].second->entriesNow().size();
        const bool rangesAllowed = wantedRanges >= 2 && !drawListRecording() && (rangesSplit() ? waiting >= 32 : order.size() >= 2 * wantedRanges);
        if (rangesAllowed)
        {
            static DrawList s_rangeLists[kMaxRanges];
            std::size_t total = 0, at = 0, done = 0;
            for (std::size_t i = 0; i < order.size(); ++i) total += order[i].second->entriesNow().size();
            // Two queues that draw entries of one RaShader must not be on two threads: begin() writes the shader's active technique and its profiler.
            // reach[i] = the last queue position (0..n-1) that uses a shader that a queue at a position <= i uses. A cut before position p is allowed when reach[p-1] < p.
            std::vector<std::size_t> reach(order.size());
            const bool split = rangesSplit();
            const bool ownParts = playListsWorldLate() != 0;    // the contexts may outlive the frame: they get parts, never a queue itself
            if (!split)
            {
                typedef std::pair<const void*, std::size_t> ShaderAt;       // a shader and a queue position that uses it
                static std::vector<ShaderAt> s_uses;
                s_uses.clear();
                for (std::size_t i = 0; i < order.size(); ++i)
                {
                    reach[i] = i;
                    order[i].second->eachShader([i](const void* shader)
                    {
                        if (s_uses.empty() || s_uses.back() != ShaderAt(shader, i))
                            s_uses.push_back(ShaderAt(shader, i));
                    });
                }
                std::sort(s_uses.begin(), s_uses.end());
                std::size_t last = 0;
                for (std::size_t k = s_uses.size(); k-- > 0; )              // the uses of one shader are neighbours, its last queue comes last
                {
                    if (k + 1 == s_uses.size() || s_uses[k + 1].first != s_uses[k].first)
                        last = s_uses[k].second;
                    reach[s_uses[k].second] = (std::max)(reach[s_uses[k].second], last);
                }
                for (std::size_t i = 1; i < order.size(); ++i)
                    reach[i] = (std::max)(reach[i], reach[i - 1]);
            }
            // [CHOSEN, not recovered] BF2_DX_CTXSTEAL=1 (off by default): the queues are cut into more, smaller ranges (at the same allowed borders, at least BF2_DX_CTXSTEALMIN entries each, default 48,
            // at most 8). In frame order each range goes to a context slot (13, 14) that has finished its last range; when both are busy the draw thread flushes that range itself and takes the next
            // free slot afterwards. The place of every range in the order of the frame stays the one it has here; only who records it changes. The last range is always the draw thread's.
            static const bool steal = [] { const char* e = std::getenv("BF2_DX_CTXSTEAL"); return e && e[0] == '1'; }();
            // With BF2_DX_CTXQUEUESALL no range is for this thread, so there is nothing to take turns with: a frame with many entries gets more ranges instead, up to one per slot
            // (BF2_DX_CTXSTEALMIN entries each, default 48). Seen 2026-12-24: with both switches the draw thread recorded a large part of the world on Karkand.
            if (split)
            {
                static const std::size_t least = [] { const char* e = std::getenv("BF2_DX_CTXSTEALMIN"); const unsigned long n = e ? std::strtoul(e, 0, 10) : 48ul; return static_cast<std::size_t>(n < 8 ? 8 : n); }();
                static const std::size_t fewest = 16;           // a cut never leaves a part of a queue below this: a part costs one begin of the shader more
                const bool byTime = rangesByTime();
                // What one entry of a queue counts. The sum of all entries, `goal` and `reached` are in the same unit.
                const auto entryWeight = [byTime](const std::pair<unsigned int, RenderQueue*>& q) { return byTime ? static_cast<double>(EntryTimes::of(q.first).load(std::memory_order_relaxed)) : 1.0; };
                static std::vector<double> s_weights;           // read once: the contexts of the last frame may still write
                s_weights.clear();
                double whole = 0.0, reached = 0.0;
                for (std::size_t i = 0; i < order.size(); ++i)
                {
                    s_weights.push_back(entryWeight(order[i]));
                    whole += s_weights.back() * static_cast<double>(order[i].second->entriesNow().size());
                }
                static QueueParts s_parts[kMaxRanges];
                const std::size_t ranges = (std::min)(static_cast<std::size_t>(kMaxRanges), (std::max)(static_cast<std::size_t>(wantedRanges), total / least));
                static const bool sizes = std::getenv("BF2_DX_CTXLOG") != 0;       // [TEMP] BF2_DX_CTXLOG
                static unsigned int s_frames = 0;
                const bool say = sizes && ++s_frames % 600 == 0;
                if (say) std::fprintf(stderr, "[ctx] world pass: %u queues, %u entries, ranges:", static_cast<unsigned>(order.size()), static_cast<unsigned>(total));
                std::size_t from = 0;                           // the first entry of order[at] that has no range yet
                bool arrangedNow = false;                       // order[at] was put in drawing order
                for (std::size_t range = 0; at < order.size() && range < ranges; ++range)
                {
                    const unsigned slot = kRangeSlots[range];
                    playListWait(slot);                         // the list of this slot from an earlier flush
                    DrawList& list = s_rangeLists[range];
                    QueueParts& parts = s_parts[range];
                    list.clear();
                    parts.used = 0;
                    // the last range takes all that is left, whatever the sums say
                    const double goal = range + 1 == ranges ? (std::numeric_limits<double>::max)() : std::floor(whole * static_cast<double>(range + 1) / static_cast<double>(ranges));
                    const std::size_t before = done;
                    if (reached >= goal) continue;              // a queue that stays whole has filled this range too
                    while (at < order.size() && reached < goal)
                    {
                        const double weight = s_weights[at];
                        // entries that take long may be cut finer: a part of 25 microseconds is worth its begin
                        const std::size_t smallest = byTime ? (std::min)(fewest, (std::max)(static_cast<std::size_t>(25000.0 / weight), static_cast<std::size_t>(4))) : fewest;
                        RenderQueue* const queue = order[at].second;
                        const std::size_t count = queue->entriesNow().size(), left = count - from;
                        std::size_t take = left;
                        // drawWalkNear draws a whole queue with the shader of its first entry: a queue with more shaders stays in one part.
                        if (reached + weight * static_cast<double>(left) > goal && left >= 2 * smallest && !queue->mixedShaders[t_ringSide & 3u])
                        {
                            take = (std::max)(static_cast<std::size_t>(std::ceil((goal - reached) / weight)), smallest);
                            if (take > left) take = left;
                            if (left - take < smallest) take = left;
                        }
                        std::atomic<float>* const time = byTime ? &EntryTimes::of(order[at].first) : 0;
                        // The default queue is always handed over as a part: only this thread uses the queue itself, now and after the ranges.
                        if (from == 0 && take == left && queue != defaultQueue)
                        {
                            const QueueFlushCall call = { ownParts ? parts.takeAll(*queue) : queue, t_ringSide, time };
                            drawListAdd(list, call);
                        }
                        else
                        {
                            if (!arrangedNow)
                            {
                                queue->arrangeByMaterial();
                                arrangedNow = true;
                            }
                            const QueueFlushCall call = { parts.take(*queue, from, from + take), t_ringSide, time };
                            drawListAdd(list, call);
                        }
                        done += take;
                        reached += weight * static_cast<double>(take);
                        from += take;
                        if (from == count)
                        {
                            if (arrangedNow)
                                queue->entriesNow().clear();    // all of it is in parts
                            ++at;
                            from = 0;
                            arrangedNow = false;
                        }
                    }
                    if (say) std::fprintf(stderr, " %u", static_cast<unsigned>(done - before));
                    playList(list, slot, true, 3);
                }
                if (say) std::fprintf(stderr, " (split), on this thread %u queues\n", static_cast<unsigned>(order.size() - at));
            }
            else if (steal && !allRanges)
            {
                static const std::size_t minEntries = [] { const char* e = std::getenv("BF2_DX_CTXSTEALMIN"); const unsigned long n = e ? std::strtoul(e, 0, 10) : 48ul; return static_cast<std::size_t>(n < 8 ? 8 : n); }();
                const std::size_t pieces = (std::min)(static_cast<std::size_t>(8), (std::max)(static_cast<std::size_t>(wantedRanges), total / minEntries));
                static DrawList s_stealLists[2];
                std::size_t from = 0, counted = 0;
                for (std::size_t piece = 0; piece < pieces && from < order.size(); ++piece)
                {
                    std::size_t end = from;
                    if (piece + 1 == pieces) end = order.size();
                    else
                    {
                        const std::size_t goal = total * (piece + 1) / pieces;
                        while (end < order.size() && (counted < goal || end == from)) { counted += order[end].second->entriesNow().size(); ++end; }
                        while (end < order.size() && reach[end - 1] >= end) { counted += order[end].second->entriesNow().size(); ++end; }   // only at a border that shares no shader
                    }
                    unsigned slotUsed = 0;
                    if (end < order.size())
                    {
                        if (playListSlotIdle(13)) slotUsed = 13;
                        else if (playListSlotIdle(14)) slotUsed = 14;
                    }
                    if (slotUsed)
                    {
                        DrawList& list = s_stealLists[slotUsed - 13];
                        list.clear();
                        for (std::size_t k = from; k < end; ++k)
                        {
                            const QueueFlushCall call = { order[k].second, t_ringSide, 0 };
                            drawListAdd(list, call);
                        }
                        playList(list, slotUsed, true, 3);
                    }
                    else
                        for (std::size_t k = from; k < end; ++k) order[k].second->flushWithArg(1);
                    from = end;
                }
                for (; from < order.size(); ++from) order[from].second->flushWithArg(1);
                at = order.size();
            }
            else
            {
            unsigned int ranges = wantedRanges;
            if (allRanges)
            {
                static const std::size_t least = [] { const char* e = std::getenv("BF2_DX_CTXSTEALMIN"); const unsigned long n = e ? std::strtoul(e, 0, 10) : 48ul; return static_cast<std::size_t>(n < 8 ? 8 : n); }();
                ranges = static_cast<unsigned int>((std::min)((std::max)(kUsualRanges, static_cast<std::size_t>(wantedRanges)), (std::max)(static_cast<std::size_t>(wantedRanges), total / least)));
            }
            static const bool sizes = std::getenv("BF2_DX_CTXLOG") != 0;       // [TEMP] BF2_DX_CTXLOG
            static unsigned int s_frames = 0;
            const bool say = sizes && ++s_frames % 600 == 0;
            if (say) std::fprintf(stderr, "[ctx] world pass: %u queues, %u entries, ranges:", static_cast<unsigned>(order.size()), static_cast<unsigned>(total));
            for (unsigned int range = 0; at < order.size() && range + (allRanges ? 0u : 1u) < ranges; ++range)
            {
                const std::size_t goal = total * (range + 1) / ranges, before = done;
                std::size_t end = at;
                while (end < order.size() && (done < goal || end == at))
                {
                    done += order[end].second->entriesNow().size();
                    ++end;
                }
                while (end < order.size() && reach[end - 1] >= end)       // not a place where no shader is shared with the rest
                {
                    done += order[end].second->entriesNow().size();
                    ++end;
                }
                if (end >= order.size() && !allRanges) break;           // nothing left for the next range: the draw thread plays the rest
                playListWait(kRangeSlots[range]);                  // the list of this slot from an earlier flush is still being recorded
                DrawList& list = s_rangeLists[range];
                list.clear();
                for (; at < end; ++at)
                {
                    const QueueFlushCall call = { order[at].second, t_ringSide, 0 };
                    drawListAdd(list, call);
                }
                if (say) std::fprintf(stderr, " %u", static_cast<unsigned>(done - before));
                playList(list, kRangeSlots[range], true, 3);
            }
            if (say) std::fprintf(stderr, ", on this thread %u queues\n", static_cast<unsigned>(order.size() - at));
            }
            for (; at < order.size(); ++at)
                order[at].second->flushWithArg(1);
        }
        else
        for (std::size_t i = 0; i < order.size(); ++i)
            order[i].second->flushWithArg(1);
    }
    else
    for (unsigned int collectionIndex = 0; collectionIndex != 2; ++collectionIndex)
    {
        // openbf2.mt.shaderTableLock: a copy, taken under the lock, because the game thread may grow the collection.
        std::vector<void*> collection;
        {
            const Ra::RaShaderTableLock tableLock;
            collection = *collections[collectionIndex];
        }
        for (std::vector<void*>::iterator it = collection.begin(); it != collection.end(); ++it)
        {
            RenderQueue* const queue = static_cast<RenderQueue*>(*it);
            if (queue->enabled && !queue->entriesNow().empty())
                queue->flushWithArg(1);
        }
    }


    // The default shader's queue flush is unconditional once the shader exists.

    if (defaultShader)
    {
        if (defaultUsed && !rangesSplit())
        {
            waitForRanges();    // drawing contexts: a range worker may still walk it
        }
        // An entry with starving streams moves to this queue while the pass runs (drawWalkNear); only this thread adds them.
        defaultQueue->flushWithArg(1);
    }
}

void renderQueuesFlushWorldPass()
{
    static_cast<RenderQueueTable*>(g_renderQueues)->flushWorldPass();
}

// [CHOSEN, not recovered] OpenBF2 PiP scope prototype: empties the queues flushWorldPass draws.
void renderQueuesDropWorldPass()
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    for (std::size_t i = 0; i < table->worldQueues.size(); ++i)
        static_cast<RenderQueue*>(table->worldQueues[i])->flushWithArg(0);
    for (std::size_t i = 0; i < table->pointLightQueues.size(); ++i)
        static_cast<RenderQueue*>(table->pointLightQueues[i])->flushWithArg(0);
    if (table->defaultShader)
        static_cast<RenderQueue*>(table->defaultShader->queue())->flushWithArg(0);
}

namespace {

// One Ra shader of the table's map: unbuild it, drop its effect and empty its technique map.
// PE 0x1004B1B0
void resetOneHemiMaterialQueue(Ra::RaShader* shader)
{
    void*& effect = shader->m_effect;                                // +0x16C
    shader->m_built = 0;                                             // +0x170
    if (effect)
    {
        // Retail deliberately zeros the pointer without Release after OnLostDevice; this cache
        // does not own an additional COM reference here.
        static_cast<ID3DXEffect*>(effect)->OnLostDevice();           // +0x114
        effect = 0;
    }

    // sub_1004CAB0 over the +0x158 technique map's nodes, then the head relinked: clear().
    shader->m_techniques.clear();
}

} // anonymous namespace

// sub_10041B90, called by EffectManager's channel reset. The table's +0x88 map owns the Ra
// shaders; the shipped body visits them in-order and resets each one.
void renderQueuesResetEffects()
{
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    for (std::map<std::string, Ra::RaShader*>::iterator node = table->shaders.begin();
         node != table->shaders.end(); ++node)
        resetOneHemiMaterialQueue(node->second);
}

// PE 0x10041C00. Unreachable in 1.50: no code or data references. The same in-order walk over the
// table's +0x88 map (the table in ecx), building each shader through its +0x04 slot; the answers
// are discarded. [INFERRED] name.
void renderQueuesBuildShaders(RenderQueueTable* table)
{
    for (std::map<std::string, Ra::RaShader*>::iterator node = table->shaders.begin();
         node != table->shaders.end(); ++node)
        node->second->slot04();
}

// [CHOSEN, not recovered] openbf2.mt.deviceRestore: a device loss drops every compiled effect, and the next use compiles it again.
// With the frame lists that use can be on a thread that must not touch the device, so the game thread builds them all at once.
void renderQueuesRebuildAfterRestore()
{
    if (g_renderQueues)
        renderQueuesBuildShaders(static_cast<RenderQueueTable*>(g_renderQueues));
}



// ---------------------------------------------------------------------------------------------------------------
// [CHOSEN, not recovered] step 3a/3b: the frame packet of the queued meshes (openbf2.mt.packet 1, serial).
// A queue entry points at the live per-object block (Ra::RaObjectParameters) that the mesh draw wrote and that the
// flush reads: world, view-projection, shadow matrices, wind, distance, and the bone matrices behind geomBones. The
// entry's own lighting block holds a second bone pointer pair (matBones). With a frame in flight the next frame would
// overwrite all of it. This section gives every queued entry an object block and bone matrices of its own, owned by
// the packet arena of the frame (two arenas, ping-pong). The flush then reads only packet data.
// Same values, same order, same thread: with the switch off nothing here runs (one flag test per queue add).
// ---------------------------------------------------------------------------------------------------------------
bool g_renderPacketActiveSide[4] = { false, false, false, false };

namespace {

// Bone matrices of one pointer array: `data` holds the matrices side by side, `pointers` the array the effect
// receives (SetMatrixPointerArray takes an array of pointers to matrices).
struct PacketBones
{
    std::vector<const float*> pointers;
    std::vector<float>        data;
};

// openbf2.mt.shadowFresh: a block of the arena with sun shadow matrices, see renderPacketRefreshShadows.
struct PacketShadowBlock
{
    void* block;            // Ra::RaObjectParameters
    bool  withWorld;
};

// openbf2.mt.packetMaterials: one copy of every material block of the frame. A plain copy: the textures are not counted, the
// material owns them, as for the live block. The addresses stay valid until the next clear().
class PacketMaterialCopies
{
public:
    PacketMaterialCopies() : m_slots(1024), m_stamp(0), m_used(0) {}

    void clear()
    {
        ++m_stamp;
        if (!m_stamp)           // wrapped: no old slot may look new
        {
            m_slots.assign(m_slots.size(), Slot());
            m_stamp = 1;
        }
        m_used = 0;
    }

    /// A copy for one entry, not shared: for entries that come after the sweep.
    void* copyNew(const void* live)
    {
        if (m_used * 2 >= m_slots.size())
            grow();
        if (m_used == m_blocks.size())
            m_blocks.push_back(std::unique_ptr<Block>(new Block));
        Block* const block = m_blocks[m_used++].get();
        std::memcpy(block->bytes, live, sizeof(block->bytes));
        return block->bytes;
    }

    void* copyOf(const void* live)
    {
        if (m_used * 2 >= m_slots.size())
            grow();
        Slot& slot = find(live);
        if (slot.stamp != m_stamp)
        {
            if (m_used == m_blocks.size())
                m_blocks.push_back(std::unique_ptr<Block>(new Block));
            Block* const block = m_blocks[m_used++].get();
            std::memcpy(block->bytes, live, sizeof(block->bytes));
            slot.live = live;
            slot.copy = block->bytes;
            slot.stamp = m_stamp;
        }
        return slot.copy;
    }

private:
    struct Block { alignas(8) unsigned char bytes[sizeof(geom::RaMaterialParameters)]; };
    struct Slot
    {
        Slot() : live(0), copy(0), stamp(0) {}
        const void*  live;
        void*        copy;
        unsigned int stamp;     // m_stamp of the frame that filled it
    };

    Slot& find(const void* live)
    {
        const std::size_t mask = m_slots.size() - 1;
        std::size_t at = ((reinterpret_cast<uintptr_t>(live) >> 4) * 2654435761u >> 8) & mask;
        while (m_slots[at].stamp == m_stamp && m_slots[at].live != live)
            at = (at + 1) & mask;
        return m_slots[at];
    }
    void grow()
    {
        std::vector<Slot> old(m_slots.size() * 2);
        old.swap(m_slots);
        for (std::size_t i = 0; i < old.size(); ++i)
            if (old[i].stamp == m_stamp)
                find(old[i].live) = old[i];
    }

    std::vector<Slot>                   m_slots;    // a power of two
    std::vector<std::unique_ptr<Block>> m_blocks;
    unsigned int                        m_stamp;
    std::size_t                         m_used;
};

struct PacketArena
{
    PacketMaterialCopies       materials;
    std::vector<PacketShadowBlock> shadowBlocks;    // of this frame
    std::vector<void*>         blocks;      // constructed Ra::RaObjectParameters, kept for reuse
    unsigned int               used;        // handed out this frame
    std::vector<PacketBones*>  bones;       // kept for reuse
    unsigned int               bonesUsed;

    PacketArena() : used(0), bonesUsed(0) {}

    void* acquire()
    {
        if (used >= blocks.size())
        {
            void* const storage = ::renddx9abi::engineAlloc(sizeof(Ra::RaObjectParameters));
            if (!storage)
                return 0;
            Ra::raObjectParametersConstruct(storage);
            blocks.push_back(storage);
        }
        return blocks[used++];
    }

    PacketBones* acquireBones()
    {
        if (bonesUsed >= bones.size())
            bones.push_back(new PacketBones);
        return bones[bonesUsed++];
    }
};

PacketArena                       g_packetArena[4];      // 2 and 3: the lens of a PiP scope
// [CHOSEN, not recovered] render 6 row 2: the game thread (extract) and the render thread (late adds) both reach the packet bookkeeping
// below; one lock keeps its sets and maps whole. Taken only when the ring is on.
std::recursive_mutex              g_packetMutex;
struct PacketLock
{
    PacketLock() : on(::dice::hfe::mt::value(::dice::hfe::mt::Render) >= 6) { if (on) g_packetMutex.lock(); }
    ~PacketLock() { if (on) g_packetMutex.unlock(); }
    bool on;
};
// The arena a thread fills: the render thread names the arena of the frame it draws, every other thread the newest frame's.
inline unsigned int packetArenaIndex();
unsigned int                      g_packetFrame = 0;
inline unsigned int packetArenaIndex() { return t_ringArena >= 0 ? static_cast<unsigned int>(t_ringArena) : ((g_packetFrame & 1u) | (t_ringSide & 2u)); }
std::unordered_set<const void*>   g_packetBlocks;     // every block of both arenas: "already a packet copy"
std::unordered_set<const void*>   g_packetBonePointers;   // every bone pointer array of both arenas
std::unordered_map<const void*, void*> g_packetCopies;     // live block -> copy, valid for the extract sweep of one frame
std::unordered_map<uintptr_t, uintptr_t> g_packetBoneCopies; // live pointer array -> copy, same lifetime
// noteShadowBlock outside the pass jobs: live block -> withWorld. Game thread. A note counts in the frame that wrote it; the nodes stay,
// because freeing thousands of them in each frame cost more than the notes themselves.
struct ShadowNote { unsigned int frame; bool withWorld; };
std::unordered_map<const void*, ShadowNote> g_shadowNotes;
unsigned int                      g_shadowNoteFrame = 1;
bool                              g_shadowNotesUsed = false;      // any note in this frame

// The pair {a = address of an array of matrix pointers, b = count} is replaced by the address of a packet-owned
// array pointing at packet-owned copies of the matrices. `cache` shares one copy between holders that name the same
// live array (the extract sweep only).
void packetCopyBones(uintptr_t& a, unsigned int b, bool cache)
{
    if (!a || !b || g_packetBonePointers.count(reinterpret_cast<const void*>(a)))
        return;
    if (cache)
    {
        const std::unordered_map<uintptr_t, uintptr_t>::iterator found = g_packetBoneCopies.find(a);
        if (found != g_packetBoneCopies.end())
        {
            a = found->second;
            return;
        }
    }
    const float* const* const source = reinterpret_cast<const float* const*>(a);
    PacketBones* const store = g_packetArena[packetArenaIndex()].acquireBones();
    store->data.resize(static_cast<std::size_t>(b) * 16u);
    store->pointers.resize(b);
    for (unsigned int i = 0; i < b; ++i)
    {
        float* const target = &store->data[static_cast<std::size_t>(i) * 16u];
        if (source[i])
            for (int k = 0; k < 16; ++k)
                target[k] = source[i][k];
        store->pointers[i] = target;
    }
    const uintptr_t copy = reinterpret_cast<uintptr_t>(&store->pointers[0]);
    g_packetBonePointers.insert(reinterpret_cast<const void*>(copy));
    if (cache)
        g_packetBoneCopies[a] = copy;
    a = copy;
}

// [CHOSEN, not recovered] which bone pairs the entry's shader reads. The pairs of entries whose shader never binds
// GeomBones / MatBones are stale or unused (a pooled entry keeps the pair of its last use), so they are not copied.
// The answer comes from the shader's bound parameters (the same list applyParameterVector walks) and is cached per shader.
struct PacketBoneUse
{
    const void* effect;
    std::size_t signature;
    bool        geom;
    bool        mat;
    unsigned    frame;      // g_packetFrame of the last signature check
    bool        unbuilt;    // the shader is not built yet: its parameter lists are unknown (see packetNoteUnbuilt)
};
std::unordered_map<const Ra::RaShader*, PacketBoneUse> g_packetBoneUse;

// [CHOSEN, not recovered] openbf2.mt.unbuiltBones. A Ra shader is built by its first RaShader::begin, and that is the draw: the
// skinned mesh shaders are made unbuilt (findOrCreateShader) and the draw finds them by their define bits, never through
// getShader again. Before that build the shader has no parameter lists, so the extract cannot see that it binds MatBones or
// GeomBones and leaves the bone pointers live. In that one frame the draw would read the bone matrices of the live mesh, which
// the game thread frees when the object goes (0xC0000005 in raApplyMatrixPointerArray, 003, 2026-12-22). Such entries are noted
// per packet arena and the draw leaves them out of that frame; the next frame finds the shader built and copies the bones.
std::mutex                              g_unbuiltMutex;
std::vector<const RenderQueueEntry*>    g_unbuiltEntries[4];
std::atomic<unsigned int>               g_unbuiltCount[4];

void packetClearUnbuilt(unsigned int arena)
{
    if (!g_unbuiltCount[arena & 3u].load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> lock(g_unbuiltMutex);
    g_unbuiltEntries[arena & 3u].clear();
    g_unbuiltCount[arena & 3u].store(0, std::memory_order_relaxed);
}

void packetNoteUnbuilt(const RenderQueueEntry* entry, unsigned int arena)
{
    if (!::dice::hfe::mt::value(::dice::hfe::mt::UnbuiltBones) || ::dice::hfe::mt::value(::dice::hfe::mt::Render) < 4)
        return;
    const Ra::RaObjectParameters* const block = static_cast<const Ra::RaObjectParameters*>(entry->objectParameters);
    const bool bones = (entry->lighting.matBones.a && entry->lighting.matBones.b)
                    || (block && block->geomBones.a && block->geomBones.b);
    if (!bones)
        return;
    std::lock_guard<std::mutex> lock(g_unbuiltMutex);
    g_unbuiltEntries[arena & 3u].push_back(entry);
    g_unbuiltCount[arena & 3u].fetch_add(1, std::memory_order_relaxed);
}

bool packetBlockUses(const void* block, const std::vector<Ra::RaBoundParameter>& parameters, int wanted)
{
    struct BlockHeader { void* vptr; const std::vector<int>* registry; };
    const std::vector<int>& offsets = *static_cast<const BlockHeader*>(block)->registry;
    for (std::size_t i = 0; i < parameters.size(); ++i)
    {
        const int index = parameters[i].offset;
        if (index >= 0 && static_cast<std::size_t>(index) < offsets.size() && offsets[index] == wanted)
            return true;
    }
    return false;
}

typedef std::unordered_map<const Ra::RaShader*, PacketBoneUse> PacketBoneUseMap;

const PacketBoneUse& packetBoneUse(const RenderQueueEntry* entry, PacketBoneUseMap& kept)
{
    static const PacketBoneUse none = { 0, 0, false, false, 0, false };
    static const PacketBoneUse unbuilt = { 0, 0, false, false, 0, true };
    const Ra::RaShader* const shader = entry->shader;
    if (!shader || !entry->objectParameters)
        return none;
    // openbf2.mt.unbuiltBones: an unbuilt shader's lists are filled by the draw thread (RaShader::begin); they are not read here.
    if (!shader->m_built)
        return ::dice::hfe::mt::value(::dice::hfe::mt::UnbuiltBones) ? unbuilt : none;
    std::atomic_thread_fence(std::memory_order_acquire);
    PacketBoneUse& use = kept[shader];
    // The signature sums 15 list sizes: once per shader and packet frame is enough, entries share shaders.
    if (use.frame == g_packetFrame && use.signature && use.effect == shader->m_effect)
        return use;
    std::size_t signature = 0;
    for (int k = 0; k < 5; ++k)
        signature += shader->m_instanceParameters[k].size() + shader->m_templateParameters[k].size()
                   + shader->m_globalParameters[k].size();
    use.frame = g_packetFrame;
    if (use.effect == shader->m_effect && use.signature == signature && signature)
        return use;
    use.effect = shader->m_effect;
    use.signature = signature;
    const int geomOffset = static_cast<int>(offsetof(Ra::RaObjectParameters, geomBones));
    const int matOffset  = static_cast<int>(offsetof(Ra::RaLightingParameters, matBones));
    use.geom = packetBlockUses(entry->objectParameters, shader->m_instanceParameters[1], geomOffset)
            || packetBlockUses(entry->objectParameters, shader->m_templateParameters[1], geomOffset)
            || packetBlockUses(entry->objectParameters, shader->m_globalParameters[1], geomOffset);
    use.mat  = packetBlockUses(&entry->lighting, shader->m_instanceParameters[3], matOffset)
            || packetBlockUses(&entry->lighting, shader->m_templateParameters[3], matOffset)
            || packetBlockUses(&entry->lighting, shader->m_globalParameters[3], matOffset);
    return use;
}

void* packetNewBlock(const void* live, bool cache, bool bones)
{
    PacketArena& arena = g_packetArena[packetArenaIndex()];
    const unsigned int before = static_cast<unsigned int>(arena.blocks.size());
    void* const copy = arena.acquire();
    if (!copy)
        return 0;
    if (arena.blocks.size() != before)
        g_packetBlocks.insert(copy);
    Ra::raObjectParametersAssignValues(copy, live);
    // An entry the draw thread adds late was built after the shadow maps, and the game thread writes the notes of the next frame by then.
    if ((cache || ::dice::hfe::mt::onGameThread()) && g_shadowNotesUsed)
    {
        const std::unordered_map<const void*, ShadowNote>::const_iterator note = g_shadowNotes.find(live);
        if (note != g_shadowNotes.end() && note->second.frame == g_shadowNoteFrame)
        {
            const PacketShadowBlock shadowBlock = { copy, note->second.withWorld };
            arena.shadowBlocks.push_back(shadowBlock);
        }
    }
    Ra::RaObjectParameters& block = *static_cast<Ra::RaObjectParameters*>(copy);
    if (bones)
        packetCopyBones(block.geomBones.a, block.geomBones.b, cache);
    return copy;
}

// One entry: its object block, the bones behind it and the bones of its lighting block.
void packetExtractEntry(RenderQueueEntry* entry, bool sweep)
{
    if (!entry)
        return;
    if (entry->materialParameters && ::dice::hfe::mt::value(::dice::hfe::mt::PacketMaterials)
        && (sweep || ::dice::hfe::mt::value(::dice::hfe::mt::PhaseEarly)))
    {
        PacketArena& arena = g_packetArena[packetArenaIndex()];
        entry->materialParameters = sweep ? arena.materials.copyOf(entry->materialParameters) : arena.materials.copyNew(entry->materialParameters);
    }
    const PacketBoneUse& use = packetBoneUse(entry, g_packetBoneUse);
    if (use.unbuilt)
        packetNoteUnbuilt(entry, packetArenaIndex());
    if (entry->objectParameters && !g_packetBlocks.count(entry->objectParameters))
    {
        void* copy = 0;
        if (sweep)
        {
            // Entries that share a live block share one copy, as they shared the live block.
            const std::unordered_map<const void*, void*>::iterator found = g_packetCopies.find(entry->objectParameters);
            if (found != g_packetCopies.end())
            {
                copy = found->second;
                if (use.geom)   // the shared copy was made for an entry that did not need bones
                {
                    Ra::RaObjectParameters& shared = *static_cast<Ra::RaObjectParameters*>(copy);
                    if (!g_packetBonePointers.count(reinterpret_cast<const void*>(shared.geomBones.a)))
                        packetCopyBones(shared.geomBones.a, shared.geomBones.b, sweep);
                }
            }
        }
        if (!copy)
        {
            copy = packetNewBlock(entry->objectParameters, sweep, use.geom);
            if (copy && sweep)
                g_packetCopies[entry->objectParameters] = copy;
        }
        if (copy)
        {
            entry->objectParameters = copy;
        }
    }
    if (use.mat)
    {
        packetCopyBones(entry->lighting.matBones.a, entry->lighting.matBones.b, sweep);
    }
}

void packetExtractQueue(RenderQueue* queue)
{
    if (!queue)
        return;
    for (std::vector<RenderQueueEntry*>::iterator it = queue->entriesNow().begin(); it != queue->entriesNow().end(); ++it)
        packetExtractEntry(*it, true);
}

// [CHOSEN, not recovered] openbf2.mt.queueList: the queues with entries of this side. An empty queue leaves the list; it comes back
// with its next entry. The order of the sweep has no effect: it only decides which arena block an entry gets.
void packetExtractFilled()
{
    const unsigned int side = t_ringSide & 3u;
    std::vector<RenderQueue*>& filled = g_filledQueues[side];
    std::size_t kept = 0;
    for (std::size_t i = 0; i < filled.size(); ++i)
    {
        RenderQueue* const queue = filled[i];
        if (queue->entriesSide[side].empty())
        {
            queue->listed[side] = false;
            continue;
        }
        packetExtractQueue(queue);
        filled[kept++] = queue;
    }
    filled.resize(kept);
}

void passJobsNewPacketFrame(unsigned int arena);

} // anonymous namespace

// openbf2.mt.unbuiltBones: true for an entry of the drawn frame whose bones were left live because its shader was not built at the
// extract (packetNoteUnbuilt). One relaxed load when there is none.
bool renderPacketSkipUnbuilt(const RenderQueueEntry* entry)
{
    const unsigned int arena = packetArenaIndex() & 3u;
    if (!g_unbuiltCount[arena].load(std::memory_order_relaxed))
        return false;
    std::lock_guard<std::mutex> lock(g_unbuiltMutex);
    const std::vector<const RenderQueueEntry*>& noted = g_unbuiltEntries[arena];
    return std::find(noted.begin(), noted.end(), entry) != noted.end();
}

void renderPacketExtractQueues()
{
    PacketLock packetLock;
    g_renderPacketActiveSide[t_ringSide & 3u] = false;
    if (!::dice::hfe::mt::value(::dice::hfe::mt::Packet))
        return;
    RenderQueueTable* const table = static_cast<RenderQueueTable*>(g_renderQueues);
    if (!table)
        return;

    const bool lens = (t_ringSide & 2u) != 0;       // a second view of the same packet frame
    if (!lens)
        ++g_packetFrame;
    const unsigned int newArena = packetArenaIndex();
    g_packetArena[newArena].used = 0;
    g_packetArena[newArena].bonesUsed = 0;
    g_packetArena[newArena].shadowBlocks.clear();
    g_packetArena[newArena].materials.clear();
    passJobsNewPacketFrame(newArena);
    packetClearUnbuilt(newArena);         // openbf2.mt.unbuiltBones
    // Serial packet: the previous frame is finished, so its bone arrays are no longer packet copies in use.
    // (A render thread will need a per-arena set instead.)
    if (!lens)
        g_packetBonePointers.clear();
    g_packetCopies.clear();
    g_packetBoneCopies.clear();

    if (::dice::hfe::mt::value(::dice::hfe::mt::QueueList))
    {
        packetExtractFilled();
        g_packetCopies.clear();
        g_packetBoneCopies.clear();
        g_renderPacketActiveSide[t_ringSide & 3u] = true;
        return;
    }
    for (unsigned int i = 0; i < 32; ++i)
        packetExtractQueue(static_cast<RenderQueue*>(table->slots[i]));
    for (std::vector<void*>::iterator it = table->worldQueues.begin(); it != table->worldQueues.end(); ++it)
        packetExtractQueue(static_cast<RenderQueue*>(*it));
    for (std::vector<void*>::iterator it = table->pointLightQueues.begin(); it != table->pointLightQueues.end(); ++it)
        packetExtractQueue(static_cast<RenderQueue*>(*it));
    for (std::map<std::string, Ra::RaShader*>::iterator it = table->shaders.begin(); it != table->shaders.end(); ++it)
        if (it->second)
            packetExtractQueue(static_cast<RenderQueue*>(it->second->queue()));
    if (table->defaultShader)
        packetExtractQueue(static_cast<RenderQueue*>(table->defaultShader->queue()));
    g_packetCopies.clear();
    g_packetBoneCopies.clear();
    g_renderPacketActiveSide[t_ringSide & 3u] = true;     // later adds copy their block when they are queued
}

// [CHOSEN, not recovered] openbf2.mt.ringExtractAsync: the sweep runs on its own thread. Between Begin and Wait the
// calling thread must not add queue entries or change queued object blocks.
namespace {

struct ExtractJob
{
    unsigned int side;
    int          arena;
};
ExtractJob                 g_extractJob;
std::atomic<unsigned long> g_extractOwner(0);   // thread id of the caller while a sweep is out, else 0

void packetExtractJob(void* argument)
{
    const ExtractJob& job = *static_cast<const ExtractJob*>(argument);
    t_ringSide = job.side;
    t_ringArena = job.arena;
    renderPacketExtractQueues();
}

} // anonymous namespace

namespace {
bool g_sweptByPassJobs = false;     // game thread: passjobs::run has already made this frame's packet
}

void renderPacketExtractBegin()
{
    if (g_sweptByPassJobs)
    {
        g_sweptByPassJobs = false;
        return;
    }
    if (!::dice::hfe::mt::value(::dice::hfe::mt::RingExtractAsync))
    {
        renderPacketExtractQueues();
        return;
    }
    g_extractJob.side = t_ringSide;
    g_extractJob.arena = t_ringArena;
    g_extractOwner.store(::dice::hfe::mt::currentThreadId());
    ::dice::hfe::mt::RenderThread::extract().post(packetExtractJob, &g_extractJob);
}

// The packet of the calling thread's view is complete when this returns.
void renderPacketExtractNow()
{
    if (g_sweptByPassJobs)
        g_sweptByPassJobs = false;
    else
        renderPacketExtractQueues();
}

void renderPacketExtractWait()
{
    if (!g_extractOwner.load())
        return;
    ::dice::hfe::mt::RenderThread::extract().waitIdle();
    g_extractOwner.store(0);
}

void renderPacketExtractWaitIfOwner()
{
    const unsigned long owner = g_extractOwner.load(std::memory_order_relaxed);
    if (owner && owner == ::dice::hfe::mt::currentThreadId())
        renderPacketExtractWait();
}

// Entry added after the extract sweep: a fresh copy each time (the live block can change between two adds, as the
// terrain patches do), never shared through a map.
void renderPacketLateEntry(RenderQueueEntry* entry)
{
    PacketLock packetLock;
    packetExtractEntry(entry, false);
}

// [CHOSEN, not recovered] openbf2.mt.shadowFresh. Retail draws the shadow maps and then builds the entries. The frame ring
// builds the entries first, so they hold the sun shadow matrices of the frame before: with a moving camera the shadow on an
// object was a few texels off. All sun shadow records of a frame share the three matrices (XpLightManager.cpp,
// finalizeShadowRecords), so the draw writes the new ones into the packet's own blocks. Draw thread, after the shadow maps.
void renderPacketNewShadowNotes()       // game thread, start of the frame
{
    ++g_shadowNoteFrame;
    g_shadowNotesUsed = false;
    if (g_shadowNotes.size() > 16384u)      // blocks of objects that are gone
        g_shadowNotes.clear();
}

namespace {
void refreshShadowBlocks(const std::vector<PacketShadowBlock>& blocks, const Mat4& projection, const Mat4& trapezoid,
                         const Mat4& occluder)
{
    for (std::size_t i = 0; i < blocks.size(); ++i)
    {
        Ra::RaObjectParameters& block = *static_cast<Ra::RaObjectParameters*>(blocks[i].block);
        if (blocks[i].withWorld)
        {
            Mat4 world = Mat4::getIdentity();
            std::memcpy(world.m, block.world.value, sizeof(world.m));
            Mat4 product = Mat4::getIdentity();
            product.fullMult(world, projection);
            std::memcpy(block.shadowProjMat.value, product.m, sizeof(product.m));
            product.fullMult(world, trapezoid);
            std::memcpy(block.shadowTrapMat.value, product.m, sizeof(product.m));
            continue;
        }
        std::memcpy(block.shadowProjMat.value, projection.m, sizeof(projection.m));
        std::memcpy(block.shadowTrapMat.value, trapezoid.m, sizeof(trapezoid.m));
        std::memcpy(block.shadowOccProjMat.value, occluder.m, sizeof(occluder.m));
    }
}
}
void passJobsRefreshShadows(unsigned int arena, const Mat4& projection, const Mat4& trapezoid, const Mat4& occluder);

void renderPacketRefreshShadows(const Mat4& projection, const Mat4& trapezoid, const Mat4& occluder)
{
    if (!g_renderPacketActiveSide[t_ringSide & 3u] || !::dice::hfe::mt::value(::dice::hfe::mt::ShadowFresh))
        return;
    const unsigned int arena = packetArenaIndex();
    refreshShadowBlocks(g_packetArena[arena].shadowBlocks, projection, trapezoid, occluder);
    passJobsRefreshShadows(arena, projection, trapezoid, occluder);
    if (g_renderPacketActiveSide[(t_ringSide & 1u) | 2u])       // openbf2.mt.lensRing: the lens uses the same shadow maps
    {
        refreshShadowBlocks(g_packetArena[arena | 2u].shadowBlocks, projection, trapezoid, occluder);
        passJobsRefreshShadows(arena | 2u, projection, trapezoid, occluder);
    }
}

void renderPacketEndFrame()
{
    g_renderPacketActiveSide[t_ringSide & 3u] = false;
}

// [CHOSEN, not recovered] render 6 (frame ring), row 2: the side and packet arena the calling thread works on.
void passJobsResetPools(unsigned int side);
void renderRingSetSide(unsigned int side, int arena)
{
    t_ringSide = side & 3u;
    t_ringArena = arena;
}
unsigned int renderRingSide() { return t_ringSide & 1u; }
bool renderOnDrawWorker() { return t_drawWorker; }
unsigned int renderRingView() { return t_ringSide & 3u; }       // openbf2.mt.lensRing: 2 and 3 are the lens of the frame on side 0 and 1
int renderRingNewestArena() { return static_cast<int>(g_packetFrame & 1u); }
// Frame end of the drawn side: the pool cursor goes back to zero (the retail frame end wrote the first word of the one pool).
void renderRingResetPool()
{
    void* const pool = renderEntryPoolOf(t_ringSide & 3u);
    if (pool)
        *static_cast<unsigned int*>(pool) = 0;
    passJobsResetPools(t_ringSide & 3u);
}

// openbf2.mt.lensRing, game thread, with the side of the lens set: nobody draws this side any more. What the last lens left in its
// queues (the first-person layer, or everything when that frame was not drawn) is dropped and its entries are free again.
void renderRingDropSide()
{
    const unsigned int side = t_ringSide & 3u;
    std::vector<RenderQueue*>& filled = g_filledQueues[side];
    for (std::size_t i = 0; i < filled.size(); ++i)
    {
        filled[i]->entriesSide[side].clear();
        filled[i]->listed[side] = false;
    }
    filled.clear();
    renderRingResetPool();
}

// ---------------------------------------------------------------------------------------------------------------
// [CHOSEN, not recovered] openbf2.mt.objectJobs, see ObjectPassJobs.h.
// ---------------------------------------------------------------------------------------------------------------
namespace passjobs {

thread_local Context* t_context = 0;

namespace {

enum OpKind { OpAdd, OpWriteWord, OpWritePointer, OpAddWord, OpCall };

struct Op
{
    OpKind    kind;
    void*     target;       // queue, address to write, or first argument of the call
    uintptr_t value;        // entry, bits, pointer, amount, or second argument
    CallFn    function;
};

struct BlockCopy
{
    const void* live;
    void*       copy;
    uintptr_t   bones;      // the copied bone array of the block, 0 = not copied
};

struct BoneCopy
{
    uintptr_t live;
    uintptr_t copy;
};

} // anonymous namespace

// Everything one thread writes while it draws a chunk of objects. Kept between frames: pools and arenas are reused.
struct Context
{
    std::atomic<bool>      busy;
    unsigned int           side;            // ring side of the pass
    unsigned int           arena;           // packet arena of the pass
    RenderEntryPool        pool[4];         // one per ring side and view: the other side is being drawn
    PacketArena            packet[4];
    PacketBoneUseMap       boneUse;
    std::vector<Op>        ops;
    std::vector<BlockCopy> blocks;          // of the current object
    std::vector<BoneCopy>  bones;
    std::vector<BlockCopy> shadowNotes;     // of the current object: live block, bones = withWorld
    std::vector<void*>     newBlocks;       // blocks built in this pass, for g_packetBlocks
    long long              entryCount;      // counters for the mt log
    long long              blockCount;
    long long              boneCount;

    Context() : busy(false), side(0), arena(0), entryCount(0), blockCount(0), boneCount(0)
    {
        pool[0].next = pool[1].next = pool[2].next = pool[3].next = 0;
    }
};

namespace {

const unsigned int kContexts = 18;          // the pool has at most 16 workers, plus the game thread
Context* g_contexts = 0;                    // built by the first run(), never freed (the packet arenas are not either)
std::atomic<unsigned int> g_contextsReady(0);

struct Item
{
    Context*     context;       // null: the game thread draws it
    unsigned int firstOp;
    unsigned int endOp;
};

std::vector<Item> g_items;
std::vector<SideJob> g_sideJobs;
std::atomic<unsigned int> g_sideNext(0);
bool g_sideDone = false;
bool g_allowed = false;
GateFn g_gate = 0;                          // openbf2.mt.passEarly
void* g_gateUser = 0;
std::vector<SideJob> g_lateJobs;
bool g_lateDone = false;

struct Pass
{
    TestFn       test;
    DrawFn       draw;
    void*        user;
    unsigned int side;
    int          ringArena;     // t_ringArena of the game thread
    unsigned int arena;
    unsigned int count;
    bool         slices;        // openbf2.mt.passSlices
};
enum { Slice = 8 };
std::atomic<unsigned int> g_itemNext(0);

Context* lease(const Pass& pass)
{
    for (;;)
        for (unsigned int i = 0; i < kContexts; ++i)
        {
            bool expected = false;
            if (!g_contexts[i].busy.load(std::memory_order_relaxed)
                && g_contexts[i].busy.compare_exchange_strong(expected, true, std::memory_order_acquire))
            {
                g_contexts[i].side = pass.side;
                g_contexts[i].arena = pass.arena;
                return &g_contexts[i];
            }
        }
}

uintptr_t copyBones(Context& c, uintptr_t live, unsigned int count)
{
    for (std::size_t i = 0; i < c.bones.size(); ++i)
        if (c.bones[i].live == live)
            return c.bones[i].copy;
    const float* const* const source = reinterpret_cast<const float* const*>(live);
    PacketBones* const store = c.packet[c.arena].acquireBones();
    store->data.resize(static_cast<std::size_t>(count) * 16u);
    store->pointers.resize(count);
    for (unsigned int i = 0; i < count; ++i)
    {
        float* const target = &store->data[static_cast<std::size_t>(i) * 16u];
        if (source[i])
            std::memcpy(target, source[i], 16 * sizeof(float));
        store->pointers[i] = target;
    }
    const BoneCopy made = { live, reinterpret_cast<uintptr_t>(&store->pointers[0]) };
    c.bones.push_back(made);
    return made.copy;
}

// The object is drawn: every queued entry gets its own copy of the object block and of the bone matrices, as
// packetExtractEntry makes them. Entries that share a live block share the copy. An entry without a shader waits: the
// queue add gives it the default shader first and then copies the block.
void finishObject(Context& c, unsigned int firstOp)
{
    c.blocks.clear();
    c.bones.clear();
    for (std::size_t i = firstOp; i < c.ops.size(); ++i)
    {
        if (c.ops[i].kind != OpAdd)
            continue;
        RenderQueueEntry* const entry = reinterpret_cast<RenderQueueEntry*>(c.ops[i].value);
        ++c.entryCount;
        if (!entry->shader || !entry->objectParameters)
            continue;
        const PacketBoneUse& use = packetBoneUse(entry, c.boneUse);
        if (use.unbuilt)
            packetNoteUnbuilt(entry, c.arena);
        BlockCopy* found = 0;
        for (std::size_t k = 0; k < c.blocks.size() && !found; ++k)
            if (c.blocks[k].live == entry->objectParameters)
                found = &c.blocks[k];
        if (!found)
        {
            PacketArena& arena = c.packet[c.arena];
            const std::size_t before = arena.blocks.size();
            BlockCopy made = { entry->objectParameters, 0, 0 };
            {
                // A new block registers itself in the device-lost list, as a new entry does.
                std::unique_lock<std::mutex> growthLock(entryGrowthMutex(), std::defer_lock);
                if (arena.used >= before)
                    growthLock.lock();
                made.copy = arena.acquire();
            }
            if (!made.copy)
                continue;
            if (arena.blocks.size() != before)
                c.newBlocks.push_back(made.copy);
            Ra::raObjectParametersAssignValues(made.copy, made.live);
            for (std::size_t k = c.shadowNotes.size(); k-- > 0;)
                if (c.shadowNotes[k].live == made.live)
                {
                    const PacketShadowBlock shadowBlock = { made.copy, c.shadowNotes[k].bones != 0 };
                    arena.shadowBlocks.push_back(shadowBlock);
                    break;
                }
            c.blocks.push_back(made);
            found = &c.blocks.back();
            ++c.blockCount;
        }
        Ra::RaObjectParameters& copy = *static_cast<Ra::RaObjectParameters*>(found->copy);
        if (use.geom && !found->bones && copy.geomBones.a && copy.geomBones.b)
            found->bones = copy.geomBones.a = copyBones(c, copy.geomBones.a, copy.geomBones.b);
        if (use.mat && entry->lighting.matBones.a && entry->lighting.matBones.b)
        {
            entry->lighting.matBones.a = copyBones(c, entry->lighting.matBones.a, entry->lighting.matBones.b);
            ++c.boneCount;
        }
        entry->objectParameters = found->copy;
    }
}

void drawItem(const Pass& pass, Context& c, unsigned int index)
{
    Item& item = g_items[index];
    item.context = &c;
    item.firstOp = static_cast<unsigned int>(c.ops.size());
    c.shadowNotes.clear();
    t_context = &c;
    pass.draw(pass.user, index);
    t_context = 0;
    finishObject(c, item.firstOp);
    item.endOp = static_cast<unsigned int>(c.ops.size());
}

// Takes the next waiting side job, if any. Any thread.
bool runSideJob()
{
    const unsigned int count = static_cast<unsigned int>(g_sideJobs.size());
    if (g_sideNext.load(std::memory_order_relaxed) >= count)
        return false;
    const unsigned int index = g_sideNext.fetch_add(1, std::memory_order_relaxed);
    if (index >= count)
        return false;
    g_sideJobs[index].run(g_sideJobs[index].user);
    return true;
}

void passJob(void* argument, unsigned int begin, unsigned int end)
{
    const Pass& pass = *static_cast<const Pass*>(argument);
    const unsigned int savedSide = t_ringSide;
    const int savedArena = t_ringArena;
    t_ringSide = pass.side;
    t_ringArena = pass.ringArena;
    runSideJob();               // one per chunk: the next chunks take the others
    Context* const context = lease(pass);
    const bool slices = pass.slices;            // then begin and end say nothing: every thread takes slices until none is left
    for (;;)
    {
        if (slices)
        {
            begin = g_itemNext.fetch_add(Slice, std::memory_order_relaxed);
            if (begin >= pass.count)
                break;
            end = (std::min)(begin + static_cast<unsigned int>(Slice), pass.count);
        }
        for (unsigned int i = begin; i < end; ++i)
        {
            if (pass.test(pass.user, i))
                drawItem(pass, *context, i);
            else
                g_items[i].context = 0;
        }
        if (!slices)
            break;
        runSideJob();
    }
    context->busy.store(false, std::memory_order_release);
    t_ringSide = savedSide;
    t_ringArena = savedArena;
}

void replay(const Item& item)
{
    Context& c = *item.context;
    for (unsigned int i = item.firstOp; i < item.endOp; ++i)
    {
        const Op& op = c.ops[i];
        switch (op.kind)
        {
        case OpAdd:
        {
            RenderQueue* const queue = static_cast<RenderQueue*>(op.target);
            RenderQueueEntry* const entry = reinterpret_cast<RenderQueueEntry*>(op.value);
            if (!entry->shader)
            {
                queue->add(entry);              // the retail default-shader arm, with the late packet copy
                break;
            }
            renderStatsCountDraw();
            queue->append(entry);
            break;
        }
        case OpWriteWord:
        {
            const unsigned int bits = static_cast<unsigned int>(op.value);
            std::memcpy(op.target, &bits, sizeof(bits));
            break;
        }
        case OpWritePointer:
            *static_cast<void**>(op.target) = reinterpret_cast<void*>(op.value);
            break;
        case OpAddWord:
            *static_cast<unsigned int*>(op.target) += static_cast<unsigned int>(op.value);
            break;
        case OpCall:
            op.function(op.target, reinterpret_cast<void*>(op.value));
            break;
        }
    }
}

} // anonymous namespace

void writeWord(void* target, unsigned int bits)
{
    if (!t_context)
    {
        std::memcpy(target, &bits, sizeof(bits));
        return;
    }
    const Op op = { OpWriteWord, target, bits, 0 };
    t_context->ops.push_back(op);
}

void writePointer(void* target, void* value)
{
    if (!t_context)
    {
        *static_cast<void**>(target) = value;
        return;
    }
    const Op op = { OpWritePointer, target, reinterpret_cast<uintptr_t>(value), 0 };
    t_context->ops.push_back(op);
}

void addWord(unsigned int* target, unsigned int amount)
{
    if (!t_context)
    {
        *target += amount;
        return;
    }
    const Op op = { OpAddWord, target, amount, 0 };
    t_context->ops.push_back(op);
}

void call(CallFn function, void* a, void* b)
{
    if (!t_context)
    {
        function(a, b);
        return;
    }
    const Op op = { OpCall, a, reinterpret_cast<uintptr_t>(b), function };
    t_context->ops.push_back(op);
}

void noteShadowBlock(const void* objectParameters, bool withWorld)
{
    if (!::dice::hfe::mt::value(::dice::hfe::mt::ShadowFresh) || !::dice::hfe::mt::value(::dice::hfe::mt::Packet))
        return;
    if (!t_context)
    {
        if (!::dice::hfe::mt::onGameThread())
            return;
        const ShadowNote note = { g_shadowNoteFrame, withWorld };
        g_shadowNotes[objectParameters] = note;
        g_shadowNotesUsed = true;
        return;
    }
    const BlockCopy note = { objectParameters, 0, withWorld ? 1u : 0u };
    t_context->shadowNotes.push_back(note);
}

void setAllowed(bool value) { g_allowed = value; }
bool allowed()              { return g_allowed && ::dice::hfe::mt::value(::dice::hfe::mt::Packet) != 0 && !g_extractOwner.load(); }

void setSideJobs(const SideJob* jobs, unsigned int count)
{
    g_sideJobs.assign(jobs, jobs + count);
    g_sideNext.store(0, std::memory_order_release);
}

void setGate(GateFn gate, void* user, const SideJob* late, unsigned int lateCount)
{
    g_gate = gate;
    g_gateUser = user;
    g_lateJobs.assign(late, late + lateCount);
    g_lateDone = false;
}

void passGate()
{
    const GateFn gate = g_gate;
    g_gate = 0;
    if (gate)
        gate(g_gateUser);
}

bool gatePending() { return g_gate != 0; }

bool takeLateJobsDone()
{
    const bool done = g_lateDone;
    g_lateDone = false;
    g_lateJobs.clear();
    return done;
}

bool takeSideJobsDone()
{
    const bool done = g_sideDone;
    g_sideDone = false;
    g_sideJobs.clear();
    return done;
}

namespace {
std::recursive_mutex& loadMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}
}

namespace {
// The second half of run(): carries out the lists in item order and draws what the workers left. Game thread.
struct SecondHalf
{
    const Pass*  pass;
    unsigned int count;
    Context*     own;
    unsigned int serial;
    bool         done;
};

void runSecondHalf(SecondHalf& half)
{
    half.done = true;
    for (unsigned int i = 0; i < half.count; ++i)
    {
        if (!g_items[i].context)
        {
            // The same path as on a worker, so the block is copied when the whole object is drawn.
            if (!half.own)
                half.own = lease(*half.pass);
            drawItem(*half.pass, *half.own, i);
            ++half.serial;
        }
        replay(g_items[i]);
    }
    if (half.own)
        half.own->busy.store(false, std::memory_order_release);
}

// Workers take the late jobs while the game thread does the second half.
void secondHalfJob(void* argument, unsigned int, unsigned int)
{
    SecondHalf& half = *static_cast<SecondHalf*>(argument);
    if (::dice::hfe::mt::onGameThread())
    {
        if (!half.done)
            runSecondHalf(half);
        else
            runSideJob();
        return;
    }
    const unsigned int savedSide = t_ringSide;
    const int savedArena = t_ringArena;
    t_ringSide = half.pass->side;
    t_ringArena = half.pass->ringArena;
    runSideJob();
    t_ringSide = savedSide;
    t_ringArena = savedArena;
}
}

LoadLock::LoadLock() : m_locked(::dice::hfe::mt::inParallelRegion())
{
    if (m_locked)
        loadMutex().lock();
}

LoadLock::~LoadLock()
{
    if (m_locked)
        loadMutex().unlock();
}

void run(unsigned int count, TestFn test, DrawFn draw, void* user)
{
    if (!g_contexts)
    {
        g_contexts = new Context[kContexts];
        g_contextsReady.store(1, std::memory_order_release);
    }

    // Entries queued before the object pass are swept now. This also starts the packet frame, so anything queued after
    // the pass copies its block when it is added.
    renderPacketExtractQueues();
    g_sweptByPassJobs = true;

    Pass pass;
    pass.test = test;
    pass.draw = draw;
    pass.user = user;
    pass.side = t_ringSide & 3u;
    pass.ringArena = t_ringArena;
    pass.arena = packetArenaIndex();
    pass.count = count;
    pass.slices = ::dice::hfe::mt::value(::dice::hfe::mt::PassSlices) != 0;
    g_itemNext.store(0, std::memory_order_relaxed);
    for (unsigned int i = 0; i < kContexts; ++i)
    {
        g_contexts[i].ops.clear();
        g_contexts[i].newBlocks.clear();
    }
    const Item none = { 0, 0, 0 };
    g_items.assign(count, none);

    {
        ::dice::hfe::mt::ParallelRegion region;
        ::dice::hfe::mt::sharedParallelFor(pass.slices ? static_cast<unsigned int>(::dice::hfe::mt::sharedPoolWorkers()) + 1u : count,
                                           pass.slices ? 1u : 4u, passJob, &pass, "job: object pass");
        while (runSideJob()) {}                     // fewer chunks than side jobs
    }
    g_sideDone = !g_sideJobs.empty();

    passGate();
    SecondHalf half = { &pass, count, 0, 0, false };
    if (!g_lateJobs.empty())
    {
        g_sideJobs = g_lateJobs;
        g_sideNext.store(0, std::memory_order_release);
        ::dice::hfe::mt::ParallelRegion region;
        ::dice::hfe::mt::sharedParallelFor(static_cast<unsigned int>(g_lateJobs.size()) + 1u, 1, secondHalfJob, &half, "job: object pass, second half");
        if (!half.done)
            runSecondHalf(half);
        while (runSideJob()) {}
        g_lateDone = true;
    }
    else
        runSecondHalf(half);

    {
        PacketLock packetLock;
        for (unsigned int i = 0; i < kContexts; ++i)
        {
            Context& c = g_contexts[i];
            g_packetBlocks.insert(c.newBlocks.begin(), c.newBlocks.end());
            c.entryCount = c.blockCount = c.boneCount = 0;
        }
    }
}

} // namespace passjobs

namespace {
void passJobsDeferAdd(RenderQueue* queue, RenderQueueEntry* entry)
{
    const passjobs::Op op = { passjobs::OpAdd, queue, reinterpret_cast<uintptr_t>(entry), 0 };
    passjobs::t_context->ops.push_back(op);
}
} // anonymous namespace

// The render thread is done with a ring side: the entries of that side are free again.
void passJobsResetPools(unsigned int side)
{
    if (!passjobs::g_contextsReady.load(std::memory_order_acquire))
        return;
    for (unsigned int i = 0; i < passjobs::kContexts; ++i)
        passjobs::g_contexts[i].pool[side & 3u].next = 0;
}

void passJobsRefreshShadows(unsigned int arena, const Mat4& projection, const Mat4& trapezoid, const Mat4& occluder)
{
    if (!passjobs::g_contexts)
        return;
    for (unsigned int i = 0; i < passjobs::kContexts; ++i)
        refreshShadowBlocks(passjobs::g_contexts[i].packet[arena].shadowBlocks, projection, trapezoid, occluder);
}

namespace {

RenderEntryPool* passJobsPool()
{
    passjobs::Context* const c = passjobs::t_context;
    return c ? &c->pool[c->side] : 0;
}

void passJobsNewPacketFrame(unsigned int arena)
{
    if (!passjobs::g_contexts)
        return;
    for (unsigned int i = 0; i < passjobs::kContexts; ++i)
    {
        passjobs::g_contexts[i].packet[arena].used = 0;
        passjobs::g_contexts[i].packet[arena].bonesUsed = 0;
        passjobs::g_contexts[i].packet[arena].shadowBlocks.clear();
    }
}

void passJobsDestroyPools()
{
    if (!passjobs::g_contexts)
        return;
    for (unsigned int i = 0; i < passjobs::kContexts; ++i)
        for (unsigned int side = 0; side < 4; ++side)
        {
            destroyPoolEntries(passjobs::g_contexts[i].pool[side]);
            passjobs::g_contexts[i].pool[side].entries.clear();
            passjobs::g_contexts[i].pool[side].next = 0;
        }
}

} // anonymous namespace

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
