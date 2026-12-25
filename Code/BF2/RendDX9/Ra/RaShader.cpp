// Path: attested by RendDX9.dll __FILE__ at 0x101E2740 (shader build, line 410).
// Ra shader lookup, construction, parameter registration and binding, recovered
// from RendDX9.dll 1.50 (PE only). Each shader owns a queue in the shared Ra table.
// Lookup preserves the default fallback and repeated find-or-create call.

#ifdef BF2_IMAGE_RENDDX9

#include "../../../RendDX9Abi/ThunkAbi.h"
#include "RaShader.h"
#include "RaDirect.h"
#include "../ShaderSet.h"       // [CHOSEN, not recovered] shader sets of a mod
#include "../../Core/StringUtil.h"           // getLowerCase (sub_10074E80)
#include "../../Geom/EnhancedTextures.h"
#include "../Texture.h"                    // EngineTexture - the engine-texture holder apply
#include "../../Geom/MeshTemplate.h"       // geom::RaMaterialParameters - the constructor's temporary

#include "../../../RendDX9Abi/BfMemory.h"
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../../RendDX9Abi/PluginAbi.h"
#include "../../../RendDX9Abi/PluginEntry.h"

#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <new>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>
#include "../../Core/Mt/MtSwitches.h"
#if defined(BF2_GFX_DX11)
#include "../../Platform/Gfx11/FastParams.h"
#include "../../Platform/Gfx11/Switch.h"   // contextDevice: openbf2.mt.drawContexts
#endif
namespace {
// openbf2.mt.drawContexts: the device a draw goes to; the context of this thread when a list plays on a worker.
inline IDirect3DDevice9* shaderDevice(IDirect3DDevice9* device)
{
#if defined(BF2_GFX_DX11)
    return ::bf2gfx11::contextDevice(device);
#else
    return device;
#endif
}
}

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_raShaderConstants;    // RenderQueues.cpp - dword_1023DDBC, the process-wide block
void* raShaderConstantsRead();         // RenderQueues.cpp: the calling thread's image while it plays a draw list, else the block (see raShaderConstantsRead)

// RendDX9Init.cpp - dword_1023B970, the base object.  Two bytes of it are read from this file:
// +0x0C (the D3D device the shader constructor copies) and +0x102 (the [UNRESOLVED] flag
// find-or-create's tail gates on, the same byte BF2Render.cpp's step 14 tests).
extern void* g_rendererBase;

