// Material ctor/apply/dtor are attested to Geom/BundledMeshTemplate.cpp.
// [INFERRED] split TU, kept beside its recovered owner. BF2 1.50 PE only.
#ifdef BF2_IMAGE_RENDDX9
#include <atomic>
#include <cstdint>
#include <mutex>
#include "../../RendDX9Abi/ThunkAbi.h"
#include "BundledMeshMaterial.h"
#include "BundledMeshTemplate.h"
#include "EnhancedSurface.h"
#include "../RendDX9/Ra/RaShader.h"
#include "../../RendDX9Abi/BfMemory.h"
#include "../../RendDX9Abi/EngineFile.h"
#include "../../RendDX9Abi/Frontier.h"
#include <cstdlib>
#include <new>

namespace dice { namespace hfe { namespace geom {
namespace {
namespace Ra = ::dice::hfe::dx9rend::Ra;
void pushDescriptor(BundledMeshMaterial::ElementList& v, const Ra::RaVertexElementDesc* value)
{
    v.push_back(value);
}

// off_101E2428 is the real abstract material base: one deleting destructor and
// eight _purecall slots, read fresh alongside100ED400. These are retail pure slots.
extern "C" int __cdecl _purecall(void);
void* RD9_THUNK destroyedMaterialDestroy(void* self RD9_THUNK_EDX, unsigned char flags);
void* const kDestroyedMaterialTable[] = {
    reinterpret_cast<void*>(&destroyedMaterialDestroy),
    reinterpret_cast<void*>(&_purecall), reinterpret_cast<void*>(&_purecall),
    reinterpret_cast<void*>(&_purecall), reinterpret_cast<void*>(&_purecall),
    reinterpret_cast<void*>(&_purecall), reinterpret_cast<void*>(&_purecall),
    reinterpret_cast<void*>(&_purecall), reinterpret_cast<void*>(&_purecall)
};
void* RD9_THUNK destroyedMaterialDestroy(void* self RD9_THUNK_EDX, unsigned char flags)
{
    *static_cast<void* const**>(self) = kDestroyedMaterialTable;
    if (flags & 1) ::renddx9abi::engineFree(self);
    return self;
}
}

// The abstract material table restored by all three mesh-material destructors (PE 0x101E2428).
void* const* materialDestroyedVtable()
{
    return kDestroyedMaterialTable;
}

// Run the shared base destructor without freeing its storage (PE 0x10048C40, flags=0).
void materialRestoreBaseVtable(void* material)
{
    destroyedMaterialDestroy(material RD9_THUNK_ARG, 0);
}

//Descriptor selection is ordered, and the two template virtual queries
// are unconditional. Missing tangent support logs the shipped diagnostic.
// The element list and the declaration map (head node 0x100493C0) are default-constructed empty.
// PE 0x100E9520: the descriptor addresses, their order and the line 111 diagnostic follow the listing.
BundledMeshMaterial::BundledMeshMaterial(BundledMeshTemplate* templ, bool hasUv1, bool hasTangent)
{
    m_dword04 = 0;
    m_template = templ;
    m_state = 0;
    Ra::raMaterialParametersConstruct(m_parameters);
    m_kind = 0;
    m_vertexStart = m_indexStart = m_primitiveCount = m_vertexCount = m_primitiveType = 0;
    m_vertexBuffer = m_indexBuffer = 0;
    m_vertexStride = 0;
    const bool compressed = m_template->getCompressVertexData();
    const bool normal16 = m_template->slot_0x84();
    pushDescriptor(m_elements, compressed ? &Ra::g_desc_1023ED9C : &Ra::g_desc_1023EF04);
    pushDescriptor(m_elements, compressed ? (normal16 ? &Ra::g_desc_1023EF54 : &Ra::g_desc_1023EE14)
                                         : &Ra::g_desc_1023EF7C);
    pushDescriptor(m_elements, &Ra::g_desc_1023EEDC);
    pushDescriptor(m_elements, compressed ? &Ra::g_desc_1023EDEC : &Ra::g_desc_1023ED4C);
    if (hasUv1) pushDescriptor(m_elements, compressed ? &Ra::g_desc_1023EE8C : &Ra::g_desc_1023F01C);
    if (hasTangent)
        pushDescriptor(m_elements, compressed ? (normal16 ? &Ra::g_desc_1023EDC4 : &Ra::g_desc_1023EEB4)
                                             : &Ra::g_desc_1023EFF4);
    else
        ::renddx9abi::logf("BundledMeshTemplate.cpp:111: tl: Material created _without_ tangent support. "
                          "Something must be wrong! (because we haven't implemented this yet!!)");
}

//100ED400, then100ED3D0's deleting flag. The state is released by the template,
// before invoking this body; the material destructor itself does not release it.
// The containers are emptied at their shipped points; their storage goes with their own
// destructors after this body.
BundledMeshMaterial::~BundledMeshMaterial()
{
    destroyMembers();
}
// [CHOSEN, not recovered] BF2_DX_CTXSPLIT=1: as in StaticMeshMaterial.cpp. Each thread remembers the declaration it found for a material and shader, so that the common case takes no lock;
// every material that goes makes all remembered ones invalid.
namespace {
std::atomic<unsigned int> g_bundledRecordsGone(1);
struct KeptDeclaration { const void* material; unsigned int key, gone; IDirect3DVertexDeclaration9* declaration; };
KeptDeclaration* keptDeclaration(const void* material)
{
    static const bool on = [] { const char* const e = std::getenv("BF2_DX_CTXSPLIT"); return e && e[0] == '1'; }();
    static thread_local KeptDeclaration s_kept[256] = {};
    return on ? &s_kept[(static_cast<unsigned int>(reinterpret_cast<std::uintptr_t>(material) >> 4) * 2654435761u) >> 24] : 0;
}
}
void BundledMeshMaterial::destroyMembers()
{
    g_bundledRecordsGone.fetch_add(1, std::memory_order_acq_rel);
    m_declarations.clear();
    m_elements.clear();
    Ra::raMaterialParametersDestroy(m_parameters);
    *reinterpret_cast<void* const**>(this) = kDestroyedMaterialTable;
}
void* BundledMeshMaterial::destroy(unsigned char flags)
{
    this->~BundledMeshMaterial();
    if (flags & 1) ::renddx9abi::engineFree(this);
    return this;
}

//starvation refuses before inserting. Bind order is stream, declaration,
// indices. Declarations belong to the process-wide cache and are not released here.
// PE 0x100E9840 (starvation diagnostic is BundledMeshTemplate.cpp line 137)
bool BundledMeshMaterial::applyStreams(void* shaderState)
{
    Ra::RaShader* const shader = static_cast<Ra::RaShader*>(shaderState);
    const unsigned int key = static_cast<unsigned int>(shader->m_buildSerial);
    // [CHOSEN, not recovered] drawing contexts: two threads may draw one material, the map is looked up and filled under a lock (released before the bind)
    KeptDeclaration* const kept = keptDeclaration(this);
    const unsigned int gone = g_bundledRecordsGone.load(std::memory_order_acquire);
    IDirect3DVertexDeclaration9* declaration = kept && kept->material == this && kept->key == key && kept->gone == gone ? kept->declaration : 0;
    if (!declaration)
    {
    static std::mutex s_declarationLock;
    std::unique_lock<std::mutex> declarationLock(s_declarationLock);
    DeclarationMap::iterator node = m_declarations.find(key);
    if (node == m_declarations.end())
    {
        enhancedSurfaceSize(bundledMeshMaterialParameters(this));       // [CHOSEN, not recovered] openbf2.gfx.enhanced.closeDetail: the pictures are loaded now
        Ra::RaStreamRequirements* required = Ra::raStreamRequirementsCreate(shader->m_requiredVertexElements);
        Ra::RaDeclarationBuilder builder;
        Ra::raDeclarationBuilderConstruct(builder);
        if (Ra::raStreamRequirementsConsume(required, m_elements))
            Ra::raDeclarationBuilderAddStream(builder, m_elements);
        if (Ra::raStreamRequirementsStarving(required))
        {
            char missing[1024];
            Ra::raStreamRequirementsDescribe(required, missing, sizeof(missing));
            ::renddx9abi::logf("BundledMeshTemplate.cpp:137: Starving streams in the shader %s, %s",
                              shader->m_name.c_str(), missing);
            Ra::raDeclarationBuilderDestroy(builder);
            Ra::raStreamRequirementsDestroy(required);
            return false;
        }
        m_declarations[key] =
            Ra::raVertexDeclarationCached(Ra::raDeclarationBuilderFinish(builder), Ra::raRendererDevice());
        node = m_declarations.find(key);
        Ra::raDeclarationBuilderDestroy(builder);
        Ra::raStreamRequirementsDestroy(required);
    }
    declaration = node->second;
    if (kept)
    {
        const KeptDeclaration found = { this, key, gone, declaration };
        *kept = found;
    }
    }
    dx9rend::stateManagerSetStreamSource(0, static_cast<IDirect3DVertexBuffer9*>(m_vertexBuffer), 0, m_vertexStride);
    dx9rend::stateManagerSetVertexDeclaration(declaration);
    dx9rend::stateManagerSetIndices(static_cast<IDirect3DIndexBuffer9*>(m_indexBuffer));
    return true;
}
int BundledMeshMaterial::getVertexCount() { return m_vertexCount; }
int BundledMeshMaterial::getBaseVertexIndex() { return -1; }
int BundledMeshMaterial::getPrimitiveCount() { return m_primitiveCount; }
int BundledMeshMaterial::getPrimitiveType() { return m_primitiveType; }
int BundledMeshMaterial::getVertexStart() { return m_vertexStart; }
int BundledMeshMaterial::getIndexOffset() { return 0; }
int BundledMeshMaterial::getIndexStart() { return m_indexStart; }

} } }
#endif
