// BSP wrapper and legacy tree support; Physics/Bsp.cpp is attested.
// Legacy walkers use shared query statics with [CHOSEN] names and are not reentrant.
// The normal load/build paths create BspV8 trees.

#include "Bsp.h"

#include <string>
#include <cmath>
#include <cstdio>
#include <cfloat>
#include <cstddef>

#include "../Core/Debug.h"
#include "../IO/Stream/IStream.h"
#include "CollisionGeometry.h"
#include "GeomUtil.h"
#include "../Platform/X87Compat.h"
#include "ResponseArithmetic.h"

namespace dice {
namespace hfe {
namespace world {

#if defined(_M_IX86)
static_assert(sizeof(BspNode) == 0x28, "retail BSP node extent");
static_assert(offsetof(BspNode, childNode1) == 0x20, "retail BSP children");
static_assert(sizeof(BspNode::Context) == 0x44, "retail legacy query context");
static_assert(offsetof(BspNode::Context, closestPoint) == 0x30, "retail query output");
static_assert(offsetof(Bsp, m_buildVertices) == 0x48, "retail legacy builder vertices");
static_assert(sizeof(Bsp) == 0x54, "retail BSP extent");
#endif
static_assert(sizeof(BspNode::SplitPlane) == 0x18, "serialized split plane extent");

int Bsp::m_totalCheckedFaces = 0;                          // the TU's first static

namespace {
// The legacy statics (see the header block). Only the ones the written legacy code touches.
std::vector<const BspNode::Face*>* s_legacyResult = 0;
const Vec3* s_legacyP0     = 0;
Vec3        s_legacyDir    = { 0.0f, 0.0f, 0.0f };         // 0x8ABAF6C..0x8ABAF74 (init _0ii_397)
const Vec3* s_legacyP1     = 0;
float       s_legacyRadius = 0.0f;
int         s_legacyStamp  = 0;                            // 0x8ABAFC8 - ++ per legacy query
} // namespace

// BspNode - the legacy node.
// all zero.
BspNode::BspNode()
{
    faceCount = 0; faces = 0;
    planePoint.x = planePoint.y = planePoint.z = 0.0f;
    planeNormal.x = planeNormal.y = planeNormal.z = 0.0f;
    childNode1 = 0; childNode2 = 0;
}


void BspNode::destroy()
{
    if (faces)      { delete[] faces; faces = 0; }
    if (childNode1) { childNode1->destroy(); delete childNode1; childNode1 = 0; }
    if (childNode2) { childNode2->destroy(); delete childNode2; childNode2 = 0; }
}


void BspNode::addFace(Face* face)
{
    faces[faceCount++] = face;
}

// ELF 0x0838D7A0. Absent children retain their existing pointers; pools must contain fresh nodes.
bool BspNode::load(io::IStream* stream, Face**& faceLists, Face*& faceRecords, BspNode*& nodes)
{
    stream->read(&planePoint, 24);
    stream->read(&faceCount, 4);
    if (faceCount)
    {
        faces = faceLists;
        faceLists += faceCount;
    }
    else faces = 0;
    for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
    {
        int index;
        stream->read(&index, 4);
        faces[i] = faceRecords + index;
    }
    unsigned char hasLeft;
    stream->read(&hasLeft, 1);
    if (hasLeft)
    {
        childNode1 = nodes++;
        childNode1->load(stream, faceLists, faceRecords, nodes);
    }
    unsigned char hasRight;
    stream->read(&hasRight, 1);
    if (hasRight)
    {
        childNode2 = nodes++;
        childNode2->load(stream, faceLists, faceRecords, nodes);
    }
    return true;
}

// ELF 0x0838D950. Writes each child flag immediately before that child's recursive data.
bool BspNode::save(io::IStream* stream, const Bsp& bsp) const
{
    stream->write(&planePoint, 24);
    const int count = faceCount;
    stream->write(&count, 4);
    for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
    {
        const unsigned int index = bsp.findFaceIndex(faces[i]);
        stream->write(&index, 4);
    }
    const bool hasLeft = childNode1 != 0;
    stream->write(&hasLeft, 1);
    if (hasLeft) childNode1->save(stream, bsp);
    const bool hasRight = childNode2 != 0;
    stream->write(&hasRight, 1);
    if (hasRight) childNode2->save(stream, bsp);
    return true;
}

namespace {
// [INFERRED] Packaging of the three inlined face-side loops in the legacy builder.
unsigned int legacyFaceSides(const BspNode::Face& face, const std::vector<Vec3>& vertices,
                              const Vec3& point, const Vec3& normal)
{
    const unsigned short indices[3] = {face.v0, face.v1, face.v2};
    unsigned int previous = 0;
    for (int i = 0; i < 3; ++i)
    {
        const Vec3& vertex = vertices[indices[i]];
        const float distance = (vertex.x - point.x) * normal.x
                             + (vertex.y - point.y) * normal.y
                             + (vertex.z - point.z) * normal.z;
        const unsigned int side = 1 + !(distance < 0.0f);
        if (i > 0 && side != previous) return 3;
        previous = side;
    }
    return previous;
}
}

// ELF 0x0838DAB0.
void BspNode::autoSplit(const LocalBoundingBox& bounds, Bsp& bsp)
{
    if (findSplitPlane(bounds, bsp))
    {
        createChildNodesFromSplitPlane(bsp);
        LocalBoundingBox left, right;
        const SplitPlane plane = {planePoint, planeNormal};
        splitBoundingBox(&left, &right, bounds, plane);
        if (childNode1) childNode1->autoSplit(left, bsp);
        if (childNode2) childNode2->autoSplit(right, bsp);
    }
}

// ELF 0x0838DBE0. The upper bound uses max + tolerance, as shipped.
bool BspNode::findSplitPlane(const LocalBoundingBox& bounds, Bsp& bsp)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838DBE0..0838DEA3: split updates retain the just-halved step only
    // on the add arm. The subtract arm reloads its binary32 copy.
    using namespace response_arithmetic;
    if (faceCount && static_cast<unsigned int>(faceCount)<static_cast<unsigned int>(bsp.m_minSplitFaces)) return false;
    const int axis=bounds.getMajorAxis();
    const Vec3& size=const_cast<LocalBoundingBox&>(bounds).getSize();
    float step=(&size.x)[axis];
    if (step<bsp.m_minSplitSize) return false;
    const Vec3 axes[]={{1,0,0},{0,1,0},{0,0,1}};
    const float minimum=(&bounds.m_min.x)[axis];
    planePoint={store(mul(wide(axes[axis].x),wide(minimum))),
                store(mul(wide(axes[axis].y),wide(minimum))),
                store(mul(wide(axes[axis].z),wide(minimum)))};
    planeNormal=axes[axis];
    const Real half=mul(wide(.5f),wide(step));
    step=store(half);
    float& split=(&planePoint.x)[axis];
    split=store(add(half,wide(split)));
    const float tolerance=store(div(wide(bsp.m_minSplitSize),wide(25)));
    int leftCount=-1,previous;
    do {
        previous=leftCount; leftCount=0;
        for (unsigned int i=0;i<static_cast<unsigned int>(faceCount);++i) {
            const Face& face=*faces[i];
            const unsigned short indices[]={face.v0,face.v1,face.v2};
            unsigned int sides=0;
            for (int vertex=0;vertex<3;++vertex) {
                const Vector delta=difference((*bsp.m_buildVertices)[indices[vertex]],planePoint);
                stored(delta);
                const Real distance=dot(delta,response_arithmetic::load(planeNormal));
                const unsigned int side=1+!greater(wide(0),distance);
                if (vertex && sides!=side) { sides=3; break; }
                sides=side;
            }
            leftCount+=sides&1;
        }
        const Real next=mul(wide(.5f),wide(step));
        step=store(next);
        if (step<tolerance) break;
        const int halfCount=static_cast<unsigned int>(faceCount)>>1;
        if (leftCount<halfCount) split=store(add(next,wide(split)));
        else {
            if (leftCount<=halfCount) break;
            split=store(sub(wide(split),wide(step)));
        }
    } while (leftCount!=previous);
    // ELF 0838DE34/0838DE41: JB rejects unordered bounds as well.
    if (!greaterEqual(wide(split),add(wide(tolerance),wide((&bounds.m_min.x)[axis])))) return false;
    if (!greaterEqual(add(wide(tolerance),wide((&bounds.m_max.x)[axis])),wide(split))) return false;
    return bsp.m_minSplitFaces/2<leftCount &&
        leftCount<static_cast<int>(static_cast<unsigned int>(faceCount)-(static_cast<unsigned int>(bsp.m_minSplitFaces)>>1));
#else
    if (faceCount != 0 && static_cast<unsigned int>(faceCount) < static_cast<unsigned int>(bsp.m_minSplitFaces))
        return false;
    const int axis = bounds.getMajorAxis();
    const Vec3& size = const_cast<LocalBoundingBox&>(bounds).getSize();
    float step = (&size.x)[axis];
    if (step < bsp.m_minSplitSize) return false;
    const Vec3 axes[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const float minimum = (&bounds.m_min.x)[axis];
    planePoint = Vec3{axes[axis].x * minimum, axes[axis].y * minimum, axes[axis].z * minimum};
    planeNormal = axes[axis];
    step *= 0.5f;
    float& split = (&planePoint.x)[axis];
    split += step;
    int leftCount = -1;
    const float tolerance = bsp.m_minSplitSize / 25.0f;
    int previous;
    do
    {
        previous = leftCount;
        leftCount = 0;
        for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
            leftCount += legacyFaceSides(*faces[i], *bsp.m_buildVertices, planePoint, planeNormal) & 1;
        step *= 0.5f;
        if (step < tolerance) break;
        const int half = static_cast<int>(static_cast<unsigned int>(faceCount) >> 1);
        if (leftCount < half) split += step;
        else
        {
            if (leftCount <= half) break;
            split -= step;
        }
    } while (leftCount != previous);
    if (!(split >= tolerance + (&bounds.m_min.x)[axis])) return false;
    if (!(tolerance + (&bounds.m_max.x)[axis] >= split)) return false;
    return bsp.m_minSplitFaces / 2 < leftCount
        && leftCount < static_cast<int>(static_cast<unsigned int>(faceCount)
                       - (static_cast<unsigned int>(bsp.m_minSplitFaces) >> 1));
#endif
}

// ELF 0x0838DEB0. Faces crossing the plane are retained by both children.
void BspNode::createChildNodesFromSplitPlane(Bsp& bsp)
{
    std::vector<Face*> left, right;
    for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0838DF10..0838DFBB: live vertex differences feed SETBE (zero <= dot).
        using namespace response_arithmetic;
        const Face& face=*faces[i];
        const unsigned short indices[]={face.v0,face.v1,face.v2};
        unsigned int sides=0;
        for (int vertex=0;vertex<3;++vertex) {
            const Vector delta=difference((*bsp.m_buildVertices)[indices[vertex]],planePoint);
            stored(delta);
            const Real distance=dot(delta,response_arithmetic::load(planeNormal));
            const unsigned int side=1+!greater(wide(0),distance);
            if (vertex && sides!=side) { sides=3; break; }
            sides=side;
        }
#else
        const unsigned int sides = legacyFaceSides(*faces[i], *bsp.m_buildVertices, planePoint, planeNormal);
#endif
        if (sides & 1) left.push_back(faces[i]);
        if (sides & 2) right.push_back(faces[i]);
    }
    if (!left.empty()) childNode1 = bsp.allocateNewBspNode(left);
    if (!right.empty()) childNode2 = bsp.allocateNewBspNode(right);
    if (faces) delete[] faces;
    faces = 0;
    bsp.m_totalFaceRefs -= faceCount;
    faceCount = 0;
}

// ELF 0x0838E140. Chooses the box's major axis, regardless of the supplied plane normal.
void BspNode::splitBoundingBox(LocalBoundingBox* left, LocalBoundingBox* right,
    const LocalBoundingBox& bounds, const SplitPlane& plane)
{
    left->m_min = bounds.m_min;
    left->m_max = bounds.m_max;
    left->m_derivedDataDirty = true;
    right->m_min = bounds.m_min;
    right->m_max = bounds.m_max;
    right->m_derivedDataDirty = true;
    const int axis = bounds.getMajorAxis();
    (&left->m_max.x)[axis] = (&plane.point.x)[axis];
    (&right->m_min.x)[axis] = (&plane.point.x)[axis];
}

// ELF 0x0838E1D0. Searches leaves with at least ten faces; steps are unchecked in retail.
void BspNode::autoAddSplitPlane(const std::vector<Vec3>& vertices, const Vec3& minimum,
    const Vec3& maximum, const Vec3& normal, float step, Bsp& bsp)
{
    const unsigned int count = static_cast<unsigned int>(faceCount);
    if (count - 1 <= 8) return;
    if (count)
    {
        Vec3 point = minimum;
        for (int axis = 0; axis < 3; ++axis)
            if ((&normal.x)[axis] == 0.0f) (&point.x)[axis] = 0.0f;
        SplitPlane best = {};
        Vec3 candidateNormal = normal;
        const Vec3 increment = {normal.x * step, normal.y * step, step * normal.z};
        float bestCost = 10.0f;
        for (;;)
        {
            planePoint = point;
            planeNormal = candidateNormal;
            int leftCount = 0, rightCount = 0;
            for (unsigned int i = 0; i < count; ++i)
            {
#if DEDICATED && !defined(_MSC_VER)
                // ELF 0838E47D..0838E4E0 classifies live differences, X/Y/Z.
                using namespace response_arithmetic;
                const Face& face=*faces[i];
                const unsigned short indices[]={face.v0,face.v1,face.v2};
                unsigned int sides=0;
                for (int vertex=0;vertex<3;++vertex) {
                    const Vector delta=difference(vertices[indices[vertex]],point);
                    stored(delta);
                    const unsigned int side=1+!greater(wide(0),dot(delta,response_arithmetic::load(candidateNormal)));
                    if (vertex && sides!=side) { sides=3; break; }
                    sides=side;
                }
#else
                const unsigned int sides = legacyFaceSides(*faces[i], vertices, point, candidateNormal);
#endif
                leftCount += sides & 1;
                if (sides & 2) ++rightCount;
            }
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0838E539..0838E600: rounded signed numerator, exact unsigned
            // denominator; only a winning cost is stored for the next comparison.
            using namespace bf2x87;
            const auto costFor=[&](int n) {
                return bf2x87::abs(sub(div(wide(static_cast<float>(n)),wide(static_cast<unsigned int>(faceCount))),wide(.5f)));
            };
            Real cost=costFor(leftCount);
            if (less(cost,wide(bestCost))) { best=SplitPlane{point,candidateNormal}; bestCost=store(cost); }
            cost=costFor(rightCount);
            if (less(cost,wide(bestCost))) { best=SplitPlane{point,candidateNormal}; bestCost=store(cost); }
            // ELF 0838E66D..0838E6AF stores copies but compares the live sums.
            const Real px=add(wide(point.x),wide(increment.x)),py=add(wide(point.y),wide(increment.y)),
                       pz=add(wide(point.z),wide(increment.z));
            point={store(px),store(py),store(pz)};
            if (greater(px,wide(maximum.x)) || greater(py,wide(maximum.y)) || greater(pz,wide(maximum.z)))
#else
            float cost = std::fabs(static_cast<float>(leftCount) / static_cast<float>(faceCount) - 0.5f);
            if (cost < bestCost) { best = SplitPlane{point, candidateNormal}; bestCost = cost; }
            cost = std::fabs(static_cast<float>(rightCount) / static_cast<float>(faceCount) - 0.5f);
            if (cost < bestCost) { best = SplitPlane{point, candidateNormal}; bestCost = cost; }
            point.x += increment.x; point.y += increment.y; point.z += increment.z;
            if (maximum.x < point.x || maximum.y < point.y || maximum.z < point.z)
#endif
            {
                if (bestCost == 10.0f)
                    Debug(DebugTypeError, "Physics/Bsp.cpp", 0x304, "") << "no splitplane found";
                planePoint = best.point;
                planeNormal = best.normal;
                createChildNodesFromSplitPlane(bsp);
                return;
            }
            candidateNormal = normal;
        }
    }
    if (childNode1) childNode1->autoAddSplitPlane(vertices, minimum, maximum, normal, step, bsp);
    if (childNode2) childNode2->autoAddSplitPlane(vertices, minimum, maximum, normal, step, bsp);
}

// the legacy ray gather. A leaf (faceCount != 0) reports each unstamped face
// whose plane the direction crosses on the requested side (dot != 0 && frontFaces != (dot > 0));
// an internal node classifies p0 and p1 against its plane and descends into the children the
// segment touches. On a server the root is always the empty ctor node: faceCount 0, no children
// -> the internal arm runs with both children null and returns false. Written in full anyway.
bool BspNode::getCollidingFaces(bool frontFaces) const
{
    if (faceCount)
    {
        for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
        {
            Face* f = faces[i];
            if (f->lastQueryStamp == s_legacyStamp)
                continue;
            f->lastQueryStamp = s_legacyStamp;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0838EA04..0838EA48: dot is tested without a binary32 store.
            using namespace bf2x87;
            const Real dot=add(add(mul(wide(s_legacyDir.y),wide(f->normal.y)),
                mul(wide(s_legacyDir.x),wide(f->normal.x))),mul(wide(s_legacyDir.z),wide(f->normal.z)));
            if (!lessEqual(dot,wide(0)) || !greaterEqual(dot,wide(0))) {
                if (frontFaces!=greater(dot,wide(0))) s_legacyResult->push_back(f);
            }
#else
            const float dot = s_legacyDir.y * f->normal.y + s_legacyDir.x * f->normal.x
                            + s_legacyDir.z * f->normal.z;
            if (dot != 0.0f && frontFaces != (dot > 0.0f))
                s_legacyResult->push_back(f);
#endif
        }
        return true;
    }

    // side of p0 (bit 1) / p1 (bit 2): equal sides -> that side only, else both (3)
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838E8E9..0838E980: live differences and dots; SETBE includes unordered.
    using namespace bf2x87;
    const auto side=[&](const Vec3& p) {
        const Real x=sub(wide(p.x),wide(planePoint.x)),y=sub(wide(p.y),wide(planePoint.y)),z=sub(wide(p.z),wide(planePoint.z));
        store(x); store(y); store(z);
        return !greater(wide(0),add(add(mul(y,wide(planeNormal.y)),mul(x,wide(planeNormal.x))),mul(z,wide(planeNormal.z))));
    };
    const int first=side(*s_legacyP0)+1,second=side(*s_legacyP1)+1;
    int sides=first==second ? first : 3;
#else
    const float s0 = (s_legacyP0->y - planePoint.y) * planeNormal.y
                   + (s_legacyP0->x - planePoint.x) * planeNormal.x
                   + (s_legacyP0->z - planePoint.z) * planeNormal.z;
    const float s1 = (s_legacyP1->y - planePoint.y) * planeNormal.y
                   + (s_legacyP1->x - planePoint.x) * planeNormal.x
                   + (s_legacyP1->z - planePoint.z) * planeNormal.z;
    int sides = 3;
    if ((s0 >= 0.0f) + 1 == (s1 >= 0.0f) + 1)
        sides = (s0 >= 0.0f) + 1;
#endif
    bool found = false;
    if ((sides & 1) && childNode1)
        found = childNode1->getCollidingFaces(frontFaces);
    if ((sides & 2) && childNode2)
        return childNode2->getCollidingFaces(frontFaces) | found;
    return found;
}

// ELF 0x838F140 / dedicated PE 0x6C2000. This no-argument const signature is attested by
// _ZNK4dice3hfe5world7BspNode30getCollidingFacesInsideCapsuleEv; Bsp fills the shared context.
bool BspNode::getCollidingFacesInsideCapsule() const
{
    if (faceCount)
    {
        for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
        {
            Face* face = faces[i];
            if (face->lastQueryStamp == s_legacyStamp)
                continue;
            face->lastQueryStamp = s_legacyStamp;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0838F2A4..0838F2CD: JB accepts an unordered facing dot.
            using namespace response_arithmetic;
            if (!greaterEqual(dot(response_arithmetic::load(s_legacyDir),response_arithmetic::load(face->normal)),wide(0)))
                s_legacyResult->push_back(face);
#else
            const float dot = s_legacyDir.y * face->normal.y + s_legacyDir.x * face->normal.x
                            + s_legacyDir.z * face->normal.z;
            if (dot < 0.0f)
                s_legacyResult->push_back(face);
#endif
        }
        return true; // A leaf reports true even if no face passed its facing/stamp tests.
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838F156..0838F213: first absolute-distance test spills, second stays live.
    using namespace response_arithmetic;
    const Vector first=difference(*s_legacyP0,planePoint),second=difference(*s_legacyP1,planePoint);
    stored(first); stored(second);
    const Real s0=dot(first,response_arithmetic::load(planeNormal)),s1=dot(second,response_arithmetic::load(planeNormal));
    const bool overlaps=greaterEqual(wide(s_legacyRadius),wide(std::fabs(store(s0)))) ||
        greaterEqual(wide(s_legacyRadius),bf2x87::abs(s1));
    if (overlaps)
#else
    const float s0 = (s_legacyP0->y - planePoint.y) * planeNormal.y
                   + (s_legacyP0->x - planePoint.x) * planeNormal.x
                   + (s_legacyP0->z - planePoint.z) * planeNormal.z;
    const float s1 = (s_legacyP1->y - planePoint.y) * planeNormal.y
                   + (s_legacyP1->x - planePoint.x) * planeNormal.x
                   + (s_legacyP1->z - planePoint.z) * planeNormal.z;
    if (std::fabs(s0) <= s_legacyRadius || std::fabs(s1) <= s_legacyRadius)
#endif
    {
        bool found = false;
        if (childNode1)
            found = childNode1->getCollidingFacesInsideCapsule();
        if (childNode2)
            return childNode2->getCollidingFacesInsideCapsule() | found;
        return found;
    }
    // Retail quirk: a crossing segment with both endpoints outside the radius still chooses
    // only child 1. Do not replace this with a geometric segment/plane intersection test.
#if DEDICATED && !defined(_MSC_VER)
    const BspNode* child=(greater(wide(0),s0) || greater(wide(0),s1)) ? childNode1 : childNode2;
#else
    const BspNode* child = (s0 < 0.0f || s1 < 0.0f) ? childNode1 : childNode2;
#endif
    return child ? child->getCollidingFacesInsideCapsule() : false;
}

// ELF 0x0838EFC0. Leaves stamp every visited face, including facing-test rejections.
// The x87 jb branches accept unordered facing dots and select the right child for unordered distances.
bool BspNode::getCollidingFacesInsideSphere() const
{
    if (faceCount)
    {
        for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
        {
            Face* face = faces[i];
            if (face->lastQueryStamp == s_legacyStamp)
                continue;
            face->lastQueryStamp = s_legacyStamp;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0838F0C4..0838F0ED: live facing dot, unordered accepted.
            using namespace response_arithmetic;
            if (!greaterEqual(dot(response_arithmetic::load(s_legacyDir),response_arithmetic::load(face->normal)),wide(0)))
                s_legacyResult->push_back(face);
#else
            const float dot = s_legacyDir.y * face->normal.y + s_legacyDir.x * face->normal.x
                            + s_legacyDir.z * face->normal.z;
            if (!(dot >= 0.0f))
                s_legacyResult->push_back(face);
#endif
        }
        return true;
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838EFD6..0838F08E: absolute-distance test spills; side test stays live.
    using namespace response_arithmetic;
    const Vector delta=difference(*s_legacyP0,planePoint);
    stored(delta);
    const Real distance=dot(delta,response_arithmetic::load(planeNormal));
    if (!greaterEqual(wide(s_legacyRadius),wide(std::fabs(store(distance)))))
#else
    const float distance = (s_legacyP0->y - planePoint.y) * planeNormal.y
                         + (s_legacyP0->x - planePoint.x) * planeNormal.x
                         + (s_legacyP0->z - planePoint.z) * planeNormal.z;
    if (!(s_legacyRadius >= std::fabs(distance)))
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        const BspNode* child=greater(wide(0),distance) ? childNode1 : childNode2;
#else
        const BspNode* child = distance < 0.0f ? childNode1 : childNode2;
#endif
        return child ? child->getCollidingFacesInsideSphere() : false;
    }
    bool found = false;
    if (childNode1)
        found = childNode1->getCollidingFacesInsideSphere();
    if (childNode2)
        return childNode2->getCollidingFacesInsideSphere() | found;
    return found;
}

// ELF 0x0838F320. Internal nodes call the segment walker, not getAllFaces recursively.
// The leaf's x87 jb facing test also accepts unordered dots.
bool BspNode::getAllFaces(bool frontFaces) const
{
    if (faceCount)
    {
        for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
        {
            Face* face = faces[i];
            if (face->lastQueryStamp == s_legacyStamp)
                continue;
            face->lastQueryStamp = s_legacyStamp;
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0838F3A4..0838F3CD: Y+X+Z dot remains live; JB accepts unordered.
            using namespace response_arithmetic;
            if (!greaterEqual(dot(response_arithmetic::load(s_legacyDir),response_arithmetic::load(face->normal)),wide(0)))
                s_legacyResult->push_back(face);
#else
            const float dot = s_legacyDir.y * face->normal.y + s_legacyDir.x * face->normal.x
                            + s_legacyDir.z * face->normal.z;
            if (!(dot >= 0.0f))
                s_legacyResult->push_back(face);
#endif
        }
        return true;
    }
    bool found = false;
    if (childNode1)
        found = childNode1->getCollidingFaces(frontFaces);
    if (childNode2)
        return childNode2->getCollidingFaces(frontFaces) | found;
    return found;
}

// ELF 0x838E820 / PE 0x6C0FA0. The mangled ELF name has no K: the old const declaration
// was wrong. Both retail bodies format into a shared buffer and produce no log/output.
void BspNode::printInfo(int depth)
{
    static char str[2048];
    if (faceCount)
    {
        std::sprintf(str, "%*d leafSz ", 2 * depth, faceCount);
        return;
    }
    std::sprintf(str, "%*d splitPlane", 2 * depth, depth);
    if (childNode1)
        childNode1->printInfo(depth + 1);
    if (childNode2)
        childNode2->printInfo(depth + 1);
}

// Bsp - the wrapper.

Bsp::Bsp()
{
    m_flag0 = 0;
    m_numFaces = 0; m_numNodes = 0;
    m_pool34 = 0; m_pool38 = 0;
    m_faceListSlots = 0;
    m_totalFaceRefs = 0;
    bspV8 = 0;
}

// Releases the owned BSP tree through destroy().
Bsp::~Bsp()
{
    destroy();
}


void Bsp::destroy()
{
    if (bspV8)
    {
        delete bspV8;
    }
    if (!m_flag0)
        bspNode.destroy();
    bspNode.faceCount = 0;
    bspNode.faces = 0;
    bspNode.childNode1 = 0;
    bspNode.childNode2 = 0;
    if (m_pool38) { delete[] static_cast<char*>(m_pool38); m_pool38 = 0; }
    if (m_pool34) { delete[] static_cast<char*>(m_pool34); m_pool34 = 0; }
    m_flag0 = 0;
    m_faceListSlots = 0;
    m_numFaces = 0;
    m_numNodes = 0;
    // bspV8 is not nulled after the delete, and m_totalFaceRefs is not reset - as shipped.
}


bool Bsp::load(io::IStream* stream, const std::vector<Vec3>* vertices,
               const std::vector<CollisionFace>* faces)
{
    BspV8* tree = new BspV8();
    bspV8 = tree;
    return tree->load(stream, vertices, faces);
}

// ELF 0x0838D050. Legacy trees are not serialized by this wrapper.
bool Bsp::save(io::IStream* stream) const
{
    return bspV8 ? bspV8->save(stream) : false;
}

// the tool path (CollisionMeshTemplate::save). BspV8::build now
// delegates to the recovered native BspBuilder; this wrapper is unchanged.
bool Bsp::build(const std::vector<Vec3>* vertices, const std::vector<CollisionFace>* faces, int a4)
{
    if (bspV8)
        return true;
    BspV8* tree = new BspV8();
    bspV8 = tree;
    return tree->build(vertices, faces, a4);
}


bool Bsp::getCollidingFaces(std::vector<const BspNode::Face*>& out, const Vec3& p0, const Vec3& p1,
                            bool frontFaces) const
{
    if (bspV8)
        return bspV8->getCollidingFaces(out, p0, p1, 0.0f, !frontFaces);

    ++s_legacyStamp;
    s_legacyResult = &out;
    s_legacyP0 = &p0;
    s_legacyP1 = &p1;
    s_legacyDir.x = p1.x - p0.x;
    s_legacyDir.y = p1.y - p0.y;
    s_legacyDir.z = p1.z - p0.z;
    bspNode.getCollidingFaces(frontFaces);
    m_totalCheckedFaces += static_cast<int>(out.size());
    return true;                                 // unconditionally, as shipped
}


bool Bsp::getCollidingFacesInsideCapsule(std::vector<const BspNode::Face*>& out, const Vec3& p0,
                                         const Vec3& p1, float radius) const
{
    if (bspV8)
        return bspV8->getCollidingFaces(out, p0, p1, radius, false);

    ++s_legacyStamp;
    s_legacyP0 = &p0;
    s_legacyP1 = &p1;
    s_legacyResult = &out;
    s_legacyDir.x = p1.x - p0.x;
    s_legacyDir.y = p1.y - p0.y;
    s_legacyDir.z = p1.z - p0.z;
    s_legacyRadius = radius;
    bspNode.getCollidingFacesInsideCapsule();
    m_totalCheckedFaces += static_cast<int>(out.size());
    return true;
}

// ELF 0x0838D240. The legacy context holds segment endpoints and reciprocal direction.
const BspNode::Face* Bsp::getClosestFace(Vec3* outPoint, float* outT, float* outPlaneDist,
                                         const Vec3& p0, const Vec3& dir,
                                         const LocalBoundingBox& box,
                                         const std::vector<Vec3>& verts,
                                         bool noFacingFilter, bool backFaces, bool firstHit) const
{
    if (bspV8)
        return bspV8->getClosestFace(outPoint, outT, outPlaneDist, p0, dir,
                                     noFacingFilter, backFaces, firstHit);
    BspNode::Context context;
    context.inverseDirection = Vec3{0.0f, 0.0f, 0.0f};
    context.closestPoint = Vec3{0.0f, 0.0f, 0.0f};
    context.origin = p0;
    context.end = Vec3{p0.x + dir.x, p0.y + dir.y, p0.z + dir.z};
    for (int axis = 0; axis < 3; ++axis)
        (&context.inverseDirection.x)[axis] = 1.0f / (&dir.x)[axis];
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838D300..0838D332: live squared sum/root through the epsilon comparison.
    using namespace bf2x87;
    const Real square=add(mul(wide(dir.z),wide(dir.z)),
        add(mul(wide(dir.x),wide(dir.x)),mul(wide(dir.y),wide(dir.y))));
    Real length=squareRoot(square);
    if (isNaN(length)) length=wide(::sqrtf(store(square)));
    if (!greater(length,wide(FLT_EPSILON))) return 0;
#else
    const float length = sqrtf(dir.z * dir.z + dir.x * dir.x + dir.y * dir.y);
    if (!(length > FLT_EPSILON)) return 0;
#endif
    context.vertices = &verts;
    context.backFaces = backFaces;
    context.noFacingFilter = noFacingFilter;
    context.firstHit = firstHit;
    const BspNode::Face* face = bspNode.getClosestFace(context, box);
    if (face)
    {
        if (outPoint) *outPoint = context.closestPoint;
        if (outT) *outT = context.closestAlong;
        if (outPlaneDist) *outPlaneDist = context.closestPlaneDistance;
    }
    return face;
}

// ELF 0x0838EA90. Reciprocal zero-direction components retain infinities and NaNs.
bool rayIntersectsBoundingBox(const Vec3& origin, const Vec3& inverseDirection,
                               const LocalBoundingBox& bounds)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838EA90..0838EB9E: reciprocal inputs and all slab intervals remain live.
    using namespace bf2x87;
    Real minimum=wide(0),maximum=wide(0);
    for (int axis=0;axis<3;++axis) {
        const Real inverse=wide((&inverseDirection.x)[axis]);
        const bool negative=!greaterEqual(inverse,wide(0));
        const Real base=wide((&origin.x)[axis]);
        const Real low=mul(sub(wide((negative ? &bounds.m_max.x : &bounds.m_min.x)[axis]),base),inverse);
        const Real high=mul(sub(wide((negative ? &bounds.m_min.x : &bounds.m_max.x)[axis]),base),inverse);
        if (!axis) { minimum=low; maximum=high; }
        else {
            if (greater(minimum,high) || greater(low,maximum)) return false;
            if (greater(low,minimum)) minimum=low;
            if (greater(maximum,high)) maximum=high;
        }
    }
    return greaterEqual(wide(1),minimum) && greaterEqual(maximum,wide(0));
#else
    float minimum, maximum;
    if (!(inverseDirection.x >= 0.0f))
    {
        minimum = (bounds.m_max.x - origin.x) * inverseDirection.x;
        maximum = (bounds.m_min.x - origin.x) * inverseDirection.x;
    }
    else
    {
        minimum = (bounds.m_min.x - origin.x) * inverseDirection.x;
        maximum = (bounds.m_max.x - origin.x) * inverseDirection.x;
    }
    float low, high;
    if (!(inverseDirection.y >= 0.0f))
    {
        low = (bounds.m_max.y - origin.y) * inverseDirection.y;
        high = (bounds.m_min.y - origin.y) * inverseDirection.y;
    }
    else
    {
        low = (bounds.m_min.y - origin.y) * inverseDirection.y;
        high = (bounds.m_max.y - origin.y) * inverseDirection.y;
    }
    if (minimum > high || low > maximum) return false;
    if (!(low > minimum)) low = minimum;
    if (high < maximum) maximum = high;
    minimum = low;
    if (!(inverseDirection.z >= 0.0f))
    {
        low = (bounds.m_max.z - origin.z) * inverseDirection.z;
        high = (bounds.m_min.z - origin.z) * inverseDirection.z;
    }
    else
    {
        low = (bounds.m_min.z - origin.z) * inverseDirection.z;
        high = (bounds.m_max.z - origin.z) * inverseDirection.z;
    }
    if (minimum > high || low > maximum) return false;
    if (!(low > minimum)) low = minimum;
    if (high < maximum) maximum = high;
    if (!(low <= 1.0f)) return false;
    return maximum >= 0.0f;
#endif
}

// ELF 0x0838EBA0. Stops at the first child containing any hit; each leaf resets its distance.
const BspNode::Face* BspNode::getClosestFace(Context& context, const LocalBoundingBox& bounds) const
{
    if (!rayIntersectsBoundingBox(context.origin, context.inverseDirection, bounds)) return 0;
    if (!faceCount)
    {
        LocalBoundingBox boxes[2];
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0838EC73..0838ECC0 keeps the differences live and adds X/Y/Z.
        using namespace bf2x87;
        const Real side=add(add(mul(sub(wide(context.origin.x),wide(planePoint.x)),wide(planeNormal.x)),
                                mul(sub(wide(context.origin.y),wide(planePoint.y)),wide(planeNormal.y))),
                            mul(sub(wide(context.origin.z),wide(planePoint.z)),wide(planeNormal.z)));
#else
        const Vec3 offset = {context.origin.x - planePoint.x, context.origin.y - planePoint.y,
                              context.origin.z - planePoint.z};
        const float side = offset.z * planeNormal.z + offset.x * planeNormal.x + offset.y * planeNormal.y;
#endif
        const BspNode* children[2];
        const SplitPlane plane = {planePoint, planeNormal};
        if (!(side >= 0.0f))
        {
            children[0] = childNode1; children[1] = childNode2;
            splitBoundingBox(&boxes[0], &boxes[1], bounds, plane);
        }
        else
        {
            children[0] = childNode2; children[1] = childNode1;
            splitBoundingBox(&boxes[1], &boxes[0], bounds, plane);
        }
        for (int i = 0; i < 2; ++i)
            if (children[i])
            {
                const Face* face = children[i]->getClosestFace(context, boxes[i]);
                if (face) return face;
            }
        return 0;
    }
    context.closestAlong = FLT_MAX;
    const Face* closest = 0;
    for (unsigned int i = 0; i < static_cast<unsigned int>(faceCount); ++i)
    {
        const Face* face = faces[i];
        Vec3 hit = {0.0f, 0.0f, 0.0f};
        const Vec3 normal = context.backFaces
            ? Vec3{-face->normal.x, -face->normal.y, -face->normal.z} : face->normal;
        float planeDistance, along;
        const std::vector<Vec3>& vertices = *context.vertices;
        if (checkFaceAndEdgeCollision(vertices[face->v0], vertices[face->v1], vertices[face->v2],
            normal, context.origin, context.end, hit, planeDistance, along, context.noFacingFilter, 0.0f)
            && along < context.closestAlong
            && hit.x >= bounds.m_min.x && hit.y >= bounds.m_min.y && hit.z >= bounds.m_min.z
            && hit.x <= bounds.m_max.x && hit.y <= bounds.m_max.y && hit.z <= bounds.m_max.z)
        {
            context.closestAlong = along;
            context.closestPoint = hit;
            context.closestPlaneDistance = planeDistance;
            closest = face;
            if (context.firstHit) return face;
        }
    }
    return closest;
}


int Bsp::getFaceIndex(const BspNode::Face* face) const
{
    const std::vector<BspNode::Face>& faces = bspV8->getFaceVector();
    return static_cast<int>(face - (faces.empty() ? static_cast<const BspNode::Face*>(0) : &faces[0]));
}


unsigned int Bsp::findFaceIndex(const BspNode::Face* face) const
{
    if (m_numFaces)
    {
        const std::vector<BspNode::Face>& faces = bspV8->getFaceVector();
        const BspNode::Face* base = faces.empty() ? 0 : &faces[0];
        for (unsigned int i = 0; i < static_cast<unsigned int>(m_numFaces); ++i)
            if (base + i == face)
                return i;
    }
    Debug(DEBUGTYPE_6, "Physics/Bsp.cpp", 289) << "notfound";
    return 0;
}


int Bsp::getApproxBspSize() const
{
    return 4 * (m_totalFaceRefs + 6 * m_numFaces + 10 * m_numNodes) + 84;
}

// > the legacy formatter (no output in the shipped images).
void Bsp::printInfo()
{
    bspNode.printInfo(0);
}

// the legacy builder's node factory.
BspNode* Bsp::allocateNewBspNode(std::vector<BspNode::Face*>& faces)
{
    ++m_numNodes;
    m_totalFaceRefs += static_cast<int>(faces.size());
    BspNode* node = new BspNode();
    node->faces = allocateNewFaceList(static_cast<int>(faces.size()));
    for (std::vector<BspNode::Face*>::iterator it = faces.begin(); it != faces.end(); ++it)
        node->addFace(*it);
    return node;
}


BspNode::Face** Bsp::allocateNewFaceList(int count)
{
    m_faceListSlots += count;
    return new BspNode::Face*[count];
}

} // namespace world
} // namespace hfe
} // namespace dice