namespace Ra {

namespace {


void RD9_THUNK raLightingListenerNullsub(void* self RD9_THUNK_EDX);

// PE table 0x101E2210: three copies of the shipped no-op at 0x10037D40.
void* const kRaHolderVtable[3] =
{
    reinterpret_cast<void*>(&raLightingListenerNullsub),
    reinterpret_cast<void*>(&raLightingListenerNullsub),
    reinterpret_cast<void*>(&raLightingListenerNullsub)
};

void* raHolder() { return const_cast<void*>(static_cast<const void*>(kRaHolderVtable)); }


// Releases lighting texture references on device loss so default-pool resources can reset.
// The next draw binds new textures; reset itself does not recreate them.

// PE 0x10043ED0.
void RD9_THUNK raLightingOnDeviceLost(void* self RD9_THUNK_EDX)
{
    RaLightingParameters* const p = static_cast<RaLightingParameters*>(self);
    if (p->terrainLightMap.value)
    {
        static_cast<IUnknown*>(p->terrainLightMap.value)->Release();       // [eax+8]
        p->terrainLightMap.value = 0;
    }
    if (p->lightMap.value)
    {
        static_cast<IUnknown*>(p->lightMap.value)->Release();
        p->lightMap.value = 0;
    }
}

void RD9_THUNK raLightingListenerNullsub(void* RD9_THUNK_EDX)
{
    // 0x10037D40 - `ret`, empty in the original too.
}

// Destroys lighting parameters and frees storage when flags bit zero is set.
void* RD9_THUNK raLightingScalarDeletingDtor(void* self RD9_THUNK_EDX, unsigned int flags)
{
    raLightingParametersDestroy(self);
    if (flags & 1u)
        ::renddx9abi::engineFree(self);
    return self;
}

void* const kRaLightingParametersVtable[4] =
{
    reinterpret_cast<void*>(&raLightingOnDeviceLost),       // +0x00
    reinterpret_cast<void*>(&raLightingListenerNullsub),    // +0x04
    reinterpret_cast<void*>(&raLightingListenerNullsub),    // +0x08
    reinterpret_cast<void*>(&raLightingScalarDeletingDtor), // +0x0C
};

void* raLightingParametersVtable()
{
    return const_cast<void*>(static_cast<const void*>(kRaLightingParametersVtable));
}

// Clears the destination before copying sixteen floats, preserving the original operation order.
void raMat4Assign(float* destination, const float* source)
{
    for (int i = 0; i < 16; ++i)
        destination[i] = 0.0f;
    for (int i = 0; i < 16; ++i)
        destination[i] = source[i];
}

void raMat4Identity(float* m)
{
    // The stack image sub_10045240 and sub_100458E0 build before each call: four 1.0f corners with
    // three memset-zeroed runs of four between them.
    for (int i = 0; i < 16; ++i)
        m[i] = 0.0f;
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// Four {offsets, names} vector pairs on a 0x20 stride; this file owns three of them (the fourth,
// 0x1023E7B0/0x1023E7C0, belongs to the material block in Geom/StaticMeshMaterial.cpp and is NOT
// redefined here).  The guard every tail uses is "the OFFSET vector is still empty"; the names
// vector is never consulted.
// The offset registries hold each named holder's byte offset inside its block; every block keeps
// its registry's address at the word after its vptr (RaShader::applyParameterVector).

std::vector<int>          g_raLightArrayOffsets;                    // unk_1023E770
std::vector<std::string> g_raLightArrayNames;                      // dword_1023E780
std::vector<int>          g_raLightingOffsets;                      // unk_1023E790
std::vector<std::string> g_raLightingNames;                        // dword_1023E7A0
std::vector<int>          g_raObjectOffsets;                        // unk_1023E7D0
std::vector<std::string> g_raObjectNames;                          // dword_1023E7E0

struct RaParameterName { const char* name; int offset; };

// Register while offsets is empty, including when it has reserved but unused capacity.
void raRegisterNames(std::vector<int>& offsets, std::vector<std::string>& names,
                     const RaParameterName* table, unsigned int count)
{
    if (!offsets.empty())
        return;

    for (unsigned int i = 0; i < count; ++i)
    {
        // Each iteration builds the std::string, pushes it, pushes the offset, and destroys the
        // string - in that order, which is why the temporary is scoped this tightly.
        std::string name(table[i].name);
        names.push_back(name);
        offsets.push_back(table[i].offset);
    }
}


// Registry of shader-visible lighting-block parameter offsets. The retail offsets are the
// RaShader.h member comments (28, 36, 44, 64, 76, 96, 164, 184, 204, 224, 244).

#define RA_LIGHTING_OFFSET(member) static_cast<int>(offsetof(RaLightingParameters, member))
const RaParameterName kRaLightingNames[11] =
{
    { "TerrainLightMap",     RA_LIGHTING_OFFSET(terrainLightMap)     },
    { "LightMap",            RA_LIGHTING_OFFSET(lightMap)            },
    { "LightMapOffset",      RA_LIGHTING_OFFSET(lightMapOffset)      },
    { "MatBones",            RA_LIGHTING_OFFSET(matBones)            },
    { "OverGrowthAmbient",   RA_LIGHTING_OFFSET(overGrowthAmbient)   },
    { "ShadowViewProj",      RA_LIGHTING_OFFSET(shadowViewProj)      },
    { "ShadowViewProjArray", RA_LIGHTING_OFFSET(shadowViewProjArray) },
    { "ClampViewProjArray",  RA_LIGHTING_OFFSET(clampViewProjArray)  },
    { "ShadowPosArray",      RA_LIGHTING_OFFSET(shadowPosArray)      },
    { "ShadowSizeArray",     RA_LIGHTING_OFFSET(shadowSizeArray)     },
    { "ShadowCount",         RA_LIGHTING_OFFSET(shadowCount)         }
};
#undef RA_LIGHTING_OFFSET


// Registry of object transform, wind, and hemi-light parameter offsets. The retail offsets are
// the RaShader.h member comments (8 .. 528).

#define RA_OBJECT_OFFSET(member) static_cast<int>(offsetof(RaObjectParameters, member))
const RaParameterName kRaObjectNames[15] =
{
    { "World",               RA_OBJECT_OFFSET(world)               },
    { "ViewProjection",      RA_OBJECT_OFFSET(viewProjection)      },
    { "WorldViewProjection", RA_OBJECT_OFFSET(worldViewProjection) },
    { "ShadowProjMat",       RA_OBJECT_OFFSET(shadowProjMat)       },
    { "ShadowOccProjMat",    RA_OBJECT_OFFSET(shadowOccProjMat)    },
    { "ShadowTrapMat",       RA_OBJECT_OFFSET(shadowTrapMat)       },
    { "GeomBones",           RA_OBJECT_OFFSET(geomBones)           },
    { "Transparency",        RA_OBJECT_OFFSET(transparency)        },
    { "ObjectSpaceCamPos",   RA_OBJECT_OFFSET(objectSpaceCamPos)   },
    { "WindSpeed",           RA_OBJECT_OFFSET(windSpeed)           },
    { "WindDir",             RA_OBJECT_OFFSET(windDir)             },
    { "UserData",            RA_OBJECT_OFFSET(userData)            },
    { "HeightOverTerrain",   RA_OBJECT_OFFSET(heightOverTerrain)   },
    { "HemiMapSkyColor",     RA_OBJECT_OFFSET(hemiMapSkyColor)     },
    { "ObjectSpaceWorldUp",  RA_OBJECT_OFFSET(objectSpaceWorldUp)  }
};
#undef RA_OBJECT_OFFSET


// Registry for the light-array parameter block and its lazy resolver (retail offsets 8 and 16).

const RaParameterName kRaLightArrayNames[2] =
{
    { "Lights",    static_cast<int>(offsetof(RaLightArrayParameters, lights))       },
    { "Lights_1X", static_cast<int>(offsetof(RaLightArrayParameters, lights1xVptr)) }
};


} // anonymous namespace


// Parameter-holder slot 0 applies a value and returns its HRESULT. Holders with
// virtual destruction put their scalar deleting destructor at slot 1.

namespace {

// The value after the holder's binder-table pointer (+0x04 on x86).
inline unsigned char* holderPayload(void* self)
{
    return static_cast<unsigned char*>(self) + sizeof(void*);
}

// off_101E1480 slot 0 - sub_10037E20: SetVector(handle, &value).
int RD9_THUNK raApplyVec4(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetVector(effect, handle, reinterpret_cast<const float*>(holderPayload(self)));
}

// off_101E1488 slot 0 - sub_10037E40: SetTexture(handle, value) - the value IS the D3D base texture.
int RD9_THUNK raApplyTexture(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetTexture(effect, handle, *reinterpret_cast<IDirect3DBaseTexture9**>(holderPayload(self)));
}

// off_101E148C slot 0 - sub_1003A170: SetFloat(handle, value).
int RD9_THUNK raApplyFloat(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetFloat(effect, handle, *reinterpret_cast<const float*>(holderPayload(self)));
}

// off_101E1494 slot 0 - sub_1003A1A0: SetFloatArray(handle, value, 3).
int RD9_THUNK raApplyVec3(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetFloats(effect, handle, reinterpret_cast<const float*>(holderPayload(self)), 3u);
}

// off_101E149C slot 0 - sub_1003A1C0: SetFloatArray(handle, value, 2).  This is the table the
// material block installs at its +0x140 ("NormalUnpack"), so that holder is a TWO-float one.
int RD9_THUNK raApplyVec2(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetFloats(effect, handle, reinterpret_cast<const float*>(holderPayload(self)), 2u);
}

// off_101E14A8 slot 0 - sub_1003A1E0: SetInt(handle, value).
int RD9_THUNK raApplyInt(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetInt(effect, handle, *reinterpret_cast<const int*>(holderPayload(self)));
}

// off_101E14BC slot 0 - sub_1003A140: nothing (and 0) for a null texture, else SetTexture(handle,
// sub_10014930(texture)) - the engine texture's D3D base object.
int RD9_THUNK raApplyEngineTexture(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    EngineTexture* const texture = *reinterpret_cast<EngineTexture**>(holderPayload(self));
    if (!texture)
        return 0;
    return raSetTexture(effect, handle, texture->baseTexture);
}

// off_101E1E78 slot 0 - sub_10046580: SetBool(handle, byte).
int RD9_THUNK raApplyBool(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetBool(effect, handle, *holderPayload(self));
}

// off_101E1E80 slot 0 - sub_100465A0 -> sub_100465C0: SetVector(handle, {f, f, f, f}).
// PE 0x100465C0: the SetVector helper is inlined in this holder adapter.
int RD9_THUNK raApplyFloatSplat(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const float f = *reinterpret_cast<const float*>(holderPayload(self));
    const float splat[4] = { f, f, f, f };
    return raSetVector(effect, handle, splat);
}

// off_101E1E88 slot 0 - sub_10046450.  The holder is {vptr, lightsHolder, resolver}: the resolver
// (raLightArrayUpdate) runs with ecx = &lightsHolder->value and answers the record handed to
// SetValue(handle, record, 68).
int RD9_THUNK raApplyLightRecordResolved(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    typedef void* (__thiscall* ResolveFn)(void*);
    void** const words = static_cast<void**>(self);
    void* const record = reinterpret_cast<ResolveFn>(words[2])(
        static_cast<unsigned char*>(words[1]) + offsetof(RaParamRef, value));   // +0x04
    return raSetValue(effect, handle, record, 68u);
}

// off_101E1E8C slot 0 - sub_100465F0: SetMatrixPointerArray(handle, pointers, count), the pair's
// +0x04 and +0x08.
int RD9_THUNK raApplyMatrixPointerArray(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const RaParamPair* const pair = static_cast<const RaParamPair*>(self);
    return raSetMatrixPointers(effect, handle, reinterpret_cast<const float* const*>(pair->a), static_cast<unsigned int>(pair->b));
}

// off_101E1E94 slot 0 - sub_10046620: SetMatrix(handle, &value).
int RD9_THUNK raApplyMat4(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetMatrix(effect, handle, reinterpret_cast<const float*>(holderPayload(self)));
}

// off_101E1E9C slot 0 - sub_100469F0 -> sub_10046A10: SetValue(handle, bytes, count), and
// SetValue(handle, 0, 0) for an empty vector - the call is made either way.
// PE 0x10046A10: the SetValue helper is inlined in this holder adapter.
int RD9_THUNK raApplyBytes(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const std::vector<unsigned char>& v = static_cast<const RaParamVector*>(self)->value;
    if (v.data())
        return raSetValue(effect, handle, v.data(), static_cast<unsigned int>(v.size()));
    return raSetValue(effect, handle, 0, 0u);
}

// off_101E1EA4 slot 0 - sub_10046BC0: SetMatrixArray(handle, first, bytes / 64) (sub_10046410).
int RD9_THUNK raApplyMat4Array(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const std::vector<unsigned char>& v = static_cast<const RaParamVector*>(self)->value;
    const unsigned int count = static_cast<unsigned int>(v.size()) >> 6;
    return raSetMatrixArray(effect, handle, reinterpret_cast<const float*>(v.data()), count);
}

// off_101E1EAC slot 0 - sub_10046BF0: SetVectorArray(handle, first, bytes / 16) (sub_10046430).
int RD9_THUNK raApplyVec4Array(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    const std::vector<unsigned char>& v = static_cast<const RaParamVector*>(self)->value;
    const unsigned int count = static_cast<unsigned int>(v.size()) >> 4;
    return raSetVectorArray(effect, handle, reinterpret_cast<const float*>(v.data()), count);
}

// off_101DD3FC slot 0 - sub_1000BE00: SetValue(handle, pointer, 68) - the pointed-at RaLightRecord.
int RD9_THUNK raApplyLightRecordPointer(void* self RD9_THUNK_EDX, void* effect, void* handle)
{
    return raSetValue(effect, handle, *reinterpret_cast<void**>(holderPayload(self)), 68u);
}

#define RD9_RA_HOLDER_TABLE(name, apply, destroy)                        \
    void* RD9_THUNK destroy(void* self RD9_THUNK_EDX, unsigned int flags); \
    void* const name[2] =                                               \
    { reinterpret_cast<void*>(&apply), reinterpret_cast<void*>(&destroy) }

RD9_RA_HOLDER_TABLE(kRaHolderVec4Vtable,               raApplyVec4,               raDeleteVec4);
RD9_RA_HOLDER_TABLE(kRaHolderFloatVtable,              raApplyFloat,              raDeleteFloat);
RD9_RA_HOLDER_TABLE(kRaHolderVec3Vtable,               raApplyVec3,               raDeleteVec3);
RD9_RA_HOLDER_TABLE(kRaHolderVec2Vtable,               raApplyVec2,               raDeleteVec2);
RD9_RA_HOLDER_TABLE(kRaHolderIntVtable,                raApplyInt,                raDeleteInt);
RD9_RA_HOLDER_TABLE(kRaHolderBoolVtable,               raApplyBool,               raDeleteBool);
RD9_RA_HOLDER_TABLE(kRaHolderFloatSplatVtable,         raApplyFloatSplat,         raDeleteFloatSplat);
RD9_RA_HOLDER_TABLE(kRaHolderMatrixPointerArrayVtable, raApplyMatrixPointerArray, raDeleteMatrixPointerArray);
RD9_RA_HOLDER_TABLE(kRaHolderMat4Vtable,               raApplyMat4,               raDeleteMat4);
RD9_RA_HOLDER_TABLE(kRaHolderBytesVtable,              raApplyBytes,              raDeleteBytes);
RD9_RA_HOLDER_TABLE(kRaHolderMat4ArrayVtable,          raApplyMat4Array,          raDeleteMat4Array);
RD9_RA_HOLDER_TABLE(kRaHolderVec4ArrayVtable,          raApplyVec4Array,          raDeleteVec4Array);
RD9_RA_HOLDER_TABLE(kRaHolderLightRecordPointerVtable, raApplyLightRecordPointer, raDeleteLightRecordPointer);

// PE 0x101E1488 / 0x101E14BC / 0x101E1E88: apply-only tables.
void* const kRaHolderTextureVtable[1] = { reinterpret_cast<void*>(&raApplyTexture) };
void* const kRaHolderEngineTextureVtable[1] = { reinterpret_cast<void*>(&raApplyEngineTexture) };
void* const kRaHolderLightRecordResolvedVtable[1] = { reinterpret_cast<void*>(&raApplyLightRecordResolved) };

#undef RD9_RA_HOLDER_TABLE

inline void* holderTable(void* const* table)
{
    return const_cast<void*>(static_cast<const void*>(table));
}

#define RD9_RA_SCALAR_DTOR(name, table)                                 \
    void* RD9_THUNK name(void* self RD9_THUNK_EDX, unsigned int flags)   \
    {                                                                  \
        *static_cast<void**>(self) = holderTable(table);                \
        if (flags & 1u) ::renddx9abi::engineFree(self);                  \
        return self;                                                   \
    }

// PE 0x10037E60
RD9_RA_SCALAR_DTOR(raDeleteVec4, kRaHolderVec4Vtable)
// PE 0x1003A080
RD9_RA_SCALAR_DTOR(raDeleteFloat, kRaHolderFloatVtable)
// PE 0x1003A0B0
RD9_RA_SCALAR_DTOR(raDeleteVec3, kRaHolderVec3Vtable)
// PE 0x1003A0E0
RD9_RA_SCALAR_DTOR(raDeleteVec2, kRaHolderVec2Vtable)
// PE 0x1003A110
RD9_RA_SCALAR_DTOR(raDeleteInt, kRaHolderIntVtable)
// PE 0x10046480
RD9_RA_SCALAR_DTOR(raDeleteBool, kRaHolderBoolVtable)
// PE 0x100464B0
RD9_RA_SCALAR_DTOR(raDeleteFloatSplat, kRaHolderFloatSplatVtable)
// PE 0x100464E0
RD9_RA_SCALAR_DTOR(raDeleteMatrixPointerArray, kRaHolderMatrixPointerArrayVtable)
// PE 0x10046510
RD9_RA_SCALAR_DTOR(raDeleteMat4, kRaHolderMat4Vtable)
// PE 0x1000BD50
RD9_RA_SCALAR_DTOR(raDeleteLightRecordPointer, kRaHolderLightRecordPointerVtable)

#undef RD9_RA_SCALAR_DTOR

#define RD9_RA_VECTOR_DTOR(name, table)                                  \
    void* RD9_THUNK name(void* self RD9_THUNK_EDX, unsigned int flags)    \
    {                                                                   \
        RaParamVector* const holder = static_cast<RaParamVector*>(self); \
        holder->vptr = holderTable(table);                              \
        holder->~RaParamVector();                                       \
        if (flags & 1u) ::renddx9abi::engineFree(self);                   \
        return self;                                                    \
    }

// PE 0x10046A50
RD9_RA_VECTOR_DTOR(raDeleteBytes, kRaHolderBytesVtable)
// PE 0x10046C20
RD9_RA_VECTOR_DTOR(raDeleteMat4Array, kRaHolderMat4ArrayVtable)
// PE 0x10046C70
RD9_RA_VECTOR_DTOR(raDeleteVec4Array, kRaHolderVec4ArrayVtable)

#undef RD9_RA_VECTOR_DTOR

} // anonymous namespace

void* raHolderVec4()                { return holderTable(kRaHolderVec4Vtable); }
void* raHolderTexture()             { return holderTable(kRaHolderTextureVtable); }
void* raHolderFloat()               { return holderTable(kRaHolderFloatVtable); }
void* raHolderVec3()                { return holderTable(kRaHolderVec3Vtable); }
void* raHolderVec2()                { return holderTable(kRaHolderVec2Vtable); }
void* raHolderInt()                 { return holderTable(kRaHolderIntVtable); }
void* raHolderEngineTexture()       { return holderTable(kRaHolderEngineTextureVtable); }
void* raHolderBool()                { return holderTable(kRaHolderBoolVtable); }
void* raHolderFloatSplat()          { return holderTable(kRaHolderFloatSplatVtable); }
void* raHolderLightRecordResolved() { return holderTable(kRaHolderLightRecordResolvedVtable); }
void* raHolderMatrixPointerArray()  { return holderTable(kRaHolderMatrixPointerArrayVtable); }
void* raHolderMat4()                { return holderTable(kRaHolderMat4Vtable); }
void* raHolderBytes()               { return holderTable(kRaHolderBytesVtable); }
void* raHolderMat4Array()           { return holderTable(kRaHolderMat4ArrayVtable); }
void* raHolderVec4Array()           { return holderTable(kRaHolderVec4ArrayVtable); }
void* raHolderLightRecordPointer()  { return holderTable(kRaHolderLightRecordPointerVtable); }

// Copies the selected light into shared scratch storage and halves its color/intensity words.
// Returns borrowed static storage, overwritten by the next call.
void* RD9_THUNK raLightArrayUpdate(void* lightsValue RD9_THUNK_EDX)
{
    static thread_local float s_lights1x[17] =   // [CHOSEN, not recovered] per thread: recording threads call this too
    {
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 1.0f
    };
    const float* const source = *static_cast<const float* const*>(lightsValue);
    for (int i = 0; i < 17; ++i)
        s_lights1x[i] = source[i];
    s_lights1x[6] *= 0.5f;
    s_lights1x[7] *= 0.5f;
    s_lights1x[8] *= 0.5f;
    s_lights1x[9] *= 0.5f;
    return s_lights1x;
}


// Shared vertex-element descriptors. Aliased semantic names intentionally share addresses;
// the shader constructor stores these pointers alongside its semantic-name vector.

RaVertexElementDesc g_desc_1023ED4C( 2,  1, 5, "Vtx_TBase");   // TBase2D  init 0x101CCC20
RaVertexElementDesc g_desc_1023ED74( 9,  0, 1, "Vtx_BoneWeights");   // Bone2Weights  init 0x101CD240
RaVertexElementDesc g_desc_1023ED9C( 0,  7, 0, "Vtx_PositionPacked");   // PositionPacked, PositionPacked0, PositionPacked1  init 0x101CCA70
RaVertexElementDesc g_desc_1023EDC4( 7,  7, 6, "Vtx_TangentSpacePacked16");   // TangentSpacePacked16  init 0x101CD160
RaVertexElementDesc g_desc_1023EDEC( 2,  6, 5, "Vtx_TBasePacked");   // TBasePacked2D  init 0x101CCC90
// declType 17 is D3DDECLTYPE_UNUSED and is a placeholder. Its real value is now known:
// sub_1004A270 overwrites dword_1023EE18 - which IS this descriptor's declType field, at +0x04 -
// with 14 (D3DDECLTYPE_DEC3N) when caps bit 0x80 is set, else 4 (D3DCOLOR). See the derivation
// beside raNormalUnpackConstants in Geom/StaticMeshMaterial.cpp. Renderer initialization constructs
// a temporary with this reset at PE 0x1000B405..0x1000B40B, before creating the render queues.
// [RETIRE-WHEN: RW-ra-normal-format-writer] Recover that temporary's full reset/cleanup and callers,
// then verify both packed-8 descriptor updates and the shared unpack constants before wiring it.
RaVertexElementDesc g_desc_1023EE14( 1, 17, 3, "Vtx_NormalPacked8");   // NormalPacked8  init 0x101CCB40
RaVertexElementDesc g_desc_1023EE3C( 5,  6, 5, "Vtx_TCrackPacked");   // TCrackPacked2D  init 0x101CCF30
RaVertexElementDesc g_desc_1023EE64( 6,  6, 5, "Vtx_TLightMapPacked");   // TLightMapPacked2D  init 0x101CD010
RaVertexElementDesc g_desc_1023EE8C( 3,  6, 5, "Vtx_TDetailPacked");   // TDetailPacked2D, TUVAnimationPacked2D  init 0x101CCD70
// Same placeholder, same writer: dword_1023EEB8 is this descriptor's declType (+0x04).
RaVertexElementDesc g_desc_1023EEB4( 7, 17, 6, "Vtx_TangentSpacePacked8");   // TangentSpacePacked8  init 0x101CD0F0
RaVertexElementDesc g_desc_1023EEDC( 8,  4, 2, "Vtx_BoneIdcs");   // Bone4Idcs  init 0x101CD1D0
RaVertexElementDesc g_desc_1023EF04( 0,  2, 0, "Vtx_Position");   // Position, Position0, Position1  init 0x101CCA10
RaVertexElementDesc g_desc_1023EF2C( 6,  1, 5, "Vtx_TLightMap");   // TLightMap2D  init 0x101CCFA0
RaVertexElementDesc g_desc_1023EF54( 1,  7, 3, "Vtx_NormalPacked16");   // NormalPacked16  init 0x101CCBB0
RaVertexElementDesc g_desc_1023EF7C( 1,  2, 3, "Vtx_Normal");   // Normal  init 0x101CCAD0
RaVertexElementDesc g_desc_1023EFA4( 4,  6, 5, "Vtx_TDirtPacked");   // TDirtPacked2D  init 0x101CCE50
RaVertexElementDesc g_desc_1023EFCC( 4,  1, 5, "Vtx_TDirt");   // TDirt2D  init 0x101CCDE0
RaVertexElementDesc g_desc_1023EFF4( 7,  2, 6, "Vtx_TangentSpace");   // TangentSpace  init 0x101CD080
RaVertexElementDesc g_desc_1023F01C( 3,  1, 5, "Vtx_TDetail");   // TDetail2D, TUVAnimation2D  init 0x101CCD00
RaVertexElementDesc g_desc_1023F044( 5,  1, 5, "Vtx_TCrack");   // TCrack2D  init 0x101CCEC0

namespace {

struct RaVertexElementEntry { const char* name; const RaVertexElementDesc* desc; };

// Preserve registration order; five temporary blocks are constructed between entries 20 and 21.
const RaVertexElementEntry kRaVertexElements[26] =
{
    { "Position",             &g_desc_1023EF04 },   //  1
    { "PositionPacked",       &g_desc_1023ED9C },   //  2
    { "Normal",               &g_desc_1023EF7C },   //  3
    { "NormalPacked8",        &g_desc_1023EE14 },   //  4
    { "NormalPacked16",       &g_desc_1023EF54 },   //  5
    { "TBase2D",              &g_desc_1023ED4C },   //  6
    { "TBasePacked2D",        &g_desc_1023EDEC },   //  7
    { "TDetail2D",            &g_desc_1023F01C },   //  8
    { "TDetailPacked2D",      &g_desc_1023EE8C },   //  9
    { "TDirt2D",              &g_desc_1023EFCC },   // 10
    { "TDirtPacked2D",        &g_desc_1023EFA4 },   // 11
    { "TCrack2D",             &g_desc_1023F044 },   // 12
    { "TCrackPacked2D",       &g_desc_1023EE3C },   // 13
    { "TLightMap2D",          &g_desc_1023EF2C },   // 14
    { "TLightMapPacked2D",    &g_desc_1023EE64 },   // 15
    { "TangentSpace",         &g_desc_1023EFF4 },   // 16
    { "TangentSpacePacked8",  &g_desc_1023EEB4 },   // 17
    { "TangentSpacePacked16", &g_desc_1023EDC4 },   // 18  <- first row using the out-of-line push
    { "Bone4Idcs",            &g_desc_1023EEDC },   // 19
    { "Bone2Weights",         &g_desc_1023ED74 },   // 20  <- THE five stack blocks GO here
    { "TUVAnimation2D",       &g_desc_1023F01C },   // 21
    { "TUVAnimationPacked2D", &g_desc_1023EE8C },   // 22
    { "Position0",            &g_desc_1023EF04 },   // 23
    { "Position1",            &g_desc_1023EF04 },   // 24
    { "PositionPacked0",      &g_desc_1023ED9C },   // 25
    { "PositionPacked1",      &g_desc_1023ED9C }    // 26
};

const unsigned int kRaVertexElementSplit = 20;   // rows [0,20) run before the blocks, [20,26) after

// sub_10011220 (PE 0x10011220) - push_back on the name vector.  The `0x92492493` multiply in the
// shipped body is the compiler's division by 28, i.e. VC7.1's sizeof(std::string).
void raPushName(std::vector<std::string>& v, const std::string& name)
{
    v.push_back(name);
}

// sub_1004D3E0 (PE 0x1004D3E0) and its seventeen inlined copies - push_back of one dword.
void raPushDescriptor(std::vector<const RaVertexElementDesc*>& v, const RaVertexElementDesc* desc)
{
    v.push_back(desc);
}


// Preserve the seven-slot table and its trailing null entry.

extern void* const kRaShaderVtable[8];

// PE 0x1004DB40 (also 0x1004DB70). The destructor body is the separate 0x1004DB70 function, reached here through the implicit destructor.
void* RD9_THUNK ras_slot00(void* self RD9_THUNK_EDX, unsigned int flags)
{
    RaShader* const shader = static_cast<RaShader*>(self);
    shader->m_vptr = const_cast<void**>(kRaShaderVtable);
    // The implicit destructor unwinds the technique map, declaration vectors/name,
    // and the three arrays of parameter vectors in the shipped reverse member order.
    // The queue, device and compiled effect are borrowed here; retail does not release them.
    shader->~RaShader();
    if (flags & 1u)
        ::renddx9abi::engineFree(shader);
    return self;
}

// +0x08 .. +0x18 - ; thin __fastcall adapters over the typed members below, as
// slot +0x04's is.  +0x08 and +0x10 .. +0x18 take the entry on the stack (`retn 4`); +0x0C takes
// nothing.
unsigned int RD9_THUNK ras_slot08(void* self RD9_THUNK_EDX, RenderQueueEntry* entry)
{
    return static_cast<RaShader*>(self)->begin(entry);
}
void RD9_THUNK ras_slot0C(void* self RD9_THUNK_EDX)
{
    static_cast<RaShader*>(self)->end();
}
void RD9_THUNK ras_slot10(void* self RD9_THUNK_EDX, RenderQueueEntry* entry)
{
    static_cast<RaShader*>(self)->applyInstanceParameters(entry);
}
void RD9_THUNK ras_slot14(void* self RD9_THUNK_EDX, RenderQueueEntry* entry)
{
    static_cast<RaShader*>(self)->applyTemplateParameters(entry);
}
void RD9_THUNK ras_slot18(void* self RD9_THUNK_EDX, RenderQueueEntry* entry)
{
    static_cast<RaShader*>(self)->draw(entry);
}

// +0x04, sub_1004B4E0.  `__thiscall`, no stack arguments (the body's terminator is a bare `retn`),
// the result in al.  Written as the table's other entries are: a thin __fastcall adapter over the
// typed member, so nothing in the table is a raw seam with an invented signature.
unsigned char RD9_THUNK ras_slot04(void* self RD9_THUNK_EDX)
{
    return static_cast<RaShader*>(self)->build() ? 1u : 0u;
}

void* const kRaShaderVtable[8] =
{
    reinterpret_cast<void*>(&ras_slot00),
    reinterpret_cast<void*>(&ras_slot04),
    reinterpret_cast<void*>(&ras_slot08),
    reinterpret_cast<void*>(&ras_slot0C),
    reinterpret_cast<void*>(&ras_slot10),
    reinterpret_cast<void*>(&ras_slot14),
    reinterpret_cast<void*>(&ras_slot18),
    0                                        // +0x1C - null in the shipped table too
};

// Compatibility FileInfo storage must include its live string and all 64 bytes.
// Existence checks discard the fields, but the file manager still writes the whole record.

bool fileManagerResolves(const std::string& path)
{
    // [CHOSEN, not recovered] Permit loading before the host publishes FileManager.
    if (!::dice::hfe::fileManager)
        return false;

    const ::renddx9abi::HostString hostPath = ::renddx9abi::makeHostString(shaderset::resolve(path));    // [CHOSEN, not recovered] ShaderSet.h

    ::dice::hfe::io::FileInfo info;
    return ::dice::hfe::fileManager->getFileInfo(hostPath, info);
}

// [CHOSEN, not recovered] A shader that is not in the shader files is not remembered by the table, so code that asks for it in every frame (a zip without the newer shaders)
// looked through the archives and the disk in every frame: about 0.3 ms on an i5-8400, on the thread that builds the draw lists. A name that was missing 32 times is
// looked for once per second from then on. The first 32 questions are answered as before, so a file that comes with the archives of a level is found while the level loads.
// BF2_SHADER_MISSCACHE=0 turns this off.
bool raShaderFileThere(const std::string& path)
{
    static const bool on = [] { const char* const e = std::getenv("BF2_SHADER_MISSCACHE"); return !e || std::atoi(e) != 0; }();
    if (!on)
        return fileManagerResolves(path);
    typedef std::chrono::steady_clock Clock;
    struct Missing { unsigned int times = 0; Clock::time_point asked; };
    static std::mutex lock;
    static std::map<std::string, Missing> missing;
    const Clock::time_point now = Clock::now();
    {
        const std::lock_guard<std::mutex> guard(lock);
        const std::map<std::string, Missing>::iterator known = missing.find(path);
        if (known != missing.end() && known->second.times >= 32u && now - known->second.asked < std::chrono::seconds(1))
            return false;
    }
    const bool there = fileManagerResolves(path);           // without the lock: this can take long
    const std::lock_guard<std::mutex> guard(lock);
    if (there)
        missing.erase(path);
    else
    {
        Missing& entry = missing[path];
        ++entry.times;
        entry.asked = now;
        if (entry.times == 32u)
            ::renddx9abi::logf("[shaders] %s is not in the shader files and is asked for again and again: looked for once per second from now on", path.c_str());
    }
    return there;
}

// sub_10075110, case-insensitive find, reproduced here rather than reached because
// Geom/StaticMeshTemplate.cpp's copy of it is file-local to that translation unit.  Both lower a
// copy of each string with pathToLower and run std::string::find on the lowered pair.
bool raContainsInsensitive(const std::string& haystack, const std::string& needle)
{
    std::string loweredHaystack(haystack.c_str());
    std::string loweredNeedle(needle.c_str());
    pathToLower(loweredHaystack);
    pathToLower(loweredNeedle);
    return ::strstr(loweredHaystack.c_str(), loweredNeedle.c_str()) != 0;
}


// Shared formatting buffer; overflow replaces the message with a fixed warning.
char g_raFormatBuffer[0x1000];

void raFormatString(std::string& out, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int written = ::_vsnprintf(g_raFormatBuffer, 0xFFF, format, args);
    va_end(args);

    if (written != -1)
        g_raFormatBuffer[written] = '\0';
    else
        ::sprintf(g_raFormatBuffer, "%s",
                  "WARNING: The original message was too long for formatString(). \n");

    out = g_raFormatBuffer;
}

// std::operator==<char>(const string&, const string&) - size first, then a byte compare, as the
// shipped inline expansion does.
bool raStringEqual(const std::string& a, const std::string& b)
{
    return a.size() == b.size() && ::memcmp(a.c_str(), b.c_str(), a.size()) == 0;
}

// sub_1004C990, std::find over a std::string array.  Returns the element index or
// -1.  The shipped body returns the iterator through a hidden ecx return slot and every caller then
// does the same `(found - _First) / 28` division; folding that in here changes nothing observable.
int raFindString(const std::vector<std::string>& names, const std::string& wanted)
{
    std::vector<std::string>::const_iterator it = names.begin();
    for (; it != names.end(); ++it)
        if (raStringEqual(*it, wanted))
            break;
    if (it == names.end())
        return -1;
    return static_cast<int>(it - names.begin());
}

// sub_1004CA60, the plain-name lookup, `retn 4`.
template <typename Names>
int raRegistryIndexOfPlain(const Names& names, const std::string& parameter)
{
    return raFindString(names, parameter);
}

// PE 0x1004CCE0 (listing read).
// Returns the name-registry index, trying the shader-model suffix before the plain name.
// The result is an index into the parallel offset table, not a byte offset.
template <typename Names>
int raRegistryIndexOf(const Names& names, const std::string& parameter, int shaderModel)
{
    int index = -1;
    {
        std::string versioned;
        raFormatString(versioned, "%s_%iX", parameter.c_str(), shaderModel);
        index = raFindString(names, versioned);
    }
    if (index < 0)
        return raRegistryIndexOfPlain(names, parameter);
    return index;
}

// One registry probe, written the way the shipped body writes it: build a temporary std::string,
// ask, destroy the temporary; and on a hit build a second temporary and ask again for the value.
// Two calls and two temporaries per hit - folded into one lookup it would still answer the same,
// but the doubling is what the instruction stream does.
template <typename Names>
void raProbeRegistry(const Names& names, unsigned int blockIndex,
                     const char* parameter, int shaderModel,
                     RaBoundParameter& record, unsigned int& block)
{
    {
        const std::string probe(parameter);
        if (raRegistryIndexOf(names, probe, shaderModel) == -1)
            return;
    }
    block = blockIndex;
    {
        const std::string fetch(parameter);
        record.offset = raRegistryIndexOf(names, fetch, shaderModel);
    }
    record.name = parameter;
}

// Monotonically assigned shader-build serial.
unsigned int g_raShaderBuildSerial = 0;

} // anonymous namespace


// sub_10045240, PE 0x10045240.
RaLightingParameters::RaLightingParameters()
{
    RaLightingParameters* const p = this;

    p->registry = &g_raLightingOffsets;      // &unk_1023E790 - see the file header
    p->vptr     = raLightingParametersVtable();   // off_101E1EB4 - the listener table (dc_core)

    p->unnamed008.vptr = raHolderVec4();
    p->unnamed008.value[0] = 1.0f; p->unnamed008.value[1] = 1.0f;
    p->unnamed008.value[2] = 1.0f; p->unnamed008.value[3] = 1.0f;

    p->terrainLightMap.vptr  = raHolderTexture();
    p->terrainLightMap.value = 0;
    p->lightMap.vptr         = raHolderTexture();
    p->lightMap.value        = 0;

    p->lightMapOffset.vptr = raHolderVec4();
    p->lightMapOffset.value[0] = 1.0f; p->lightMapOffset.value[1] = 1.0f;
    p->lightMapOffset.value[2] = 1.0f; p->lightMapOffset.value[3] = 1.0f;

    // Initialize the value pair before publishing its holder table.
    p->matBones.a    = 0;
    p->matBones.b    = 0;
    p->matBones.vptr = raHolderMatrixPointerArray();

    p->overGrowthAmbient.vptr = raHolderVec4();
    p->overGrowthAmbient.value[0] = 1.0f; p->overGrowthAmbient.value[1] = 1.0f;
    p->overGrowthAmbient.value[2] = 1.0f; p->overGrowthAmbient.value[3] = 1.0f;

    {
        float identity[16];
        raMat4Identity(identity);
        p->shadowViewProj.vptr = raHolderMat4();
        raMat4Assign(p->shadowViewProj.value, identity);
    }

    // The four array holders, each copy-constructed from an empty vector: they start empty. The
    // 64/16-byte strides are the `sar 6` / `sar 4` in sub_10046CC0 and sub_10046D60.
    p->shadowViewProjArray.vptr = raHolderMat4Array();    // off_101E1EA4, stride 64
    p->clampViewProjArray.vptr  = raHolderMat4Array();    // off_101E1EA4, stride 64
    p->shadowPosArray.vptr      = raHolderVec4Array();    // off_101E1EAC, stride 16
    p->shadowSizeArray.vptr     = raHolderVec4Array();    // off_101E1EAC, stride 16

    p->shadowCount.vptr  = raHolderInt();
    p->shadowCount.value = 0;

    p->tail10C       = 0;                                  // tail0FC starts empty

    raRegisterNames(g_raLightingOffsets, g_raLightingNames, kRaLightingNames, 11);

    // The last instruction of the shipped body.  Priority 3, the same one RaShaderConstants and
    // BufferManager register with.  The matching detach is the first thing sub_10044120 does, so a
    // stack-lifetime block leaves the list exactly as it found it.
    registerDeviceLostResetListener(static_cast<void*>(p), 3);
}

void raLightingParametersConstruct(void* storage)
{
    new (storage) RaLightingParameters();
}


// sub_10044120, PE 0x10044120.  An ordinary VC7.1 destructor: detach, free the owned buffers,
// republish each member's vptr on the way out, and release the two reference holders through their
// own vtable slot +0x08.
// The vectors' storage is released at the shipped points; their destructors then find them empty.
RaLightingParameters::~RaLightingParameters()
{
    RaLightingParameters* const p = this;

    p->vptr = raLightingParametersVtable();             // off_101E1EB4, republished first
    unregisterDeviceLostResetListener(static_cast<void*>(p));

    std::vector<unsigned char>().swap(p->tail0FC);

    p->shadowCount.vptr = raHolderInt();

    p->shadowSizeArray.vptr = raHolderVec4Array();
    std::vector<unsigned char>().swap(p->shadowSizeArray.value);

    p->shadowPosArray.vptr = raHolderVec4Array();
    std::vector<unsigned char>().swap(p->shadowPosArray.value);

    p->clampViewProjArray.vptr = raHolderMat4Array();
    std::vector<unsigned char>().swap(p->clampViewProjArray.value);

    p->shadowViewProjArray.vptr = raHolderMat4Array();
    std::vector<unsigned char>().swap(p->shadowViewProjArray.value);

    p->shadowViewProj.vptr    = raHolderMat4();
    p->overGrowthAmbient.vptr = raHolderVec4();
    p->matBones.vptr          = raHolderMatrixPointerArray();
    p->lightMapOffset.vptr    = raHolderVec4();

    // Restore the holder table before releasing its texture through IBase::release.
    {
        void* const held = p->lightMap.value;
        p->lightMap.vptr = raHolderTexture();
        if (held)
        {
            void** const vtbl = *reinterpret_cast<void***>(held);
            reinterpret_cast<int (__stdcall*)(void*)>(vtbl[2])(held);
        }
    }
    {
        void* const held = p->terrainLightMap.value;
        p->terrainLightMap.vptr = raHolderTexture();
        if (held)
        {
            void** const vtbl = *reinterpret_cast<void***>(held);
            reinterpret_cast<int (__stdcall*)(void*)>(vtbl[2])(held);
        }
    }

    p->unnamed008.vptr = raHolderVec4();
}

void raLightingParametersDestroy(void* storage)
{
    static_cast<RaLightingParameters*>(storage)->~RaLightingParameters();
}


// sub_100458E0, PE 0x100458E0.

RaObjectParameters::RaObjectParameters()
{
    RaObjectParameters* const p = this;
    void* const holder = raHolder();

    p->registry = &g_raObjectOffsets;        // &unk_1023E7D0
    p->vptr     = holder;

    {
        // The same identity matrix is rebuilt on the stack before every one of the six assigns,
        // which is what the shipped body does rather than building it once.
        float identity[16];

        raMat4Identity(identity);
        p->world.vptr = raHolderMat4();
        raMat4Assign(p->world.value, identity);

        raMat4Identity(identity);
        p->viewProjection.vptr = raHolderMat4();
        raMat4Assign(p->viewProjection.value, identity);

        raMat4Identity(identity);
        p->worldViewProjection.vptr = raHolderMat4();
        raMat4Assign(p->worldViewProjection.value, identity);

        raMat4Identity(identity);
        p->shadowProjMat.vptr = raHolderMat4();
        raMat4Assign(p->shadowProjMat.value, identity);

        raMat4Identity(identity);
        p->shadowOccProjMat.vptr = raHolderMat4();
        raMat4Assign(p->shadowOccProjMat.value, identity);

        raMat4Identity(identity);
        p->shadowTrapMat.vptr = raHolderMat4();
        raMat4Assign(p->shadowTrapMat.value, identity);
    }

    p->geomBones.vptr = raHolderMatrixPointerArray();
    p->geomBones.a    = 0;
    p->geomBones.b    = 0;

    p->transparency.vptr  = raHolderFloatSplat();
    p->transparency.value = 1.0f;

    p->objectSpaceCamPos.vptr = raHolderVec4();
    p->objectSpaceCamPos.value[0] = 1.0f; p->objectSpaceCamPos.value[1] = 1.0f;
    p->objectSpaceCamPos.value[2] = 1.0f; p->objectSpaceCamPos.value[3] = 1.0f;

    // Initialize the value before installing the holder table.
    p->windSpeed.value = 0.0f;
    p->windSpeed.vptr  = raHolderFloat();

    p->windDir.vptr = raHolderVec3();
    p->windDir.value[0] = 0.0f; p->windDir.value[1] = 0.0f; p->windDir.value[2] = 0.0f;

    p->userData.vptr = raHolderBytes();               // off_101E1E9C - a byte vector, empty

    p->heightOverTerrain.vptr  = raHolderFloat();
    p->heightOverTerrain.value = 0.0f;

    p->hemiMapSkyColor.vptr = raHolderVec4();
    p->hemiMapSkyColor.value[0] = 1.0f; p->hemiMapSkyColor.value[1] = 1.0f;
    p->hemiMapSkyColor.value[2] = 1.0f; p->hemiMapSkyColor.value[3] = 1.0f;

    p->objectSpaceWorldUp.vptr = raHolderVec3();
    p->objectSpaceWorldUp.value[0] = 0.0f;
    p->objectSpaceWorldUp.value[1] = 0.0f;
    p->objectSpaceWorldUp.value[2] = 0.0f;
    p->tail220 = 0;

    raRegisterNames(g_raObjectOffsets, g_raObjectNames, kRaObjectNames, 15);
}

void raObjectParametersConstruct(void* storage)
{
    new (storage) RaObjectParameters();
}


// sub_1004D900, PE 0x1004D900.  A pure teardown: republish thirteen member vptrs in reverse
// declaration order and free the one owned buffer.  It does NOT detach a device-lost listener,
// because sub_100458E0 never registers one.
RaObjectParameters::~RaObjectParameters()
{
    RaObjectParameters* const p = this;

    p->objectSpaceWorldUp.vptr = raHolderVec3();
    p->hemiMapSkyColor.vptr    = raHolderVec4();
    p->heightOverTerrain.vptr  = raHolderFloat();

    p->userData.vptr = raHolderBytes();
    std::vector<unsigned char>().swap(p->userData.value);   // freed here; its destructor finds it empty

    p->windDir.vptr           = raHolderVec3();
    p->windSpeed.vptr         = raHolderFloat();
    p->objectSpaceCamPos.vptr = raHolderVec4();
    p->transparency.vptr      = raHolderFloatSplat();
    p->geomBones.vptr         = raHolderMatrixPointerArray();

    p->shadowTrapMat.vptr       = raHolderMat4();
    p->shadowOccProjMat.vptr    = raHolderMat4();
    p->shadowProjMat.vptr       = raHolderMat4();
    p->worldViewProjection.vptr = raHolderMat4();
    p->viewProjection.vptr      = raHolderMat4();
    p->world.vptr               = raHolderMat4();
}

void raObjectParametersDestroy(void* storage)
{
    static_cast<RaObjectParameters*>(storage)->~RaObjectParameters();
}

// [CHOSEN, not recovered] value copy of one object block into another. Every holder of the block is
// listed in kRaObjectNames (15 names) plus tail220; the vptrs (binder tables) stay the destination's own.
// geomBones holds the address and count of the live bone matrices: they are copied as the pair, not the matrices.
void raObjectParametersAssignValues(void* destinationStorage, const void* sourceStorage)
{
    RaObjectParameters& d = *static_cast<RaObjectParameters*>(destinationStorage);
    const RaObjectParameters& s = *static_cast<const RaObjectParameters*>(sourceStorage);
    if (&d == &s)
        return;
    for (int i = 0; i < 16; ++i)
    {
        d.world.value[i]               = s.world.value[i];
        d.viewProjection.value[i]      = s.viewProjection.value[i];
        d.worldViewProjection.value[i] = s.worldViewProjection.value[i];
        d.shadowProjMat.value[i]       = s.shadowProjMat.value[i];
        d.shadowOccProjMat.value[i]    = s.shadowOccProjMat.value[i];
        d.shadowTrapMat.value[i]       = s.shadowTrapMat.value[i];
    }
    d.geomBones.a = s.geomBones.a;
    d.geomBones.b = s.geomBones.b;
    d.transparency.value = s.transparency.value;
    for (int i = 0; i < 4; ++i)
    {
        d.objectSpaceCamPos.value[i] = s.objectSpaceCamPos.value[i];
        d.hemiMapSkyColor.value[i]   = s.hemiMapSkyColor.value[i];
    }
    d.windSpeed.value = s.windSpeed.value;
    for (int i = 0; i < 3; ++i)
    {
        d.windDir.value[i]            = s.windDir.value[i];
        d.objectSpaceWorldUp.value[i] = s.objectSpaceWorldUp.value[i];
    }
    raAssignParamBytes(d.userData.value, s.userData.value);
    d.heightOverTerrain.value = s.heightOverTerrain.value;
    d.tail220 = s.tail220;
}


// sub_10044F70, PE 0x10044F70.

void raLightArrayParametersConstruct(void* storage)
{
    RaLightArrayParameters* const p = static_cast<RaLightArrayParameters*>(storage);
    void* const holder = raHolder();

    p->registry = &g_raLightArrayOffsets;    // &unk_1023E770
    p->vptr     = holder;

    p->lights.vptr  = raHolderLightRecordPointer();
    p->lights.value = 0;

    p->lights1xVptr = raHolderLightRecordResolved();
    p->lights1xSelf = &p->lights;            // this + 8
    p->lights1xFn   = reinterpret_cast<void*>(&raLightArrayUpdate);

    raRegisterNames(g_raLightArrayOffsets, g_raLightArrayNames, kRaLightArrayNames, 2);
}

// The one-instruction inlined destructor: republish the +0x08 holder's vptr and nothing else.
void raLightArrayParametersDestroyInline(void* storage)
{
    static_cast<RaLightArrayParameters*>(storage)->lights.vptr = raHolderLightRecordPointer();
}

// PE 0x100450D0. Unreachable in 1.50: no code or data references. The block's copy constructor:
// the constructor's stores, then the source's light record assigned over this block's record
// (RaLightRecord's assignment, PE 0x100FF680), then the registry fill. Answers `storage`.
// shipped defect: the record pointer was stored as 0 two instructions earlier, so the assignment
// writes the 0x44-byte record through a null pointer.
void* raLightArrayParametersCopyConstruct(void* storage, const RaLightArrayParameters& other)
{
    RaLightArrayParameters* const p = static_cast<RaLightArrayParameters*>(storage);

    p->registry = &g_raLightArrayOffsets;    // &unk_1023E770
    p->vptr     = raHolder();

    p->lights.vptr  = raHolderLightRecordPointer();
    p->lights.value = 0;

    p->lights1xSelf = &p->lights;            // this + 8
    p->lights1xVptr = raHolderLightRecordResolved();
    p->lights1xFn   = reinterpret_cast<void*>(&raLightArrayUpdate);

    *static_cast<RaLightRecord*>(p->lights.value) =
        *static_cast<const RaLightRecord*>(other.lights.value);

    raRegisterNames(g_raLightArrayOffsets, g_raLightArrayNames, kRaLightArrayNames, 2);
    return storage;
}

// PE 0x10044100. Unreachable in 1.50: no code or data references. The block's assignment: unless
// both are the same block, the source's light record is assigned over this block's record
// (PE 0x100FF680); the holders and the record pointer stay. Answers `self`.
RaLightArrayParameters& raLightArrayParametersAssign(RaLightArrayParameters& self,
                                                     const RaLightArrayParameters& other)
{
    if (&self != &other)
        *static_cast<RaLightRecord*>(self.lights.value) =
            *static_cast<const RaLightRecord*>(other.lights.value);
    return self;
}


// sub_10046540, the 0x44 light record.  Fourteen zero stores
// (dwords 0..13), then 1.0f at dword 15 and dword 16.  Dword 14 (+0x38, the inverse squared
// range) is deliberately NOT written, exactly as shipped; the StaticMesh draw stores it per light.

RaLightRecord* raLightRecordConstruct(void* storage)
{
    RaLightRecord* const r = static_cast<RaLightRecord*>(storage);
    r->position[0] = 0.0f; r->position[1] = 0.0f; r->position[2] = 0.0f;
    r->direction[0] = 0.0f; r->direction[1] = 0.0f; r->direction[2] = 0.0f;
    r->color[0] = 0.0f; r->color[1] = 0.0f; r->color[2] = 0.0f;
    r->scaled24 = 0.0f;
    r->unread28[0] = 0.0f; r->unread28[1] = 0.0f; r->unread28[2] = 0.0f; r->unread28[3] = 0.0f;
    r->float3C = 1.0f;
    r->float40 = 1.0f;
    return r;
}

unsigned int raLightingParametersSize()   { return sizeof(RaLightingParameters); }
unsigned int raObjectParametersSize()     { return sizeof(RaObjectParameters); }
unsigned int raLightArrayParametersSize() { return sizeof(RaLightArrayParameters); }


// sub_1004BDC0, the 0x178-byte shader's constructor.

RaShader::RaShader(const std::string& shaderName, void* renderQueue)
    : m_name(shaderName)     // +0x118 - a copy of the caller's lowered name.  The shipped body
                             // builds it between the seventeen vector clears and the +0x134 byte;
                             // a member initialiser is the only way to say that in source without
                             // constructing the string twice.
{
    m_queue = renderQueue;                       // +0x04, written before the vptr
    m_vptr  = const_cast<void*>(static_cast<const void*>(kRaShaderVtable));

    // The seventeen vectors at +0x08 .. +0x108 are constructed empty, which is what the shipped
    // constructor's _First/_Last/_End clears amount to.

    m_byte134  = 1;
    m_pad135[0] = m_pad135[1] = m_pad135[2] = 0;
    m_dword138 = 0;
    m_float150 = 1.0f;
    m_queueProfiler = 0;

    // The technique map at +0x158 is constructed empty too (sub_1004CAF0's 24-byte sentinel).

    m_activeTechnique = 0;
    m_technique = 0;
    m_effect    = 0;
    m_built     = 0;
    m_pad171[0] = m_pad171[1] = m_pad171[2] = 0;
    m_buildSerial = -1;

    // g_rendererBase[+0x0C] - the D3D device.  Read straight out of the base object, exactly as
    // Texture.cpp and QueryManager.cpp read it, rather than from any renderer accessor.  The
    // shipped pair is two instructions with no test (`mov edx, dword_1023B970; mov eax, [edx+0Ch]`);
    // the null test below is the same deviation every other recovered reader of that global in this
    // tree takes, including BF2Render.cpp's step 14 and Ra/EffectManager.cpp's define builder.
    m_device = 0;
    if (g_rendererBase)
    {
        m_device = static_cast<const RendDX9Base*>(g_rendererBase)->device;
    }

    // Rows 1..20 of the vertex-element table.
    for (unsigned int i = 0; i < kRaVertexElementSplit; ++i)
    {
        std::string name(kRaVertexElements[i].name);
        raPushName(m_vertexElementNames, name);
        raPushDescriptor(m_vertexElementDescriptors, kRaVertexElements[i].desc);
    }


    // Temporary parameter blocks trigger one-time registry initialization.
    // Preserve construction and destruction order, including light-array teardown first.
    // The material block is 0x150 bytes and the constants block 0xAFC on x86; both are native
    // sizes on x64 (issue #7).
    alignas(geom::RaMaterialParameters)
        unsigned char materialStorage[sizeof(geom::RaMaterialParameters)];
    alignas(void*) unsigned char constantsStorage[kRaShaderConstantsSize];
    alignas(RaLightingParameters) unsigned char lightingStorage[sizeof(RaLightingParameters)];
    alignas(RaObjectParameters) unsigned char   objectStorage[sizeof(RaObjectParameters)];
    RaLightArrayParameters lightArrayStorage;

    raMaterialParametersConstruct(materialStorage);
    raLightingParametersConstruct(lightingStorage);
    raObjectParametersConstruct(objectStorage);

    // sub_10038BF0(stack, 0xFFFFFFFF) - a whole RaShaderConstants built on this frame with the
    // device argument -1.  Not a typo in the transcription: `push 0FFFFFFFFh`.  All ones on x64.
    raShaderConstantsConstructInPlace(constantsStorage,
                                      reinterpret_cast<void*>(~static_cast<uintptr_t>(0)));

    raLightArrayParametersConstruct(&lightArrayStorage);

    // Rows 21..26 of the vertex-element table, with the blocks alive.
    for (unsigned int i = kRaVertexElementSplit; i < 26; ++i)
    {
        std::string name(kRaVertexElements[i].name);
        raPushName(m_vertexElementNames, name);
        raPushDescriptor(m_vertexElementDescriptors, kRaVertexElements[i].desc);
    }

    raLightArrayParametersDestroyInline(&lightArrayStorage);  // the one inlined store
    raShaderConstantsDestroyInPlace(constantsStorage);
    raObjectParametersDestroy(objectStorage);
    raLightingParametersDestroy(lightingStorage);
    raMaterialParametersDestroy(materialStorage);
}


// Render-queue shader application helpers.

namespace {

// dword_1023F3D4 - read by sub_1004B340 alone and written by nothing in the image: the entry's
// clip planes are never released after use in retail.  Kept as the word it is.
unsigned int g_raReleaseClipPlanesAfterUse = 0;

// [CHOSEN, not recovered] The bindings of the shader between begin and end, null while its parameters go through the effect.
thread_local RaTechniqueBindings* g_raBindings = 0;   // per thread: a recording thread sets its own shader state

// [CHOSEN, not recovered] BF2_DX_DRAWRUN with openbf2.mt.drawLean: the material blocks the last recorded entry took its template and instance values from. The next entry of the same material
// sets only the object, light and lighting values. 0 = unknown.
thread_local const void* g_raRunTemplate = 0;
thread_local const void* g_raRunInstance = 0;

// [CHOSEN, not recovered] openbf2.mt.drawLean: the material block whose instance values the registers hold. Entry after entry of
// one material then sets only the object, light and lighting values. 0 = unknown: after a pass or a template set begins.
static thread_local const void* g_raInstanceMaterial = 0;

} // anonymous namespace

// Maps each valid effect technique's case-insensitive name hash to its handle.
// PE 0x1004B2A0.
void RaShader::fillTechniqueMap()
{
    D3DXHANDLE handle = 0;
    for (long hr = static_cast<ID3DXEffect*>(m_effect)->FindNextValidTechnique(0, &handle);
         hr >= 0;
         hr = static_cast<ID3DXEffect*>(m_effect)->FindNextValidTechnique(handle, &handle))
    {
        if (!handle)
            break;
        // Shipped defect: a failed descriptor query leaves the name unchecked.
        D3DXTECHNIQUE_DESC desc;
        static_cast<ID3DXEffect*>(m_effect)->GetTechniqueDesc(handle, &desc);
        const unsigned int key = raHashString(std::string(desc.Name));
        m_techniques[key] = ::renddx9abi::d3dxHandleValue(handle);   // sub_1004D9C0 / sub_1004D460
    }
}

// sub_1004B3D0, PE 0x1004B3D0.  An empty map is filled first.  A miss inserts a null entry for
// the key (operator[] semantics, as shipped) and answers false with nothing else changed.
bool RaShader::selectTechnique(unsigned int key)
{
    if (m_techniques.empty())
        fillTechniqueMap();
    void* const handle = m_techniques[key];
    if (!handle)
        return false;
    m_activeTechnique = handle;
    return true;
}

// [CHOSEN, not recovered] openbf2.mt.drawContexts 2 or more: one shader (its technique map, m_activeTechnique and its D3DX effect) is used by one thread from begin to end. A draw-list recording
// thread and the draw thread (or two recording threads) can draw with the same shader in the same moment; the shader takes a lock from a striped table (recursive: a thread may nest) at begin and
// gives it back at end. Without contexts nothing is locked and begin/end are exactly as before. The shader class keeps its retail layout: the held locks are listed per thread.
namespace {
std::recursive_mutex g_shaderUseLocks[1024];      // many, so that two shaders rarely share one
thread_local std::vector<std::recursive_mutex*> t_shaderUseHeld;
inline bool builtAcquire(const unsigned char& flag) { const bool on = *static_cast<const volatile unsigned char*>(&flag) != 0; std::atomic_thread_fence(std::memory_order_acquire); return on; }
bool shaderUseLocksOn() { return ::dice::hfe::mt::value(::dice::hfe::mt::DrawContexts) >= 2; }   // read at every begin: the switch can change at run time (end() only looks at the held list)
void shaderUseReleaseLast()
{
    if (t_shaderUseHeld.empty()) return;
    std::recursive_mutex* const use = t_shaderUseHeld.back();
    t_shaderUseHeld.pop_back();
    if (use) use->unlock();
}
// [CHOSEN, not recovered] BF2_DX_CTXSPLIT=1 (off by default, see RenderQueues.cpp flushWorldPass): several threads draw with one shader at the same time. The technique map and m_activeTechnique are
// used in begin only, the bindings are per thread (RaDirect.cpp) and the values of the effect are per context, so the lock goes back inside begin. The place in the list of held locks stays: end()
// takes it out.
void shaderUseReleaseEarly()
{
    if (t_shaderUseHeld.empty() || !t_shaderUseHeld.back()) return;
    t_shaderUseHeld.back()->unlock();
    t_shaderUseHeld.back() = 0;
}
bool shaderUseShared()
{
    static const bool on = [] { const char* const e = std::getenv("BF2_DX_CTXSPLIT"); return e && e[0] == '1'; }();
    return on;
}
}

// A list that ended (or threw) with shaders still begun: every lock this thread holds goes back (DrawListContexts.cpp, after each list).
void raShaderUseReleaseAll() { while (!t_shaderUseHeld.empty()) shaderUseReleaseLast(); }
// +0x08, sub_1004B410 (0xC9 B).
unsigned int RaShader::begin(RenderQueueEntry* entry)
{
    if (!builtAcquire(m_built))                                   // open point N6: acquire read of the flag the build writes last
    {
        const RaShaderTableLock tableLock;                         // openbf2.mt.shaderTableLock: one build at a time
        if (!m_built && !slot04())                                // the +0x04 build, by vtable
            return 0;
    }

    unsigned int passes = 0;
    bool locked = false;
    if (m_effect)
    {
        if (shaderUseLocksOn())
        {
            locked = true;
            std::recursive_mutex* const use = &g_shaderUseLocks[(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this) >> 4) * 2654435761u) >> 22];
            use->lock();
            t_shaderUseHeld.push_back(use);
        }
        if (entry->techniqueKey)
        {
            if (!selectTechnique(entry->techniqueKey))
                m_activeTechnique = m_technique;
        }
        else
        {
            m_activeTechnique = m_technique;
        }
        g_raBindings = ::dice::hfe::mt::value(::dice::hfe::mt::DirectParams) ? raDirectBindings(this) : 0;   // [CHOSEN, not recovered]
        void* const technique = m_activeTechnique;
        if (locked && shaderUseShared() && g_raBindings && g_raBindings->api && g_raBindings->api->ownValues())
            shaderUseReleaseEarly();
        stateManagerPush();
        shaderManagerSetActiveRaEffect(m_effect);
        static_cast<ID3DXEffect*>(m_effect)->SetTechnique(
            ::renddx9abi::d3dxHandle(technique));
        ::dice::hfe::geom::enhancedTexturesApplyRa(static_cast<ID3DXEffect*>(m_effect));   // [CHOSEN, not recovered] dx12-enhanced
        static_cast<ID3DXEffect*>(m_effect)->Begin(&passes, 7u);
        applyParameterSet(m_globalParameters, entry, 0);         // sub_1004B210(this + 0x58)
        if (passes != 1)
            g_raBindings = 0;       // only pass 0 was asked about
        if (passes == 0 && locked)   // the callers call end() only after a pass count above 0: this begin has no end
            shaderUseReleaseLast();
    }

