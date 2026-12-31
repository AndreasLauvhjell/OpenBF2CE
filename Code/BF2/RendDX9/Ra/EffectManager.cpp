// Ra effect compilation, shader definitions, cache and device-reset handling.

#ifdef BF2_IMAGE_RENDDX9

#if defined(BF2_GFX_DX11)
#include "../../Geom/EnhancedWaterDefines.h"   // dx12-enhanced water look defines
#include "../../Geom/EnhancedShaderRedirect.h"   // dx12-enhanced include redirect
#include "../../Geom/EnhancedTextures.h"
#include "../../Platform/Gfx11/Switch.h"
#endif
#include "../../../RendDX9Abi/ThunkAbi.h"
#include "../AtomicRef.h"      // render 4: locked reference counts
#include "../../../RendDX9Abi/HfeAbi.h"
#include "../../../RendDX9Abi/ModuleCommon.h"
#include "../../../RendDX9Abi/BfMemory.h"
#include "../../../RendDX9Abi/Frontier.h"
#include "../../../RendDX9Abi/PluginEntry.h"   // dice::hfe::fileManager - the +0x38 getFileInfo probe
#include "../../../RendDX9Abi/D3dx9Sdk.h"
#include "../D3dxCompile.h"         // OpenBF2 mod: which D3DX compiles
#if defined(_WIN32)
#include <dxerr9.h>
#endif
#include "../RendDX9Base.h"
#include "../ShaderLoading.h"
#include "../ShaderSet.h"         // [CHOSEN, not recovered] shader sets of a mod, cache folder
#include "../../RendMisc/IRenderer.h"   // Renderer +0xBC, typed (see below)
#include "../../Game/Main/IVideoOptions.h"
#include "../../Core/StringUtil.h"
// FOR sub_10033740 only, and it is a read, not a policy change. The block at the
// top of this file explains that the two translation units deliberately meet at the linker; that is
// still true for metaFxConstruct/metaFxParse, which stay externs. sub_10033740 is different: it
// walks the MetaFx cache and drives ONE MetaFx through its public surface (getGeneratedNames() and
// generateShader()), and there is no way to do that through an extern without defining a new body
// in Ra/RaShaderPermutator.cpp - a file this sitting may not edit. Nothing below indexes a MetaFx
// by offset and no private member is touched.
#include "RaShaderPermutator.h"
#include "RaShader.h"          // RaShaderTable + findOrCreateShader, for the load pass
#include "../../Geom/WaterShader.h"   // [CHOSEN, not recovered] openbf2.water.shader include redirect
#include "ProfileTable.h"
#include "EffectCacheFile.h"    // [CHOSEN, not recovered] the header of a .cfx file
#include "WarmupScreen.h"       // [CHOSEN, not recovered] the loading screen while shaders are built
#if defined(_WIN32) && defined(BF2_GFX_DX11)
#include "ShaderPrecompile.h"   // [CHOSEN, not recovered] BF2_SHADER_THREADS
#include "../../Platform/Gfx11/d9/LinkAhead.h"
#include "../../Platform/Gfx11/fx/ShaderLater.h"
#include "../../Platform/Gfx11/fx/ShaderPack.h"
#endif
#if !defined(_MSC_VER)
// [CHOSEN, not recovered] Native overloads retain declaration order.
#include "../../IO/File/FileChangeManager.h"
#endif

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <new>
#include <string>
#include <list>
#include <map>
#include <regex>
#include <set>
#include <vector>

namespace dice {
namespace hfe {

extern IBase* fileChangeManager; // PluginEntry.cpp, PE 0x10244AC8

namespace dx9rend {

// From RendDX9Init.cpp - the DeviceCaps this file interrogates, and the base object.
extern void* g_deviceCaps;
extern void* g_rendererBase;

// BF2Render.cpp, dword_1023D098 - the Renderer singleton (`g_Renderer = this` in its ctor). The
// MetaFx loader guards the path fixup on it and the fixup dispatches its xpack test through it.
// Distinct from g_rendererBase (dword_1023B970); do not substitute one for the other.
extern IBase* g_Renderer;

// RenderQueues.cpp, dword_1023E408 - the 184-byte render-queue table. getMetaFx reads exactly ONE
// byte of it, the +0xB4 flag its constructor sets to 1, and hands it to the loader.
extern void* g_renderQueues;

// StateManager.cpp, dword_1023B984. getEffect hands it to every effect it compiles through
// ID3DXEffect::SetStateManager (+0x11C) - the same attested slot Effect::bind uses.
extern void* g_stateManager;

// Shared in-place shader deobfuscation.
void deobfuscateShader(unsigned char* buf, unsigned int size);

namespace Ra {

extern void* g_effectManager;

// MetaFx construction and parsing are implemented in RaShaderPermutator.cpp.
// Its constructor takes the path stem, extension and mode flag.

class MetaFx;

// The size of the object `metaFxConstruct` builds in `storage`. It is NOT the shipped literal
// 0xC0. Retail measures 0xC0 with a 16-byte std::vector and a 12-byte std::map; this toolchain's
// are 12 and 8, so the same members measure less here. Asking the owning translation unit keeps the
// allocation and the object in agreement on whatever toolchain builds this DLL, which a hard-coded
// 0xC0 would not. See the seam at the bottom of Ra/RaShaderPermutator.cpp.
unsigned int metaFxObjectSize();

// PE 0x1003E110. `storage` is the engine allocation sized by the call above; returns it.
MetaFx* metaFxConstruct(void* storage,
                        const std::string& stem,
                        const std::string& extension,
                        bool flag);

// PE 0x1003EEF0 - `do { sub_1003EAB0(this); } while (!sub_1003E3B0(this));`, the permutation parse
// loop. __thiscall, no arguments.
void metaFxParse(MetaFx* self);


// Reads device capabilities from the D3DCAPS9 record at offset zero.

namespace {

struct CapsView
{
    D3DCAPS9               caps;
    D3DADAPTER_IDENTIFIER9 adapter;
};

const CapsView* capsOf()      { return static_cast<const CapsView*>(g_deviceCaps); }

bool         isNvidia()       { const CapsView* c = capsOf(); return c && c->adapter.VendorId == 4318u; }
bool         isAti()          { const CapsView* c = capsOf(); return c && c->adapter.VendorId == 4098u; }
// The shader-major readers are RendDX9Init.cpp's deviceCapsVertexShaderMajor (retail sub_100010B0)
// and deviceCapsPixelShaderMajor (retail sub_100010D0); the calls below use them directly.

// sub_100010E0 - `*(BYTE*)(this + 204)`, byte 0 of D3DCAPS9.PixelShaderVersion: the minor number.
// The compile search wants the pair as one 0xMMmm word, which is how 0x100354EF..0x10035504 builds
// it (`major << 8 | minor`).
unsigned int psMinor()        { const CapsView* c = capsOf(); return c ? (c->caps.PixelShaderVersion & 0xFF) : 0u; }
// sub_10001450 - `*(DWORD*)(this + 264) & 1`. Byte 264 of D3DCAPS9 is PS20Caps.Caps, and bit 0 is
// the documented D3DPS20CAPS_ARBITRARYSWIZZLE.
bool ps20ArbitrarySwizzle()   { const CapsView* c = capsOf(); return c && (c->caps.PS20Caps.Caps & 1u) != 0; }
unsigned int maxAnisotropy()  { const CapsView* c = capsOf(); return c ? c->caps.MaxAnisotropy : 0u; }
bool         minAniso()       { const CapsView* c = capsOf(); return c && (c->caps.TextureFilterCaps & 0x400u) != 0; }
bool         magAniso()       { const CapsView* c = capsOf(); return c && (c->caps.TextureFilterCaps & 0x4000000u) != 0; }

// The three trees' head nodes, by the node-size rule BufferManager.cpp records (size == flag
// offset + 3, confirmed against two read allocators):
//     sub_10036120  flag 45  -> 48   [INFERRED] by the rule - the two string -> pointer caches
//     sub_10036250  flag 69  -> 72   [INFERRED] by the rule - the string -> string memory files
//     sub_100362F0  flag 41  -> 44   [INFERRED] by the rule - the include handler's name set

// sub_10036390 / sub_100372D0 (the effect cache) and sub_10035E40 / sub_10035FD0 / sub_10036470
// (the memory files) push their two c_str()s straight into MSVCR71's `_stricmp`.
struct RaStricmpLess
{
    bool operator()(const std::string& a, const std::string& b) const
    {
        return ::_stricmp(a.c_str(), b.c_str()) < 0;
    }
};

typedef std::map<std::string, void*, RaStricmpLess>        RaEffectCache;     // -> ID3DXEffect*
typedef std::map<std::string, MetaFx*>                     RaMetaFxCache;     // strcmp order
typedef std::map<std::string, std::string, RaStricmpLess> RaMemoryFileMap;
typedef std::set<std::string>                              RaWatchSet;        // strcmp order

// Reads the shared vendor-probe transparency-AA code as a 32-bit value.
inline unsigned int transparencyAACode(const unsigned char (&code)[4])
{
    unsigned int value;
    ::memcpy(&value, code, sizeof(value));
    return value;
}


// Include resolver and file-change listener owned by EffectManager.
// Tracks watched names case-sensitively and keeps the current shader's fully expanded text.

void* raIncludeVtable();
void* raIncludeListenerVtable();

struct EffectSubObject
{
    // PE 0x10035A00
    EffectSubObject()
        : vptr(raIncludeVtable()), vptr2(raIncludeListenerVtable()), refCount(1) {}
    ~EffectSubObject();

    void*        vptr;        // +0x00  &off_101E139C - the ID3DXInclude table, installed below
    void*        vptr2;       // +0x04  off_101E1388
    int          refCount;    // +0x08  1
    RaWatchSet   watched;     // +0x0C  the registered-watch name set
    std::string text;        // +0x18  "Generated.fx"
};

// off_101E143C, the DeviceLostResetListener at EffectManager+0x04. Defined
// after resetEffects, which its lost slot tail-jumps to.
void* effectManagerListenerVtable();
void* effectManagerPrimaryVtable();

} // anonymous namespace


// dice::hfe::dx9rend::Ra::EffectManager - 168 bytes (0xA8), ctor sub_10035A60 (0x10035A60).
// Every offset below is one the constructor writes.

class EffectManager
{
public:
    explicit EffectManager(IDirect3DDevice9* device, bool disableShaderCache);
    ~EffectManager();

    // PE 0x1001A010 / 0x10051870.
    int addRef() { return ::renddx9ref::refInc(m_refCount); }
    int getRef() { return m_refCount; }
    int release();

    void rebuildShaderDefines();   // sub_10033240, EffectManager.cpp:438
    void rebuildDebugDefines();
    void setShowChannel(unsigned int channel);

    // The MetaFx cache at +0x54. See the block after the class bodies for the evidence.
    MetaFx* getMetaFx(const std::string& name);
    // THE name IS taken BY value, and that is read from the epilogue (`retn 20h` = a 28-byte
    // std::string plus the flag dword), not guessed. The callee destroys it.
    MetaFx* loadMetaFx(std::string name, bool flag);

    const std::string& shaderDefines() const { return m_shaderDefines; }

    // The single byte ShaderManager_updateShaderDefines reads.
    bool flag40() const { return m_flag40 != 0; }

    // the in-memory shader-file table at +0x9C. The permutator writes
    // each generated .fx into it under a lowercased name and drops them again afterwards, which is
    // how a generated permutation reaches the D3DX include handler without ever touching disk.
    bool addMemoryFile(const std::string& name, const std::string& contents);
    void removeMemoryFile(const std::string& name);


    // sub_10035900, `retn 4`. The one call the RaShader build makes.
    void* getEffect(const std::string& name);

    // sub_10034F60, `retn 0Ch`. The compile, including the .cfx disk cache.
    void* compileEffect(const std::string& name, int unused, void** effectOut);

    // Compiles source into an ID3DXBuffer containing effect bytecode.
    ID3DXBuffer* compileEffectSource(const char* source, unsigned int sourceLen,
                                     const D3DXMACRO* defines, unsigned long* flags,
                                     ID3DXBuffer** errors);

    // sub_10033DB0, `retn 8`. Reads one effect file whole into an engine-heap, NUL-terminated
    // buffer. Falls back to the in-memory table and then to generating the permutation.
    unsigned int readEffectFile(const std::string& name, unsigned char** bufferOut);

    // sub_10033AA0, `retn 4`. The in-memory table lookup; null on a miss.
    const std::string* findMemoryFile(const std::string& name);

    // sub_100336C0, `retn 0`. Re-parse every cached MetaFx while the memory table is empty.
    void refillMemoryFiles();

    // sub_10033740, `retn 4`. Generate the one permutation whose clean name matches.
    bool generateMissingShader(const std::string& name);

    // sub_10033170, `retn 8`. Write a compiled blob to the .cfx cache, index-XORed.
    bool writeEffectCache(ID3DXBuffer* blob, const std::string& path);
    bool dumpEffectDisassembly(const std::string& filter);   // PE 0x10033860, unreachable in 1.50

    // The include handler needs these three; it runs as a free __stdcall function on m_sub.
    const std::string& debugDefines() const { return m_debugDefines; }
    EffectSubObject*    includeHandler() const { return m_sub; }

    // Resets cached effects without changing the selected debug channel.
    void resetEffects();

    // [CHOSEN, not recovered] Level-load warm-up: builds every generated permutation whose .cfx is
    // missing or older than its source, so the cache is full before play. Windows renderer only.
    void warmShaderCache();
    // [CHOSEN, not recovered] BF2_SHADER_THREADS: builds the effects of the warm-up on threads first (ShaderPrecompile.h).
    // `rest` (BF2_SHADER_FIRST) is built while the game runs.
    void precompileShaders(const std::vector<std::string>& keys, const std::vector<std::string>& rest, WarmupScreen& screen);
    // BF2_SHADER_PACKMAKE: builds the same effects, and those of the ShaderManager, for all terrain qualities, lighting qualities and
    // antialiasing on and off, so that the pack fits every player. Only the shaders are kept.
    void packVariants(const std::vector<std::string>& keys);
    // Paints the loading screen in the middle of the warm-up. Its own effects are then built as in any other frame.
    void showWarmup(WarmupScreen& screen, unsigned int ready, bool compiling);
    // The effects of the warm-up, each once, in the order they are built.
    void warmupEffects(std::vector<std::string>& keys) const;

    // The DeviceLostResetListener subobject at +0x04, and its owner back from it.
    void* deviceLostListener() { return &m_vptr2; }
    static EffectManager* fromDeviceLostListener(void* listener)
    {
        return reinterpret_cast<EffectManager*>(
            static_cast<unsigned char*>(listener) - offsetof(EffectManager, m_vptr2));
    }

    void setFlag40(unsigned char value) { m_flag40 = value; }

    // The eight debug-toggle setters: when the byte changes it is stored and every cached effect is
    // rebuilt (resetEffects, sub_10034210). These and the device-pointer setter are unreachable in 1.50:
    // no code or data references. [INFERRED] names.
    // PE 0x10034330: byte +0x48.
    void setDisableDiffuseMap(unsigned char value) { if (m_disableDiffuseMap != value) { m_disableDiffuseMap = value; resetEffects(); } }
    // PE 0x10034350: byte +0x49.
    void setDisableBumpMap(unsigned char value) { if (m_disableBumpMap != value) { m_disableBumpMap = value; resetEffects(); } }
    // PE 0x10034370: byte +0x4A.
    void setDisableSpecular(unsigned char value) { if (m_disableSpecular != value) { m_disableSpecular = value; resetEffects(); } }
    // PE 0x10034390: byte +0x4B.
    void setDisableSpecularMap(unsigned char value) { if (m_disableSpecularMap != value) { m_disableSpecularMap = value; resetEffects(); } }
    // PE 0x100343B0: byte +0x4C.
    void setDisableLightmap(unsigned char value) { if (m_disableLightmap != value) { m_disableLightmap = value; resetEffects(); } }
    // PE 0x100343D0: byte +0x4D.
    void setEnableWireframe(unsigned char value) { if (m_enableWireframe != value) { m_enableWireframe = value; resetEffects(); } }
    // PE 0x100343F0: byte +0x4E.
    void setDisableVsPs(unsigned char value) { if (m_disableVsPs != value) { m_disableVsPs = value; resetEffects(); } }
    // PE 0x10034410: byte +0x4F.
    void setDisableVsPs20(unsigned char value) { if (m_disableVsPs20 != value) { m_disableVsPs20 = value; resetEffects(); } }
    // PE 0x10033220: stores the device pointer (+0x38) without AddRef.
    void setDevice(IDirect3DDevice9* device) { m_device = device; }

private:
    void clearMetaFx();

    void*            m_vptr;          // +0x00  off_101E1448
    void*            m_vptr2;         // +0x04  off_101E143C - DeviceLostResetListener
    int              m_refCount;      // +0x08  1
    // Most recently requested effect and its lowercase name, updated on hits and misses.
    std::string     m_name;          // +0x0C
    void*            m_lastEffect;    // +0x28
    // +0x2C: THE effect cache, lowered name -> ID3DXEffect. THE comparator IS `_stricmp`, not the
    // case-sensitive ordering the +0x54 cache uses: sub_10036390 (find) and sub_100372D0
    // (operator[]) both push their two c_str()s straight into MSVCR71's `_stricmp`.
    RaEffectCache    m_effectCache;   // +0x2C
    IDirect3DDevice9* m_device;       // +0x38
    // +0x3C is D3DXCreateEffect's pPool. The constructor zeroes it and nothing in the image ever
    // writes it, so every Ra effect is created with a NULL effect pool - which is legal and means
    // no cross-effect parameter sharing.
    void*            m_effectPool;    // +0x3C
    unsigned char    m_flag40;        // +0x40  <- the byte ShaderManager reads
    unsigned char    m_flag41;        // +0x41
    unsigned char    m_pad42[2];
    EffectSubObject* m_sub;           // +0x44

