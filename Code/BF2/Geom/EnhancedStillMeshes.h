// [CHOSEN, not recovered] The still meshes of a level as simple draws, for pictures that are taken from somewhere else than the camera: the sun (EnhancedSunMap.cpp) and the lamps
// (EnhancedLampShadow.cpp). The game thread makes the draws, the draw thread sends them. They hold pointers to the buffers of the templates, see the rule for threads in EnhancedSunMap.h.
#pragma once
#include "IGeometryTemplate.h"
#include "MeshDetail.h"                 // openbf2.gfx.autoLod
#include "StaticMesh.h"
#include "StaticMeshRenderer.h"
#include "StaticMeshTemplate.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend {
void vertexBufferBindStream(void* wrapper, unsigned int stream);
void indexBufferBind(void* wrapper);
void vertexDeclarationBind(void* wrapper);
void rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);
}

namespace geom { namespace stillmeshes {

constexpr unsigned int kStaticMeshClass = 0x870CA653u;     // StaticMeshTemplate::getClassId

struct Draw                                        // one material of one object
{
    void* vertices;                                // buffers of the template
    void* indices;
    void* leafCoordinates;                         // second stream, only for a material with holes whose coordinates lie there
    void* holes;                                   // texture whose alpha has the holes, null = closed
    void* declaration;
    float world[16];
    float unpack[4];                               // size of the packed positions, w = size of the packed texture coordinates
    const StaticMeshMaterial* material;            // for its first vertex, which is read at the draw: mergeShadowIndexRanges changes it and the indices once for each template
    unsigned int primitives, type, minIndex, vertexCount, startIndex;
    unsigned int sides;                            // lamps: bit for each side of the picture that the object can be in
    unsigned int corner;                           // sun: 1 to 4 = one of four draws, each a quarter of a texel to another corner. 0 = drawn once
};

// openbf2.gfx.autoLod: a heavy model of a mod gives its coarser list when that is wrong by less than this part of a texel of the picture. The eye sees the finer mesh, and it must not lie in the shade
// of a coarser copy of itself, so this is less than the depth that the shaders allow.
constexpr double kListError = 0.25;

// The longest axis of a place.
inline double stretchOf(const Mat4& world)
{
    const float* const m = world.m;
    double most = 0.0;
    for (int i = 0; i < 3; ++i)
        most = (std::max)(most, static_cast<double>(m[4 * i]) * m[4 * i] + static_cast<double>(m[4 * i + 1]) * m[4 * i + 1] + static_cast<double>(m[4 * i + 2]) * m[4 * i + 2]);
    return std::sqrt(most);
}

// texel: metres in the world of one texel of the picture where the object stands. It must not depend on the camera, or the edges of the shadows move.
inline void addMaterials(const StaticMeshTemplate& mesh, int geom, const Mat4& place, const StaticMeshRenderer& renderer, std::vector<Draw>& out, double texel, unsigned int sides = 0)
{
    if (geom < 0 || static_cast<std::size_t>(geom) >= mesh.m_materials.size() || mesh.m_materials[geom].empty()) return;
    for (const StaticMeshMaterial& material : mesh.m_materials[geom][0])       // the finest version: a wall must not lie in the shade of a coarser copy of itself
    {
        if (material.m_alphaMode == 1u || !material.m_shaderMaterial) continue;                                         // glass
        Draw d = {};
        d.vertices = mesh.m_vertexStream;
        d.indices = mesh.m_indexBuffer;
        d.declaration = mesh.m_compressVertexData ? renderer.m_decl34 : renderer.m_decl2C;
        if (material.m_alphaMode == 2u)                                        // leaves, wire fences: coordinates as StaticMesh::drawShadowMap
        {
            const ShaderMaterial& shader = *material.m_shaderMaterial;
            const bool ownCoordinates = !mesh.m_isVegetation && shader.shaderCombo != 10u && shader.shaderCombo != 0u;
            d.holes = shader.textures[ownCoordinates ? 2 : 1];                 // the wire of a fence is in the detail picture, and its coordinates too. The game takes [1] here: the fence is then a closed wall
            if (d.holes && ownCoordinates)
            {
                d.leafCoordinates = mesh.m_streamIndexA >= 0 && mesh.m_streamIndexA < 5 ? mesh.m_uvStreams[mesh.m_streamIndexA] : 0;
                if (d.leafCoordinates) d.declaration = renderer.m_decl30;
                else d.holes = 0;
            }
        }
        std::memcpy(d.world, place.m, sizeof(d.world));
        d.unpack[0] = mesh.m_decompressScale.x; d.unpack[1] = mesh.m_decompressScale.y; d.unpack[2] = mesh.m_decompressScale.z;
        d.unpack[3] = mesh.m_uvDecompress;
        d.primitives = static_cast<unsigned int>(material.getPrimitiveCount());
        d.type = static_cast<unsigned int>(material.getDword1F0());
        d.material = &material;
        d.minIndex = static_cast<unsigned int>(material.slot_0x1C());
        d.vertexCount = static_cast<unsigned int>(material.getVertexCount());
        d.startIndex = static_cast<unsigned int>(material.getIndexStart());
        if (mesh.m_detail)
        {
            const double stretch = stretchOf(place);
            if (stretch > 0.0) meshdetail::rangeForError(mesh.m_detail, static_cast<float>(kListError * texel / stretch), d.startIndex, d.primitives);
        }
        d.sides = sides;
        if (d.primitives) out.push_back(d);
    }
}

// The ball round an object in the world. Returns its radius.
inline double ballOf(MeshBounds& bounds, const Mat4& world, float (&middle)[3])
{
    if (bounds.dirty) meshBoundsFinalize(bounds);
    const float* const m = world.m;
    const Vec3& c = bounds.center;
    for (int i = 0; i < 3; ++i) middle[i] = c.x * m[i] + c.y * m[4 + i] + c.z * m[8 + i] + m[12 + i];
    return bounds.radius * stretchOf(world);
}

inline StaticMeshTemplate* drawable(IGeometryTemplate* geometry)
{
    if (!geometry || geometry->getClassId() != kStaticMeshClass) return 0;
    StaticMeshTemplate* const mesh = static_cast<StaticMeshTemplate*>(geometry);
    return mesh->m_loaded && mesh->m_vertexStream && mesh->m_indexBuffer && !mesh->m_isWater && !mesh->m_isRoad ? mesh : 0;
}

// Draw thread, inside a pass that has the values of this draw.
inline void drawNow(const Draw& d)
{
    dx9rend::vertexBufferBindStream(d.vertices, 0);
    if (d.leafCoordinates) dx9rend::vertexBufferBindStream(d.leafCoordinates, 1);
    dx9rend::indexBufferBind(d.indices);
    dx9rend::vertexDeclarationBind(d.declaration);
    dx9rend::rendererDrawIndexedPrimitive(d.primitives, d.type, static_cast<int>(d.material->getVertexStart()), d.minIndex, d.vertexCount, d.startIndex);
}

} } } }