    return passes;
}

// +0x0C, sub_1004AEA0.
void RaShader::end()
{
    if (!m_effect)
        return;
    static_cast<ID3DXEffect*>(m_effect)->End();
    shaderManagerSetActiveRaEffect(0);
    stateManagerPop();
    shaderUseReleaseLast();   // the lock of the begin that this end closes (none: nothing happens)
}


void RaShader::beginPass(unsigned int pass)
{
    if (m_effect)
        static_cast<ID3DXEffect*>(m_effect)->BeginPass(pass);
    g_raInstanceMaterial = 0;
    raDirectPassActive(m_effect && g_raBindings);
    raDrawRunNewPass();
}

// PE 0x1004AF10.
void RaShader::endPass()
{
    raDirectPassActive(false);
    g_raInstanceMaterial = 0;
    if (m_effect)
        static_cast<ID3DXEffect*>(m_effect)->EndPass();
}

// +0x10, sub_1004B340 (0x8A B).  The instance set (effect-gated), then every 16-byte plane of the
// entry's lighting.tail0FC onto the device as a clip plane, indexed from 0.
void RaShader::applyInstanceParameters(RenderQueueEntry* entry)
{
    if (m_effect)
    {
        if (g_raBindings && g_raInstanceMaterial && g_raInstanceMaterial == entry->materialParameters)
        {
            RaDirectSet* const bindings = g_raBindings->instances;
            applyParameterVector(entry->objectParameters, m_instanceParameters[1], &bindings[1]);
            applyParameterVector(&entry->lightArray,      m_instanceParameters[4], &bindings[4]);
            applyParameterVector(&entry->lighting,        m_instanceParameters[3], &bindings[3]);
        }
        else
        {
            applyParameterSet(m_instanceParameters, entry, g_raBindings ? g_raBindings->instances : 0);       // sub_1004B210(this + 0x08)
            g_raInstanceMaterial = g_raBindings && ::dice::hfe::mt::value(::dice::hfe::mt::DrawLean) ? entry->materialParameters : 0;
        }
    }

    std::vector<unsigned char>& planes = entry->lighting.tail0FC;
    const unsigned int planeCount = static_cast<unsigned int>(planes.size()) / 16;
    for (unsigned int index = 0; index < planeCount; ++index)
        shaderDevice(m_device)->SetClipPlane(index, reinterpret_cast<const float*>(&planes[16 * index]));   // device +0xDC

    if (g_raReleaseClipPlanesAfterUse)                            // dword_1023F3D4, never set
        std::vector<unsigned char>().swap(planes);
}