    // Eight debug toggles, in the order rebuildDebugDefines emits them.
    unsigned char    m_disableDiffuseMap;   // +0x48
    unsigned char    m_disableBumpMap;      // +0x49
    unsigned char    m_disableSpecular;     // +0x4A
    unsigned char    m_disableSpecularMap;  // +0x4B
    unsigned char    m_disableLightmap;     // +0x4C
    unsigned char    m_enableWireframe;     // +0x4D
    unsigned char    m_disableVsPs;         // +0x4E
    unsigned char    m_disableVsPs20;       // +0x4F

    unsigned int     m_showChannel;   // +0x50
    RaMetaFxCache    m_metaFxCache;   // +0x54  lowered .mfx name -> MetaFx (strcmp order)
    unsigned char    m_byte60;        // +0x60  GSDisableShaderCache
    unsigned char    m_byte61;        // +0x61
    unsigned char    m_byte62;        // +0x62  ctor: 1
    unsigned char    m_pad63;
    std::string     m_debugDefines;  // +0x64
    std::string     m_shaderDefines; // +0x80
    RaMemoryFileMap  m_memoryFiles;   // +0x9C  lowered generated-file name -> its source
};

namespace {

// [CHOSEN, not recovered] Typed dispatch over PE table 0x101E1448. The named
// deleting entry keeps its single manual slot on both native and MSVC builds.
class EffectManagerPrimaryFace
{
public:
    virtual int addRef() = 0;
    virtual int getRef() = 0;
    virtual int release() = 0;
    virtual void* queryInterface(unsigned int) const = 0;
    virtual void onFileChange(const std::string&, unsigned int) = 0;
    virtual void* destroy(unsigned int) = 0;
};

// PE 0x1001A010.
int RD9_THUNK em_addRef(void* self RD9_THUNK_EDX)
{
    return static_cast<EffectManager*>(self)->addRef();
}
// PE 0x10051870.
int RD9_THUNK em_getRef(void* self RD9_THUNK_EDX)
{
    return static_cast<EffectManager*>(self)->getRef();
}
// PE 0x1001A020.
int RD9_THUNK em_release(void* self RD9_THUNK_EDX)
{
    return static_cast<EffectManager*>(self)->release();
}
// PE 0x10041990.
void* RD9_THUNK em_queryInterface(void* self RD9_THUNK_EDX, unsigned int iid)
{
    return iid == RD9_IID_IBASE || iid == 0x3C7B54FFu ? self : 0;
}
// PE 0x10034450. Neither callback argument is read.
void RD9_THUNK em_onFileChange(void* self RD9_THUNK_EDX,
                              const std::string&, unsigned int)
{
    static_cast<EffectManager*>(self)->resetEffects();
}
// PE 0x10037D90.
void* RD9_THUNK em_destroy(void* self RD9_THUNK_EDX, unsigned int flags)
{
    static_cast<EffectManager*>(self)->~EffectManager();
    if (flags & 1u)
        ::renddx9abi::engineFree(self);
    return self;
}

void* const kEffectManagerPrimaryVtable[6] =
{
    reinterpret_cast<void*>(&em_addRef),
    reinterpret_cast<void*>(&em_getRef),
    reinterpret_cast<void*>(&em_release),
    reinterpret_cast<void*>(&em_queryInterface),
    reinterpret_cast<void*>(&em_onFileChange),
    reinterpret_cast<void*>(&em_destroy)
};

void* effectManagerPrimaryVtable()
{
    return const_cast<void**>(kEffectManagerPrimaryVtable);
}

} // anonymous namespace

// PE 0x10035A60. The shipped constructor reads GSDisableShaderCache itself (settings slot +0x50,
// default false) after the sub-object allocation; createEffectManager's caller reads the same
// setting with the same default and passes it in.
EffectManager::EffectManager(IDirect3DDevice9* device, bool disableShaderCache)
    : m_vptr(effectManagerPrimaryVtable())
    , m_vptr2(effectManagerListenerVtable())
    , m_refCount(1)
    , m_lastEffect(0)
    , m_device(device)
    , m_effectPool(0)
    , m_flag40(0)
    , m_flag41(0)
    , m_sub(0)
    , m_disableDiffuseMap(0)
    , m_disableBumpMap(0)
    , m_disableSpecular(0)
    , m_disableSpecularMap(0)
    , m_disableLightmap(0)
    , m_enableWireframe(0)
    , m_disableVsPs(0)
    , m_disableVsPs20(0)
    , m_showChannel(0)
    , m_byte60(0)
    , m_byte61(0)
    , m_byte62(1)
    , m_pad63(0)
{
    m_pad42[0] = 0;
    m_pad42[1] = 0;

    // The three trees (+0x2C, +0x54, +0x9C) are constructed empty with the members.

    void* const subStorage = ::renddx9abi::engineAlloc(sizeof(EffectSubObject));   // sub_10035A00
    m_sub = subStorage ? new (subStorage) EffectSubObject : 0;

    // The setting the constructor reads. The original stores it into the byte at +0x60.
    m_byte60 = disableShaderCache ? 1 : 0;

    rebuildShaderDefines();
    rebuildDebugDefines();
}


// PE 0x10033040 (listing read). Eight bools and a channel enum, appended to the string at
// +0x64. Self-contained; no caps, no device, no settings.
void EffectManager::rebuildDebugDefines()
{
    m_debugDefines.clear();

    if (m_disableDiffuseMap)  m_debugDefines += "#define DISABLE_DIFFUSEMAP\n";
    if (m_disableBumpMap)     m_debugDefines += "#define DISABLE_BUMPMAP\n";
    if (m_disableSpecular)    m_debugDefines += "#define DISABLE_SPECULAR\n";
    if (m_disableSpecularMap) m_debugDefines += "#define DISABLE_SPECULARMAP\n";
    if (m_disableLightmap)    m_debugDefines += "#define DISABLE_LIGHTMAP\n";
    if (m_enableWireframe)    m_debugDefines += "#define ENABLE_WIREFRAME\n";
    if (m_disableVsPs)        m_debugDefines += "#define DISABLE_VSPS\n";
    if (m_disableVsPs20)      m_debugDefines += "#define DISABLE_VSPS20\n";

    if (m_showChannel)
    {
        m_debugDefines += "#define SHOW_CHANNEL\n";
        // SIX separate `if`s IN THE original, NOT A switch, and the last one returns while the
        // others fall through. Functionally identical because the values are distinct; reproduced
        // as a chain rather than tidied into a switch.
        if (m_showChannel == 1) m_debugDefines += "#define DIFFUSE_CHANNEL\n";
        if (m_showChannel == 2) m_debugDefines += "#define NORMAL_CHANNEL\n";
        if (m_showChannel == 3) m_debugDefines += "#define SPECULAR_CHANNEL\n";
        if (m_showChannel == 4) m_debugDefines += "#define ALPHA_CHANNEL\n";
        if (m_showChannel == 5) m_debugDefines += "#define ENVIRONMENT_CHANNEL\n";
        if (m_showChannel == 6) m_debugDefines += "#define SHADOW_CHANNEL\n";
    }
}


namespace {

// [CHOSEN, not recovered] The two lines of m_shaderDefines that follow a setting of the player and change the shaders.
const char kDefineRaPath[]     = "#define RAPATH ";
const char kDefineAlpha2Mask[] = "#define HASALPHA2MASK ";

std::string raDefineValue(const std::string& defines, const char* define)
{
    const std::string::size_type line = defines.find(define);
    if (line == std::string::npos)
        return std::string();
    const std::string::size_type value = line + ::strlen(define);
    return defines.substr(value, defines.find(' ', value) - value);
}

void raSetDefineValue(std::string& defines, const char* define, const std::string& value)
{
    const std::string::size_type line = defines.find(define);
    if (line != std::string::npos)
        defines.replace(line + ::strlen(define), raDefineValue(defines, define).size(), value);
}

} // anonymous namespace

// EffectManager.cpp:438. complete except the two A2M values.

void EffectManager::rebuildShaderDefines()
{
    RendDX9Base* base = reinterpret_cast<RendDX9Base*>(g_rendererBase);
    char line[128];

    m_shaderDefines = "";

    m_shaderDefines += isNvidia() ? "#define NVIDIA 1\n" : "#define NVIDIA 0\n";
    m_shaderDefines += isAti()    ? "#define ATI 1\n"    : "#define ATI 0\n";

    // A shader-model level requires support from both vertex and pixel shaders.
    m_shaderDefines += (deviceCapsPixelShaderMajor() < 3 || deviceCapsVertexShaderMajor() < 3)
        ? "#define SM30 0\n" : "#define SM30 1\n";
    m_shaderDefines += (deviceCapsPixelShaderMajor() < 2 || deviceCapsVertexShaderMajor() < 2)
        ? "#define SM20 0\n" : "#define SM20 1\n";

    // base[435] - byte 1740, the same field updateShaderDefines prints as rapath.
#if defined(_M_IX86)
    const unsigned int raPath =
        base ? *reinterpret_cast<const unsigned int*>(reinterpret_cast<const unsigned char*>(base) + 1740) : 0u;
#else
    // [CHOSEN, not recovered] (issue #7) The x64 Renderer is native, so the field (+0x6CC) is read
    // through its accessor, which needs the published Renderer. The first rebuild runs inside the
    // base construction (constructD3DHalf), before `g_Renderer = this`, when the Renderer
    // constructor has already zeroed the field - 0 is what the read would find there.
    const unsigned int raPath = (base && g_Renderer) ? rendererRaPath() : 0u;
#endif
    ::sprintf_s(line, "#define RAPATH %i \n", raPath);          // kDefineRaPath
    m_shaderDefines += line;

    // base[1302] gates it alongside the multisample check - see hasAlpha2Mask in ShaderManager.cpp.
    bool a2m = false;
    if (base)
    {
        // Unlike the shared probe, this test reads the first type unsigned (any non-zero type).
        const bool multisampleOk =
            !base->multiSamples.empty() ? (base->multiSamples[0].type > 0) : false;
        a2m = (base->forceMultisample                                  // base[1300]
               || (!base->disableMultisample && multisampleOk))        // base[1301]
              && base->hasAlphaToCoverage;                             // base[1302]
    }
    ::sprintf_s(line, "#define HASALPHA2MASK %i \n", a2m ? 1 : 0);          // kDefineAlpha2Mask
    m_shaderDefines += line;

    // "AdaptiveTess_Y" is nvidia's documented alpha-to-coverage trigger - a magic FOURCC written
    // into a render state. On anything else the define falls back to PointSize, which is the same
    // trick played through a different state.
    m_shaderDefines += isNvidia() ? "#define Alpha2Mask AdaptiveTess_Y \n"
                                  : "#define Alpha2Mask PointSize \n";

    // the shared transparency-AA codes, see transparencyAACode above.
    ::sprintf_s(line, "#define A2MEnable 0x%X \n", transparencyAACode(g_transparencyAAOn));
    m_shaderDefines += line;
    ::sprintf_s(line, "#define A2MDisable 0x%X \n", transparencyAACode(g_transparencyAAOff));
    m_shaderDefines += line;

    // base->vslot+0x74 is `return this + 1016` - the VideoOptions inside the base object - and
    // VideoOptions' vslot+0x04 is `return this[index + 10]`. Index 7 is the texture filter quality.
    unsigned int filterQuality = 0;
    if (base)
    {
        filterQuality = static_cast<unsigned int>(base->videoOptions.quality[7]);   // this[7 + 10]
    }

    std::string stmNormMip("#define FILTER_STM_NORM_MIP LINEAR \n");
    std::string bmNormMip ("#define FILTER_BM_NORM_MIP LINEAR \n");

    switch (filterQuality)
    {
    case 1:
        stmNormMip = "#define FILTER_STM_NORM_MIP POINT \n";
        // falls into case 2 - the original jumps into the middle of it
    case 2:
        bmNormMip = "#define FILTER_BM_NORM_MIP POINT \n";
        m_shaderDefines += "#define FILTER_STM_DIFF_MIN LINEAR \n";
        m_shaderDefines += "#define FILTER_STM_DIFF_MAG LINEAR \n";
        m_shaderDefines += "#define FILTER_BM_DIFF_MIN LINEAR \n";
        m_shaderDefines += "#define FILTER_BM_DIFF_MAG LINEAR \n";
        break;

    case 3:
    {
        // Bundled and static meshes use anisotropy limits of four and two respectively.
        unsigned int anisoBm  = maxAnisotropy(); if (anisoBm  >= 4) anisoBm  = 4;
        unsigned int anisoStm = maxAnisotropy(); if (anisoStm >= 2) anisoStm = 2;

        const char* minF = minAniso() ? "ANISOTROPIC" : "LINEAR";
        const char* magF = magAniso() ? "ANISOTROPIC" : "LINEAR";

        ::sprintf_s(line, "#define FILTER_STM_DIFF_MIN %s \n", minF);          m_shaderDefines += line;
        ::sprintf_s(line, "#define FILTER_STM_DIFF_MAG %s \n", magF);          m_shaderDefines += line;
        ::sprintf_s(line, "#define FILTER_STM_DIFF_MAX_ANISOTROPY %i\n", anisoStm); m_shaderDefines += line;
        ::sprintf_s(line, "#define FILTER_BM_DIFF_MIN %s \n", minF);           m_shaderDefines += line;
        ::sprintf_s(line, "#define FILTER_BM_DIFF_MAG %s \n", magF);           m_shaderDefines += line;
        ::sprintf_s(line, "#define FILTER_BM_DIFF_MAX_ANISOTROPY %i\n", anisoBm);   m_shaderDefines += line;
        break;
    }

    default:
        // EffectManager.cpp:438. AND IT does NOT return - the two NORM_MIP lines below are still
        // appended, with their linear defaults. Same shape as BF2Render.cpp:761's "aborting."
        ::renddx9abi::logf("EffectManager.cpp:438 Undefined texture filter quality. (got %u; "
                           "VideoOptions is not initialised on any written path, so this is "
                           "expected here rather than a bad setting)", filterQuality);
        break;
    }

    m_shaderDefines += stmNormMip;
    m_shaderDefines += bmNormMip;
}

namespace {

// PE +0x14 removes all listener registrations; +0x18 removes one named registration.
// MSVC reverses same-name virtual overloads, so declare the named overload first.
#if defined(_MSC_VER)
class IFileChangeManagerPe : public IBase
{
public:
    virtual renddx9abi::HostString addListener(IBase* listener,
                                               const renddx9abi::HostString& name,
                                               unsigned int userData) = 0; // +0x10
    virtual bool removeListener(IBase* listener,
                                const renddx9abi::HostString& name) = 0; // +0x18
    virtual bool removeListener(IBase* listener) = 0; // +0x14
};
#endif

} // anonymous namespace

namespace {

EffectSubObject* includeFromListener(void* listener)
{
    return reinterpret_cast<EffectSubObject*>(static_cast<unsigned char*>(listener)
        - offsetof(EffectSubObject, vptr2));
}

// PE 0x100359A0
EffectSubObject::~EffectSubObject()
{
    vptr = raIncludeVtable();
    vptr2 = raIncludeListenerVtable();
#if !defined(_MSC_VER)
    // [CHOSEN, not recovered] Use the native provider's overload ordering.
    static_cast<io::IFileChangeManager*>(static_cast<void*>(::dice::hfe::fileChangeManager))
        ->removeListener(reinterpret_cast<io::IFileChangeListener*>(&vptr2));
#else
    static_cast<IFileChangeManagerPe*>(static_cast<void*>(::dice::hfe::fileChangeManager))
        ->removeListener(reinterpret_cast<IBase*>(&vptr2));
#endif
}

// PE 0x1000CB20; the listener is the secondary face, with the count at its +4.
int RD9_THUNK includeListenerAddRef(void* listener RD9_THUNK_EDX)
{
    return ::renddx9ref::refInc(includeFromListener(listener)->refCount);
}

// PE 0x101A9A10
int RD9_THUNK includeListenerGetRef(void* listener RD9_THUNK_EDX)
{
    return includeFromListener(listener)->refCount;
}

// PE 0x10037D60
int RD9_THUNK includeListenerRelease(void* listener RD9_THUNK_EDX)
{
    EffectSubObject* const sub = includeFromListener(listener);
    const int remaining = ::renddx9ref::refDec(sub->refCount);
    if (!remaining && sub)
    {
        sub->~EffectSubObject();
        ::renddx9abi::engineFree(sub);
    }
    return remaining;
}

// PE 0x10037420; IBase deliberately answers the include face, not this listener face.
void* RD9_THUNK includeListenerQuery(void* listener RD9_THUNK_EDX, unsigned int iid)
{
    EffectSubObject* const sub = includeFromListener(listener);
    if (iid == RD9_IID_IBASE) return sub;
    if (iid == 0x3C7B54FFu) return sub ? listener : 0; // IID_IFileChangeListener, dword_10208E10
    return 0;
}

// PE 0x10037D30; neither callback argument nor the receiver is read.
void RD9_THUNK includeListenerChanged(void* /*listener*/ RD9_THUNK_EDX,
                                     const std::string& /*name*/, unsigned int /*userData*/)
{
    static_cast<EffectManager*>(g_effectManager)->resetEffects();
}

void* const kRaIncludeListenerVtable[5] =
{
    reinterpret_cast<void*>(&includeListenerAddRef),
    reinterpret_cast<void*>(&includeListenerGetRef),
    reinterpret_cast<void*>(&includeListenerRelease),
    reinterpret_cast<void*>(&includeListenerQuery),
    reinterpret_cast<void*>(&includeListenerChanged)
};

void* raIncludeListenerVtable()
{
    return const_cast<void**>(kRaIncludeListenerVtable);
}

} // anonymous namespace

// PE 0x1001A020.
int EffectManager::release()
{
    const int remaining = ::renddx9ref::refDec(m_refCount);
    if (!remaining)
        reinterpret_cast<EffectManagerPrimaryFace*>(this)->destroy(1);
    return remaining;
}

// PE 0x10034170. MetaFx cache ownership uses direct destruction, not release().
void EffectManager::clearMetaFx()
{
    for (const auto& item : m_metaFxCache)
    {
        MetaFx* const meta = item.second;
        if (meta)
        {
            meta->~MetaFx();
            ::renddx9abi::engineFree(meta);
        }
    }
    m_metaFxCache.clear();
}

// PE 0x10035BC0.
EffectManager::~EffectManager()
{
#if defined(_WIN32) && defined(BF2_GFX_DX11)
    ShaderPrecompile::restStop();
#endif
    m_vptr = effectManagerPrimaryVtable();
    m_vptr2 = effectManagerListenerVtable();
#if !defined(_MSC_VER)
    static_cast<io::IFileChangeManager*>(static_cast<void*>(::dice::hfe::fileChangeManager))
        ->removeListener(reinterpret_cast<io::IFileChangeListener*>(this));
#else
    static_cast<IFileChangeManagerPe*>(static_cast<void*>(::dice::hfe::fileChangeManager))
        ->removeListener(reinterpret_cast<IBase*>(this));
#endif
    if (m_sub)
    {
        m_sub->~EffectSubObject();
        ::renddx9abi::engineFree(m_sub);
    }
    ::dice::hfe::geom::enhancedTexturesForgetRa();   // [CHOSEN, not recovered] dx12-enhanced: before the first Release
    for (auto& item : m_effectCache)
    {
        static_cast<ID3DXEffect*>(item.second)->Release();
        item.second = 0;
    }
    clearMetaFx();
    // Native members then unwind memory files, define strings, caches and name.
}

// The reset is deliberately broad: shader/debug define strings, every material
// queue's compiled effect, every cached Effect wrapper/watch, and the secondary string cache.
void EffectManager::resetEffects()
{
    rebuildDebugDefines();
    rebuildShaderDefines();
    renderQueuesResetEffects();
    ::dice::hfe::geom::enhancedTexturesForgetRa();   // [CHOSEN, not recovered] dx12-enhanced: before the first Release

    for (RaEffectCache::iterator node = m_effectCache.begin(); node != m_effectCache.end(); ++node)
    {
        if (node->second)
        {
            static_cast<ID3DXEffect*>(node->second)->Release();
            node->second = 0;
        }

        const renddx9abi::HostString hostKey = renddx9abi::makeHostString(node->first);
#if !defined(_MSC_VER)
        // [CHOSEN, not recovered] Use the provider's typed native interface.
        static_cast<io::IFileChangeManager*>(static_cast<void*>(::dice::hfe::fileChangeManager))
            ->removeListener(reinterpret_cast<io::IFileChangeListener*>(this), hostKey);
#else
        static_cast<IFileChangeManagerPe*>(
            static_cast<void*>(::dice::hfe::fileChangeManager))->removeListener(
                reinterpret_cast<IBase*>(this), hostKey);
#endif
    }

    // sub_100369E0 over the cache's nodes, then the head relinked.
    m_effectCache.clear();

#if defined(_WIN32)
    // [CHOSEN, not recovered] A reset (device loss, level shader reload) gives failed effects one
    // new attempt; the family/profile hints are about the compilers, not the device, and stay.
    {
        d3dxcompile::FailState& state = d3dxcompile::failState();
        if (!state.dead.empty())
        {
            ::renddx9abi::logf("[SHADERFAIL] effect reset: %u dead effect(s) forgotten, %u profile hint(s) kept",
                               static_cast<unsigned int>(state.dead.size()),
                               static_cast<unsigned int>(state.legacyFirst.size()));
            state.dead.clear();
        }
    }
#endif

    // sub_10036A80 over the memory files: each node's mapped string, then its key string.
    m_memoryFiles.clear();
}

namespace {


// Device loss rebuilds defines and drops compiled effects/watches; reset does nothing.
// Subsequent draws compile effects again, using valid disk caches when available.

void RD9_THUNK em_onDeviceLost(void* listener RD9_THUNK_EDX)
{
    EffectManager::fromDeviceLostListener(listener)->resetEffects();
}

void RD9_THUNK em_listenerNullsub(void* RD9_THUNK_EDX)
{
    // 0x10037D40 - `ret`, empty in the original too.
}

void* const kEffectManagerListenerVtable[3] =
{
    reinterpret_cast<void*>(&em_onDeviceLost),      // +0x00
    reinterpret_cast<void*>(&em_listenerNullsub),   // +0x04
    reinterpret_cast<void*>(&em_listenerNullsub),   // +0x08
};

void* effectManagerListenerVtable()
{
    return const_cast<void**>(kEffectManagerListenerVtable);
}

} // anonymous namespace

// PE 0x10034430.
void EffectManager::setShowChannel(unsigned int channel)
{
    if (m_showChannel != channel)
    {
        m_showChannel = channel;
        resetEffects();
    }
}


// The MetaFx cache at +0x54: lowered .mfx name -> MetaFx, case-sensitive (strcmp) order.


namespace {


// Compatibility FileInfo needs a live VC7.1 string and the full 64-byte output record,
// even though this path only consumes getFileInfo's Boolean result.


bool fileManagerGetFileInfo(const std::string& path)
{
    // [CHOSEN, not recovered] Permit loading before the host publishes FileManager.
    if (!::dice::hfe::fileManager)
        return false;

    const renddx9abi::HostString hostPath = renddx9abi::makeHostString(shaderset::resolve(path));    // [CHOSEN, not recovered] ShaderSet.h

    ::dice::hfe::io::FileInfo info;
    return ::dice::hfe::fileManager->getFileInfo(hostPath, info);
}


// Prefixes unqualified shader paths; a null renderer selects xpack.
// [CHOSEN, not recovered] Scratch strings are local rather than shared static storage.

void applyModPrefix(std::string& path)
{
    if (::strstr(path.c_str(), "mods/"))
        return;

    bool xpack = true;                 // the shipped default when g_Renderer is null
    if (g_Renderer)
    {
        xpack = static_cast<IRenderer*>(g_Renderer)->isExpansionPack();
    }

    std::string prefixed(xpack ? "mods/xpack/" : "mods/bf2/");
    prefixed += path;
    path = prefixed;
}

} // anonymous namespace


// Returns a cached MetaFx by lower-case key, loading with the original name on a miss.
// PE 0x10033D40 (listing read).
MetaFx* EffectManager::getMetaFx(const std::string& name)
{
    // sub_10074E80 is `std::string toLower(const std::string&)` - a copy, then the in-place
    // lowercase at sub_10074D10 that this tree already carries as pathToLower.
    std::string key(name);
    pathToLower(key);

    // sub_10036410 is std::map::find: a lower_bound (sub_101C0AD0) and then "is the probe less
    // than what we landed on", which selects between the node and end(). Its caller compares the
    // result against *(this + 0x58) - the head - so a miss is end().
    const RaMetaFxCache::const_iterator node = m_metaFxCache.find(key);
    if (node != m_metaFxCache.end())
        return node->second;

    // Requires the render-queue table published by initializeD3DSubsystems: its +0xB4 byte.
    const unsigned char flag = static_cast<const RaShaderTable*>(g_renderQueues)->byteB4;

    return loadMetaFx(name, flag != 0);
}


// Constructs and caches a MetaFx; returns null if it is already cached.
// Use getMetaFx to retrieve existing entries. Diagnostics use the resolved path.
// PE 0x10033B10 (listing read).
MetaFx* EffectManager::loadMetaFx(std::string name, bool flag)
{
    {
        // The re-check, on the same lowered key and the same map as getMetaFx.
        std::string key(name);
        pathToLower(key);
        if (m_metaFxCache.find(key) != m_metaFxCache.end())
            return 0;                       // null, NOT the cached MetaFx - see above
    }

    // THE fixup IS guarded ON g_Renderer BY THE caller even though sub_10029D00 handles a null
    // g_Renderer itself. Both tests are shipped; both are kept.
    std::string path(name);
    if (g_Renderer)
        applyModPrefix(path);

    if (!fileManagerGetFileInfo(path))      // FileManager vslot +0x38
    {
        ::renddx9abi::logf("EffectManager.cpp:483: Can't find metaShader file: %s", path.c_str());
        return 0;
    }

    MetaFx* metaFx = 0;

    // sub_1005F320(0xC0) in the image; see metaFxObjectSize's note on why the literal is not used.
    void* const storage = ::renddx9abi::engineAlloc(metaFxObjectSize());
    if (storage)
    {
        // Derive extension before stem from the resolved path.
        std::string extension;
        extension = extractFileExt(path);                   // sub_10075180 -> sub_10075580
        std::string stem;
        pathStripExtension(stem, path);                      // sub_100753D0 -> sub_10075A50

        // AND THE boolean IS inverted ON THE WAY IN. 0x10033C4E is `cmp [ebp+arg_1C], 0` -
        // a byte compare - followed by `setz al`, so the constructor receives the negation of the
        // byte getMetaFx read out of the render-queue table.
        metaFx = metaFxConstruct(storage, stem, extension, !flag);
    }
    // NO free() ON THE failure ARM, because there is no failure arm: a null allocation skips the
    // constructor entirely (0x10033C4C) and the two strings are never built, which is what the
    // `ebx = 3` / `ebx = var_4` destructor-flag bookkeeping at 0x10033C5B and 0x10033C7E encodes.

    if (metaFx)
    {
        // sub_10074E80 a second time - the first lowered key was destroyed with the re-check.
        std::string key(name);
        pathToLower(key);

        // sub_100367F0 - std::map::insert(value_type(key, metaFx)). The pair is assembled on the
        // stack at 0x10033CB5 (the string) and 0x10033CC1 (the pointer 28 bytes later), copied
        // once more at 0x10033CD4, and handed over by reference. The key cannot already be present
        // here: the re-check above returned on a hit.
        m_metaFxCache.insert(std::make_pair(key, metaFx));

        metaFxParse(metaFx);
    }

    return metaFx;
}

// dword_1023D954 in the shipped image.
void* g_effectManager = 0;

bool createEffectManager(IDirect3DDevice9* device, bool disableShaderCache)
{
    EffectManager* em = new EffectManager(device, disableShaderCache);
    g_effectManager = em;

    ::renddx9abi::logf("EffectManager: built at 0x%08X, %u bytes of shader defines",
                       ::renddx9abi::addr(em), em->shaderDefines().size());
    return true;
}

// the expression initializeD3DSubsystems registers at 0x1000B3DD..0x1000B3FB:
// `dword_1023D954 ? dword_1023D954 + 4 : 0`. The null arm is shipped - it registers a null listener.
void* effectManagerDeviceLostListener()
{
    return g_effectManager ? static_cast<EffectManager*>(g_effectManager)->deviceLostListener() : 0;
}

// [CHOSEN, not recovered] Owner-TU seam for PE 0x1000AE7D..0x1000AE8E.
// The caller removes the listener first; retain the primary deleting-slot dispatch.
void destroyEffectManager()
{
    if (g_effectManager)
        static_cast<EffectManagerPrimaryFace*>(g_effectManager)->destroy(1u);
}

// The +0x40 byte (the _FORCE_1_4_SHADERS_ input) for ShaderManager.cpp and RaShaderPermutator.cpp,
// and its writer for VideoOptions' shader-path change. Unguarded, as the shipped readers are.
unsigned char effectManagerFlag40()
{
    return static_cast<EffectManager*>(g_effectManager)->flag40() ? 1u : 0u;
}

void effectManagerSetFlag40(unsigned char value)
{
    static_cast<EffectManager*>(g_effectManager)->setFlag40(value);
}

} // namespace Ra

void effectManagerSetShowChannel(unsigned int channel)
{
    // PE sub_10034430 dereferences the singleton without a guard.
    static_cast<Ra::EffectManager*>(Ra::g_effectManager)->setShowChannel(channel);
}

// sub_10033240 for VideoOptions' resolution change (sub_1000F8D0, its last call:
// 0x1000FB54 `mov ecx, dword_1023D954` / 0x1000FB5A `call sub_10033240`). Unguarded, as that call
// site is. It runs right after the two probes, so the A2M defines pick up what they just found.
void effectManagerRebuildShaderDefines()
{
    static_cast<Ra::EffectManager*>(Ra::g_effectManager)->rebuildShaderDefines();
}

// The seam StaticMeshStateManager::initTechniques (Code/BF2/Geom/StaticMeshTemplate.cpp, the
// RW-124 frontier) needs. Its declaration belongs beside effectManagerSetShowChannel in
// RendDX9Base.h and is deliberately NOT added there this sitting, because another agent owns that
// header right now; whoever unblocks the Geom side adds the one line.

// unguarded ON purpose. Both shipped call sites - 0x10115D08 and load
// dword_1023D954 straight into ecx and call, with no null test.
Ra::MetaFx* effectManagerGetMetaFx(const std::string& name)
{
    return static_cast<Ra::EffectManager*>(Ra::g_effectManager)->getMetaFx(name);
}


// Returns the compiled ID3DXEffect for path, or null. Requires the effect-manager singleton.

void* effectManagerGetEffect(const std::string& path)
{
    return static_cast<Ra::EffectManager*>(Ra::g_effectManager)->getEffect(path);
}


// In-memory generated shader files: a string -> string map at +0x9C (72-byte nodes in the image).
// Names compare case-insensitively and are also lowercased.

namespace Ra {


// Inserts a lowercase name without replacing duplicates; always returns true.

// PE 0x10034080.
bool EffectManager::addMemoryFile(const std::string& name, const std::string& contents)
{
    std::string lowered(name);
    pathToLower(lowered);

    // std::map::insert semantics: an existing equivalent key wins and nothing is stored.
    m_memoryFiles.insert(std::make_pair(lowered, contents));
    return true;                                      // shipped: the result is a constant true
}


// 0x10034460, 79 B, `retn 4`. `erase(lower_bound(k), upper_bound(k))` - and note the shipped order:
// upper_bound is computed first (0x10034481) and lower_bound second (0x1003448B), which is
// equal_range evaluated backwards. Preserved, because both descents read the same tree and the
// order is observable if either ever faulted.

// PE 0x10034460.
void EffectManager::removeMemoryFile(const std::string& name)
{
    std::string lowered(name);
    pathToLower(lowered);                          // sub_10074E80's lowering half

    const RaMemoryFileMap::iterator last  = m_memoryFiles.upper_bound(lowered);   // sub_10035FD0, first
    const RaMemoryFileMap::iterator first = m_memoryFiles.lower_bound(lowered);   // sub_10035E40, second
    m_memoryFiles.erase(first, last);
}


// Ra effects use virtual include files, a per-adapter compiled cache and a shader-model
// search. Their include resolver also maintains the fully expanded source text.


namespace {


// FileManager vslot +0x38 again, but this time the record is read: the size and the last-write
// filetime, which is what the .cfx freshness test compares. The 64-byte PE record is the one the
// block above fileManagerGetFileInfo describes; the native flavour has the typed io::FileInfo, and
// the two are NOT the same layout, which is why this is written once, here, with the split.

struct RaFileInfo
{
    unsigned int size;
    unsigned int writeTimeLow;
    unsigned int writeTimeHigh;
};

bool raGetFileInfo(const std::string& path, RaFileInfo& out)
{
    out.size = 0;
    out.writeTimeLow = 0;
    out.writeTimeHigh = 0;

    // [CHOSEN, not recovered] Permit loading before the host publishes FileManager.
    if (!::dice::hfe::fileManager)
        return false;

    const renddx9abi::HostString hostPath = renddx9abi::makeHostString(shaderset::resolve(path));    // [CHOSEN, not recovered] ShaderSet.h

    ::dice::hfe::io::FileInfo info;
    if (!::dice::hfe::fileManager->getFileInfo(hostPath, info))
        return false;
    out.size          = info.size;
    out.writeTimeLow  = info.lastWriteTimeLow;
    out.writeTimeHigh = info.lastWriteTimeHigh;
    return true;
}

// FileManager vslot +0x18. The read pair is (2, 0) and the write pair is (0, 2), both read off
// their call sites: 0x1003528C pushes 0,0,2,path and 0x1003317F pushes 0,2,0,path.
renddx9abi::HostStream* raOpen(const std::string& path, int mode, int access)
{
    if (!::dice::hfe::fileManager)
        return 0;
    // [CHOSEN, not recovered] A shader is read from the set of the map when that has the file (ShaderSet.h).
    const renddx9abi::HostString hostPath = renddx9abi::makeHostString(mode == 2 ? shaderset::resolve(path) : path);
    return ::dice::hfe::fileManager->open(hostPath,
                                          static_cast<renddx9abi::HostFileMode>(mode),
                                          static_cast<renddx9abi::HostFileAccess>(access), 0);
}

#if defined(_WIN32)
// [CHOSEN, not recovered] Key of the failure memory (D3dxCompile.h, failState().dead). The level-load warm-up names an effect
// "mods/bf2/shaders/x.fx", a draw asks for "shaders/x.fx". One effect must have one key, or an effect that no profile builds is
// held back in the warm-up and then tried again in play (seen 24.12: 18 effects, 10 attempts each, about 17 minutes in play).
// The mod folder is the one that compileEffect uses for a name without one.
std::string raDeadKey(const std::string& key)
{
    if (key.compare(0, 5, "mods/") == 0)
        return key;
    const bool expansion = g_Renderer && static_cast<IRenderer*>(g_Renderer)->isExpansionPack();
    return std::string(expansion ? "mods/xpack/" : "mods/bf2/") + key;
}
#endif

// Returns the basename without its final extension, accepting either path separator.
void raCacheStem(std::string& out, const std::string& in)
{
    std::string t(in.c_str(), in.size());
    const std::string::size_type back = t.rfind('\\');
    const std::string::size_type fwd  = t.rfind('/');
    std::string::size_type cut = back;
    if (fwd != std::string::npos && (cut == std::string::npos || fwd > cut))
        cut = fwd;
    if (cut != std::string::npos)
        t = t.substr(cut + 1);
    const std::string::size_type dot = t.rfind('.');
    if (dot != std::string::npos)
        t = t.substr(0, dot);
    out = t.c_str();
}

// Generates the first permutation whose cleaned name matches wanted; returns false on a miss.
// PE 0x1003DD70.
bool raGenerateShaderByCleanName(MetaFx* fx, const std::string& wanted)
{
    std::string clean;
    clean.reserve(256);
    const MetaFxStringArray& names = fx->getGeneratedNames();
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        clean = cleanPermutationName(names[i]);   // PE 0x1003C440
        if (clean == wanted)
        {
            fx->generateShader(names[i]);
            return true;
        }
    }
    return false;
}

} // anonymous namespace


// Regenerates cached in-memory shaders only when the memory store is empty.
// The mode test assumes every MetaFx was constructed by loadMetaFx with the queue flag;
// a second producer requires reading each object's own mode instead.

void EffectManager::refillMemoryFiles()
{
    if (!m_memoryFiles.empty())
        return;

    const bool writeGeneratedFiles =
        static_cast<const RaShaderTable*>(g_renderQueues)->byteB4 == 0;   // the table's +0xB4

    for (RaMetaFxCache::const_iterator node = m_metaFxCache.begin();
         node != m_metaFxCache.end(); ++node)
    {
        MetaFx* const fx = node->second;
        if (!fx)
            continue;
        if (!writeGeneratedFiles)
            metaFxParse(fx);
    }
}


// sub_10033AA0, 0x10033AA0, 101 B, `retn 4`. The in-memory shader-file lookup.

//     refillMemoryFiles();
//     it = m_memoryFiles.find(toLower(name));
//     return it == end() ? 0 : &it->second;

// Refreshes memory files before looking up the lowercase name.

const std::string* EffectManager::findMemoryFile(const std::string& name)
{
    refillMemoryFiles();

    std::string key(name);
    pathToLower(key);

    // sub_10036470 - the map's find, the same `_stricmp` lower_bound shape as sub_10036390.
    const RaMemoryFileMap::const_iterator node = m_memoryFiles.find(key);
    if (node == m_memoryFiles.end())
        return 0;
    return &node->second;
}


// Generates a missing shader from the first matching MetaFx name.
// The suffix starts at prefix length even when the substring match was not at offset zero.

bool EffectManager::generateMissingShader(const std::string& name)
{
    std::string stripped;
    pathStripExtension(stripped, name);
    std::string wanted(stripped);
    pathToLower(wanted);                                      // the sub_10074E80 half

    for (RaMetaFxCache::const_iterator node = m_metaFxCache.begin();
         node != m_metaFxCache.end(); ++node)
    {
        std::string prefix;
        pathStripExtension(prefix, node->first);

        const std::string haystack(wanted.c_str(), wanted.size());
        if (haystack.find(prefix.c_str(), 0, prefix.size()) == std::string::npos)
            continue;

        const std::string tail(wanted.c_str() + prefix.size());
        MetaFx* const fx = node->second;
        raGenerateShaderByCleanName(fx, tail);
        return true;
    }
    return false;
}


// Reads a NUL-terminated effect source into engine-allocated bufferOut and returns its size.
// Tries disk, generated memory files, then on-demand generation. Returns zero on failure;
// buffers allocated before a read/open failure are retained.

unsigned int EffectManager::readEffectFile(const std::string& name, unsigned char** bufferOut)
{
    std::string path(name);
    if (::bf2gfx11::active())
    {
        // [CHOSEN, not recovered] dx12-enhanced: the leaf shader is also loaded as a file of its own ("shaders/rashaderleaf.fx"). On an expansion map that name
        // means the xpack file, a different shader, so the table is asked with the xpack spelling there. No such file in a tier zip = stock path.
        std::string asked(name);
        if (g_Renderer && static_cast<IRenderer*>(g_Renderer)->isExpansionPack())
            asked.insert(0, "mods/xpack/");
        std::string candidate;
        if (::dice::hfe::geom::enhancedShaderCandidate(asked, candidate))
        {
            if (g_Renderer)
                applyModPrefix(candidate);
            const bool found = ::dice::hfe::geom::enhancedFileExists(candidate);
            ::dice::hfe::geom::enhancedLogRedirect("ra file", asked, candidate, found);
            if (found)
                path = candidate;
        }
    }
    if (g_Renderer)
        applyModPrefix(path);

    RaFileInfo info;
    if (raGetFileInfo(path, info))                            // FileManager +0x38
    {
        *bufferOut = static_cast<unsigned char*>(::renddx9abi::engineAlloc(info.size + 1));

        renddx9abi::HostStream* const file = raOpen(path, 2, 0);   // FileManager +0x18
        if (!file)
        {
            ::renddx9abi::logf("EffectManager.cpp:884: Can't open effect file: %s", path.c_str());
            return 0;
        }

        // THE `*bufferOut ?` test IS ours. sub_1005F340's answer is used unchecked at
        // a failed allocation there hands the host FileManager a null destination.
        const unsigned int read = *bufferOut ? file->read(*bufferOut, info.size) : 0;
        file->release();

        if (read != info.size)
        {
            ::renddx9abi::logf("EffectManager.cpp:892: Can't read whole file: %s", path.c_str());
            return 0;
        }

        (*bufferOut)[read] = 0;
        return read;
    }

    const std::string* const stored = findMemoryFile(path);
    if (stored)
    {
        // An effect source; its size fits the shipped 32-bit count.
        const unsigned int size = static_cast<unsigned int>(stored->size());
        *bufferOut = static_cast<unsigned char*>(::renddx9abi::engineAlloc(size + 1));
        if (*bufferOut)
            ::strcpy(reinterpret_cast<char*>(*bufferOut), stored->c_str());
        return size;
    }

    // [CHOSEN, not recovered] The answer is also true when nothing was made for this path, and the shipped code then calls itself until the stack is
    // full. Such an effect is now a missing one.
    if (generateMissingShader(name) && (raGetFileInfo(path, info) || findMemoryFile(path)))
        return readEffectFile(name, bufferOut);               // the shipped recursion

    ::renddx9abi::logf("EffectManager.cpp:871: Can't find effect file: %s Loading Filename:%s",
                       name.c_str(), path.c_str());
    return 0;
}


// PE 0x10033860 (listing read). Unreachable in 1.50: no code or data references. For every cached
// effect whose name contains `filter` (case-insensitive) it disassembles the effect with colour code
// and writes the text to "<name without extension>_dis.htm" through the file manager. Always returns
// true. Retail continues into the write after an open failure, dereferencing the null stream and the
// buffer it has just released; that continuation is omitted here and the effect is skipped.
bool EffectManager::dumpEffectDisassembly(const std::string& filter)
{
#if defined(_WIN32)
    for (RaEffectCache::iterator node = m_effectCache.begin(); node != m_effectCache.end(); ++node)
    {
        // PE 0x10075110: both names lowered, then std::string::find on the pair.
        std::string loweredName(node->first.c_str());
        std::string loweredFilter(filter.c_str());
        pathToLower(loweredName);
        pathToLower(loweredFilter);
        if (loweredName.find(loweredFilter.c_str(), 0, loweredFilter.size()) == std::string::npos)
            continue;

        ID3DXBuffer* buffer = 0;
        const long hr = D3DXDisassembleEffect(static_cast<ID3DXEffect*>(node->second), TRUE, &buffer);
        if (hr != 0)
        {
            ::renddx9abi::logf("Ra/EffectManager.cpp:1469 Failed to disasm. %s",
                               DXGetErrorDescription9A(hr));
            continue;
        }

        std::string stem;
        pathStripExtension(stem, node->first);
        std::string path(stem);
        path += "_dis.htm";
        renddx9abi::HostStream* const file = raOpen(path, 0, 2);   // FileManager +0x18, the write pair
        if (!file)
        {
            buffer->Release();
            ::renddx9abi::logf("Ra/EffectManager.cpp:1478 Failed to open disasm file.");
            continue;
        }

        file->write(buffer->GetBufferPointer(), buffer->GetBufferSize());   // stream +0x14
        file->release();
        buffer->Release();
    }
    return true;
#else
    // [CHOSEN, not recovered] The native D3DX backend has no effect disassembler; report and refuse.
    (void)filter;
    ::fprintf(stderr, "[CHOSEN, not recovered] dice::hfe::dx9rend::Ra::EffectManager::dumpEffectDisassembly: "
                      "no effect disassembler on this port\n");
    ::fflush(stderr);
    return false;
#endif
}

// Writes a binary compiled-effect cache with each byte XORed by its index.
// Returns false if the output cannot be opened; individual writes are unchecked.
// [CHOSEN, not recovered] The bytes are written behind a header, see EffectCacheFile.h.

bool EffectManager::writeEffectCache(ID3DXBuffer* blob, const std::string& path)
{
    return writeEffectCacheFile(path, blob->GetBufferPointer(), blob->GetBufferSize());
}

// The two seams Ra/RaShaderPermutator.cpp calls. The shipped bodies are methods on the
// EffectManager; the permutator reaches them through the singleton, exactly as its own call sites
// do (`mov ecx, dword_1023D954`). Unguarded, as those call sites are.
bool effectManagerAddMemoryFile(const std::string& name, const std::string& contents)
{
    return static_cast<EffectManager*>(g_effectManager)->addMemoryFile(name, contents);
}

// sub_10034210 - published for Renderer::handleLevelPreLoad, which calls it directly one
// statement before the load pass (which calls it again; both are shipped).
void effectManagerResetEffects()
{
    static_cast<EffectManager*>(g_effectManager)->resetEffects();
}

void effectManagerRemoveMemoryFile(const std::string& name)
{
    static_cast<EffectManager*>(g_effectManager)->removeMemoryFile(name);
}

// byte_1023D950 - set to 1 the first time a compile produces a usable technique (PE 0x100357B9).
// The same retail byte is read and written by SwiffRender's getFlag/setFlag slots (PE 0x10153490 /
// PE 0x101534A0), so it has external linkage and SwiffRender.cpp refers to this one definition.
unsigned char g_anyEffectCompiled = 0;

#if defined(_WIN32) && defined(BF2_GFX_DX11)
// [CHOSEN, not recovered] Set only inside precompileShaders: compileEffect then hands its text over and builds nothing.
ShaderPrecompile* g_precompile = 0;
bool g_precompileRest = false;                 // BF2_SHADER_FIRST: the effects of now are left for later
bool g_precompileOnlyShaders = false;          // packVariants: no .cfx file
struct Precompiling
{
    explicit Precompiling(ShaderPrecompile& target) { g_precompile = &target; }
    ~Precompiling() { g_precompile = 0; g_precompileRest = false; g_precompileOnlyShaders = false; }      // also when a text cannot be allocated
};
#endif

namespace {


// Default compile flags disable preshaders; debug, skipped optimization and partial precision
// remain off unless their switches change.

unsigned char g_noPreshader      = 1;   // byte_102382A0 - ONE, not zero
unsigned char g_shaderDebug      = 0;   // byte_1023DD9B
unsigned char g_skipOptimization = 0;   // byte_1023DD9A
unsigned char g_partialPrecision = 0;   // byte_1023DD99
unsigned char g_forceOneFour     = 0;   // byte_1023DD98


// The macro tables, transcribed from 0x101E1268..0x101E1308. Each row is {name, value}.
const char* const kPsVersion[6][2] =
{
    { "PSVERSION", "13" }, { "PSVERSION", "14" }, { "PSVERSION", "21" },
    { "PSVERSION", "22" }, { "PSVERSION", "20" },
    { "PSVERSION", "30" }   // [CHOSEN, not recovered] index 5: openbf2.dx9.sm3 only
};
const char* const kPsModel[6][2] =
{
    { "PSMODEL", "ps_1_3" }, { "PSMODEL", "ps_1_4" }, { "PSMODEL", "ps_2_a" },
    { "PSMODEL", "ps_2_b" }, { "PSMODEL", "ps_2_0" },
    { "PSMODEL", "ps_3_0" }   // [CHOSEN, not recovered] index 5: openbf2.dx9.sm3 only
};
const char* const kVsModel[3][2] =
{
    { "VSMODEL", "vs_1_1" }, { "VSMODEL", "vs_2_0" },
    { "VSMODEL", "vs_3_0" }   // [CHOSEN, not recovered] index 2: openbf2.dx9.sm3 only
};
const char* const kForce14[2][2] =
{
    { "_FORCE_1_4_SHADERS_", "0" }, { "_FORCE_1_4_SHADERS_", "1" }
};
// dword_101E12F8 - the minimum (major<<8 | minor) pixel-shader version each psmodel row needs.
const unsigned int kMinPsVersion[6] = { 0x103u, 0x104u, 0x201u, 0x202u, 0x200u, 0x300u };

// PE 0x10035DC0.
template <typename Interface>
inline void raRelease(Interface*& p)
{
    // sub_10035DC0 - `if (p) { p->Release(); p = 0; }`, the 23-byte helper every arm here uses.
    if (p)
    {
        p->Release();
        p = 0;
    }
}

// [CHOSEN, not recovered] Native regex carrier for the fixed PME expressions below (issue #7).
// PCRegExp.dll is a VC7.1/x86 dependency. Retain its global cursor and input-object identity;
// C++14 ECMAScript has no multiline/dotall options, and its dot also excludes carriage returns.
class RaProjectedPattern
{
public:
    RaProjectedPattern(const std::string& expression, bool dotAll = false)
        : anchored(!expression.empty() && expression[0] == '^'), lastInput(0), cursor(0)
    {
        std::string native;
        bool characterClass = false;
        for (std::string::size_type i = anchored ? 1 : 0; i < expression.size(); ++i)
        {
            const char c = expression[i];
            if (c == '\\' && i + 1 < expression.size())
            {
                native += c;
                native += expression[++i];
                continue;
            }
            if (c == '[') characterClass = true;
            if (c == ']') characterClass = false;
            if (c == '.' && !characterClass)
                native += dotAll ? "[\\s\\S]" : "[^\\n]";
            else
            {
                // The only braces in these fixed expressions delimit an asm block.
                if (!characterClass && (c == '{' || c == '}')) native += '\\';
                native += c;
            }
        }
        pattern.assign(native, std::regex::ECMAScript | std::regex::icase);
    }

