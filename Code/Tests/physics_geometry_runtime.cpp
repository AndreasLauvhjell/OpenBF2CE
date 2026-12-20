// [TEMP] [CHOSEN, not recovered] Synthetic fixtures for the original BSP and geometry contracts.
#include <algorithm>
#include <cmath>
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "../BF2/Physics/BspBuilder.h"
#undef private
#include "../BF2/Physics/Bsp.h"
#include "../BF2/Physics/GeomUtil.h"
#include "../BF2/Physics/CollisionGeometry.h"
#include "../BF2/Physics/CollisionStats.h"
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/SmartItf.h"
#include "../BF2/Core/Debug.h"
#include "../BF2/Game/Utility/Vars.h"
#include "../BF2/IO/Stream/IStream.h"
#if defined(__x86_64__) && !defined(_MSC_VER)
#include "expanded_edge_instruction_oracle.h"
#endif

using namespace dice::hfe;
using namespace dice::hfe::world;
using dice::anim::Skeleton;

namespace {
int failures;
int selectedBone = -1;
std::vector<std::string> variableNames;
float ignoredVariable = 123.0f;
void check(bool value, const char* name)
{
    if (!value) { std::fprintf(stderr, "FAIL %s\n", name); ++failures; }
}
bool near(float a, float b) { return std::fabs(a - b) < 0.00002f; }
bool same(const Vec3& a, const Vec3& b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }
LocalBoundingBox bounds(const Vec3& minimum, const Vec3& maximum)
{
    LocalBoundingBox box;
    box.m_min = minimum; box.m_max = maximum;
    return box;
}

struct Bytes : io::IStream
{
    std::vector<unsigned char> bytes;
    std::vector<unsigned int> calls;
    unsigned int cursor = 0;
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return nullptr; }
    unsigned int read(void* out, unsigned int size) override
    {
        calls.push_back(size);
        if (cursor + size > bytes.size()) std::abort();
        std::memcpy(out, bytes.data() + cursor, size); cursor += size;
        return size;
    }
    unsigned int write(const void* data, unsigned int size) override
    {
        calls.push_back(size);
        const unsigned char* first = static_cast<const unsigned char*>(data);
        bytes.insert(bytes.end(), first, first + size);
        return size;
    }
    int skip(unsigned int size) override { cursor += size; return cursor; }
    int getAvailableBytes() override { return bytes.size() - cursor; }
    io::IStream* clone() override { std::abort(); }
    bool canRead() override { return true; }
    bool canWrite() override { return true; }
};