// +0x14, sub_1004B280.
void RaShader::applyTemplateParameters(RenderQueueEntry* entry)
{
    g_raInstanceMaterial = 0;
    if (m_effect)
        applyParameterSet(m_templateParameters, entry, g_raBindings ? g_raBindings->templates : 0);           // sub_1004B210(this + 0xA8)
}

// sub_1004B210, PE 0x1004B210.  One five-vector set against the entry's blocks, in the shipped
// order: the material block, the object block, the process-wide RaShaderConstants, the light
// array, the lighting block.
void RaShader::applyParameterSet(std::vector<RaBoundParameter>* set, RenderQueueEntry* entry, RaDirectSet* bindings)
{
    applyParameterVector(entry->materialParameters, set[0], bindings ? &bindings[0] : 0);
    applyParameterVector(entry->objectParameters,   set[1], bindings ? &bindings[1] : 0);
    applyParameterVector(raShaderConstantsRead(),   set[2], bindings ? &bindings[2] : 0);      // dword_1023DDBC
    applyParameterVector(&entry->lightArray,        set[4], bindings ? &bindings[4] : 0);
    applyParameterVector(&entry->lighting,          set[3], bindings ? &bindings[3] : 0);
}

// sub_1004D280, PE 0x1004D280.  For every 80-byte bound parameter: its registry index, through the
// block's own offset vector (the word after the block's vptr -> std::vector<int>), names the byte
// offset of the holder inside the block; the holder's slot 0 applies it to this shader's effect
// under the bound D3DXHANDLE.  No null test on the block, the registry or the holder, as shipped.
void RaShader::applyParameterVector(void* block, const std::vector<RaBoundParameter>& parameters, RaDirectSet* bindings)
{
    const unsigned int count = static_cast<unsigned int>(parameters.size());
    if (!count)
        return;

    typedef int (__thiscall* ApplyFn)(void*, void*, void*);
    struct BlockHeader { void* vptr; const std::vector<int>* registry; };
    unsigned char* const bytes = static_cast<unsigned char*>(block);
    const std::vector<int>& offsets = *reinterpret_cast<const BlockHeader*>(bytes)->registry;
    if (bindings)       // [CHOSEN, not recovered] openbf2.mt.directParams
    {
        raDirectApply(*bindings, bytes, parameters, offsets);
        return;
    }
    for (unsigned int i = 0; i < count; ++i)
    {
        const RaBoundParameter& bound = parameters[i];
        unsigned char* const holder = bytes + offsets[bound.offset];
        reinterpret_cast<ApplyFn>((*reinterpret_cast<void***>(holder))[0])(
            holder, m_effect, bound.handle);
    }
}


