// Native-pointer BSP builder. [INFERRED] Source path and member names follow the
// adjacent attested BSP implementation; do not pack its pointer or STL members.
#ifndef PHYSICS_BSPBUILDER_H
#define PHYSICS_BSPBUILDER_H

#include <vector>
#include "../Math/Vec3.h"

namespace dice { namespace hfe { namespace world {
struct CollisionFace;

struct AABB
{
    Vec3 mins, maxs;
    AABB() : mins{0.0f, 0.0f, 0.0f}, maxs{0.0f, 0.0f, 0.0f} {}
    void fitPointSet(const Vec3* points, unsigned int count);
};

struct BspBuilderFace
{
    const CollisionFace* face;                  // x86 +00, borrowed
    AABB bounds;                                // +04
    unsigned int index;                         // +1C, original face index
    AABB clippedBounds;                         // +20, triangle clipped to the current node
    bool clippedAway;                           // +38, build2 stores a byte; ctor leaves it unset
    Vec3 normal;                                // +3C
    BspBuilderFace() : normal{0.0f, 0.0f, 0.0f} {}
};

struct BspBuilderNode
{
    AABB bounds;                                // ELF +00
    std::vector<BspBuilderFace*> faces;          // ELF +18
    BspBuilderNode* children[2];                 // ELF +24
    int axis;                                   // ELF +2C
    float split;                                // ELF +30; ELF node size 0x34
    BspBuilderNode() : children{0, 0}, axis(-1), split(0.0f) {}
};

// Clips a polygon against one axis plane. Null output counts vertices only; count may be null.
// The output needs room for the input vertices plus its plane crossings.
bool clipPolyToPlane(Vec3* output, unsigned int* count, const Vec3* input,
                     unsigned int inputCount, float plane, int axis, bool positiveSide);
// Clips a triangle to six box planes; output needs nine vertices and count must be non-null.
bool clipTriToAABB(Vec3* output, unsigned int* count, const Vec3* triangle,
                   const Vec3& minimum, const Vec3& maximum);
// Fits the clipped triangle, leaving output unchanged when the intersection is empty.
bool getMinimalTriAABBInAABB(AABB* output, const Vec3* triangle, const AABB& bounds);

struct BspSimpleNode
{
    float split;
    int axis;
    unsigned int children[2];
    unsigned int faceCount[2];
    const unsigned int* faceIndices[2];
};

class BspBuilder
{
public:
    BspBuilder(const std::vector<Vec3>& vertices, const std::vector<CollisionFace>& faces, int mode);
    ~BspBuilder();
    const Vec3& getMins() const;
    const Vec3& getMaxs() const;
    const std::vector<BspSimpleNode>& getNodes() const;
    unsigned int getNumFaceReferences() const;

private:
    void build(BspBuilderNode& node, unsigned int depth);
    void build2(BspBuilderNode& node, unsigned int depth);
    unsigned int classifyFace(const BspBuilderFace& face, const BspBuilderNode& node,
                              float split, int axis);
    unsigned int buildSimpleNode(BspBuilderNode& node);
    void partition(const std::vector<BspBuilderFace*>& faces, const AABB& parent,
                   const AABB& left, std::vector<BspBuilderFace*>& leftFaces,
                   const AABB& right, std::vector<BspBuilderFace*>& rightFaces,
                   int axis, float split, std::vector<BspBuilderFace*>& coplanar);
    float computeCost(const AABB& bounds, unsigned int count);
    void createLeaf(const BspBuilderNode& node, unsigned int depth);
    void deleteNode(BspBuilderNode* node);

    const std::vector<Vec3>& m_vertices;         // ELF +00
    BspBuilderFace* m_faces;                     // +04
    BspBuilderNode* m_root;                      // +08
    std::vector<BspSimpleNode> m_nodes;           // +0C
    std::vector<unsigned int> m_faceReferences; // +18
    unsigned int m_maxDepth;                     // +24
    float m_minImprovement;                      // +28
    unsigned int m_maxLeafSize;                  // +2C
    unsigned int m_smallNodeSize;                // +30
    unsigned int m_leafThreshold;                // +34
    float m_epsilon;                             // +38
    float m_coplanarEpsilon;                     // +3C
    // Two four-word statistics blocks: minimum, maximum, sum, sample count.
    unsigned int m_minFaces, m_maxFaces, m_totalFaces, m_nonemptyLeaves; // +40/+44/+48/+4C
    unsigned int m_minDepth, m_deepestDepth, m_totalDepth, m_depthSamples; // +50/+54/+58/+5C
    unsigned int m_leafCount, m_emptyLeaves, m_numFaceReferences; // +60/+64/+68
    // Original member extent: ELF 0x6C, PE 0x74 due to vector-layout differences.
    // The constructor selects build; build2 has only recursive callers in the ELF.
};
} } }
#endif
