#ifndef BF2_GEOM_MESHSIMPLIFY_H
#define BF2_GEOM_MESHSIMPLIFY_H

// [CHOSEN, not recovered] openbf2.gfx.autoLod. Makes coarser index lists of a triangle list. The vertices stay as they are:
// every coarser list uses a part of the same vertices, so one vertex buffer serves all levels.

#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {
namespace geom {
namespace simplify {

// Where the parts of one vertex are, in bytes from its start; NoField = the vertex has none.
enum { NoField = -1, MaxUvSets = 5 };

struct VertexLayout
{
    VertexLayout() : position(0), normal(NoField), bones(NoField), weights(NoField), weightCount(0), uvCount(0) {}
    int position;               // three floats
    int normal;                 // three floats
    int bones;                  // four bytes that name bones or moving parts: points with other bones are never joined
    int weights;                // weightCount floats
    int weightCount;
    int uv[MaxUvSets];          // two floats each
    int uvCount;
};

struct Input
{
    Input() : vertices(0), vertexCount(0), stride(0), indices(0), indexCount(0), locked(0) {}
    const void* vertices;           // the vertex that index 0 names
    unsigned int vertexCount;
    unsigned int stride;
    VertexLayout layout;
    const unsigned short* indices;  // a triangle list
    unsigned int indexCount;
    const unsigned char* locked;    // one byte a vertex, not 0 = it stays (a border shared with another material); may be 0
};

struct Level
{
    std::vector<unsigned short> indices;
    float error;                    // object units: how far the picture of this level can lie from that of the full list
};

// Fills `levels` with lists of about 1/2, 1/4, 1/8 ... of the triangles, the errors never fall from one level to the next.
// It stops at `minTriangles`, at `maxError`, or when a step takes away less than a fifth.
void makeLevels(const Input& input, unsigned int minTriangles, float maxError, std::vector<Level>& levels);

} // namespace simplify
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_GEOM_MESHSIMPLIFY_H