// +0x18, sub_1004AF30 (0x8C B).  The material's primitive count decides everything; the vertex
// count is fetched beside it and not used until the argument list.  Then the state manager's
// pre-draw apply and the device's DrawIndexedPrimitive straight from the material's getters, the
// entry's lighting.tail10C added to the index start - no renderer wrapper, no statistics.  The
// getters are the StaticMeshMaterial table's, by slot: +0x10 primitives, +0x08 vertices, +0x20
// index start, +0x1C the zero slot, +0x18 vertex start, +0x14 the primitive type word.
void RaShader::draw(RenderQueueEntry* entry)
{
    typedef int (__thiscall* IntSlotFn)(void*);
    void* const material = entry->material;
    void** const slots = *static_cast<void***>(material);

    const int primitiveCount = entry->detailPrimitives ? static_cast<int>(entry->detailPrimitives)     // openbf2.gfx.autoLod
                                                       : reinterpret_cast<IntSlotFn>(slots[0x10 / 4])(material);
    (void)reinterpret_cast<IntSlotFn>(slots[0x08 / 4])(material);
    if (!primitiveCount)
        return;

    {
        stateManagerPreDrawApply();
    }

    const int startIndex  = (entry->detailPrimitives ? static_cast<int>(entry->detailStart) : reinterpret_cast<IntSlotFn>(slots[0x20 / 4])(material))
                          + static_cast<int>(entry->lighting.tail10C);
    const int numVertices = reinterpret_cast<IntSlotFn>(slots[0x08 / 4])(material);
    const int minIndex    = reinterpret_cast<IntSlotFn>(slots[0x1C / 4])(material);
    const int baseVertex  = reinterpret_cast<IntSlotFn>(slots[0x18 / 4])(material);
    const int type        = reinterpret_cast<IntSlotFn>(slots[0x14 / 4])(material);
    {
    shaderDevice(m_device)->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(type), baseVertex,
                                   static_cast<UINT>(minIndex), static_cast<UINT>(numVertices),
                                   static_cast<UINT>(startIndex),
                                   static_cast<UINT>(primitiveCount));   // device +0x148
    }
}