    void reset()
    {
        lastInput = 0;
        cursor = 0;
        markers.clear();
        subject.clear();
    }

    bool match(const std::string& input)
    {
        if (lastInput != &input)
            cursor = 0;
        lastInput = &input;
        markers.clear();
        subject = input;
        std::string::size_type at = cursor;
        if (anchored && at && at <= subject.size() && subject[at - 1] != '\n')
        {
            at = subject.find('\n', at);
            if (at != std::string::npos) ++at;
        }
        while (at != std::string::npos && at <= subject.size())
        {
            std::cmatch found;
            const char* const begin = subject.c_str() + at;
            const bool matched = std::regex_search(begin, subject.c_str() + subject.size(), found,
                pattern, anchored ? std::regex_constants::match_continuous
                                  : std::regex_constants::match_default);
            if (matched)
            {
                for (size_t i = 0; i < found.size(); ++i)
                {
                    const std::string::size_type first = at + found.position(i);
                    markers.push_back(std::make_pair(first, first + found.length(i)));
                }
                cursor = markers[0].second;
                return true;
            }
            if (!anchored) break;
            at = subject.find('\n', at);
            if (at != std::string::npos) ++at;
        }
        cursor = 0;
        return false;
    }

    std::string group(unsigned int index) const
    {
        const std::pair<size_t, size_t>& span = markers[index];
        return subject.substr(span.first, span.second - span.first);
    }