void clipping()
{
    // ELF 0x0838F7E0: previous vertices precede crossings; plane coordinates are exact.
    const Vec3 triangle[3] = {{-1, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    Vec3 polygon[9]; unsigned int count = 99;
    check(clipPolyToPlane(polygon, &count, triangle, 3, 0, 0, true), "plane clip intersects");
    check(count == 4 && same(polygon[0], Vec3{0,1,0}) && same(polygon[1], Vec3{0,1,0})
          && same(polygon[2], Vec3{0,0,0}) && same(polygon[3], Vec3{1,0,0}), "plane vertex order and duplicate boundary");
    unsigned int counted = 0;
    check(clipPolyToPlane(nullptr, &counted, triangle, 3, 0, 0, true) && counted == count,
          "count-only plane clip");
    check(!clipPolyToPlane(nullptr, &counted, nullptr, 0, 0, 0, true) && counted == 0,
          "empty polygon resets count");
    check(clipPolyToPlane(nullptr, nullptr, triangle, 3, 0, 0, false), "optional plane count");
    // ELF 0838F958..0838F963: the negative side compares zero >= each
    // live difference. Boundary vertices are retained, unordered ones are outside.
    check(clipPolyToPlane(polygon,&count,triangle,3,0,0,false) && count==4 &&
        same(polygon[0],{0,1,0}) && same(polygon[1],{-1,0,0}) &&
        same(polygon[2],{0,0,0}) && same(polygon[3],{0,1,0}),"negative plane vertex order");
    // ELF 0838F89C..0838F8F3: retain the one-third fraction through the Y sum.
    const Vec3 thirdCrossing[]={{0,-1,0},{3,1,0}};
    check(clipPolyToPlane(polygon,&count,thirdCrossing,2,1,0,true) && count==3 &&
        polygon[1].x==1 && polygon[1].y==-0x1.555556p-2f,
        "0838F89C live plane crossing quotient");
    const Vec3 crossing[3] = {{-2,-2,0}, {2,-2,0}, {0,2,0}};
    const AABB box = [] { AABB b; b.mins = Vec3{-1,-1,-1}; b.maxs = Vec3{1,1,1}; return b; }();
    AABB fitted;
    // ELF 0838F9C5..0838FA9F: six clips, then upper-before-lower clamping.
    check(clipTriToAABB(polygon,&count,crossing,box.mins,box.maxs) && count>0,"six-plane triangle clip");
    for (unsigned i=0;i<count;++i)
        check(polygon[i].x>=-1 && polygon[i].x<=1 && polygon[i].y>=-1 && polygon[i].y<=1 &&
            polygon[i].z==0,"six-plane clipped vertices");
    check(getMinimalTriAABBInAABB(&fitted, crossing, box), "triangle box clipping");
    check(same(fitted.mins, Vec3{-1,-1,0}) && same(fitted.maxs, Vec3{1,1,0}), "clipped tight bounds");
    const Vec3 outside[3] = {{2,2,2}, {3,2,2}, {2,3,2}};
    fitted.mins = Vec3{7,8,9}; fitted.maxs = Vec3{10,11,12};
    check(!getMinimalTriAABBInAABB(&fitted, outside, box) && same(fitted.mins, Vec3{7,8,9})
          && same(fitted.maxs, Vec3{10,11,12}), "empty clip preserves destination");
    // ELF 083AC6C0..083AC9AB: select the first capsule crossing, project
    // onto the finite edge, normalize upward and report remaining travel.
    Vec3 contact,normal; float first,second;
    const Mat4 identity=Mat4::getIdentity();
    check(checkExpandedEdgesCollision(0,{-2,0,0},{2,0,0},{0,0,2},{0,1,0},
        {0,1,0},{0,-1,0},.5f,contact,normal,first,second,identity) &&
        same(contact,{0,0,0}) && same(normal,{0,1,0}) && first==-1.5f && second==-1.5f,
        "083AC710 expanded edge contact and depths");
#if defined(__x86_64__) && !defined(_MSC_VER)
    unsigned random=0x3b16ea5u,cases=0;
    auto sample=[&]() {
        random=random*1664525u+1013904223u;
        const unsigned bits=(random&0x807fffffu)|0x3f800000u;
        float value; std::memcpy(&value,&bits,4); return value;
    };
    const int oldMode=std::fegetround();
    for (int mode : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);
        for (int i=0;i<2000;++i) {
            const Vec3 vertices[]={{sample(),sample(),sample()},{sample(),sample(),sample()},
                                   {sample(),sample(),sample()}};
            const Vec3 start={sample(),sample(),sample()},end={sample(),sample(),sample()};
            const Vec3 velocity={end.x-start.x,end.y-start.y,end.z-start.z};
            const Vec3* selectedFirst=nullptr; const Vec3* selectedLast=nullptr;
            Vec3 center{}; float best=std::numeric_limits<float>::max();
            for (int current=0,previous=2;current<3;previous=current++) {
                const Vec3 edge={vertices[previous].x-vertices[current].x,
                    vertices[previous].y-vertices[current].y,vertices[previous].z-vertices[current].z};
                float times[2]; Vec3 points[2]={{0,0,0},{0,0,0}};
                const int count=getIntersectionOfCapsAndEdgeNew(start,velocity,vertices[current],edge,1,times,points);
                if (count<=0) continue;
                // ELF 083ACB43..083ACB5D and 083AC6CF..083AC6E7.
                const int selected=count==2 && !(times[1]>times[0]) ? 1 : 0;
                if (!(times[selected]>=best)) {
                    best=times[selected];center=points[selected];
                    selectedFirst=&vertices[current];selectedLast=&vertices[previous];
                }
            }
            Vec3 actualPoint{91,92,93},actualNormal{94,95,96}; float actualA=97,actualB=98;
            const bool hit=checkExpandedEdgesCollision(0,vertices[0],vertices[1],vertices[2],{0,1,0},start,end,1,
                actualPoint,actualNormal,actualA,actualB,identity);
            check(hit==(selectedFirst!=nullptr),"expanded edge candidate selection");
            if (!selectedFirst) continue;
            Vec3 expectedPoint,expectedNormal; float expectedA,expectedB;
            expandedEdgeResultOracle(center,*selectedFirst,*selectedLast,end,expectedPoint,expectedNormal,expectedA,expectedB);
            const bool matches=std::memcmp(&actualPoint,&expectedPoint,sizeof(Vec3))==0 &&
                std::memcmp(&actualNormal,&expectedNormal,sizeof(Vec3))==0 &&
                std::memcmp(&actualA,&expectedA,4)==0 && std::memcmp(&actualB,&expectedB,4)==0;
            if (!matches && failures<5)
                std::fprintf(stderr,"expanded edge oracle mode=%d case=%d A=%a/%a B=%a/%a\n",mode,i,actualA,expectedA,actualB,expectedB);
            check(matches,"083AC71F relocated collision result"); ++cases;
        }
    }
    std::fesetround(oldMode);
    check(cases>1000,"expanded edge oracle exercised contacts");
    std::printf("expanded edge instruction checks: %u contacts\n",cases);
#endif
}

void builder()
{
    const std::vector<Vec3> vertices = {{0,0,0},{1,0,0},{0,1,0}};
    std::vector<CollisionFace> faces(1);
    faces[0].v0 = 0; faces[0].v1 = 1; faces[0].v2 = 2;
    BspBuilder builder(vertices, faces, 0);
    // ELF 083906FB..08390721 stores the cross product, then normalizes it.
    check(same(builder.m_faces[0].normal,{0,0,-1}),"08390721 constructor face normal");
#if DEDICATED && !defined(_MSC_VER)
    const std::vector<CollisionFace> noFaces;
    BspBuilder empty(vertices,noFaces,0),emptyAlternate(vertices,noFaces,1);
    // ELF 083904C7 / 08390B78: FISTP qword of -Inf has low word zero;
    // the subsequent 32-bit increment sets the depth limit to one.
    check(empty.m_maxDepth==1 && emptyAlternate.m_maxDepth==1,"083904E7 empty constructor depth");
#endif
    // ELF 08392CA0..08392CDD: XZ+XY+ZY, then unsigned face count.
    AABB costBounds; costBounds.mins={0,0,0}; costBounds.maxs={2,3,5};
    check(builder.computeCost(costBounds,2)==62 &&
          builder.computeCost(costBounds,0xffffffffu)==0x1.fp36f,"builder unsigned surface cost");
    // ELF 083945E0..08394673: ordered extrema reject an unordered lane.
    const Vec3 samples[]={{std::numeric_limits<float>::quiet_NaN(),5,-2},{2,-1,3},{-4,4,1}};
    AABB fitted; fitted.fitPointSet(samples,3);
    check(same(fitted.mins,{-4,-1,-2}) && same(fitted.maxs,{2,5,3}),"point-set ordered extrema");
    BspBuilderNode node;
    node.bounds.mins = Vec3{0,0,0}; node.bounds.maxs = Vec3{10,4,4};
    BspBuilderFace face;
    face.clippedBounds.mins = face.clippedBounds.maxs = Vec3{5,0,0};
    check(builder.classifyFace(face, node, 5, 0) == 2, "coplanar equal spans select right");
    face.clippedBounds.mins.x = face.clippedBounds.maxs.x = 2;
    check(builder.classifyFace(face, node, 2, 0) == 1, "coplanar selects shorter left span");
    face.clippedBounds.mins.x = 1; face.clippedBounds.maxs.x = 8;
    check(builder.classifyFace(face, node, 4, 0) == 3, "straddling face classification");
    // ELF 083927D2..083927E1: two float differences compare in registers.
    node.bounds.mins.x=-2; node.bounds.maxs.x=0x1p-25f;
    face.clippedBounds.mins.x=face.clippedBounds.maxs.x=-1;
    check(builder.classifyFace(face,node,-1,0)==1,"083927DD live unequal child spans");
    // ELF 08392895..083928E1 compares the live minimum difference and
    // the stored maximum difference. |-1 - (-2^-25)| is below one.
#if DEDICATED && !defined(_MSC_VER)
    BspBuilderFace coplanarFace;
    coplanarFace.face=&faces[0]; coplanarFace.bounds.mins={-1,-1,-1}; coplanarFace.bounds.maxs={0,1,1};
    std::vector<BspBuilderFace*> input{&coplanarFace},leftFaces,rightFaces,coplanar;
    const float previousEpsilon=builder.m_coplanarEpsilon;
    builder.m_coplanarEpsilon=1;
    builder.partition(input,coplanarFace.bounds,coplanarFace.bounds,leftFaces,
        coplanarFace.bounds,rightFaces,0,-0x1p-25f,coplanar);
    check(coplanar.size()==1 && leftFaces.empty() && rightFaces.empty(),"083928C0 live coplanar minimum");
    builder.m_coplanarEpsilon=previousEpsilon;
    // ELF 0838DE41..0838DE46: the final JB refuses an unordered upper bound.
    std::vector<Vec3> splitPoints={{1,0,0},{3,0,0}};
    Bsp splitTree; splitTree.m_buildVertices=&splitPoints;
    splitTree.m_minSplitSize=.5f; splitTree.m_minSplitFaces=0;
    BspNode splitNode;
    BspNode::Face splitFaces[2]={};
    splitFaces[1].v0=splitFaces[1].v1=splitFaces[1].v2=1;
    splitNode.faceCount=2; splitNode.faces=new BspNode::Face*[2]{&splitFaces[0],&splitFaces[1]};
    LocalBoundingBox splitBounds;
    splitBounds.m_min={0,0,0}; splitBounds.m_max={std::numeric_limits<float>::quiet_NaN(),2,2};
    splitBounds.m_size={4,2,2}; splitBounds.m_derivedDataDirty=false;
    check(!splitNode.findSplitPlane(splitBounds,splitTree),"0838DE41 unordered split upper bound");
#endif

    // Six faces on each side: build2 must recurse, retain input ordering and account for all references.
    std::vector<Vec3> points;
    std::vector<CollisionFace> triangles(12);
    for (int i = 0; i < 12; ++i)
    {
        const float x = i < 6 ? 1.0f : 19.0f;
        points.push_back(Vec3{x,0,0}); points.push_back(Vec3{x,1,0}); points.push_back(Vec3{x,0,1});
        triangles[i].v0 = 3*i; triangles[i].v1 = 3*i+1; triangles[i].v2 = 3*i+2;
    }
    BspBuilder alternate(points, triangles, 0);
    BspBuilderNode root;
    root.bounds.mins = Vec3{0,0,0}; root.bounds.maxs = Vec3{20,1,1};
    for (int i = 0; i < 12; ++i) root.faces.push_back(&alternate.m_faces[i]);
    const unsigned int before = alternate.m_numFaceReferences;
    alternate.build2(root, 1);
    check(root.children[0] && root.children[1] && root.axis == 0, "alternate builder splits separated clusters");
    check(alternate.m_numFaceReferences - before == 12, "alternate builder leaf accounting");
    if (root.children[0] && root.children[1])
    {
        check(root.children[0]->faces.size() == 6 && root.children[1]->faces.size() == 6,
              "alternate builder child memberships");
        check(root.children[0]->faces[0]->index == 0 && root.children[1]->faces[0]->index == 6,
              "alternate builder input ordering");
    }
    alternate.deleteNode(root.children[0]); alternate.deleteNode(root.children[1]);
    root.children[0] = root.children[1] = nullptr;
}

void persistence()
{
    std::vector<Vec3> vertices = {{0,0,0},{1,0,0},{0,1,0}};
    std::vector<CollisionFace> faces(2);
    for (auto& face : faces) { face.v0 = 0; face.v1 = 1; face.v2 = 2; }
    Bsp owner;
    owner.build(&vertices, &faces, 0);
    owner.m_numFaces = 2;
    BspNode root, child;
    root.planePoint = Vec3{1,2,3}; root.planeNormal = Vec3{1,0,0}; root.childNode1 = &child;
    BspNode::Face* reference = const_cast<BspNode::Face*>(&owner.bspV8->getFaceVector()[1]);
    child.faceCount = 1; child.faces = &reference;
    Bytes stream;
    check(root.save(&stream, owner), "legacy save reports success");
    // Root: six floats, u32 zero, left flag, child six floats/u32 count/u32 index/two flags, right flag.
    check(stream.bytes.size() == 64 && stream.bytes[28] == 1 && stream.bytes[53] == 1
          && stream.bytes[57] == 1 && stream.bytes[61] == 0 && stream.bytes[63] == 0,
          "legacy serialized widths and recursive field order");
    const std::vector<unsigned int> writes = {24,4,1,24,4,4,1,1,1};
    check(stream.calls == writes, "legacy stream write boundaries");
    BspNode decoded, nodes[1]; BspNode* nodeCursor = nodes;
    BspNode::Face* pool[1]; BspNode::Face** listCursor = pool;
    BspNode::Face* base = const_cast<BspNode::Face*>(owner.bspV8->getFaceVector().data());
    BspNode::Face* originalBase = base;
    stream.calls.clear();
    check(decoded.load(&stream, listCursor, base, nodeCursor), "legacy load reports success");
    check(nodeCursor == nodes+1 && listCursor == pool+1 && base == originalBase,
          "legacy pool cursor advancement");
    check(decoded.faceCount == 0 && decoded.faces == nullptr && decoded.childNode1 == nodes
          && decoded.childNode2 == nullptr && nodes[0].faceCount == 1 && pool[0] == reference,
          "legacy decoded child and face reference");
    check(same(decoded.planePoint, root.planePoint) && same(decoded.planeNormal, root.planeNormal)
          && stream.calls == writes, "legacy plane and read boundaries");
    Bytes empty;
    BspNode leaf;
    leaf.save(&empty, owner);
    BspNode retained;
    retained.childNode1 = &child;
    retained.load(&empty, listCursor, base, nodeCursor);
    check(retained.childNode1 == &child, "absent serialized child leaves existing pointer untouched");
}

void legacySplits()
{
    std::vector<Vec3> vertices;
    BspNode::Face faces[12] = {};
    for (int i = 0; i < 12; ++i)
    {
        const float x = i < 6 ? 1.0f : 19.0f;
        vertices.push_back(Vec3{x,0,0}); vertices.push_back(Vec3{x,1,0}); vertices.push_back(Vec3{x,0,1});
        faces[i].v0 = 3*i; faces[i].v1 = 3*i+1; faces[i].v2 = 3*i+2;
    }
    LocalBoundingBox box = bounds(Vec3{0,0,0}, Vec3{20,1,1});
    Bsp automatic;
    automatic.m_minSplitFaces = 8; automatic.m_minSplitSize = 1; automatic.m_buildVertices = &vertices;
    automatic.bspNode.faces = automatic.allocateNewFaceList(12);
    for (int i=0;i<12;++i) automatic.bspNode.addFace(&faces[i]);
    automatic.m_totalFaceRefs = 12;
    automatic.bspNode.autoSplit(box, automatic);
    check(automatic.bspNode.faceCount == 0 && automatic.bspNode.faces == nullptr
          && automatic.bspNode.childNode1 && automatic.bspNode.childNode2, "legacy automatic split publishes children");
    check(automatic.m_numNodes == 2 && automatic.m_totalFaceRefs == 12 && automatic.m_faceListSlots == 24,
          "legacy split allocation bookkeeping");
    check(near(automatic.bspNode.planePoint.x, 10), "legacy median split plane");
    LocalBoundingBox left, right;
    BspNode::splitBoundingBox(&left, &right, box, BspNode::SplitPlane{Vec3{7,8,9}, Vec3{0,1,0}});
    check(left.m_max.x == 7 && right.m_min.x == 7 && left.m_max.y == 1 && right.m_min.y == 0,
          "box split follows box major axis rather than normal");
    check(left.m_derivedDataDirty && right.m_derivedDataDirty, "split bounds invalidate derived data");
    Bsp stepped;
    stepped.m_buildVertices = &vertices;
    stepped.bspNode.faces = stepped.allocateNewFaceList(12);
    for (int i=0;i<12;++i) stepped.bspNode.addFace(&faces[i]);
    stepped.m_totalFaceRefs = 12;
    stepped.bspNode.autoAddSplitPlane(vertices, Vec3{0,9,9}, Vec3{20,9,9}, Vec3{1,0,0}, 1, stepped);
    check(stepped.bspNode.childNode1 && stepped.bspNode.childNode2
          && same(stepped.bspNode.planePoint, Vec3{2,0,0}), "stepped split retains first best plane and zeroes inactive axes");
}

void closestFaces()
{
    LocalBoundingBox box = bounds(Vec3{-2,-2,-2}, Vec3{2,2,2});
    check(rayIntersectsBoundingBox(Vec3{-3,0,0}, Vec3{0.25f,1,1}, box), "slab segment intersects");
    check(!rayIntersectsBoundingBox(Vec3{-9,0,0}, Vec3{1,1,1}, box), "slab intersection beyond endpoint rejected");
    check(!rayIntersectsBoundingBox(Vec3{3,0,0}, Vec3{1,1,1}, box), "slab intersection behind origin rejected");
    const std::vector<Vec3> vertices = {{-1,-1,0},{1,-1,0},{0,1,0},
                                      {-1,-1,0.5f},{1,-1,0.5f},{0,1,0.5f}};
    BspNode::Face face = {};
    face.normal = Vec3{0,0,1}; face.v0=0; face.v1=1; face.v2=2;
    {
        std::vector<CollisionFace> meshFaces(2);
        for (int i=0;i<2;++i) { meshFaces[i].v0=3*i; meshFaces[i].v1=3*i+2; meshFaces[i].v2=3*i+1; }
        Bsp packed;
        packed.build(&vertices,&meshFaces,0);
        Vec3 packedHit; float packedAlong,packedPlane;
        const auto* expected=&packed.bspV8->getFaceVector()[1];
        // ELF 08395BCF..08395D88: both facing-policy paths reach the same
        // accepted leaf hits and publish the stored point/distance fields;
        // 08395D8E..08395D9C stops on the first face when firstHit is set.
        check(packed.getClosestFace(&packedHit,&packedAlong,&packedPlane,{0,0,1},{.1f,.1f,-2},box,
            vertices,true,false,false)==expected && same(packedHit,{.025f,.025f,.5f}),
            "08395D84 packed closest leaf without facing filter");
        check(packed.getClosestFace(nullptr,nullptr,nullptr,{0,0,1},{.1f,.1f,-2},box,
            vertices,false,false,true)==&packed.bspV8->getFaceVector()[0],
            "08395D8E packed closest leaf facing and first hit");
    }
    Bsp bsp;
    bsp.bspNode.faces = new BspNode::Face*[1]; bsp.bspNode.addFace(&face);
    Vec3 hit = {9,9,9}; float along=9, plane=9;
    check(bsp.getClosestFace(&hit, &along, &plane, Vec3{0,0,1}, Vec3{0.1f,0.1f,-2}, box,
          vertices, false, false, false) == &face, "legacy wrapper reaches closest leaf");
    check(same(hit, Vec3{0.05f,0.05f,0}) && near(plane,-1) && near(along,-std::sqrt(4.02f)*0.5f),
          "legacy closest outputs");
    check(!bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0,0,0},box,vertices,false,false,false),
          "legacy zero direction rejected");
    BspNode::Face upper = face;
    upper.v0=3; upper.v1=4; upper.v2=5;
    delete[] bsp.bspNode.faces;
    bsp.bspNode.faces = new BspNode::Face*[2];
    bsp.bspNode.faceCount=0;
    bsp.bspNode.addFace(&face); bsp.bspNode.addFace(&upper);
    check(bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0.1f,0.1f,-2},box,vertices,false,false,false)==&upper,
          "legacy leaf chooses closest along distance");
    check(bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0.1f,0.1f,-2},box,vertices,false,false,true)==&face,
          "legacy first hit preserves face ordering");
    check(!bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0.1f,0.1f,-2},box,vertices,false,true,false),
          "legacy back face flag reverses tested normal");
    delete[] bsp.bspNode.faces;
    bsp.bspNode.faces=nullptr; bsp.bspNode.faceCount=0;
    bsp.bspNode.planePoint=Vec3{0,0,0.25f}; bsp.bspNode.planeNormal=Vec3{0,0,1};
    bsp.bspNode.childNode1=new BspNode;
    bsp.bspNode.childNode2=new BspNode;
    bsp.bspNode.childNode1->faces=new BspNode::Face*[1];
    bsp.bspNode.childNode2->faces=new BspNode::Face*[1];
    bsp.bspNode.childNode1->addFace(&face); bsp.bspNode.childNode2->addFace(&upper);
    box=bounds(Vec3{-1,-1,-2},Vec3{1,1,2});
    check(bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0.1f,0.1f,-2},box,vertices,false,false,false)==&upper,
          "legacy traversal visits origin side first");
    // A duplicate face outside the first child's box must not prevent the far child's hit.
    bsp.bspNode.childNode2->faces[0]=&face;
    check(bsp.getClosestFace(nullptr,nullptr,nullptr,Vec3{0,0,1},Vec3{0.1f,0.1f,-2},box,vertices,false,false,false)==&face,
          "legacy traversal rejects hits outside child bounds and visits far child");
}

