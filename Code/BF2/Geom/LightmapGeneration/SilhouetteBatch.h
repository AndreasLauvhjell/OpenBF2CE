// [CHOSEN, not recovered] The lightmap trace's silhouettes of a whole batch.
//
// Retail sets the whole effect again for every mesh in every tile. Every silhouette is black and a tile only counts the
// light that is left, so the order does not matter. Here the solid ones of all tiles are drawn first, then the alpha-tested
// ones: the effect is set twice per batch, and between two draws only the mesh, the matrix and the tile change, straight on
// the device. Tile after tile, because a new viewport is what costs the graphics card most. Choosing the draws and their
// matrices is the job pool's work (choose). BF2_EDITOR_MT traceGroups=0 takes it back.
#ifdef BF2_IMAGE_RENDDX9
#ifndef BF2_GEOM_LIGHTMAPGENERATION_SILHOUETTEBATCH_H
#define BF2_GEOM_LIGHTMAPGENERATION_SILHOUETTEBATCH_H

#include "../../Math/Mat4.h"

#include <map>
#include <vector>

struct IDirect3DDevice9;

namespace dice {
namespace hfe {
struct Frustum;
namespace geom {

class StaticMesh;
class StaticMeshMaterial;
class StaticMeshTemplate;

// One material of one mesh in one tile.
struct SilhouetteDraw
{
    unsigned int material;          // index in SilhouetteBatch's list
    unsigned int tile;
    const StaticMesh* mesh;
    Mat4         worldViewProjection;
};

class SilhouetteBatch
{
public:
    // Where a mesh's materials are in the list. count 0: nothing to draw.
    struct Mesh { const StaticMesh* mesh; unsigned int first; unsigned int count; };

    // False when the shader's matrix register is not found, or the renderer wants the fast arm: then the caller draws
    // the retail way. Main thread.
    bool begin();
    void clear();
    // Lists the materials of the mesh's selected lod (once per lod). Main thread.
    Mesh add(const StaticMesh* mesh);

    // Adds the visible materials of `mesh` to `out`. Any thread; it only reads.
    void choose(const Mesh& mesh, const Frustum& frustum, const Mat4& inverseView, const Mat4& projection,
                unsigned int tile, std::vector<SilhouetteDraw>& out) const;

    // Draws every list in `tiles`, each the draws of one tile. Tiles are `tileSize` square, `tilesPerRow` in a row. Main thread, in a scene.
    // `flush` is called now and then, so that the graphics card starts early.
    void draw(IDirect3DDevice9* device, const std::vector<SilhouetteDraw>* const* tiles, unsigned int count,
              unsigned int tileSize, unsigned int tilesPerRow, float minZ, float maxZ,
              void (*flush)(void*), void* context);

    unsigned int drawCount() const { return m_drawCount; }

private:
    struct Material { const StaticMeshTemplate* mesh; const StaticMeshMaterial* material; };
    struct Registers { unsigned int matrix, position, texture; bool good; };     // the vertex shader's constants
    void setMesh(IDirect3DDevice9* device, const StaticMeshTemplate* t) const;
    void setMatrix(IDirect3DDevice9* device, const Mat4& matrix) const;
    void setState(const Material& material, const Mat4& worldViewProjection);

    std::vector<Material>                     m_materials;
    std::map<const void*, unsigned int>       m_first;          // per lod's material list
    Registers                                 m_registers;
    bool                                      m_cull;
    unsigned int                              m_drawCount;
};

} // namespace geom
} // namespace hfe
} // namespace dice

#endif
#endif // BF2_IMAGE_RENDDX9