    std::pair<size_t, size_t> span(unsigned int index) const { return markers[index]; }

private:
    bool anchored;
    std::regex pattern;
    const std::string* lastInput;
    std::string::size_type cursor;
    std::string subject;
    std::vector<std::pair<size_t, size_t> > markers;
};

// Pumps the renderer's inactive/device-lost wait and reports whether it reset the device.
// g_Renderer must be non-null. A true result invalidates shader compilation state.
bool rendererDeviceWasReset()
{
    // `mov ecx, dword_1023D098; mov eax, [ecx]; call [eax+0BCh]; test al, al; jne skip` - the
    // caller already tested g_Renderer; the dispatch is typed through the shared interface, whose
    // +0xBC is Renderer::waitWhileAppInactive (0x100055B0). true means "no wait, no reset".
    return !static_cast<IRenderer*>(g_Renderer)->waitWhileAppInactive();
}


// Creates the Ra effect compiler (retail: lazily loaded from d3dx9_24.dll).
// The permutator has its own copy (RaShaderPermutator.cpp, createEffectCompiler).

#if defined(__APPLE__) || defined(BF2_LINUX_CLIENT)
// [CHOSEN, not recovered] Native compiler entry; no Win32 DLL recursion workaround.
long raCreateEffectCompiler(const char* srcData, unsigned int srcDataLen,
    const D3DXMACRO* defines, LPD3DXINCLUDE include, unsigned long flags,
    ID3DXEffectCompiler** compilerOut, ID3DXBuffer** parseErrorsOut)
{
    return D3DXCreateEffectCompiler(srcData, srcDataLen, defines, include,
        static_cast<DWORD>(flags), compilerOut, parseErrorsOut);
}
#else
// [CHOSEN, not recovered] OpenBF2 mod: retail binds d3dx9_24.dll here at run time (dword_1023E108 /
// dword_1023E10C) to avoid an April 2005 compiler recursion. createEffectCompiler does the same when the DLLs of the original
// game are there; else it compiles on d3dx9_43.dll with the d3dx9_31 fallback (D3dxCompile.h), neither of which has that defect.
long raCreateEffectCompiler(const char* srcData, unsigned int srcDataLen,
                            const D3DXMACRO* defines, LPD3DXINCLUDE include, unsigned long flags,
                            ID3DXEffectCompiler** compilerOut, ID3DXBuffer** parseErrorsOut)
{
    // [CHOSEN, not recovered] Ra permutations all include RaCommon.fx; d3dx9_43 creates their
    // compiler but refuses CompileEffect (X3650, half global), so they compile on d3dx9_31 only.
    // BF2_SHADER_31_FALLBACK=0 restores the d3dx9_43-first order.
    namespace cx = ::dice::hfe::dx9rend::d3dxcompile;
    cx::AttemptContext& context = cx::attemptContext();
    const bool previousLegacyOnly = context.legacyOnly;
    context.legacyOnly = true;
    const long result = cx::createEffectCompiler(
        srcData, srcDataLen, defines, include, static_cast<DWORD>(flags), compilerOut,
        parseErrorsOut, "Ra EffectManager");
    context.legacyOnly = previousLegacyOnly;
    return result;
}
#endif


// StringFromGUID2's output, spelled out. The shipped body calls ole32's StringFromGUID2 into 39
// wide characters and then narrows them a byte at a time. This implementation formats the same
// canonical braced upper-case form directly: 38 characters and a NUL, without an ole32 call.
// Byte-for-byte identical output; [CHOSEN, not recovered] as a mechanism.

void raFormatGuid(char out[40], const GUID& guid)
{
    ::sprintf_s(out, 40, "{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
                static_cast<unsigned long>(guid.Data1),
                static_cast<unsigned int>(guid.Data2), static_cast<unsigned int>(guid.Data3),
                guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
                guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7]);
}

} // anonymous namespace


// Compiles source with this manager's include resolver and supplied macro definitions.
// Returns a compiled-effect buffer, or null with compiler diagnostics in errors.
// The optional second pass fixes projected-texture shaders for pixel shader 1.4.
// PE 0x100344B0.
ID3DXBuffer* EffectManager::compileEffectSource(const char* source, unsigned int sourceLen,
                                                const D3DXMACRO* defines, unsigned long* flags,
                                                ID3DXBuffer** errors)
{
    {
        // The shipped expression, with the four copy-constructed temporaries MSVC emitted for it
        // collapsed: `text = std::string("#line 2 \"Generated.fx\"\r\n") + source`.
        std::string generated("#line 2 \"Generated.fx\"\r\n");
        generated += source;
        m_sub->text = generated;
    }

    ID3DXBuffer* blob = 0;

    for (int pass = 1; ; ++pass)
    {
        ID3DXEffectCompiler* compiler = 0;

        // sub_1003C610 - the lazily-bound D3DXCreateEffectCompiler in d3dx9_24.dll, with `pInclude`
        // set to this object's +0x44 sub-object, whose +0x00 is the off_101E139C include table.
        const long created = raCreateEffectCompiler(
            source, sourceLen, defines, reinterpret_cast<LPD3DXINCLUDE>(m_sub), *flags, &compiler,
            errors);
        if (created != 0)
        {
            raRelease(compiler);
            return 0;
        }

        raRelease(*errors);

        blob = 0;
        const long hr = compiler->CompileEffect(*flags, &blob, errors);
        raRelease(compiler);

#if defined(_WIN32)
        long compileResult = hr;
        if (compileResult != 0)
        {
            // [CHOSEN, not recovered] failure diagnostics (D3dxCompile.h, [SHADERFAIL]).
            d3dxcompile::AttemptContext& context = d3dxcompile::attemptContext();
            d3dxcompile::logShaderFailInContext("CompileEffect", context.lastCompiler, hr, *errors);
            if (blob)
            {
                blob->Release();
                blob = 0;
            }

            // [CHOSEN, not recovered] d3dx9_43 can create a compiler for a source and still refuse
            // CompileEffect; compile the same source once more on d3dx9_31.
            if (context.lastCompiler == d3dxcompile::Compiler43)
            {
                char firstLine[200];
                d3dxcompile::firstErrorLine(*errors, firstLine, sizeof(firstLine));
                ID3DXBuffer* rescueErrors = 0;
                const HRESULT rescued = d3dxcompile::rescueCompileOnLegacy(
                    source, sourceLen, defines, reinterpret_cast<LPD3DXINCLUDE>(m_sub),
                    static_cast<DWORD>(*flags), static_cast<DWORD>(*flags), &blob, &rescueErrors,
                    firstLine);
                if (SUCCEEDED(rescued))
                {
                    raRelease(*errors);
                    compileResult = 0;
                }
                else if (rescueErrors)
                {
                    raRelease(*errors);
                    *errors = rescueErrors;
                }
            }
        }
        if (compileResult != 0)
        {
            if (blob)
                blob->Release();
            return 0;
        }
#else
        if (hr != 0)
        {
            if (blob)
                blob->Release();
            return 0;
        }
#endif

        if (pass > 1)
            break;
        if (!blob)
            return 0;


        // PE 0x100345C4..0x100345FF: preserve the flag and the shipped macro-index test.
        // The compatibility test reads entry 3, rather than PSVERSION at entry 5.

#if defined(BF2_GFX_DX11)
        // [CHOSEN, not recovered] The rewrite below patches D3D9 assembly; shader model 5 code needs none.
        if (bf2gfx11::active())
            break;
#endif

        if (!m_byte61
            || ::strcmp(defines[3].Name, "PSVERSION") != 0
            || ::strcmp(defines[3].Definition, "14") != 0)
        {
            break;
        }

        // PE 0x100345FF..0x10034896. These are function-local static PME patterns in retail.
        static RaProjectedPattern projectedFlags(
            "^\\s*TextureTransformFlags\\s*\\[([0-6])\\]\\s*=.*PROJECTED.*;.*");
        projectedFlags.reset();
        std::vector<std::string> projectedRegisters;
        while (projectedFlags.match(std::string(m_sub->text.c_str())))
            projectedRegisters.push_back(std::string("r") + projectedFlags.group(1));
        if (projectedRegisters.empty())
            return blob;

        static RaProjectedPattern projectedCall("=\\s*tex2Dproj\\s*\\(.*\\)");
        if (!projectedCall.match(std::string(m_sub->text.c_str())))
            return blob;

        static RaProjectedPattern compiledPixelShader(
            "^\\s*PixelShader\\s*=\\s*compile\\s+(ps_1_4|M?PSMODEL)\\s+.+\\(.*\\)\\s*;");
        compiledPixelShader.reset();
        if (!compiledPixelShader.match(std::string(m_sub->text.c_str())))
            return blob;
        const std::pair<size_t, size_t> insertion = compiledPixelShader.span(0);
        m_sub->text.erase(insertion.first, insertion.second - insertion.first);

#if defined(_WIN32)
        // PE 0x1003489C..0x10034946. Shipped defect: the disassembly failure describes the
        // GetPassDesc result, rather than the failing D3DXDisassembleEffect HRESULT.
        ID3DXEffect* effect = 0;
        const HRESULT createdEffect = D3DXCreateEffect(m_device, blob->GetBufferPointer(),
            blob->GetBufferSize(), 0, 0,
            static_cast<DWORD>(*flags & ~0x800u & ~d3dxcompile::kBackwardsCompatibility),
            static_cast<ID3DXEffectPool*>(m_effectPool), &effect, 0);
        if (createdEffect != 0)
        {
            blob->Release();
            raRelease(effect);
            return 0;
        }
        const D3DXHANDLE technique = effect->GetTechnique(0);
        const D3DXHANDLE effectPass = effect->GetPass(technique, 0);
        D3DXPASS_DESC passDescription;
        const HRESULT describedPass = effect->GetPassDesc(effectPass, &passDescription);
        const DWORD* const pixelShader = passDescription.pPixelShaderFunction;
        ID3DXBuffer* disassembly = 0;
        if (D3DXDisassembleEffect(effect, FALSE, &disassembly) != 0)
        {
            ::renddx9abi::logf("Ra/EffectManager.cpp:672 Failed to disasm. %s",
                               DXGetErrorDescription9A(describedPass));
            raRelease(effect);
            raRelease(blob);
            raRelease(disassembly);
            return 0;
        }
        const std::string disassembled(static_cast<const char*>(disassembly->GetBufferPointer()));
        raRelease(disassembly);

        // PE 0x1003494B..0x10034B43. Only the first texld match per projected register changes.
        static RaProjectedPattern assembledPixelShader(
            "^\\s*PixelShader\\s*=\\s*asm\\s*{.*}\\s*;", true);
        assembledPixelShader.reset();
        std::string assembly;
        if (assembledPixelShader.match(std::string(disassembled.c_str())))
        {
            assembly = assembledPixelShader.group(0);
            bool changed = false;
            for (size_t i = 0; i < projectedRegisters.size(); ++i)
            {
                RaProjectedPattern load(std::string("^\\s*texld\\s+") + projectedRegisters[i]
                    + ",\\s*t[0-6]_dw(\\.xyww)", true);
                if (load.match(std::string(assembly.c_str())))
                {
                    const std::pair<size_t, size_t> swizzle = load.span(1);
                    assembly.replace(swizzle.first, swizzle.second - swizzle.first, ".xyzw");
                    changed = true;
                }
            }
            if (!changed)
            {
                raRelease(effect);
                return blob;
            }
        }
        // Shipped defect: absence of an assembly match still takes the recompile path,
        // inserting an empty assembly string after removing the compiled shader statement.
        m_sub->text.insert(insertion.first, assembly);

        // PE 0x10034B4E..0x10034D51. The table and its description result are unchecked.
        ID3DXConstantTable* constants = 0;
        D3DXGetShaderConstantTable(pixelShader, &constants);
        std::string bindings;
        unsigned int index = 0;
        for (D3DXHANDLE constant = constants->GetConstant(0, index); constant;
             constant = constants->GetConstant(0, ++index))
        {
            D3DXCONSTANT_DESC descriptions[16];
            ::memset(descriptions, 0, sizeof(descriptions));
            UINT count = 16;
            constants->GetConstantDesc(constant, descriptions, &count);
            const char* format = 0;
            switch (descriptions[0].RegisterSet)
            {
            case D3DXRS_SAMPLER: format = "Sampler[%i] = (%s);\r\n"; break;
            case D3DXRS_FLOAT4: format = "PixelShaderConstantF[%i] = (%s);\r\n"; break;
            case D3DXRS_INT4: format = "PixelShaderConstantI[%i] = (%s);\r\n"; break;
            case D3DXRS_BOOL: format = "PixelShaderConstantB[%i] = (%s);\r\n"; break;
            default:
                ::renddx9abi::logf("Ra/EffectManager.cpp:770 Unknown register set.");
                break;
            }
            if (format)
                bindings += ::dice::hfe::formatString(format,
                    descriptions[0].RegisterIndex, descriptions[0].Name);
        }
        m_sub->text.insert(insertion.first, bindings);
        raRelease(constants);
        raRelease(effect);
        m_sub->text = m_sub->text + "";
        source = m_sub->text.c_str();
        sourceLen = static_cast<unsigned int>(m_sub->text.size());
        raRelease(blob);
#else
        // [CHOSEN, not recovered] The native D3DX backend has no effect disassembler.
        // Refuse this compilation rather than returning a blob without the required rewrite.
        ::fprintf(stderr, "[CHOSEN, not recovered] dice::hfe::dx9rend::Ra::EffectManager::compileEffectSource: "
                          "projected ps_1_4 rewrite unavailable; compilation refused\n");
        ::fflush(stderr);
        blob->Release();
        return 0;
#endif
    }

    // PE 0x10034DE7: clear the expanded copy and hand the blob back.
    m_sub->text.clear();
    return blob;
}


// Loads or compiles an effect and replaces the reference in effectOut.
// Cache identity includes the adapter, build number and filter quality; stale caches
// are recompiled across supported shader models. unused is retained for ABI compatibility.

void* EffectManager::compileEffect(const std::string& name, int unused, void** effectOut)
{
    // PE 0x10034F60.
    (void)unused;   // arg_4: passed by getEffect as 0, never read by the shipped body

    loadStat->m_unknown08 = true;

    unsigned long flags = 0;
    if (g_noPreshader)      flags  = 0x100u;
    if (g_shaderDebug)      flags |= 0x001u;
    if (g_skipOptimization) flags |= 0x004u;
    if (g_partialPrecision) flags |= 0x020u;

    // sub_10001260 on dword_1023B980 - sixteen bytes at DeviceCaps + 1384, which is
    // D3DADAPTER_IDENTIFIER9::DeviceIdentifier (the adapter block starts at +304 and the GUID is
    // 1080 bytes into it; the same arithmetic puts VendorId at +1368, which is the dword the
    // isNvidia/isAti pair above already reads). The shipped body then StringFromGUID2s it into 39
    // wide characters and copies them one byte at a time - a deliberate narrowing, not a
    // conversion. See raFormatGuid for why the OLE call itself is not made here.
    char guidText[40];
    guidText[0] = '\0';
    {
        const CapsView* const caps = capsOf();
        if (caps)
            raFormatGuid(guidText, deviceCapsDeviceIdentifier());          // sub_10001260
    }

    // g_rendererBase->vslot+0x74 -> VideoOptions; VideoOptions->vslot+0x04(7) -> filter quality.
    unsigned int filterQuality = 0;
    if (g_rendererBase)
    {
        IVideoOptions* const videoOptions =
            static_cast<IRenderer*>(g_rendererBase)->getVideoOptions();
        if (videoOptions)
        {
            filterQuality = static_cast<unsigned int>(videoOptions->getQuality(7));
        }
    }

    // Shipped: the cache is under @HOME@ (PE 0x10035054 pushes "@HOME@/"), not the game folder.
    // Retail BF2.exe expands @HOME@ to SHGetFolderPathW(CSIDL_PERSONAL) + "\Battlefield 2" (PE
    // 0x6C5A80), so Windows writes Documents\Battlefield 2\mods\bf2\cache\. The macOS client data
    // directory stands in for that folder (docs/macos-write-paths.md).
    // [CHOSEN, not recovered] One folder per mod, renderer and shader set, and eight digits for the graphics card in place of its whole GUID:
    // the longest effect names come near the 260 characters that Windows allows for a path.
    std::string cachePath = shaderset::cacheFolder();
    {
        // dx12-enhanced: one more folder per shader edition, "obf2_<tier>_<hash of the zip>/". Without a tier zip (and in the 2005 edition) there is none.
        const std::string edition = ::dice::hfe::geom::enhancedEffectCacheTag();
        if (!edition.empty())
            cachePath += edition.substr(1) + "/";
    }
    {
        char suffix[64];
        ::sprintf_s(suffix, "%08x_%d_%d", effectCacheNumber(guidText, ::strlen(guidText)), 0xC51, filterQuality);   // sub_10074AB0, "_%d_%d", 3153, q
        cachePath += suffix;
        if (::bf2gfx11::active() && ::getenv("BF2_DX_NOPROFILETABLE") == 0)
            // [CHOSEN, not recovered] ProfileTable.h: effects built with the table are another cache. The night shaders of the expansion came into the table later, so theirs has a new name.
            cachePath += (g_Renderer && static_cast<IRenderer*>(g_Renderer)->isExpansionPack()) ? "_pt2" : "_pt1";
        if (::bf2gfx11::active())
        {
            // [CHOSEN, not recovered] Both are in the text of an effect. Retail leaves them out of the name, so after a change of the lighting
            // quality or of antialiasing it goes on with the effects of the old setting until somebody empties the cache.
            cachePath += "_r" + raDefineValue(m_shaderDefines, kDefineRaPath) + "a" + raDefineValue(m_shaderDefines, kDefineAlpha2Mask);
        }
#if defined(_WIN32)
        cachePath += d3dxcompile::cacheTag();   // [CHOSEN, not recovered] the compiler and its switches, Direct3D 9 only
#if defined(BF2_GFX_DX11)
        static const bool told = (::renddx9abi::logf("[D3DX] %s", ::bf2gfx11::d3dxGenerationText()), true);
        (void)told;
#endif
#endif
    }
    cachePath += "/";
    {
        std::string stem;
        raCacheStem(stem, name);
        cachePath += effectCacheName(stem);
    }
    cachePath += ".cfx";

    // The freshness test. this+0x78 is the _Mysize of the string at +0x64 - m_debugDefines - so
    // the cache is used only when NO debug define is active, which is what makes the cached blob
    // safe to reuse at all.
    // [CHOSEN, not recovered] The content of the shader files decides as well as the time stamp: a file in a zip has no time.
    bool useCache = false;
    std::vector<char> cached;               // the compiled effect, empty for the probe of the warm-up
#if defined(_WIN32)
    const bool probe = d3dxcompile::failState().warmupProbe;
#else
    const bool probe = false;
#endif
    RaFileInfo cacheInfo;
    cacheInfo.size = 0;
    cacheInfo.writeTimeLow = 0;
    cacheInfo.writeTimeHigh = 0;

    if (!m_byte60 && m_debugDefines.size() == 0)
    {
        if (raGetFileInfo(cachePath, cacheInfo) && readEffectCacheFile(cachePath, probe ? 0 : &cached))
        {
            useCache = true;
            RaFileInfo sourceInfo;
            if (raGetFileInfo(name, sourceInfo))
            {
                // Equal timestamps require recompilation.
                const bool newer =
                    (cacheInfo.writeTimeHigh > sourceInfo.writeTimeHigh)
                    || (cacheInfo.writeTimeHigh == sourceInfo.writeTimeHigh
                        && cacheInfo.writeTimeLow > sourceInfo.writeTimeLow);
                useCache = newer;
            }
            // Keep using the cache if the source file is absent.
        }
    }

#if defined(_WIN32)
#if defined(BF2_GFX_DX11)
    if (g_precompile && ::bf2gfx11::makesShaderPack())
        useCache = false;                      // [CHOSEN, not recovered] BF2_SHADER_PACKMAKE: every shader has to be asked for once
#endif
    if (useCache && probe)
    {
        // [CHOSEN, not recovered] warm-up: this permutation is already cached.
        loadStat->m_unknown08 = false;
        *effectOut = 0;
        return 0;
    }
#if defined(BF2_GFX_DX11)
    unsigned long long restId = 0;
    if (g_precompile && g_precompileRest)
    {
        restId = ShaderPrecompile::restId(cachePath, shaderset::contentHash());
        if (ShaderPrecompile::restDone(restId))
        {
            // [CHOSEN, not recovered] BF2_SHADER_FIRST: its shaders are in the store. Not worth reading its files.
            loadStat->m_unknown08 = false;
            *effectOut = 0;
            return 0;
        }
    }
#endif
    if (!useCache && !probe && d3dxcompile::failState().warmupDone
        && d3dxcompile::warmupEnabled())
    {
        d3dxcompile::FailState& missState = d3dxcompile::failState();
        ++missState.warmupMisses;
        if (missState.missLogged.insert(name).second)
            ::renddx9abi::logf("[SHADERFAIL] [WARMUP-MISS] %s compiled during play, not in the "
                               "level-load warm-up (miss %u)", name.c_str(), missState.warmupMisses);
#if defined(BF2_GFX_DX11)
        ShaderPrecompile::remember(name);      // the next warm-up builds it too
        const unsigned long begin = ::GetTickCount();
        if (const unsigned int others = ShaderPrecompile::restMiss())      // BF2_SHADER_FIRST
            ::renddx9abi::logf("[WARMUP] BF2_SHADER_FIRST: this level uses effects that used.txt does not name; the other %u were built now, %lu ms",
                               others, ::GetTickCount() - begin);
#endif
    }
#endif
    unsigned char* source = 0;
    // [CHOSEN, not recovered] Retail reads a cached effect twice, here for its length only. It is in `cached` already.
    const unsigned int sourceLen =
        useCache ? static_cast<unsigned int>(cached.size()) : readEffectFile(name, &source);
    if (sourceLen == 0)
    {
        // shipped defect: this early return leaves suppression set and skips the progress event.
        *effectOut = 0;
        ::renddx9abi::engineFree(source);
        return 0;
    }

    ID3DXEffect* effect    = 0;
    ID3DXBuffer* errors    = 0;
    D3DXHANDLE   technique = 0;
    unsigned int attempts  = 0;       // [CHOSEN, not recovered] profile attempts, for the DEAD line

    if (useCache)
    {
        // The cached effect moves into D3DX-owned storage.
        // Local failure guards report a bad cache and leave a null effect for build failure.
        ID3DXBuffer* buffer = 0;
        if (D3DXCreateBuffer(sourceLen, &buffer) != 0)
            ::renddx9abi::logf("EffectManager.cpp:1000 (D3DXCreateBuffer(%u) failed for \"%s\")",
                               sourceLen, cachePath.c_str());

        if (buffer)
        {
            ::memcpy(buffer->GetBufferPointer(), &cached[0], sourceLen);

            const unsigned long createFlags =
                (flags & ~static_cast<unsigned long>(d3dxcompile::kBackwardsCompatibility))
                | (m_byte62 ? 0x800u : 0u);   // /Gec is a compile flag, not a creation flag
            const long hr = D3DXCreateEffect(
                m_device,
                buffer->GetBufferPointer(),
                buffer->GetBufferSize(),
                0, 0, createFlags, static_cast<LPD3DXEFFECTPOOL>(m_effectPool), &effect, &errors);
            if (hr != 0)
                ::renddx9abi::logf("EffectManager.cpp:1016 Failed to create effect: hr=0x%08X (%s)",
                                   static_cast<unsigned>(hr), cachePath.c_str());
        }

        if (effect)
        {
            technique = effect->GetTechniqueByName("defaultTechnique");
            if (!technique)
                effect->FindNextValidTechnique(0, &technique);
            effect->OnLostDevice();

            raRelease(buffer);

            // AND then IT does IT again. When the +0xBC query says a device reset happened the
            // body runs OnResetDevice, re-finds the technique and calls OnLostDevice a second time.
            // Both OnLostDevice calls are shipped and both are kept.
            if (g_Renderer && rendererDeviceWasReset())
            {
                effect->OnResetDevice();
                technique = effect->GetTechniqueByName("defaultTechnique");
                if (!technique)
                    effect->FindNextValidTechnique(0, &technique);
                effect->OnLostDevice();
            }
        }
        else
        {
            raRelease(buffer);
        }
    }
    else
    {
        // GSLoadObfuscated, read per call in the shipped body with its default byte seeded to 1.
        if (readBoolSetting("GSLoadObfuscated", true))
            deobfuscateShader(source, sourceLen);

        const unsigned int psVersion = (deviceCapsPixelShaderMajor() << 8) | psMinor();

        // GSQuickShaderPermutation starts the pixel-model search at ps_2_a instead of ps_1_3.
        const bool quick = readBoolSetting("GSQuickShaderPermutation", false);

        // THE TWO skips ARE PER-vendor AND they ARE NOT symmetric.
        //   ps_2_a (index 2) is skipped on an ATI part that lacks PS20Caps.Caps bit 0
        //                    (D3DPS20CAPS_ARBITRARYSWIZZLE, sub_10001450 = caps[66] & 1)
        //   ps_2_b (index 3) is skipped on any nvidia part
        const bool skipPs2a = isAti() && !ps20ArbitrarySwizzle();
        const bool skipPs2b = isNvidia();

        // _FORCE_1_4_SHADERS_. It is NOT the same expression the permutator's own macro builder
        // uses (sub_1003CA30 omits the debug byte); both are shipped, in different bodies.
        const unsigned int forceIndex =
            (psVersion < 0x200u || g_forceOneFour || m_flag40) ? 1u : 0u;

        const int firstPs = quick ? 3 : 0;

        // [CHOSEN, not recovered] ProfileTable.h: on the DX11/DX12 layer an effect starts at the pixel profile D3D9 ended in.
        static const bool logProfiles = ::getenv("BF2_DX_PROFILELOG") != 0;
        static const bool useTable = ::getenv("BF2_DX_NOPROFILETABLE") == 0;
        const std::uint64_t profileId = (logProfiles || useTable) ? profileKey(name.c_str(), source, sourceLen) : 0;
        int tablePs = 0;
        if (useTable && ::bf2gfx11::active() && !profileTableLookup(profileId, tablePs))
            tablePs = 0;

#if defined(_WIN32)
        // [CHOSEN, not recovered] Failure diagnostics and profile hints (D3dxCompile.h). The family
        // is the MetaFx whose name prefixes this permutation, found as generateMissingShader does.
        d3dxcompile::AttemptContext& attempt = d3dxcompile::attemptContext();
        attempt.name = name;
        std::string family(name);
        {
            std::string stripped;
            pathStripExtension(stripped, name);
            for (RaMetaFxCache::const_iterator node = m_metaFxCache.begin();
                 node != m_metaFxCache.end(); ++node)
            {
                std::string prefix;
                pathStripExtension(prefix, node->first);
                if (stripped.find(prefix.c_str(), 0, prefix.size()) != std::string::npos)
                {
                    family = prefix.c_str();
                    break;
                }
            }
        }
#endif

        // [CHOSEN, not recovered] openbf2.dx9.sm3: a first pass over the 3_0 pair (vs_3_0 with ps_3_0, the only
        // legal pairing) before the shipped search. No shader has a 3_0 branch yet, so PSVERSION is 30 and the
        // sources take their default paths. openbf2.dx9.skipPs1x: the shipped search without ps_1_3 and ps_1_4.
        const bool sm3Search = d3dxcompile::pureSwitches().sm3 != 0 && psVersion >= 0x300u
                               && deviceCapsVertexShaderMajor() >= 3;
        const bool skipPs1x = d3dxcompile::pureSwitches().skipPs1x != 0;
        d3dxcompile::RefusalScope refusals;     // [CHOSEN, not recovered] a refused profile is logged only when no other one builds the effect
        for (int sm3Pass = sm3Search ? 0 : 1; sm3Pass < 2; ++sm3Pass)
        for (int vsIndex = (sm3Pass == 0 ? 2 : 0); vsIndex < (sm3Pass == 0 ? 3 : 2); )
        {
            int psIndex = (sm3Pass == 0 ? 5 : firstPs);
            for (; psIndex < (sm3Pass == 0 ? 6 : 5); ++psIndex)
            {
                if (skipPs2a && psIndex == 2) continue;
                if (skipPs2b && psIndex == 3) continue;
                if (skipPs1x && psIndex < 2) continue;
                if (psVersion < kMinPsVersion[psIndex]) continue;
                if (psIndex < tablePs) continue;               // ProfileTable.h

                // A device reset restarts both profile indices and immediately compiles index zero.
                if (g_Renderer && rendererDeviceWasReset())
                {
                    vsIndex = (sm3Pass == 0 ? 2 : 0);
                    psIndex = (sm3Pass == 0 ? 5 : 0);
                }

                D3DXMACRO defines[7];
                defines[0].Name = kVsModel[vsIndex][0];  defines[0].Definition = kVsModel[vsIndex][1];
                defines[1].Name = kPsModel[psIndex][0];  defines[1].Definition = kPsModel[psIndex][1];
                defines[2].Name = kForce14[forceIndex][0];
                defines[2].Definition = kForce14[forceIndex][1];
                defines[3].Name = "_FORCE_1_3_SHADERS_"; defines[3].Definition = "0";
                defines[4].Name = "LOWPSMODEL";          defines[4].Definition = skipPs1x ? "ps_2_0" : "ps_1_4";
                defines[5].Name = kPsVersion[psIndex][0];
                defines[5].Definition = kPsVersion[psIndex][1];
                defines[6].Name = 0;                     defines[6].Definition = 0;

#if defined(_WIN32) && defined(BF2_GFX_DX11)
                if (g_precompile)
                {
                    // [CHOSEN, not recovered] ShaderPrecompile.h: only the text of the first profile is wanted. The DX11/DX12
                    // layer builds that one; an effect that needs a later profile is left to the warm-up loop.
                    g_precompile->add(reinterpret_cast<const char*>(source), sourceLen, defines,
                                      logProfiles || g_precompileOnlyShaders ? std::string() : cachePath, restId);
                    ::renddx9abi::engineFree(source);
                    loadStat->m_unknown08 = false;
                    *effectOut = 0;
                    return 0;
                }
#endif

                raRelease(errors);

                ++attempts;
#if defined(_WIN32)
                // [CHOSEN, not recovered] profile for the failure log, and the "d3dx9_31 first" hint
                // learned from an earlier permutation of the same family and profile.
                attempt.profile = std::string(kVsModel[vsIndex][1]) + "/" + kPsModel[psIndex][1];
                const std::string hintKey = family + "|" + attempt.profile;
                attempt.preferLegacy = d3dxcompile::failCacheEnabled()
                    && d3dxcompile::failState().legacyFirst.count(hintKey) != 0;
                attempt.lastCompiler = d3dxcompile::CompilerNone;
                attempt.legacyAfterCompat = false;
#endif

                unsigned long passFlags = flags;      // the shipped body passes a copy by pointer
                ID3DXBuffer* const blob = compileEffectSource(
                    reinterpret_cast<const char*>(source), sourceLen, defines, &passFlags, &errors);
                if (!blob)
                    continue;

                const unsigned long createFlags =
                (flags & ~static_cast<unsigned long>(d3dxcompile::kBackwardsCompatibility))
                | (m_byte62 ? 0x800u : 0u);   // /Gec is a compile flag, not a creation flag
                raRelease(errors);

                const long hr = D3DXCreateEffect(
                    m_device,
                    blob->GetBufferPointer(),
                    blob->GetBufferSize(),
                    0, 0, createFlags, static_cast<LPD3DXEFFECTPOOL>(m_effectPool), &effect,
                    &errors);

                // NOT reproduced, AND nothing IS lost. 0x1003573D and 0x10035743 call
                // DXGetErrorStringA (sub_1005F380, 48,672 B) and DXGetErrorDescription9A
                // (9,617 B) on `hr` and discard both results - the DXTRACE_ERR macro with its
                // output compiled out. Both are DXErr9 library code, not dice's.
#if defined(_WIN32)
                if (!effect)
                    d3dxcompile::logShaderFailInContext("CreateEffect", attempt.lastCompiler,
                                                        static_cast<HRESULT>(hr), errors);
#else
                (void)hr;
#endif

                if (!effect)
                {
                    blob->Release();                          // [CHOSEN, not recovered] the shipped body leaks it
                    continue;
                }

                effect->FindNextValidTechnique(0, &technique);
                effect->OnLostDevice();

                if (technique)
                {
                    refusals.built();
                    g_anyEffectCompiled = 1;                  // byte_1023D950
                    if (logProfiles)
                        ::fprintf(stderr, "[PROFILE] %016llx %d %s\n", static_cast<unsigned long long>(profileId), psIndex, name.c_str());
                    writeEffectCache(blob, cachePath);
                    blob->Release();
#if defined(_WIN32)
                    if (attempt.legacyAfterCompat && d3dxcompile::failCacheEnabled()
                        && d3dxcompile::failState().legacyFirst.insert(hintKey).second)
                    {
                        ::renddx9abi::logf("[SHADERFAIL] NEEDS31 %s [%s]: d3dx9_43 refuses this profile "
                                           "with a compatibility error and d3dx9_31 builds it; later "
                                           "permutations of this family try d3dx9_31 first",
                                           family.c_str(), attempt.profile.c_str());
                    }
#endif
                    goto compiled;
                }

#if defined(_WIN32)
                d3dxcompile::logShaderFailInContext("NoValidTechnique", attempt.lastCompiler, 0, 0);
#endif
                blob->Release();
                raRelease(effect);
            }
            ++vsIndex;
        }
    }

compiled:
    if (!effect && attempts != 0 && shaderset::canUseStock())
    {
        // [CHOSEN, not recovered] ShaderSet.h: an effect of a mod's set that no profile builds is built from the stock shaders, and cached like that.
        raRelease(errors);
        ::renddx9abi::engineFree(source);
        const shaderset::Stock scope;
        void* const stock = compileEffect(name, unused, effectOut);
        if (stock)
            shaderset::reportBroken(name);
        return stock;
    }
#if defined(_WIN32)
    {
        // [CHOSEN, not recovered] Failure memory (D3dxCompile.h): an effect for which every profile
        // failed is logged once here and held back by getEffect until the next effect reset.
        d3dxcompile::AttemptContext& finished = d3dxcompile::attemptContext();
        finished.name.clear();
        finished.profile.clear();
        finished.preferLegacy = false;
        if (!effect && attempts != 0 && d3dxcompile::failCacheEnabled())
        {
            d3dxcompile::FailState& state = d3dxcompile::failState();
            if (state.dead.insert(raDeadKey(name)).second)
            {
                ++state.deadCount;
                ::renddx9abi::logf("[SHADERFAIL] DEAD %s: no profile built an effect (%u attempts); "
                                   "not built again until the next effect reset (dead since start: %u)",
                                   name.c_str(), attempts, state.deadCount);
            }
        }
    }
#endif
    if (effect)
    {
        // Release the caller's previous effect before replacing it.
        if (*effectOut)
            static_cast<ID3DXEffect*>(*effectOut)->Release();
        *effectOut = effect;


#if !defined(_MSC_VER)
        static_cast<io::IFileChangeManager*>(static_cast<void*>(::dice::hfe::fileChangeManager))
            ->addListener(reinterpret_cast<io::IFileChangeListener*>(this), name, 4);
#else
        static_cast<IFileChangeManagerPe*>(static_cast<void*>(::dice::hfe::fileChangeManager))
            ->addListener(reinterpret_cast<IBase*>(this), name, 4);
#endif
    }

    raRelease(errors);

    loadStat->m_unknown08 = false;
#if defined(_WIN32)
    if (!d3dxcompile::failState().warmupProbe)                // [CHOSEN, not recovered] in the warm-up showWarmup paints
#endif
    shaderLoadingEvent();                                     // PE 0x1003582C..0x100358A6

    ::renddx9abi::engineFree(source);                          // sub_1005F360 on Str1
    return effect;
}


// Returns the cached effect or compiles it using the lower-case name.
// Updates the last-name/effect cache even when compilation returns null.

void* EffectManager::getEffect(const std::string& name)
{
    std::string key(name);
    pathToLower(key);

    void* effect = 0;

    // sub_10036390 - std::map::find with the `_stricmp` comparator. Its caller compares the
    // returned iterator against *(this + 0x30), the head, so a miss is end().
    const RaEffectCache::const_iterator node = m_effectCache.find(key);
    if (node != m_effectCache.end())
    {
        effect = node->second;
    }
#if defined(_WIN32)
    // [CHOSEN, not recovered] A null answer is not cached in the shipped body, so an effect that
    // cannot be built was compiled again on every request: RaShader::begin asks once per draw
    // batch and frame. Its profile loop then cost hundreds of milliseconds per frame. The effect
    // stays null, exactly as before, but is not rebuilt until the next effect reset.
    // BF2_SHADER_FAILCACHE=0 restores the shipped behaviour.
    else if (d3dxcompile::failCacheEnabled() && d3dxcompile::failState().dead.count(raDeadKey(key)) != 0)
    {
        effect = 0;
    }
#endif
    else
    {
#if defined(_WIN32) && defined(BF2_GFX_DX11)
        ShaderPrecompile::noteUsed(raDeadKey(key));      // [CHOSEN, not recovered] BF2_SHADER_FIRST
#endif
        compileEffect(key, 0, &effect);
        if (effect)
        {
            // sub_100372D0 - operator[], which inserts on a miss and returns &node->second.
            m_effectCache[key] = effect;

            // Requires the published StateManager.
            static_cast<ID3DXEffect*>(effect)->SetStateManager(
                static_cast<LPD3DXEFFECTSTATEMANAGER>(g_stateManager));
        }
#if defined(_WIN32)
        else if (d3dxcompile::failCacheEnabled())
        {
            d3dxcompile::failState().dead.insert(raDeadKey(key));   // also covers a missing source file
        }
#endif
    }

    m_lastEffect = effect;                                     // +0x28
    m_name       = key;                                        // +0x0C
    return effect;
}


// [CHOSEN, not recovered] The names of the warm-up: first the effects an earlier game had to compile during play, then every
// generated permutation.
void EffectManager::warmupEffects(std::vector<std::string>& keys) const
{
    std::set<std::string> seen;
#if defined(_WIN32) && defined(BF2_GFX_DX11)
    const std::vector<std::string> remembered = ShaderPrecompile::remembered();
    for (std::size_t i = 0; i < remembered.size(); ++i)
        if (seen.insert(raDeadKey(remembered[i])).second)
            keys.push_back(remembered[i]);
#endif
    for (RaMetaFxCache::const_iterator node = m_metaFxCache.begin();
         node != m_metaFxCache.end(); ++node)
    {
        MetaFx* const fx = node->second;
        if (!fx)
            continue;

        const MetaFxStringArray& names = fx->getGeneratedNames();
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            // The generated file's name, built as MetaFx::dropGeneratedFiles builds it.
            std::string key(fx->getName());
            key += cleanPermutationName(names[i]);
            key += ".fx";
            pathToLower(key);
#if defined(_WIN32)
            if (seen.insert(raDeadKey(key)).second)       // the remembered names have no mod folder in front
#else
            if (seen.insert(key).second)
#endif
                keys.push_back(key);
        }
    }
}

// [CHOSEN, not recovered] BF2_SHADER_THREADS=N: the slow part of the warm-up below, on N threads (ShaderPrecompile.h). Every
// effect that the loop would compile is read and preprocessed here, on the calling thread. The threads fill the shader store,
// and the .cfx file of a finished effect is written as compileEffect writes it. Without threads, on D3D9 or with a full cache
// nothing happens.
void EffectManager::precompileShaders(const std::vector<std::string>& keys, const std::vector<std::string>& rest, WarmupScreen& screen)
{
#if defined(_WIN32) && defined(BF2_GFX_DX11)
    const unsigned int threads = ShaderPrecompile::threadCount();
    if (threads == 0)
        return;

    const d3dxcompile::FailState& state = d3dxcompile::failState();
    const unsigned long startTick = ::GetTickCount();
    const ::bf2gfx11::CompileCounts before = ::bf2gfx11::compileCounts();

    unsigned int handled = 0;              // effects that were looked at; the threads may still have some of them
    m_sub->text.clear();   // the expanded copy is empty between two compiles, so the include handler has nothing to splice
    ShaderPrecompile precompile(threads, reinterpret_cast<LPD3DXINCLUDE>(m_sub),
        [this](const std::string& path, const std::string& effect)
        {
            ID3DXBuffer* blob = 0;
            if (D3DXCreateBuffer(static_cast<DWORD>(effect.size()), &blob) != 0 || !blob)
                return;                        // the loop writes the file
            ::memcpy(blob->GetBufferPointer(), effect.data(), effect.size());
            writeEffectCache(blob, path);
            blob->Release();
        },
        [this, &screen, &handled, &before](unsigned int open)
        {
            showWarmup(screen, handled > open ? handled - open : 0u, ::bf2gfx11::compileCounts().compiled != before.compiled);
        });
    {
        const Precompiling scope(precompile);
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            ++handled;
            if (m_effectCache.find(keys[i]) != m_effectCache.end() || state.dead.count(raDeadKey(keys[i])) != 0)
                continue;
            void* effect = 0;
            compileEffect(keys[i], 0, &effect);   // answers at once for a cached one, else calls g_precompile->add
        }
        g_precompileRest = true;
        for (std::size_t i = 0; i < rest.size(); ++i)
        {
            void* effect = 0;
            ++handled;
            compileEffect(rest[i], 0, &effect);   // the same, and only the text is made
        }
    }
    loadStat->m_unknown08 = false;
    const unsigned long readTick = ::GetTickCount();
    precompile.finish();
    const unsigned int left = precompile.restStart();
    if (!rest.empty())
        ::renddx9abi::logf("[WARMUP] BF2_SHADER_FIRST: %u effect(s) that this computer has used are built now, %u of the other %u are built "
                           "while the game runs", static_cast<unsigned int>(keys.size()), left, static_cast<unsigned int>(rest.size()));
    const ::bf2gfx11::CompileCounts after = ::bf2gfx11::compileCounts();
    ::renddx9abi::logf("[WARMUP] %u shader thread(s): %u effect(s) built ahead, %u ready in the pack or the store, %u left to the loop, %u pixel shaders linked, "
                       "%u shaders compiled, %u taken from the store, %u put back, %u waited for, %u difference(s), %lu ms (texts ready after %lu ms)",
                       threads, precompile.built(), precompile.known(), precompile.dropped(), precompile.linked(),
                       after.compiled - before.compiled, after.stored - before.stored,
                       precompile.putBack(), after.waited - before.waited, after.differences - before.differences,
                       ::GetTickCount() - startTick, readTick - startTick);
#else
    (void)keys;
    (void)rest;
    (void)screen;
#endif
}