void distances()
{
    // ELF 083ADA63..083ADA89: the live squared distance exceeds radius squared.
    Vec3 pointHit{7,8,9},pointNormal{4,5,6}; float pointDistance=3;
    const Vec3 spherePoint{0,0,0};
    check(!checkSpherePointCollision({1,0x1p-13f,0},1,&spherePoint,pointHit,pointNormal,pointDistance) &&
        same(pointHit,{7,8,9}) && pointDistance==3,"083ADA85 live sphere-point rejection");
    check(checkSpherePointCollision({3,4,0},5,&spherePoint,pointHit,pointNormal,pointDistance) &&
        same(pointNormal,{.6f,.8f,0}) && pointDistance==0,"083ADAB4 sphere-point normalization");
    // ELF 083A9CFC..083A9D02 refuses a zero segment; 083AA06B..083AA0DD
    // writes the accepted plane point, endpoint distance and signed along value.
    const Vec3 a={-2,-2,0},b={2,-2,0},c={0,2,0},normal={0,0,1};
    Vec3 hit={7,8,9}; float plane=10,hitAlong=11;
    check(!checkFaceAndEdgeCollision(a,b,c,normal,{0,0,1},{0,0,1},hit,plane,hitAlong,false,0)
          && same(hit,{7,8,9}) && plane==10 && hitAlong==11,"face edge zero segment preserves outputs");
    check(checkFaceAndEdgeCollision(a,b,c,normal,{0,0,1},{0,0,-1},hit,plane,hitAlong,false,0)
          && same(hit,{0,0,0}) && plane==-1 && hitAlong==-1,"face edge plane crossing outputs");
    // ELF 083A9E33..083A9E65 admits coplanar interpolation only in two-sided mode.
    check(checkFaceAndEdgeCollision(a,b,c,normal,{0,0,0},{1,0,0},hit,plane,hitAlong,true,0)
          && std::isnan(hit.x) && std::isnan(hit.y) && std::isnan(hit.z) && std::isnan(hitAlong),
          "face edge coplanar unordered interpolation");
    check(same(Vec3::getZero(),Vec3{0,0,0}) && &Vec3::getZero()==&Vec3::getZero(),"shared zero vector");
    check(same(Vec3::getIdentity(),Vec3{1,1,1}) && &Vec3::getIdentity()==&Vec3::getIdentity(),"shared identity vector");
    const Vec3 start={0,0,0}, end={4,0,0}, point={1,3,0};
    Vec3 direction;
    getClosestDistanceToLine(point,&start,&end,direction);
    check(same(direction,Vec3{0,-1,0}), "nearest segment direction");
    getClosestDistanceToLine(Vec3{-3,4,0},&start,&end,direction);
    check(same(direction,Vec3{0.6f,-0.8f,0}), "nearest start endpoint direction");
    getClosestDistanceToLine(Vec3{7,4,0},&start,&end,direction);
    check(same(direction,Vec3{-0.6f,-0.8f,0}), "nearest end endpoint direction");
    getClosestDistanceToLine(start,&start,&end,direction);
    check(std::isnan(direction.x) && std::isnan(direction.y) && std::isnan(direction.z),
          "zero distance has no normalization guard");
    float along;
    check(near(getClosestDistanceToLine(point,start,end,along),std::sqrt(18.0f)) && near(along,1),
          "projected distance retains missing second division");
    check(near(getClosestDistanceToLine(Vec3{8,3,0},start,end,along),5) && near(along,8),
          "projection remains unbounded at endpoint");
    check(std::isnan(getClosestDistanceToLine(point,start,start,along)) && std::isnan(along),
          "zero length projection preserves unordered interpolation");
    std::vector<float> roots(1,42);
    const int checks = collisionStatsData->sphereChecks;
    checkSphereAndEdgeCollision(Vec3{1,0,0},1,Vec3{3,0,0},Vec3{5,0,0},roots);
    check(roots.size()==3 && near(roots[0],42) && near(roots[1],-3) && near(roots[2],-1),
          "sphere quadratic appends negative roots without clamping");
    check(collisionStatsData->sphereChecks == checks+1, "sphere statistics increment");
    float t,s,d;
    check(checkSweptSphereToSweptSphereCollision(Vec3{0,0,0},Vec3{2,0,0},Vec3{1,2,0},Vec3{1,2,2},1,1,t,s,d)
          && near(d,2) && near(t,0.5f) && near(s,0), "swept spheres include tangency and forward parameters");
    check(!checkSweptSphereToSweptSphereCollision(Vec3{0,0,0},Vec3{2,0,0},Vec3{1,2,0},Vec3{1,2,2},0.9f,1,t,s,d)
          && near(d,2), "swept sphere miss still writes distance");
    // ELF 083AA9B5/083AA9BF store c: 2 + 2^-26 rounds to 2 before the
    // endpoint-distance expression and FSQRT (083AAAAA). This case is tangent.
    check(checkSweptSphereToSweptSphereCollision({-1,0,0},{1,0,0},{0,1,0x1p-13f},{0,1,1},
        .5f,.5f,t,s,d) && d==1,"083AA9BF stored coefficient removes tiny offset");
    // With c rounded to 1 + 2^-23 instead, FSQRT returns a live value above
    // one that rounds to one at 083AAE87; FUCOMIP at 083AAE91 still rejects.
    check(!checkSweptSphereToSweptSphereCollision({0,0,0},{2,0,0},{0,1,0x1.6a09e6p-12f},{0,1,1},
        .5f,.5f,t,s,d) && d==1,"083AAE91 live swept-sphere distance exceeds stored one");
    Vec3 contact{7,8,9},contactNormal{4,5,6}; float depth=10;
    // ELF 083AA7BE rejects positive depth; 083AA801..083AA85B publishes
    // the tangent contact, normal and zero depth only on acceptance.
    check(capsuleVsCapsuleCollision({0,0,0},{2,0,0},{1,2,0},{1,2,2},1,contact,contactNormal,depth)
        && same(contact,{1,1,0}) && same(contactNormal,{0,-1,0}) && depth==0,"083AA85B capsule tangency");
    const Vec3 previousContact=contact;
    check(!capsuleVsCapsuleCollision({0,0,0},{2,0,0},{1,2,0},{1,2,2},.9f,contact,contactNormal,depth)
        && same(contact,previousContact),"083AA7CF capsule miss preserves outputs");
    int endpoint=-1;
    const Vec3 edgeStart{0,0,0},edgeEnd{2,0,0};
    check(checkSphereLineCollision({1,.5f,0},1,&edgeStart,&edgeEnd,contact,contactNormal,depth,endpoint)
        && same(contact,{1,0,0}) && same(contactNormal,{0,1,0}) && depth==-.5f,
        "083AD9CD sphere line interior contact");
    check(!checkSphereLineCollision({-1,.5f,0},1,&edgeStart,&edgeEnd,contact,contactNormal,depth,endpoint)
        && endpoint==0,"083AD8CA sphere line start endpoint");
    check(!checkSphereLineCollision({3,.5f,0},1,&edgeStart,&edgeEnd,contact,contactNormal,depth,endpoint)
        && endpoint==1,"083AD8F5 sphere line end endpoint");
    const Vec3 tri[]={{-1,-1,0},{1,-1,0},{0,1,0}};
    const Vec3* triangle[]={&tri[0],&tri[1],&tri[2]};
    check(classifyPointToTriEdges(triangle,{0,0,1},{0,0,0})==7,"083AD7AB inside edge mask");
    check(classifyPointToTriEdges(triangle,{0,0,1},{4,0,0})!=7,"083AD7AB outside edge mask");
    check(checkSphereTriCollision(triangle,{0,0,1},{0,0,.5f},1,contact,contactNormal,depth)
        && same(contact,{0,0,0}) && same(contactNormal,{0,0,1}) && depth==-.5f,
        "083ADD13 sphere triangle interior contact");
    check(!checkSphereTriCollision(triangle,{0,0,1},{0,0,2},1,contact,contactNormal,depth),
        "083ADB9C sphere triangle radius rejection");
    float shiftedPlane=0,shiftedAlong=0;
    check(checkShiftedFaceCollision(tri[0],tri[1],tri[2],{0,0,1},{0,0,2},{0,0,-2},.5f,
        contact,shiftedPlane,shiftedAlong,Mat4::getIdentity()) && same(contact,{0,0,0}),
        "083ABE16 shifted face restores contact position");
    debugOn[DebugTypeError] = false;
    Vec3 untouched={7,8,9}; float first=10, second=11;
    check(!checkFaceAndSphereCollision(nullptr,nullptr,nullptr,start,end,1,untouched,first,second,false)
          && same(untouched,Vec3{7,8,9}) && first==10 && second==11,
          "retail unimplemented sphere face test preserves outputs when diagnostic is filtered");
    debugOn[DebugTypeError] = true;
}