bool RaShader::runOpen(RenderQueueEntry* templates, RenderQueueEntry* entry, unsigned int entries)
{
    if (!m_effect || !g_raBindings || !raDrawRunOpen(g_raBindings, entries))
        return false;
    const bool lean = ::dice::hfe::mt::value(::dice::hfe::mt::DrawLean) != 0;
    g_raRunTemplate = lean ? templates->materialParameters : 0;
    g_raRunInstance = lean ? entry->materialParameters : 0;
    g_raInstanceMaterial = 0;       // the run may leave textures of another material on the stages
    return true;
}

DrawRunAnswer RaShader::runDraw(RenderQueueEntry* templates, RenderQueueEntry* entry)
{
    typedef int (__thiscall* IntSlotFn)(void*);
    if (entry->lighting.tail0FC.size() >= 16u)          // clip planes go to the device
    {
        raDrawRunClose();
        return DrawRunNormal;
    }

    // The holders and the order of applyTemplateParameters, applyInstanceParameters and applyParameterSet.
    const bool lean = ::dice::hfe::mt::value(::dice::hfe::mt::DrawLean) != 0;
    raDrawRunBegin();
    for (int set = 0; set < 2; ++set)
    {
        RenderQueueEntry* const from = set ? entry : templates;
        if (!from)
            continue;
        const std::vector<RaBoundParameter>* const parameters = set ? m_instanceParameters : m_templateParameters;
        RaDirectSet* const bindings = set ? g_raBindings->instances : g_raBindings->templates;
        const void*& material = set ? g_raRunInstance : g_raRunTemplate;
        const bool known = material && material == from->materialParameters;
        if (!known)
            applyParameterVector(from->materialParameters, parameters[0], &bindings[0]);
        applyParameterVector(from->objectParameters, parameters[1], &bindings[1]);
        if (!known)
            applyParameterVector(raShaderConstantsRead(), parameters[2], &bindings[2]);
        applyParameterVector(&from->lightArray, parameters[4], &bindings[4]);
        applyParameterVector(&from->lighting, parameters[3], &bindings[3]);
        material = lean ? from->materialParameters : 0;
    }

    // As draw().
    void* const material = entry->material;
    void** const slots = *static_cast<void***>(material);
    const int primitives = entry->detailPrimitives ? static_cast<int>(entry->detailPrimitives) : reinterpret_cast<IntSlotFn>(slots[0x10 / 4])(material);
    if (!primitives)
        return raDrawRunEnd(0, 0, 0, 0);
    const int startIndex = (entry->detailPrimitives ? static_cast<int>(entry->detailStart) : reinterpret_cast<IntSlotFn>(slots[0x20 / 4])(material))
                         + static_cast<int>(entry->lighting.tail10C);
    const int baseVertex = reinterpret_cast<IntSlotFn>(slots[0x18 / 4])(material);
    const int type       = reinterpret_cast<IntSlotFn>(slots[0x14 / 4])(material);
    return raDrawRunEnd(static_cast<unsigned int>(primitives), static_cast<unsigned int>(type), baseVertex, static_cast<unsigned int>(startIndex));
}