// [CHOSEN, not recovered] See the declaration. The settings of the maker of the pack do not change: the RaDefines text is put back, and the
// ShaderManager keeps its list. An effect that needs a later profile than its first is not covered (precompileShaders leaves those to the loop).
void EffectManager::packVariants(const std::vector<std::string>& keys)
{
#if defined(_WIN32) && defined(BF2_GFX_DX11)
    const unsigned int threads = ShaderPrecompile::threadCount();
    if (threads == 0)
    {
        ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE: BF2_SHADER_THREADS is 0, so the pack gets only the shaders of the settings of this game");
        return;
    }
    static const unsigned int kRaPaths[] = { 0, 1, 3 };          // lighting quality high, medium, low (videoOptionsApplyCore)
    const int kTerrains = 3;
    const RendDX9Base* const base = static_cast<const RendDX9Base*>(g_rendererBase);
    const int masks = base && base->hasAlphaToCoverage ? 2 : 1;

    // The effects of the ShaderManager: every effect file that is not one of the Ra system. The includes among them have no technique and drop out.
    std::set<std::string> stems;
    std::string folder("shaders/");
    for (int pass = 0; pass < 2 && ::dice::hfe::fileManager; ++pass)
    {
        std::list< ::dice::hfe::io::FileInfo> files;
        ::dice::hfe::fileManager->findFiles(::renddx9abi::makeHostString(folder), false, files);
        shaderset::addFiles(files);
        for (std::list< ::dice::hfe::io::FileInfo>::const_iterator file = files.begin(); file != files.end(); ++file)
        {
            std::string name(file->name.c_str());
            pathToLower(name);
            if (name.size() <= 3 || name.compare(name.size() - 3, 3, ".fx") != 0 || name.find("rashader") != std::string::npos
                || name.compare(0, 5, "obf2_") == 0)          // these stand in for the file whose name follows, which is in the list
                continue;
            stems.insert(name.substr(0, name.size() - 3));
        }
        if (g_Renderer)
            applyModPrefix(folder);
    }

    const unsigned int raVariants = static_cast<unsigned int>(sizeof(kRaPaths) / sizeof(kRaPaths[0])) * masks;
    const unsigned int total = static_cast<unsigned int>(keys.size()) * (raVariants - 1u) + static_cast<unsigned int>(stems.size()) * raVariants * kTerrains;
    const bool own = ::bf2gfx11::packsOwnSettingsOnly();         // BF2_SHADER_PACKMAKE=3: precompileShaders built the Ra effects, the other files are left
    WarmupScreen screen(own ? static_cast<unsigned int>(stems.size()) : total);
    const unsigned long startTick = ::GetTickCount();
    unsigned int handled = 0;
    const std::string mine = m_shaderDefines;

    for (int mask = 0; mask < masks; ++mask)
    for (std::size_t path = 0; path < sizeof(kRaPaths) / sizeof(kRaPaths[0]); ++path)
    {
        const ::bf2gfx11::CompileCounts before = ::bf2gfx11::compileCounts();
        const unsigned long begin = ::GetTickCount();
        raSetDefineValue(m_shaderDefines, kDefineRaPath, std::to_string(kRaPaths[path]));
        raSetDefineValue(m_shaderDefines, kDefineAlpha2Mask, mask ? "1" : "0");
        if (own && m_shaderDefines != mine)
            continue;
        m_sub->text.clear();
        // One for each variant, because it reads an include file, and so RaDefines, only once.
        ShaderPrecompile precompile(threads, reinterpret_cast<LPD3DXINCLUDE>(m_sub), [](const std::string&, const std::string&) {},
            [this, &screen, &handled](unsigned int open) { showWarmup(screen, handled > open ? handled - open : 0u, true); });
        {
            const Precompiling scope(precompile);
            g_precompileOnlyShaders = true;
            for (std::size_t i = 0; i < keys.size() && m_shaderDefines != mine; ++i)       // mine: precompileShaders did it
            {
                void* effect = 0;
                ++handled;
                compileEffect(keys[i], 0, &effect);
            }
        }
        for (int terrain = 0; terrain < kTerrains; ++terrain)
        {
            if (own && terrain != shaderManagerTerrain())
                continue;
            const std::vector<std::string> defines = shaderManagerDefinesFor(terrain, kRaPaths[path], mask != 0);
            std::vector<D3DXMACRO> macros(defines.size() / 2 + 1);           // the last one stays empty: the end mark
            for (std::size_t i = 0; i + 1 < macros.size(); ++i)
            {
                macros[i].Name       = defines[2 * i].c_str();
                macros[i].Definition = defines[2 * i + 1].c_str();
            }
            for (std::set<std::string>::const_iterator stem = stems.begin(); stem != stems.end(); ++stem)
            {
                std::string file = "shaders/" + *stem;                       // as shaderManagerGetEffect names it
                if (g_Renderer)
                    applyModPrefix(file);
                file += ".fx";
                ++handled;
                effectSourceText(file.c_str(), [&precompile, &macros](const char* source, unsigned int size, void* include)
                {
                    precompile.addNow(source, size, &macros[0], static_cast<ID3DXInclude*>(include));
                });
            }
        }
        loadStat->m_unknown08 = false;
        precompile.finish();
        const ::bf2gfx11::CompileCounts after = ::bf2gfx11::compileCounts();
        ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE: RAPATH %u, alpha to coverage %d, %s: %u effect(s) built, %u the same as before, "
                           "%u without a result, %u shaders compiled, %lu ms", kRaPaths[path], mask, own ? "own terrain quality" : "all terrain qualities", precompile.built(), precompile.known(),
                           precompile.dropped(), after.compiled - before.compiled, ::GetTickCount() - begin);
    }
    m_shaderDefines = mine;
    m_sub->text.clear();
    ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE: %u variants of %u Ra effects, and %u other effect files, %lu ms", own ? 1u : raVariants,
                       static_cast<unsigned int>(keys.size()), static_cast<unsigned int>(stems.size()), ::GetTickCount() - startTick);