struct Mesh
{
    void* slots[64] = {};
    std::string name = "initial";
    Vec4 colour = {};
};
struct MeshObject
{
    void** table;
    Mesh state;
    MeshObject() : table(state.slots)
    {
        state.slots[3] = reinterpret_cast<void*>(&query);
#if defined(BF2_STATIC_PLUGINS)
        state.slots[26] = reinterpret_cast<void*>(&setName);
        state.slots[62] = reinterpret_cast<void*>(&setColour);
#else
        state.slots[27] = reinterpret_cast<void*>(&setName);
        state.slots[63] = reinterpret_cast<void*>(&setColour);
#endif
    }
    static void* query(const MeshObject* self, unsigned int iid)
    { check(iid==80007,"debug cylinder interface id"); return const_cast<MeshObject*>(self); }
    static void setName(MeshObject* self,const std::string& name) { self->state.name=name; }
    static void setColour(MeshObject* self,const Vec4& colour) { self->state.colour=colour; }
};
struct Queue : IBase
{
    struct Entry { unsigned int cid; Mat4 matrix; };
    std::vector<Entry> entries;
    std::vector<unsigned int> acquisitions;
    MeshObject cylinder, sphere;
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return nullptr; }
    virtual void flush() { std::abort(); }
    virtual void queueGeometry(unsigned int cid,const Mat4& transform,const std::string& name)
    { check(name.empty(),"empty debug technique"); entries.push_back(Entry{cid,transform}); }
    virtual void* acquireGeometry(unsigned int cid)
    {
        acquisitions.push_back(cid);
        check(cid==81016 || cid==81010,"debug shape class id");
        return cid==81016 ? &cylinder : &sphere;
    }
};