// sub_1004AFD0, read in full. GetParameterByName(0, "ShaderVersion") is D3DX slot +0x24 and GetInt
// slot +0x6C.
int* RaShader::shaderVersion()
{
    if (!m_effect)
    {
        const RaShaderTableLock tableLock;                         // openbf2.mt.shaderTableLock: one build at a time, as in begin()
        if (!m_effect)
            slot04();
        if (!m_effect)
        {
            m_byte134 = 1;
            m_dword138 = 0;
            return reinterpret_cast<int*>(&m_dword138);
        }
    }
    if (m_byte134)
    {
        const D3DXHANDLE handle =
            static_cast<ID3DXEffect*>(m_effect)->GetParameterByName(0, "ShaderVersion");
        int value = 0;
        int read = 0;
        if (handle)
        {
            if (static_cast<ID3DXEffect*>(m_effect)->GetInt(handle, &read) >= 0)
                value = read;
            else
                value = 0;
        }
        m_dword138 = static_cast<unsigned int>(value);
        m_byte134 = 0;
    }
    return reinterpret_cast<int*>(&m_dword138);
}

// off_101E2958 slot +0x04.  The shipped lookups reach the body only through the vtable, so the
// dispatch is kept even though the body is now written.
bool RaShader::slot04()
{
    void** const vtbl = *reinterpret_cast<void***>(this);
    return reinterpret_cast<unsigned char (__thiscall*)(void*)>(vtbl[1])(this) != 0;
}


// Loads "shaders/rashader" + lowercase name + ".fx"; the prefix has no trailing slash.
// Retains initialization of the unused mod-prefix static.

void* RaShader::loadEffect()
{
    // unk_1023F3B4 / unk_1023F398 / unk_1023F37C.  The shipped guards are three bits of
    // dword_1023F3D0 plus an atexit() per string; a function-local static is the same lazy
    // construct-once with the same lifetime, and the destructor registration differs only in which
    // mechanism runs it.
    static const std::string s_prefix("shaders/rashader");
    static const std::string s_modPrefix("mods/bf2/");      // constructed, never read
    static const std::string s_extension(".fx");
    (void)s_modPrefix;

    // `s_prefix + m_name + s_extension`.  MSVC expanded that expression into four extra
    // copy-constructed temporaries in the shipped body; the bytes it produces are these.
    std::string path(s_prefix);
    path += m_name;
    path += s_extension;

    return effectManagerGetEffect(path);                     // sub_10035900 on dword_1023D954
}

