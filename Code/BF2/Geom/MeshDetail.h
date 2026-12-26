#ifndef BF2_GEOM_MESHDETAIL_H
#define BF2_GEOM_MESHDETAIL_H

// [CHOSEN, not recovered] openbf2.gfx.autoLod. Coarser index lists for heavy materials, made while the mesh loads, for the
// models of modders: a model made for 2026 has triangles smaller than a pixel already at a few metres, and each of them costs.
// The switch is the largest error in pixels that is allowed on the screen, 0 = off. A material takes part if it is opaque and
// has autoLodTriangles triangles or more. The lists lie behind the others in the index buffer of the mesh and use the same
// vertices, so nothing else changes: not the shaders, not the vertex data, not the levels of detail of the author.
// The switch has to be on when the map loads. Turned to 0 later, the full lists are drawn again at once.

#include <atomic>
#include <vector>

#include "../Math/Mat4.h"

namespace dice {
namespace hfe {
namespace dx9rend { struct RenderQueueEntry; }
namespace geom {

class MeshTemplate;
struct MeshDetail;          // the coarser lists of one mesh, MeshTemplate::m_detail

namespace meshdetail {

std::atomic<float>& allowedPixels();        // openbf2.gfx.autoLod
std::atomic<int>&   minTriangles();         // openbf2.gfx.autoLodTriangles

// One material of a mesh that is loading.
struct Range
{
    unsigned int indexStart, primitiveCount, vertexStart, vertexCount;
    unsigned int lod;       // materials with the same number are drawn together: their common borders stay as they are
    bool keep;              // not opaque: it keeps its full list and counts only for the borders
};

// Makes the lists and puts them behind the index data of the template. Runs after the materials are merged and before the
// buffers are built. Does nothing if the switch is off or no material is heavy enough.
void build(MeshTemplate& mesh, const std::vector<Range>& ranges);
void destroy(MeshDetail* detail);

// The vertices of a material moved by `delta` inside its buffer: the coarser lists get the same shift as the full one.
void shiftIndices(const MeshDetail* detail, unsigned int indexStart, unsigned short* indices, unsigned short delta);

// The draw of one object. While it lives, every queue entry of this thread with a heavy material of the mesh takes the
// coarsest list whose error stays below the allowed one, and range() does the same for a draw without an entry.
class Scope
{
public:
    // `places`: where the parts of the object stand (one for a mesh in one piece). ownView: the mesh has its own field of view.
    Scope(const MeshDetail* detail, const Mat4* const* places, unsigned int count, bool ownView);
    ~Scope();
    // True = the start and the number of triangles were replaced.
    bool range(unsigned int& indexStart, unsigned int& primitiveCount) const;
    bool active() const { return m_detail != 0; }

private:
    Scope(const Scope&);
    Scope& operator=(const Scope&);
    const MeshDetail* m_detail;
    float m_allowed;            // object units
    const Scope* m_before;
};

// While it lives, the objects that this thread draws go into a shadow picture. Their Scopes then take the coarser one of two lists: the list for the
// screen, and the list that fits the pixels of the picture. `allowed` = the largest error in metres, 0 = no picture.
class PictureScope
{
public:
    explicit PictureScope(float allowed);
    ~PictureScope();

private:
    PictureScope(const PictureScope&);
    PictureScope& operator=(const PictureScope&);
    float m_before;
};

// The choice for a picture that is not taken from the camera (a map of the sun or of a lamp): the coarsest list whose error stays
// below `allowed`, in units of the object. It knows no camera, so the same numbers always give the same list. True = replaced.
// For a map with pixels of p metres at the place of the object, and an object scaled by s: allowed = 0.5 * p / s.
bool rangeForError(const MeshDetail* detail, float allowed, unsigned int& indexStart, unsigned int& primitiveCount);

// Called for every entry that goes to a queue: fills detailStart and detailPrimitives.
void apply(dx9rend::RenderQueueEntry* entry);

} // namespace meshdetail
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_MESHDETAIL_H