#else
    (void)keys;
#endif
}

// The loading screen has effects of its own, and at the first start nobody has built them yet. They must not go to the threads (the screen would
// get nothing and remember them as dead), nor be answered with "is in the cache" as the warm-up is.
void EffectManager::showWarmup(WarmupScreen& screen, unsigned int ready, bool compiling)
{
#if defined(_WIN32)
    if (!WarmupScreen::shown())
        return;
    d3dxcompile::FailState& state = d3dxcompile::failState();
    const bool probe = state.warmupProbe;
    state.warmupProbe = false;
    std::string text;
    text.swap(m_sub->text);
#if defined(BF2_GFX_DX11)
    ShaderPrecompile* const precompile = g_precompile;
    const bool rest = g_precompileRest;
    g_precompile = 0;
    g_precompileRest = false;
#endif
    screen.update(ready, compiling);
#if defined(BF2_GFX_DX11)
    g_precompile = precompile;
    g_precompileRest = rest;
#endif
    text.swap(m_sub->text);
    state.warmupProbe = probe;
#else
    (void)screen;
    (void)ready;
    (void)compiling;
#endif
}

// [CHOSEN, not recovered] Level-load warm-up of the shader cache (Windows renderer only).
// Retail compiled a permutation when the first object needing it was created, which with an empty
// cache is during the level load but spread over geometry creation and later during play. The
// permutation names are all known after the MetaFx parse, so every one of them is built here, in
// the loading screen, and the effect is released again (only the .cfx is kept). With a full cache
// compileEffect answers from the file timestamps alone and creates no effect at all.
// Permutations that fail on every profile are logged once as DEAD and not retried.
// BF2_SHADER_WARMUP=0 turns it off. The macOS and Linux images and the dedicated server do not
// build this code.
void EffectManager::warmShaderCache()
{
#if defined(_WIN32)
    if (!d3dxcompile::warmupEnabled())
        return;

    d3dxcompile::FailState& state = d3dxcompile::failState();
    state.warmupDone = false;
    state.warmupProbe = true;

    const unsigned long startTick = ::GetTickCount();
    unsigned long lastPump = startTick;
    unsigned int total = 0;
    unsigned int built = 0;
    unsigned int cached = 0;
    unsigned int failed = 0;
    unsigned int skipped = 0;
    std::vector<std::string> keys;
    warmupEffects(keys);
    std::vector<std::string> rest;
#if defined(BF2_GFX_DX11)
    ShaderPrecompile::restStop();
    if (ShaderPrecompile::firstOnly())
    {
        // The list of the effects in use. Without one (a new shader store) everything is built now, as before.
        std::set<std::string> used = ShaderPrecompile::used();
        if (!used.empty())
        {
            const std::vector<std::string> remembered = ShaderPrecompile::remembered();
            for (std::size_t i = 0; i < remembered.size(); ++i)
                used.insert(raDeadKey(remembered[i]));
            std::vector<std::string> first;
            for (std::size_t i = 0; i < keys.size(); ++i)
                (used.count(raDeadKey(keys[i])) != 0 ? first : rest).push_back(keys[i]);
            keys.swap(first);
        }
    }
#endif

    WarmupScreen screen(static_cast<unsigned int>(keys.size() + rest.size()));
    ::renddx9abi::logf("[WARMUP] shader cache warm-up starts (%u MetaFx families)",
                       static_cast<unsigned int>(m_metaFxCache.size()));

#if defined(BF2_GFX_DX11)
    ::bf2gfx11::linkAheadReset();
    ::bf2gfx11::linkAheadPause(true);          // the effects made here are released again, not drawn
    precompileShaders(keys, rest, screen);
    const bool threaded = ShaderPrecompile::threadCount() != 0;   // then the loop below only looks at what is ready
#else
    const bool threaded = false;
#endif

    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const std::string& key = keys[i];
        ++total;

        if (m_effectCache.find(key) != m_effectCache.end() || state.dead.count(raDeadKey(key)) != 0)
        {
            ++skipped;
            continue;
        }

        void* effect = 0;
        const unsigned int deadBefore = state.deadCount;
        compileEffect(key, 0, &effect);
        if (effect)
        {
            static_cast<ID3DXEffect*>(effect)->Release();   // keep the .cfx, not the effect
            ++built;
        }
        else if (state.deadCount != deadBefore)
            ++failed;
        else
            ++cached;

        // Keeps the window answering while a long compile runs. With a loading screen its messages are read as well, so the game can be closed.
        const unsigned long now = ::GetTickCount();
        if (now - lastPump >= 500u)
        {
            MSG message;
            ::PeekMessageA(&message, 0, 0, 0, PM_NOREMOVE);
            lastPump = now;
            showWarmup(screen, threaded ? static_cast<unsigned int>(keys.size() + rest.size()) : total, threaded || built != 0);
        }
        if (built != 0 && (built % 100u) == 0)
            ::renddx9abi::logf("[WARMUP] %u built, %u cached, %u dead of %u so far (%lu ms)",
                               built, cached, failed, total, now - startTick);
    }