// PE 0x1004B4E0, slot +0x04: load the effect, choose a technique, measure its shader
// model with an empty pass, then rebuild vertex elements and parameter bindings.
// OnResetDevice runs before technique validation; retail calls GetPass, not SetTechnique.
// Keep the 16 KiB shader buffer (with a size check since dx12-enhanced), name-as-D3DXHANDLE lookup and all five
// registry probes: later hits overwrite earlier ones; unknown names keep block/offset 0.
bool RaShader::build()
{
    // -- 1. the effect
    ID3DXEffect* const effect = static_cast<ID3DXEffect*>(loadEffect());
    m_effect      = effect;                                              // +0x16C
    m_buildSerial = -1;                                                  // +0x174
    if (!effect)
        return false;

    m_byte134 = 1;                                                       // +0x134

    // -- 2. the technique
    m_technique = ::renddx9abi::d3dxHandleValue(effect->GetTechniqueByName("defaultTechnique"));
    if (!m_technique)
    {
        D3DXHANDLE next = ::renddx9abi::d3dxHandle(m_technique);
        effect->FindNextValidTechnique(0, &next);
        m_technique = ::renddx9abi::d3dxHandleValue(next);
    }

    effect->OnResetDevice();

    if (!m_technique)
        return false;

    // +0x38 - GetPass(technique, 0).  The answer is discarded; see the note above.
    effect->GetPass(::renddx9abi::d3dxHandle(m_technique), 0);

    // -- 3. the bound pixel-shader model. [CHOSEN, not recovered] Retail runs the empty pass on the shared state manager; see raDirectPixelShader.
    int shaderModel = 0;
    if (IDirect3DPixelShader9* const pixelShader =
            static_cast<IDirect3DPixelShader9*>(raDirectPixelShader(effect)))
    {
#if defined(__APPLE__) || defined(BF2_LINUX_CLIENT)
        // [CHOSEN, not recovered] D3D shader tokens are 32-bit even on LP64.
        DWORD function[16384 / sizeof(DWORD)];
#else
        unsigned long function[16384 / sizeof(unsigned long)];
#endif
        UINT          size = 0;
        pixelShader->GetFunction(0, &size);
        // [CHOSEN, not recovered] dx12-enhanced: retail never checks the size and writes past the 16 KiB. A shader model 5 shader of the 2026 tier is up to 21 KB.
        // Only the first token is read below, so a bigger shader gets a buffer of its own size; smaller ones take the retail path.
        std::vector<DWORD> large;
        if (size > sizeof(function))
            large.resize((size + sizeof(DWORD) - 1) / sizeof(DWORD));
        const DWORD* const code = large.empty() ? reinterpret_cast<const DWORD*>(function) : large.data();
        pixelShader->GetFunction(const_cast<DWORD*>(code), &size);
        shaderModel = static_cast<int>((::D3DXGetShaderVersion(code) >> 8) & 0xFFu);
    }

    // Elements are borrowed pointers, so emptying the vector releases nothing else.
    m_requiredVertexElements.clear();

    const D3DXHANDLE required = effect->GetParameterByName(0, "reqVertexElement");
    if (required)
    {
        D3DXPARAMETER_DESC requiredDesc;
        effect->GetParameterDesc(required, &requiredDesc);

        for (unsigned int i = 0; i < requiredDesc.Elements; ++i)
        {
            const D3DXHANDLE element = effect->GetParameterElement(required, i);
            const char* value = 0;
            effect->GetString(element, &value);

            int index = -1;
            {
                const std::string wanted(value);
                index = raFindString(m_vertexElementNames, wanted);
            }
            if (index != -1)
            {
                raPushDescriptor(m_requiredVertexElements, m_vertexElementDescriptors[index]);
            }
        }
    }

    // -- 5a. drop the previous binding, all fifteen vectors (each element's name string with it)
    for (int slot = 0; slot < 5; ++slot)
    {
        m_instanceParameters[slot].clear();
        m_globalParameters[slot].clear();
        m_templateParameters[slot].clear();
    }

    // -- 5b. re-bind
    // The shipped body builds a local vector<std::string> of the three struct names and walks it;
    // the order it pushes them in is Instance, Template, Global, and that is the order the effect is
    // interrogated in.
    std::vector<std::string> blockNames;
    { const std::string n("InstanceParameters"); raPushName(blockNames, n); }
    { const std::string n("TemplateParameters"); raPushName(blockNames, n); }
    { const std::string n("GlobalParameters");   raPushName(blockNames, n); }

    for (std::vector<std::string>::const_iterator cursor = blockNames.begin();
         cursor != blockNames.end(); ++cursor)
    {
        const std::string& blockName = *cursor;

        const D3DXHANDLE block = effect->GetParameterByName(0, blockName.c_str());
        if (!block)
            continue;

        // case-insensitive, AND NOT else-if.  Three independent _stricmp tests against the same
        // three literals the vector holds, so the target can only be one of the three - but nothing
        // guards the case where it is none, and the shipped body would then index off address zero.
        // The missing guard is preserved.
        std::vector<RaBoundParameter>* scope = 0;
        if (!::_stricmp(blockName.c_str(), "InstanceParameters")) scope = m_instanceParameters;
        if (!::_stricmp(blockName.c_str(), "TemplateParameters")) scope = m_templateParameters;
        if (!::_stricmp(blockName.c_str(), "GlobalParameters"))   scope = m_globalParameters;

        D3DXPARAMETER_DESC blockDesc;
        effect->GetParameterDesc(block, &blockDesc);

        for (unsigned int member = 0; member < blockDesc.Elements; ++member)
        {
            const D3DXHANDLE element = effect->GetParameterElement(block, member);
            const char* memberName = 0;
            effect->GetString(element, &memberName);

            // Initialize only the handle, descriptor's first word, and offset.
            RaBoundParameter record;                    // record.name default-constructs to ""
            unsigned int     blockIndex = 0;
            record.handle    = 0;
            record.desc.Name = 0;
            record.offset    = 0;

            record.handle =
                ::renddx9abi::d3dxHandleValue(effect->GetParameterByName(0, memberName));
            if (!record.handle)
            {
                // RaShader.cpp:410, severity 6, empty channel.  The shipped diagnostic goes through
                // the unread debug-stream family (sub_10074300 / sub_10074690 and the ~4 KB of
                // std::ostream machinery behind them); this image renders every recovered diagnostic
                // through its own log instead - see Texture.cpp:484 and RaShaderPermutator.cpp:81
                // for the precedent.  The text and the operand order are the shipped ones.
                ::renddx9abi::logf(
                    "RaShader.cpp:410: Required .fx parameter %s in %s didn't match any parameter "
                    "declared in the effect: %s",
                    memberName ? memberName : "(null)", blockName.c_str(), m_name.c_str());
            }
            else
            {
                record.name = memberName;

                // THE name IS passed AS THE handle.  See the note above the body.
                effect->GetParameterDesc(memberName, &record.desc);

                // The five probes, in the shipped order.  The index each one assigns is its block's
                // slot inside the scope array; see RaShader.h.
                raProbeRegistry(raMaterialParameterNames(),         0, memberName, shaderModel,
                                record, blockIndex);   // unk_1023E7B0
                raProbeRegistry(g_raLightingNames,                  3, memberName, shaderModel,
                                record, blockIndex);   // unk_1023E790
                raProbeRegistry(g_raObjectNames,                    1, memberName, shaderModel,
                                record, blockIndex);   // unk_1023E7D0
                raProbeRegistry(raShaderConstantsParameterNames(),  2, memberName, shaderModel,
                                record, blockIndex);   // unk_1023DDC0
                raProbeRegistry(g_raLightArrayNames,                4, memberName, shaderModel,
                                record, blockIndex);   // unk_1023E770

                // `ecx = scope + blockIndex * 16` - written as the byte arithmetic the image does,
                // so that a null `scope` faults the way the shipped body would instead of being
                // folded away as undefined array indexing.
                std::vector<RaBoundParameter>* const target =
                    reinterpret_cast<std::vector<RaBoundParameter>*>(
                        reinterpret_cast<char*>(scope)
                        + blockIndex * sizeof(std::vector<RaBoundParameter>));
                target->push_back(record);
            }
        }
    }

    // [CHOSEN, not recovered] openbf2.gfx.enhanced.parallax: the lists of the wall shader are generated from the original .mfx file, which knows nothing of the height map of a
    // material. A shader that declares these names gets them with its other material values (Geom/EnhancedHeightMaps.h, EnhancedSurface.h).
    static const char* const kHeightNames[] = { "OBF2HeightMap", "OBF2HeightParams", "OBF2SurfaceMap", "OBF2SurfaceRow", "OBF2RoundEnds" };
    for (const char* const name : kHeightNames)
    {
        RaBoundParameter record;
        unsigned int     blockIndex = 0;
        record.offset = 0;
        record.desc.Name = 0;
        record.handle = ::renddx9abi::d3dxHandleValue(effect->GetParameterByName(0, name));
        if (!record.handle) continue;
        effect->GetParameterDesc(name, &record.desc);
        raProbeRegistry(raMaterialParameterNames(), 0, name, shaderModel, record, blockIndex);
        if (!record.name.empty()) m_templateParameters[0].push_back(record);
    }
    // [CHOSEN, not recovered] openbf2.gfx.enhanced.lodFade: the same for a value of each draw. Houses and vehicles do not use the light of the overgrowth, so its place in the block carries the state
    // of the change between two lods (Geom/EnhancedLodFade.h). The name is another one, because the shader reads it in another way.
    if (const D3DXHANDLE lodFade = effect->GetParameterByName(0, "OBF2LodFade"))
    {
        RaBoundParameter record;
        unsigned int     blockIndex = 0;
        record.offset = 0;
        record.handle = ::renddx9abi::d3dxHandleValue(lodFade);
        effect->GetParameterDesc("OBF2LodFade", &record.desc);
        raProbeRegistry(g_raLightingNames, 3, "OverGrowthAmbient", shaderModel, record, blockIndex);
        if (!record.name.empty()) m_instanceParameters[3].push_back(record);
    }

    // Publish the built flag and serial before the local vector is destroyed on return.
    // [CHOSEN, not recovered] the serial goes first (retail: the flag): it is the key of the declaration caches, and another thread draws as soon as it sees the flag.
    m_buildSerial = static_cast<int>(g_raShaderBuildSerial++);           // dword_1023F078
    std::atomic_thread_fence(std::memory_order_release);   // open point N6: every member the build wrote is visible before the flag
    m_built       = 1;                                                   // +0x170

    return true;
}


// sub_10041C70, find-or-create.

namespace {
std::recursive_mutex& raShaderTableMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}
} // namespace

RaShaderTableLock::RaShaderTableLock()
    : m_locked(::dice::hfe::mt::value(::dice::hfe::mt::ShaderTableLock) != 0)
{
    if (m_locked)
        raShaderTableMutex().lock();
}

RaShaderTableLock::~RaShaderTableLock()
{
    if (m_locked)
        raShaderTableMutex().unlock();
}

RaShader* findOrCreateShader(RaShaderTable* table, const std::string& name, bool skipFileCheck)
{
    const RaShaderTableLock tableLock;                                 // openbf2.mt.shaderTableLock
    std::string lowered = getLowerCase(name);                          // sub_10074E80

    // sub_101C0AD0 is lower_bound on the map at +0x88; the caller then applies the second half of
    // std::map::find by hand - "not end, and not (key < node->key)".  std::map::find is that pair.
    const std::map<std::string, RaShader*>::const_iterator found = table->shaders.find(lowered);
    if (found != table->shaders.end())
        return found->second;

    if (!skipFileCheck)
    {
        // The name supplies the separator after "shaders/rashader".
        std::string path("shaders/rashader");
        path += lowered;
        path += ".fx";
        if (!raShaderFileThere(path))
            return 0;
    }

    // One 0x2B0 render queue per shader, named after it (sub_1005F320(0x2B0) + sub_1003B330), then
    // its +0x08 draw mode forced to 1.

    // Queue creation is not null-checked before setting its flag.
    void* const queue = renderQueueCreateNamed(lowered);
    renderQueueSetDrawMode(queue, 1u);

    // sub_10075110 against "pointlight", then push_back into ONE of the two collections.
    {
        const std::string needle("pointlight");
        std::vector<void*>& collection = raContainsInsensitive(lowered, needle)
            ? table->pointLightQueues      // +0xA4
            : table->worldQueues;          // +0x94
        collection.push_back(queue);
    }

    void* const storage = ::renddx9abi::engineAlloc(sizeof(RaShader));   // sub_1005F320(0x178)
    RaShader* shader = 0;
    if (storage)
        shader = new (storage) RaShader(lowered, queue);

    // sub_10043600 - map::insert(value_type(lowered, shader)).  The shipped body builds the pair
    // through three copy-constructed temporaries; the observable result is one node keyed by the
    // lowered name whose value is the shader.  The find above guarantees the key is new.
    table->shaders.insert(std::make_pair(lowered, shader));

    // Creation tests the renderer base's [UNRESOLVED] flag at +0x102;
    // lookup of an existing shader instead tests that shader's built flag.
    if (!readBoolSetting("GSDeferredShaderPermutation", false))
    {
        const RendDX9Base* const base = static_cast<const RendDX9Base*>(g_rendererBase);
        if (base && base->flag102 == 0)                          // +0x102
        {
            if (shader)
                shader->slot04();
        }
    }

    return shader;
}


// sub_10041F20, the outer entry.

RaShader* getShader(RaShaderTable* table, const std::string& name, bool skipFileCheck)
{
    const RaShaderTableLock tableLock;                                 // openbf2.mt.shaderTableLock
    std::string lowered = getLowerCase(name);                          // sub_10074E80

    // Empty names and failed creation return the default shader.
    RaShader* result = table->defaultShader;                    // +0x84

    if (!lowered.empty())                                       // std::operator!=(lowered, "")
    {
        // sub_10036410 - the map's own find on the 0x88 map, compared against the +0x8C end.
        const std::map<std::string, RaShader*>::const_iterator node =
            table->shaders.find(lowered);
        if (node == table->shaders.end())
        {
            // Preserve the repeated lookup after the successful creation test.
            if (findOrCreateShader(table, lowered, skipFileCheck))
                result = findOrCreateShader(table, lowered, skipFileCheck);
        }
        else
        {
            result = node->second;

            // The found arm's gate: the setting, then the shader's own byte at +0x170.
            if (!readBoolSetting("GSDeferredShaderPermutation", false))
            {
                if (result && result->m_built == 0)
                    result->slot04();
            }
        }
    }

    return result;
}

} // namespace Ra
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
