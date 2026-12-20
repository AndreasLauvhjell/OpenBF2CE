#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif


// Static-mesh silhouette rendering for lightmap generation and shadow passes.


#include "StaticMesh.h"

// RendDX9-only, like every StaticMesh TU: the engine and client globs compile this file as an
// empty translation unit, exactly as they do StaticMesh.cpp.
#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/Frontier.h"        // renddx9abi::logf - the two "removed" arms
#include <string>
#include "../Math/Mat4.h"
#include "../RendDX9/RendDX9Math.h"       // rendmath::constructIdentity, the PE 0x10077A30 product
#include "../RendDX9/QueueProfiler.h"         // the silhouette draw's profiler scope
#include "../RendDX9/RendDX9Base.h"           // the effect seams, rendererGetRenderView
#include "../RendMisc/IRenderView.h"
#include "StaticMeshRenderer.h"               // the shadow effect, the declarations, the flags
#include "StaticMeshTemplate.h"
#include "../Core/Mt/EditorJobs.h"             // the editor's switches
#include "../RendDX9/Texture.h"
#include "BoxCorners.h"                       // the batch's own visibility test
#include "LightmapGeneration/SilhouetteBatch.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"

namespace dice {
namespace hfe {

namespace dx9rend {
// The stream / draw / state-manager seams, declared per-TU exactly as StaticMesh.cpp and
// SkyDome.cpp declare them (RendDX9Base.h publishes the effect seams but not these).
void vertexBufferBindStream(void* wrapper, unsigned int stream);
void indexBufferBind(void* wrapper);
void vertexDeclarationBind(void* wrapper);
void rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex,
                                  unsigned int minIndex, unsigned int numVertices,
                                  unsigned int startIndex);
void stateManagerPush();
void stateManagerPop();
void* effectD3dxHandle(void* effect);
IDirect3DVertexBuffer9* vertexBufferD3D(void* wrapper);
unsigned int vertexBufferStride(void* wrapper);
IDirect3DIndexBuffer9* indexBufferD3D(void* wrapper);
IDirect3DVertexDeclaration9* vertexDeclarationD3D(void* wrapper);
void stateManagerSetStreamSource(unsigned int stream, IDirect3DVertexBuffer9* vertexBuffer, unsigned int offset,
                                 unsigned int stride);
}

namespace geom {

namespace {

// `push name; lea ecx, local; call string-ctor; ...; call sub_1001E3A0` - the shipped body builds
// a temporary std::string for every parameter lookup.  A formatting helper, not a recovered one.
dx9rend::ShaderParameter* staticMeshShadowParameter(dx9rend::Effect* effect, const char* name)
{
    return dx9rend::effectGetShaderParameterTyped(effect, std::string(name));
}

// [CHOSEN, not recovered] Stream 1 carries the texture coordinates of the alpha test. A mesh with one texture layer (the
// bushes) has no detail stream, and retail then leaves the stream of whatever was drawn before: its leaves are cut with
// another mesh's coordinates, so the shadow depends on the order. Its only coordinates are the base set in stream 0.
// BF2_EDITOR_MT traceUv=0 takes retail's way back.
struct SilhouetteUv { IDirect3DVertexBuffer9* buffer; unsigned int offset; unsigned int stride; };
SilhouetteUv silhouetteUv(const StaticMeshTemplate* t)
{
    static const bool baseSet = mt::editorOption("traceUv", 1) != 0;
    SilhouetteUv uv = { 0, 0, 0 };
    if (t->m_uvStreams[0])
    {
        uv.buffer = dx9rend::vertexBufferD3D(t->m_uvStreams[0]);
        uv.stride = dx9rend::vertexBufferStride(t->m_uvStreams[0]);
    }
    else if (baseSet)
    {
        // Stream 0 as StaticMeshTemplate::buildVertexBuffers packs it: position, normal, base coordinates.
        uv.buffer = dx9rend::vertexBufferD3D(t->m_vertexStream);
        uv.stride = dx9rend::vertexBufferStride(t->m_vertexStream);
        uv.offset = t->m_compressVertexData ? 12u : 24u;
    }
    return uv;
}

} // anonymous namespace


// drawSilhouette - +0x1C.  Attested to StaticMeshLightmapGeneration.cpp line 278.  The fast arm runs
// inside the "StaticMeshSilhouette" QueueProfiler scope (static, guard bit 0 at 0x10264610, object
// 0x102643A8; begin PE 0x10046EE0, end PE 0x10046EF0 at both exits).
// PE 0x10199350
void StaticMesh::drawSilhouette(void* unused, int legacyArm)
{
    StaticMeshTemplate* const t = static_cast<StaticMeshTemplate*>(m_template);
    if (!t->m_loaded)                                                     // +0x4C
        return;

    StaticMeshRenderer* const smr = staticMeshRenderer();
    if (t->m_hasAlphaMaterial || !smr->m_flags60[3])                      // +0x186, +0x63
    {
        drawSilhouetteSlow(unused, legacyArm);
        return;
    }

    static dx9rend::QueueProfiler profiler(std::string("StaticMeshSilhouette"));
    profiler.begin();

    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();  // +0x48
    if (m_byte358)
    {
        fullInvert(*m_transform, m_matrix290);
        m_byte358 = 0;
    }

    if (legacyArm != 0)
    {
        ::renddx9abi::logf("StaticMeshLightmapGeneration.cpp:278 MattiasH removed me");
        dx9rend::QueueProfiler::end();
        return;
    }

    Mat4 worldViewProjection;
    rendmath::constructIdentity(worldViewProjection);                     // 0x10199405
    Mat4 worldView;
    rendmath::constructIdentity(worldView);                               // 0x1019940D
    const Mat4 inverseView(*view->getInverseViewMatrixPtr());             // +0x68, sub_10030DD0
    geometryRendererMatrixProduct(worldView, *m_transform, inverseView);  // 0x10199436 (0x10077A30)
    geometryRendererMatrixProduct(worldViewProjection, worldView,
                                  *view->getProjectionMatrixPtr());       // +0x6C, 0x1019944D
    (void)view->getViewMatrixPtr();                                       // +0x64, discarded

    t->mergeShadowIndexRanges();
    dx9rend::vertexDeclarationBind(smr->m_decl38);                        // +0x38
    dx9rend::vertexBufferBindStream(t->m_vertexStream, 0);
    dx9rend::indexBufferBind(t->m_indexBuffer);
    smr->m_worldViewProj->setValue(&worldViewProjection, 0);              // +0x48, slot +0x18

    dx9rend::effectSetTechniqueByName(smr->m_shadowEffect, std::string("lightmapGeneration"));
    dx9rend::effectBegin(smr->m_shadowEffect);
    dx9rend::effectBeginPass(smr->m_shadowEffect, 0);

    const StaticMeshLod* const lodRecord = m_dword30C;
    dx9rend::rendererDrawIndexedPrimitive(
        lodRecord->mergedPrimitiveCount, t->m_primitiveType,
        static_cast<int>(lodRecord->vertexStart), 0, lodRecord->mergedVertexCount, 0);
    dx9rend::effectEnd(smr->m_shadowEffect);
    dx9rend::QueueProfiler::end();
}


// drawSilhouetteSlow - sub_10198DF0.  Line 207 of the same file.

void StaticMesh::drawSilhouetteSlow(void* unused, int legacyArm)
{
    (void)unused;
    StaticMeshTemplate* const t = static_cast<StaticMeshTemplate*>(m_template);
    StaticMeshRenderer* const smr = staticMeshRenderer();
    dx9rend::Effect* const effect = smr->m_shadowEffect;

    dx9rend::stateManagerPush();
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();  // +0x48
    if (m_byte358)
    {
        fullInvert(*m_transform, m_matrix290);
        m_byte358 = 0;
    }

    {
        const float* const packed = staticMeshPackVec4(
            reinterpret_cast<const float*>(&t->m_decompressScale), 1.0f);    // template +0x138
        staticMeshShadowParameter(effect, "POSUNPACK")->setValue(packed, 0);
    }
    staticMeshShadowParameter(effect, "TEXUNPACK")->setFloat(t->m_uvDecompress);   // +0x24

    if (legacyArm != 0)
    {
        ::renddx9abi::logf("StaticMeshLightmapGeneration.cpp:207 Mattiash removed this");
    }
    else
    {
        Mat4 worldViewProjection = Mat4::getIdentity();
        Mat4 worldView = Mat4::getIdentity();
        const Mat4 inverseView(*view->getInverseViewMatrixPtr());         // +0x68
        worldView.fullMult(*m_transform, inverseView);
        worldViewProjection.fullMult(worldView, *view->getProjectionMatrixPtr());   // +0x6C
        (void)view->getViewMatrixPtr();                                   // +0x64, discarded

        dx9rend::vertexDeclarationBind(t->m_compressVertexData ? smr->m_decl3C : smr->m_decl38);
        dx9rend::vertexBufferBindStream(t->m_vertexStream, 0);
        const SilhouetteUv uv = silhouetteUv(t);                          // +0x158
        if (uv.buffer)
            dx9rend::stateManagerSetStreamSource(1, uv.buffer, uv.offset, uv.stride);
        dx9rend::indexBufferBind(t->m_indexBuffer);
        smr->m_worldViewProj->setValue(&worldViewProjection, 0);

        const unsigned int materialCount = static_cast<unsigned int>(getMaterialCount());
        for (unsigned int i = 0; i < materialCount; ++i)
        {
            StaticMeshMaterial* const material =
                m_dword310->data() + i;
            const ShaderMaterial* const shaderMaterial = material->m_shaderMaterial;   // +0x28
            if (!materialVisible(material, 0))
                continue;

            StaticMeshMaterial* const typed = material;
            const bool alphaTested = typed->m_alphaMode == 2u;
            if (alphaTested)
            {
                staticMeshShadowParameter(effect, "AlphaTest")->setBool(1);     // slot +0x1C
                dx9rend::effectSetTechniqueByName(effect, std::string("lightmapGenerationAlphaTest"));
                staticMeshShadowParameter(effect, "TEXLAYER0")->setValue(
                    shaderMaterial->textures[1], 0);
            }
            else
            {
                dx9rend::effectSetTechniqueByName(effect, std::string("lightmapGeneration"));
            }
            dx9rend::effectBegin(effect);
            dx9rend::effectBeginPass(effect, 0);
            dx9rend::rendererDrawIndexedPrimitive(
                typed->m_primitiveCount, t->m_primitiveType,
                static_cast<int>(typed->m_vertexStart), 0,
                typed->m_vertexCount, typed->m_indexStart);
            dx9rend::effectEnd(effect);
            if (alphaTested)
                staticMeshShadowParameter(effect, "AlphaTest")->setBool(0);
        }
    }

    dx9rend::stateManagerPop();
}

// The trace's grouped silhouettes (SilhouetteBatch.h). The state and the values are drawSilhouetteSlow's.

void SilhouetteBatch::clear()
{
    m_materials.clear();
    m_first.clear();
}

bool SilhouetteBatch::begin()
{
    StaticMeshRenderer* const smr = staticMeshRenderer();
    m_drawCount = 0;
    m_cull = smr->m_flags60[0] != 0;
    if (smr->m_flags60[3] || !smr->m_shadowEffect)
        return false;
    static bool looked = false;
    static Registers found = { 0, 0, 0, false };
    if (!looked)
    {
        looked = true;
        ID3DXEffect* const effect = static_cast<ID3DXEffect*>(dx9rend::effectD3dxHandle(smr->m_shadowEffect));
        D3DXPASS_DESC pass;
        ID3DXConstantTable* table = 0;
        // Both techniques use the same vertex shader.
        if (effect && effect->GetPassDesc(effect->GetPass(effect->GetTechniqueByName("lightmapGenerationAlphaTest"), 0),
                                          &pass) == D3D_OK
            && pass.pVertexShaderFunction
            && D3DXGetShaderConstantTable(pass.pVertexShaderFunction, &table) == D3D_OK && table)
        {
            const char* const names[3] = { "viewProjMatrix", "PosUnpack", "TexUnpack" };
            unsigned int* const registers[3] = { &found.matrix, &found.position, &found.texture };
            int good = 0;
            for (int i = 0; i < 3; ++i)
            {
                D3DXCONSTANT_DESC constant;
                UINT one = 1;
                const D3DXHANDLE handle = table->GetConstantByName(0, names[i]);
                if (!handle || table->GetConstantDesc(handle, &constant, &one) != D3D_OK
                    || constant.RegisterSet != D3DXRS_FLOAT4
                    || (i == 0 && (constant.Class != D3DXPC_MATRIX_COLUMNS || constant.RegisterCount != 4)))
                    continue;
                *registers[i] = constant.RegisterIndex;
                ++good;
            }
            found.good = good == 3;
            table->Release();
        }
        if (!found.good)
            ::renddx9abi::logf("SilhouetteBatch: the shader's registers were not found, the trace draws the retail way");
    }
    m_registers = found;
    return found.good;
}

SilhouetteBatch::Mesh SilhouetteBatch::add(const StaticMesh* mesh)
{
    Mesh result = { mesh, 0, 0 };
    const StaticMeshTemplate* const t = static_cast<const StaticMeshTemplate*>(mesh->m_template);
    if (!t->m_loaded || !mesh->m_transform)
        return result;
    result.count = static_cast<unsigned int>(mesh->getMaterialCount());
    if (!result.count)
        return result;
    const std::pair<std::map<const void*, unsigned int>::iterator, bool> entry =
        m_first.insert(std::make_pair(static_cast<const void*>(mesh->m_dword310->data()),
                                      static_cast<unsigned int>(m_materials.size())));
    result.first = entry.first->second;
    if (entry.second)
        for (unsigned int i = 0; i < result.count; ++i)
        {
            const Material material = { t, mesh->m_dword310->data() + i };
            m_materials.push_back(material);
        }
    return result;
}

void SilhouetteBatch::choose(const Mesh& mesh, const Frustum& frustum, const Mat4& inverseView, const Mat4& projection,
                             unsigned int tile, std::vector<SilhouetteDraw>& out) const
{
    bool ready = false;
    Mat4 worldViewProjection;
    for (unsigned int i = 0; i < mesh.count; ++i)
    {
        const StaticMeshMaterial* const material = m_materials[mesh.first + i].material;
        if (m_cull && BoxCorners(reinterpret_cast<const LocalBoundingBox&>(material->m_bounds),
                                 *mesh.mesh->m_transform).outside(frustum))
            continue;
        if (!ready)
        {
            Mat4 worldView;
            worldView.fullMult(*mesh.mesh->m_transform, inverseView);
            worldViewProjection.fullMult(worldView, projection);
            ready = true;
        }
        out.push_back(SilhouetteDraw());
        out.back().material = mesh.first + i;
        out.back().tile = tile;
        out.back().mesh = mesh.mesh;
        out.back().worldViewProjection = worldViewProjection;
    }
}

// One material's state and its effect, left open for the draws.
void SilhouetteBatch::setState(const Material& entry, const Mat4& worldViewProjection)
{
    const StaticMeshTemplate* const t = entry.mesh;
    StaticMeshRenderer* const smr = staticMeshRenderer();
    dx9rend::Effect* const effect = smr->m_shadowEffect;
    const float* const packed = staticMeshPackVec4(reinterpret_cast<const float*>(&t->m_decompressScale), 1.0f);
    staticMeshShadowParameter(effect, "POSUNPACK")->setValue(packed, 0);
    staticMeshShadowParameter(effect, "TEXUNPACK")->setFloat(t->m_uvDecompress);
    dx9rend::vertexDeclarationBind(t->m_compressVertexData ? smr->m_decl3C : smr->m_decl38);
    dx9rend::vertexBufferBindStream(t->m_vertexStream, 0);
    const SilhouetteUv uv = silhouetteUv(t);
    if (uv.buffer)
        dx9rend::stateManagerSetStreamSource(1, uv.buffer, uv.offset, uv.stride);
    dx9rend::indexBufferBind(t->m_indexBuffer);
    smr->m_worldViewProj->setValue(&worldViewProjection, 0);
    if (entry.material->m_alphaMode == 2u)
    {
        staticMeshShadowParameter(effect, "AlphaTest")->setBool(1);
        dx9rend::effectSetTechniqueByName(effect, std::string("lightmapGenerationAlphaTest"));
        staticMeshShadowParameter(effect, "TEXLAYER0")->setValue(entry.material->m_shaderMaterial->textures[1], 0);
    }
    else
        dx9rend::effectSetTechniqueByName(effect, std::string("lightmapGeneration"));
    dx9rend::effectBegin(effect);
    dx9rend::effectBeginPass(effect, 0);
}

// What the state manager does not see: the same state, straight to the device.
void SilhouetteBatch::setMesh(IDirect3DDevice9* device, const StaticMeshTemplate* t) const
{
    StaticMeshRenderer* const smr = staticMeshRenderer();
    device->SetVertexDeclaration(dx9rend::vertexDeclarationD3D(t->m_compressVertexData ? smr->m_decl3C : smr->m_decl38));
    device->SetStreamSource(0, dx9rend::vertexBufferD3D(t->m_vertexStream), 0, dx9rend::vertexBufferStride(t->m_vertexStream));
    const SilhouetteUv uv = silhouetteUv(t);
    if (uv.buffer)
        device->SetStreamSource(1, uv.buffer, uv.offset, uv.stride);
    device->SetIndices(dx9rend::indexBufferD3D(t->m_indexBuffer));
    const float position[4] = { t->m_decompressScale.x, t->m_decompressScale.y, t->m_decompressScale.z, 1.0f };
    device->SetVertexShaderConstantF(m_registers.position, position, 1);
    const float texture[4] = { t->m_uvDecompress, 0.0f, 0.0f, 0.0f };
    device->SetVertexShaderConstantF(m_registers.texture, texture, 1);
}

void SilhouetteBatch::setMatrix(IDirect3DDevice9* device, const Mat4& matrix) const
{
    float columns[16];
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            columns[4 * row + column] = matrix.m[4 * column + row];
    device->SetVertexShaderConstantF(m_registers.matrix, columns, 4);
}

void SilhouetteBatch::draw(IDirect3DDevice9* device, const std::vector<SilhouetteDraw>* const* tiles, unsigned int count,
                           unsigned int tileSize, unsigned int tilesPerRow, float minZ, float maxZ,
                           void (*flush)(void*), void* context)
{
    dx9rend::Effect* const effect = staticMeshRenderer()->m_shadowEffect;
    dx9rend::stateManagerPush();
    unsigned int sinceFlush = 0;
    for (int alpha = 0; alpha < 2; ++alpha)
    {
        const Material* known = 0;                  // the first draw's: the state manager has this one
        const SilhouetteDraw* knownDraw = 0;
        const StaticMeshTemplate* mesh = 0;         // on the device
        const void* texture = 0;
        const SilhouetteDraw* matrix = 0;           // the last one set: the materials of a mesh in a tile share it
        unsigned int tile = 0xFFFFFFFFu;
        for (unsigned int i = 0; i < count; ++i)
            for (const SilhouetteDraw& item : *tiles[i])
            {
                const Material& entry = m_materials[item.material];
                const StaticMeshMaterial* const material = entry.material;
                if ((material->m_alphaMode == 2u) != (alpha != 0) || !material->m_primitiveCount)
                    continue;
                if (tile != item.tile)
                {
                    tile = item.tile;
                    const D3DVIEWPORT9 viewport = { (tile % tilesPerRow) * tileSize, (tile / tilesPerRow) * tileSize,
                                                    tileSize, tileSize, minZ, maxZ };
                    device->SetViewport(&viewport);
                }
                ++m_drawCount;
                if (!known)
                {
                    known = &entry;
                    knownDraw = matrix = &item;
                    mesh = entry.mesh;
                    texture = material->m_shaderMaterial->textures[1];
                    setState(entry, item.worldViewProjection);
                    dx9rend::rendererDrawIndexedPrimitive(material->m_primitiveCount, entry.mesh->m_primitiveType,
                                                          static_cast<int>(material->m_vertexStart), 0,
                                                          material->m_vertexCount, material->m_indexStart);
                    continue;
                }
                if (mesh != entry.mesh)
                {
                    mesh = entry.mesh;
                    setMesh(device, mesh);
                }
                if (matrix->mesh != item.mesh || matrix->tile != item.tile)
                {
                    matrix = &item;
                    setMatrix(device, item.worldViewProjection);
                }
                if (alpha && texture != material->m_shaderMaterial->textures[1])
                {
                    texture = material->m_shaderMaterial->textures[1];
                    device->SetTexture(0, texture ? static_cast<const dx9rend::EngineTexture*>(texture)->baseTexture : 0);
                }
                device->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(mesh->m_primitiveType),
                                             static_cast<int>(material->m_vertexStart), 0, material->m_vertexCount,
                                             material->m_indexStart, material->m_primitiveCount);
                if (flush && ++sinceFlush > 1500)
                {
                    flush(context);
                    sinceFlush = 0;
                }
            }
        if (!known)
            continue;
        // The state manager only skips what it believes is set, so the device gets the first draw's state back.
        setMesh(device, known->mesh);
        setMatrix(device, knownDraw->worldViewProjection);
        if (alpha)
        {
            const dx9rend::EngineTexture* const first =
                static_cast<const dx9rend::EngineTexture*>(known->material->m_shaderMaterial->textures[1]);
            device->SetTexture(0, first ? first->baseTexture : 0);
        }
        dx9rend::effectEnd(effect);
        if (alpha)
            staticMeshShadowParameter(effect, "AlphaTest")->setBool(0);
    }
    dx9rend::stateManagerPop();
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