#if defined(BF2_GFX_DX11)
    ::bf2gfx11::linkAheadPause(false);
    if (::bf2gfx11::shaderThreads() != 0)
        ::bf2gfx11::shaderLaterStart();        // BF2_SHADER_QUICK=3: what the optimiser has not seen yet
#endif
    loadStat->m_unknown08 = false;             // a remembered effect whose file is gone returns early and leaves it set
    state.warmupProbe = false;
    state.warmupDone = true;
    ::renddx9abi::logf("[WARMUP] done: %u permutation(s): %u compiled, %u already cached, %u dead, "
                       "%u skipped, %lu ms", total, built, cached, failed, skipped,
                       ::GetTickCount() - startTick);
    if (state.refused != 0)
        ::renddx9abi::logf("[WARMUP] %u profile attempt(s) refused on the way to an effect that was built; normal with Direct3D 9, "
                           "the game asks for the old pixel profiles first", state.refused);
#if defined(BF2_GFX_DX11)
    if (::bf2gfx11::makesShaderPack())         // BF2_SHADER_PACKMAKE
    {
        // The other settings can take hours. A pack for the settings of this game is there from now on, so the maker can stop the game early.
        if (!::bf2gfx11::packsOwnSettingsOnly())
            ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE, first without the other settings: %s", ::bf2gfx11::writeShaderPack().c_str());
        ::bf2gfx11::linkAheadPause(true);
        state.warmupDone = false;
        packVariants(keys);
        state.warmupDone = true;
        ::bf2gfx11::linkAheadPause(false);
        ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE: %s", ::bf2gfx11::writeShaderPack().c_str());
    }