void skeletonDrawing()
{
    ClassManager registry;
    dice::hfe::classManager = &registry;
    Queue renderer;
    IBase* singleton = &renderer;
    SingletonRegInfo info = {"DebugRenderer", &singleton, 0, 0, 4};
    registry.registerSingleton(info);
    Skeleton skeleton;
    Skeleton::BoneTemplate metadata[2];
    Skeleton::Bone bones[2];
    Mat4 transforms[2] = {Mat4::getIdentity(),Mat4::getIdentity()};
    metadata[0].m_parentIndex=-1; metadata[1].m_parentIndex=0;
    metadata[0].m_float18=2; metadata[0].m_float1C=0.25f;
    metadata[1].m_float18=-4; metadata[1].m_float1C=0.5f;
    transforms[0].m[14]=1; transforms[1].m[14]=3;
    skeleton.m_boneTemplates=metadata; skeleton.m_bones=bones;
    skeleton.m_transforms=transforms; skeleton.m_boneCount=2;
    skeleton.addHitPoint(123,Vec3{7,8,9}); skeleton.debugDrawBlendInfo();
    check(skeleton.m_boneCount==2 && skeleton.m_pendingStages.empty(),"empty retail skeleton hooks");
    skeleton.debugDraw(Mat4::getIdentity());
    check(renderer.entries.size()==4 && renderer.acquisitions.size()==4,"hierarchy and two parent axes queued");
    check(near(renderer.entries[0].matrix.m[14],0.5f)
          && near(renderer.entries[1].matrix.m[14],2),"hierarchy cylinder midpoints");
    check(near(renderer.entries[0].matrix.m[0],0.005f)
          && near(renderer.entries[2].matrix.m[10],0.1f),"hierarchy and parent axis scales");
    check(renderer.cylinder.state.colour.x==1 && renderer.cylinder.state.colour.z==1,"axis colour call");
    skeleton.m_vector24.push_back(0); skeleton.m_vector24.push_back(1);
    renderer.entries.clear(); renderer.acquisitions.clear(); variableNames.clear();
    selectedBone=-1;
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(renderer.entries.size()==6 && renderer.acquisitions==std::vector<unsigned int>({81010,81016}),
          "collision capsules queue cylinder and two spheres per bone");
    check(renderer.sphere.state.name.empty() && renderer.cylinder.state.name.empty(),"collision geometry names cleared");
    const std::vector<std::string> names={"cskel-len","cskel-rad","cskel-ofsx","cskel-ofsy","cskel-ofsz","cskel-bone"};
    check(variableNames==names,"collision variable registration order");
    check(near(renderer.entries[0].matrix.m[0],0.25f),"registered float values are ignored");
    renderer.entries.clear(); selectedBone=1;
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(renderer.entries.size()==3 && near(renderer.entries[0].matrix.m[0],0.5f),"selected collision bone only");
    renderer.entries.clear(); selectedBone=99;
    skeleton.debugDrawCollisionBones(Mat4::getIdentity());
    check(renderer.entries.size()==6,"out of range bone selection draws all");
    skeleton.m_transforms=nullptr; skeleton.m_bones=nullptr; skeleton.m_boneTemplates=nullptr;
    registry.unregisterSingleton("DebugRenderer"); dice::hfe::classManager=nullptr;
}
}

namespace dice { namespace hfe {
ClassManager* classManager = nullptr;
int* Vars::getInt(const char* name,int) { variableNames.push_back(name); return &selectedBone; }
float* Vars::getFloat(const char* name,float) { variableNames.push_back(name); return &ignoredVariable; }
namespace world {
CollisionStatsData collisionStatsData_internal = {};
CollisionStatsData* collisionStatsData = &collisionStatsData_internal;
}
} }

int main()
{
    clipping(); builder(); persistence(); legacySplits(); closestFaces(); distances(); skeletonDrawing();
    std::printf("physics geometry checks: %d failures\n",failures);
    return failures ? 1 : 0;
}