#endif
#endif
}

namespace {
// [CHOSEN, not recovered] Milliseconds that the first frames of this level may still wait for known pipelines (Platform/Gfx11/d9/LinkAhead.h), and how many of them may. BF2_DX12_PIPEWAIT, 0 = no wait.
unsigned int g_pipeWaitMs = 0;
unsigned int g_pipeWaitFrames = 0;
}

void effectManagerLevelRuns()
{
#if defined(_WIN32) && defined(BF2_GFX_DX11)
    if (g_pipeWaitFrames != 0)
    {
        --g_pipeWaitFrames;
        const unsigned int waited = ::bf2gfx11::linkAheadFinish(g_pipeWaitMs);
        g_pipeWaitMs -= waited < g_pipeWaitMs ? waited : g_pipeWaitMs;
    }
    ShaderPrecompile::restLevelRuns();
    // BF2_SHADER_PACKMAKE: the pack of the loading screen lacks what the level asked for after it: compute shaders, links that only a draw knows.
    static const bool makes = ::bf2gfx11::makesShaderPack();
    static unsigned int frames = 0;
    if (makes && ++frames % 1000u == 0 && ::bf2gfx11::notedSincePack() != 0)
        ::renddx9abi::logf("[WARMUP] BF2_SHADER_PACKMAKE: %s", ::bf2gfx11::writeShaderPack().c_str());
#endif
}

namespace {
bool g_warmupWanted = false;
}

// [CHOSEN, not recovered] A level is about to load and its shader files are chosen. The warm-up takes minutes when the shader store is empty, so it
// waits for the loading screen: the event comes from GameLogic::beginLoadStats, before the first object of the level is read. What the loading
// screen itself has to build until then is no miss.
void effectManagerWarmLater()
{
    g_warmupWanted = true;
    static const char* const wait = std::getenv("BF2_DX12_PIPEWAIT");
    g_pipeWaitMs = wait && *wait ? static_cast<unsigned int>(std::atoi(wait) > 0 ? std::atoi(wait) : 0) : 10000u;
    g_pipeWaitFrames = 30u;
#if defined(_WIN32)
    if (d3dxcompile::warmupEnabled())
        d3dxcompile::failState().warmupDone = false;
#endif
}

void effectManagerLoadingScreenReady()
{
    if (!g_warmupWanted)
        return;
    g_warmupWanted = false;
    static_cast<EffectManager*>(g_effectManager)->warmShaderCache();
}


// THE Ra ID3DXInclude handler - off_101E139C, the sub-object's primary table.


namespace {


// [CHOSEN, not recovered] The pattern matched by hand when the file name holds no regex syntax but
// '.' (any character except '\n' and '\r', as in the regex): std::regex cost about 2 ms per effect
// request on macOS (every line of every include, thousands of requests per level load). Same
// result as std::regex_match of the line against the pattern.
bool raIncludeLineMatches(const char* line, const char* lineEnd, const char* fileName)
{
    static const char kDirective[] = "#include";
    const std::size_t directive = sizeof(kDirective) - 1;
    if (static_cast<std::size_t>(lineEnd - line) < directive || ::memcmp(line, kDirective, directive) != 0)
        return false;
    const char* p = line + directive;
    const char* const spaces = p;
    while (p < lineEnd && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\v' || *p == '\f' || *p == '\r'))
        ++p;
    if (p == spaces || p == lineEnd || *p++ != '"')
        return false;
    for (const char* n = fileName; *n; ++n, ++p)
        if (p == lineEnd || (*n == '.' ? (*p == '\n' || *p == '\r') : *p != *n))
            return false;
    if (p == lineEnd || *p++ != '"')
        return false;
    for (; p < lineEnd; ++p)
        if (*p == '\n' || *p == '\r')
            return false;
    return true;
}

// PME("^#include\s+\"<name>\".*", "mg") driven one line at a time. Ra/RaShaderPermutator.cpp
// records why PME itself is not here: it is a third-party pcre wrapper (?match@PME@@, ??apme@@,
// ?getMarkers@PME@@) that this tree does not carry, so the pattern is transcribed verbatim and the
// cursor is written out. `matchEnd` is where PME::getMarkers(0) would put the match's end - the
// byte before the newline, because `.` does not match '\n' but does match the '\r' of a CRLF.
bool raFindIncludeLine(const std::string& text, const char* fileName,
                       std::string::size_type& matchBegin, std::string::size_type& matchEnd)
{
    const bool literal = ::strpbrk(fileName, "\\^$*+?()[]{}|") == 0;
    const std::string pattern = literal ? std::string() : "^#include\\s+\"" + std::string(fileName) + "\".*";
    std::regex re;
    if (!literal) try
    {
        re.assign(pattern);
    }
    catch (const std::regex_error&)
    {
        // The shipped pattern embeds the requested file name unescaped, so a name carrying regex
        // punctuation is a pattern PME would accept and std::regex may not. Refusing here leaves
        // the expanded copy un-spliced, which only the (unreachable) ps_1_4 fixup would have read.
        ::renddx9abi::logf("Ra include: the transcribed #include pattern did not compile for "
                           "\"%s\"; the expanded copy is left alone", pattern.c_str());
        return false;
    }

    std::string::size_type from = 0;
    for (;;)
    {
        std::string::size_type rawEnd = text.find('\n', from);
        if (rawEnd == std::string::npos)
            rawEnd = text.size();
        std::string::size_type lineEnd = rawEnd;
        while (lineEnd > from && text[lineEnd - 1] == '\r')
            --lineEnd;

        if (literal ? raIncludeLineMatches(text.data() + from, text.data() + lineEnd, fileName)
                    : std::regex_match(text.begin() + static_cast<std::ptrdiff_t>(from),
                                       text.begin() + static_cast<std::ptrdiff_t>(lineEnd), re))
        {
            matchBegin = from;
            matchEnd   = rawEnd;
            return true;
        }

        if (rawEnd >= text.size())
            return false;
        from = rawEnd + 1;
    }
}


// PE 0x10037470.
// Supplies virtual RaDefines.fx or reads and watches an include, then splices its text
// into the expanded source. Always returns S_OK, including file failures; on open failure
// outBytes remains untouched and the allocated buffer is not released.
long __stdcall raIncludeOpen(void* self, int /*includeType*/, const char* fileName,
                             const void* /*parentData*/, const void** outData,
                             unsigned int* outBytes)
{
    EffectSubObject* const sub = static_cast<EffectSubObject*>(self);
    EffectManager* const  owner = static_cast<EffectManager*>(g_effectManager);

    // [CHOSEN, not recovered] Reject missing callback arguments or an unpublished owner.
    if (!fileName || !outData || !outBytes || !sub || !owner)
    {
        if (outData)  *outData  = 0;
        if (outBytes) *outBytes = 0;
        return 0;                                              // the shipped constant
    }

    if (::_stricmp(fileName, "shaders/RaDefines.fx") == 0
        || ::_stricmp(fileName, "mods/xpack/shaders/RaDefines.fx") == 0)
    {
        std::string defines(owner->shaderDefines());
        defines += owner->debugDefines();
        // [CHOSEN] Two lines are added at this place by different branches; keep both when merging: the next one is
        // the real-water defines (openbf2.water.shaderPhases / shaderFoam, skipped for the foam while
        // openbf2.gfx.enhanced.water is 1); the DX12 water look (ce/feature/dx12-enhanced) adds its own define line here too.
        defines += ::dice::hfe::geom::waterShaderDefines();   // [CHOSEN] openbf2.water.shaderPhases / shaderFoam
        defines += ::dice::hfe::geom::enhancedWaterDefines();   // [CHOSEN] dx12-enhanced: "" while the water switches are off

        const unsigned int size = static_cast<unsigned int>(defines.size());   // a few KB of text
        *outBytes = size;
        char* const buffer = static_cast<char*>(::renddx9abi::engineAlloc(size + 1));
        *outData = buffer;
        if (buffer)
            ::strcpy(buffer, defines.c_str());
    }
    else
    {
        std::string path(fileName);
        // [CHOSEN, not recovered] openbf2.water.shader: the water base include is replaced by our file (the shipped
        // one stays reachable as shaders/openbf2_orig_waterbase.fx). A missing replacement keeps the shipped file.
        if (const char* const replacement = ::dice::hfe::geom::waterShaderInclude(fileName))
        {
            std::string candidate(replacement);
            if (g_Renderer)
                applyModPrefix(candidate);
            RaFileInfo probe;
            if (raGetFileInfo(candidate, probe))
                path = replacement;
            else
                ::dice::hfe::geom::waterShaderMissing(replacement);
        }
        {   // [CHOSEN] dx12-enhanced: a mounted tier zip may carry obf2_bf2_X / obf2_xpack_X for X in the redirect table. Probe first; no file = stock path.
            std::string candidate;
            if (::bf2gfx11::active() && ::dice::hfe::geom::enhancedShaderCandidate(path, candidate))   // D3D9: never redirected, the stock file is read
            {
                if (g_Renderer)
                    applyModPrefix(candidate);
                RaFileInfo probe;
                const bool found = raGetFileInfo(candidate, probe);
                ::dice::hfe::geom::enhancedLogRedirect("ra", fileName, candidate, found);
                if (found)
                    path = candidate;
            }
        }
        if (g_Renderer)
            applyModPrefix(path);

        // Read the setting on every call before opening the file.
        const bool obfuscated = readBoolSetting("GSLoadObfuscated", true);

        RaFileInfo info;
        if (!raGetFileInfo(path, info))
        {
            // AND IT carries ON. 0x1003751D logs EffectManager.cpp:107 and then allocates
            // `info.size + 1` out of a record the probe never filled.
            ::renddx9abi::logf("EffectManager.cpp:107 Can't load effect file: %s", path.c_str());
        }

        char* const buffer = static_cast<char*>(::renddx9abi::engineAlloc(info.size + 1));
        *outData = buffer;

        renddx9abi::HostStream* const file = raOpen(path, 2, 0);
        if (!file)
        {
            ::renddx9abi::logf("EffectManager.cpp:114 Can't load effect file: %s", path.c_str());
            return 0;
        }

        *outBytes = buffer ? file->read(buffer, info.size) : 0;
        file->release();

        if (*outBytes != info.size)
        {
            ::renddx9abi::logf("EffectManager.cpp:122 Can't load whole file: %s", path.c_str());
            return 0;
        }

        buffer[info.size] = 0;
        if (obfuscated)
            deobfuscateShader(reinterpret_cast<unsigned char*>(buffer), info.size);

        // PE 0x100376C8: insert before registering, and ignore the returned resolved path.
        if (sub->watched.find(path) == sub->watched.end())
        {
            sub->watched.insert(path);
#if !defined(_MSC_VER)
            // [CHOSEN, not recovered] The native provider uses its C++ interface.
            static_cast<io::IFileChangeManager*>(static_cast<void*>(::dice::hfe::fileChangeManager))
                ->addListener(reinterpret_cast<io::IFileChangeListener*>(&sub->vptr2), path, 3);
#else
            static_cast<IFileChangeManagerPe*>(static_cast<void*>(::dice::hfe::fileChangeManager))
                ->addListener(reinterpret_cast<IBase*>(&sub->vptr2), path, 3);
#endif
        }
    }

    // The splice. `"^#include\\s+\"" + fileName + "\".*"`, PME flags "mg", applied to the expanded
    // copy until no match remains.
    {
        for (;;)
        {
            // PE 0x10037878: basic_string(const char*) from c_str(), so the copy stops at an embedded NUL.
            std::string text(sub->text.c_str());
            std::string::size_type begin = 0;
            std::string::size_type end   = 0;
            if (!raFindIncludeLine(text, fileName, begin, end))
                break;

            const unsigned int bytes = *outBytes;
            const char* const  data  = static_cast<const char*>(*outData);

            std::string spliced;
            spliced.reserve(text.size() + bytes);
            spliced.append(text, 0, begin);
            if (data && bytes)
                spliced.append(data, bytes);
            spliced.append(text, end, text.size() - end);

            // std::string::operator=(char const*) at so an embedded NUL truncates
            // here in the original too.
            sub->text = spliced.c_str();
        }
    }

    return 0;
}

// sub_10037450, 0x10037450, 21 B - ID3DXInclude::Close, slot +0x04. `bf_free(pData); return 0;`
// with no null test of its own.
long __stdcall raIncludeClose(void* /*self*/, const void* data)
{
    ::renddx9abi::engineFree(const_cast<void*>(data));
    return 0;
}

void* const kRaIncludeVtable[2] =
{
    reinterpret_cast<void*>(&raIncludeOpen),     // +0x00
    reinterpret_cast<void*>(&raIncludeClose)     // +0x04
};

void* raIncludeVtable()
{
    return const_cast<void**>(kRaIncludeVtable);
}

} // anonymous namespace


// Shader-directory loading helpers.
// Flag bit 0 loads bare shaders/*.mfx; bit 1 scans mod-prefixed rashader*.fx;
// bit 2 additionally builds those shaders immediately. STM/SM/BM master shaders use the
// meta-effect path and are excluded from the ordinary scan.
// [PLATFORM] compatibility builds retain a reporting seam because the host file-list ABI
// is unavailable; native builds perform the scan.
namespace {

// sub_10041AC0 - see the block above.  The argument is already lowercased.
bool raIsLoadableShaderFx(const char* lowered)
{
    bool candidate = false;
    if (::strstr(lowered, "rashader") != 0 && ::strstr(lowered, ".fx") != 0)
        candidate = (::strstr(lowered, "common") == 0);

    return candidate
        && ::strncmp(lowered, "obf2_", 5) != 0   // [CHOSEN, not recovered] dx12-enhanced: overrides are only read through the redirect table
        && ::_stricmp(lowered, "rashaderSTM.fx") != 0
        && ::_stricmp(lowered, "rashaderSM.fx")  != 0
        && ::_stricmp(lowered, "rashaderBM.fx")  != 0;
}

} // anonymous namespace

int raLoadAllShaders(RaShaderTable* table, unsigned char flags)
{
    static_cast<EffectManager*>(g_effectManager)->resetEffects();

    {
        const std::string defaultName("default");
        table->defaultShader = findOrCreateShader(table, defaultName, false);   // +0x84
    }

    int created = 0;

    std::list< ::dice::hfe::io::FileInfo> files;

    if (::dice::hfe::fileManager)
    {
        const ::renddx9abi::HostString bare =
            ::renddx9abi::makeHostString(std::string("shaders/"));
        ::dice::hfe::fileManager->findFiles(bare, false, files);         // vslot +0x34
    }
    shaderset::addFiles(files);                                          // [CHOSEN, not recovered]

    if ((flags & 1u) != 0)
    {
        for (std::list< ::dice::hfe::io::FileInfo>::const_iterator it = files.begin();
             it != files.end(); ++it)
        {
            // sub_10075180 on the entry name, then sub_100750C0 against std::string("mfx") over 3 chars.
            if (!equalsIgnoreCase(extractFileExt(it->name), std::string("mfx"), 3))
                continue;

            std::string full("shaders/");
            full += it->name.c_str();

            // The flag is the table's own +0xB4 - the same byte refillMemoryFiles reads one
            // indirection later to decide whether a MetaFx writes its generated files out.
            static_cast<EffectManager*>(g_effectManager)->loadMetaFx(full, table->byteB4 != 0);
        }
    }

    static_cast<EffectManager*>(g_effectManager)->refillMemoryFiles();

    std::string modRoot("shaders/");
    if (g_Renderer)
        applyModPrefix(modRoot);

    files.clear();                                                       // sub_10043B60(0, ...)
    if (::dice::hfe::fileManager)
    {
        const ::renddx9abi::HostString prefixed = ::renddx9abi::makeHostString(modRoot);
        ::dice::hfe::fileManager->findFiles(prefixed, false, files);
    }
    if (!files.empty())
        shaderset::addFiles(files);                                      // [CHOSEN, not recovered]

    if ((flags & 2u) != 0)
    {
        for (std::list< ::dice::hfe::io::FileInfo>::const_iterator it = files.begin();
             it != files.end(); ++it)
        {
            // sub_10074E80 is `copy then sub_10074D10`, and sub_10074D10 is the pathToLower this
            // file already uses twice above; written out rather than reaching into RaShader.cpp's
            // file-local copy of the pair.
            std::string lowered(it->name.c_str());
            pathToLower(lowered);
            if (!raIsLoadableShaderFx(lowered.c_str()))
                continue;

            std::string stem;
            raCacheStem(stem, lowered);
            if (stem.size() < 8u)
                continue;                                                 // see the note above

            const std::string name(stem.c_str() + 8);                    // substr(8) - "rashader"
            RaShader* const shader = findOrCreateShader(table, name, false);

            if ((flags & 4u) != 0 && shader)
                shader->slot04();

            ++created;
        }
    }

    ::renddx9abi::logf("Ra: shaders/* load pass - %u file(s) scanned, %d Ra shader(s) created "
                       "(flags 0x%02X)",
                       static_cast<unsigned int>(files.size()), created,
                       static_cast<unsigned int>(flags));

    return created;
}


} // namespace Ra


} // namespace dx9rend

} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
