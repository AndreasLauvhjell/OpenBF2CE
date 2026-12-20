// Editable heightmap-cluster operations. Source path is attested by __FILE__.
// Arithmetic retains the ELF's observed stores and live intermediates between them.

#include "HeightmapClusterEditable.h"
#include "../Platform/X87Compat.h"

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#include "../Core/ClassManager.h"
#include "../Core/Debug.h"
#include "../Core/EventManager.h"
#include "../Core/Ids.h"
#include "../Core/Random.h"
#include "../Core/SettingsRepostitory.h"
#include "../Game/IEventListener.h"
#include "../Geom/HeightmapEventNode.h"
#include "../IO/File/File.h"
#include "../IO/File/FileManager.h"
#include "../IO/File/IFileSystem.h"
#include "../IO/Stream/IStream.h"
#include "Heightmap.h"
#include "HeightmapEditable.h"

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;     // Core/Globals.cpp

namespace world {

namespace {

#if DEDICATED && !defined(_MSC_VER)
// [INFERRED] Factoring of the shared ELF brush setup (08389630,
// 083898C7, 08389C97 and 0838A2F0). Integer arithmetic wraps before clamps.
int brushWord(std::uint32_t word)
{ int value; std::memcpy(&value,&word,4); return value; }
int brushAdd(int a,int b)
{ return brushWord(static_cast<std::uint32_t>(a)+static_cast<std::uint32_t>(b)); }
int brushSub(int a,int b)
{ return brushWord(static_cast<std::uint32_t>(a)-static_cast<std::uint32_t>(b)); }
struct BrushBox { int x0,x1,z0,z1; };
BrushBox brushBox(int count,int size,int x,int z,float radius)
{
    const int extent=brushWord(static_cast<std::uint32_t>(count)*static_cast<std::uint32_t>(size))/2;
    const int low=brushSub(0,extent),r=bf2x87::toIntTruncate(radius);
    const int x0=brushSub(x,r),x1=brushAdd(x,r),z0=brushSub(z,r),z1=brushAdd(z,r);
    return {x0>low?x0:low,x1>extent?extent:x1,z0>low?z0:low,z1>extent?extent:z1};
}
int brushCount(int delta,float step)
{ return bf2x87::toIntTruncate(bf2x87::store(bf2x87::div(bf2x87::wide(static_cast<float>(delta)),bf2x87::wide(step)))); }
bf2x87::Real brushRoot(bf2x87::Real square)
{
    const auto root=bf2x87::squareRoot(square);
    return bf2x87::isNaN(root)?bf2x87::wide(::sqrtf(bf2x87::store(square))):root;
}
bf2x87::Real brushWeight(bf2x87::Real distance,float inverse)
{
    using namespace bf2x87;
    const Real weight=wide(bf2x87::libCosf(store(mul(mul(distance,wide(inverse)),wide(1.5707964f))))); // ELF calls 0838982C / 08389B88 / 0838A25C
    return greater(weight,wide(0))?weight:wide(0);
}
#endif

// Every brush and disable(false) announce their rectangle the same way (ELF: operator new(0x30),
// HeightmapEventNode(100), setAffectedArea, eventManager->postEvent(8, node, 0) - vtable +0x10,
// PE +0x14).
void postHeightmapModified(float x0, float z0, float x1, float z1)
{
    geom::HeightmapEventNode* node = new geom::HeightmapEventNode(100);
    Vec4 area;
    area.x = x0;
    area.y = z0;
    area.z = x1;
    area.w = z1;
    node->setAffectedArea(area);
    eventManager->postEvent(ECEditor, node, 0.0f);
}

// [INFERRED] Packaging of the inlined uniform draw both random() and smoothEdges() carry: the
// engine's ((raw >> 7) | 1) + 1 draw scaled by 2^-24, mapped onto lo..hi as (hi - lo) * u + lo
// (ELF 0x838A4D5.. / 0x838AE62..: `(hi - lo) * (u * 2^-24) + lo`). PE: getRaw is the shared
// Random::getRaw at 0x580750.
float randomRange(Random& random, float lo, float hi)
{
    const float u = static_cast<float>(((random.getRaw() >> 7) | 1u) + 1u) * 0.000000059604645f;
    return (hi - lo) * u + lo;
}

} // namespace

// lifetime

// ELF 0x8386F90 (C1) / 0x8386F40 (C2), 72 B; The cluster base (which
// tail-calls its own init()), the three vptrs, then the two flags and a 1.0 water depth.
HeightmapClusterEditable::HeightmapClusterEditable()
    : m_disabled(false)
    , m_simulateWater(false)
    , m_simulatedWaterDepth(1.0f)
{
}

// BF2.exe 0x006F8710; dedicated PE 0x006AF9E0; ELF 0x8386FE0/0x8387020/0x8387060.
// Nothing of its own beyond base teardown.
HeightmapClusterEditable::~HeightmapClusterEditable()
{
}

// ; PE 0x691890. The registry shape (see HeightmapCluster::create).
IBase* HeightmapClusterEditable::create(unsigned int iid, IBase* outer)
{
    if (outer != 0)
        return 0;

    HeightmapClusterEditable* self = new HeightmapClusterEditable();
    IBase* result = static_cast<IBase*>(self->queryInterface(iid));
    if (!result)
        self->release();
    return result;
}

// IBase - HeightmapCluster's refcount (+0xC here)

void HeightmapClusterEditable::addRef() { ++m_refCount; }
int  HeightmapClusterEditable::getRef() { return m_refCount; }

// The last reference deletes through the HeightmapCluster subobject's deleting
// destructor (`call [[this+4]+14h]` on this+4, null-tested) - the subobject is what gets deleted.
int HeightmapClusterEditable::release()
{
    const int refs = --m_refCount;
    if (refs == 0)
        delete static_cast<HeightmapCluster*>(this);
    return refs;
}

// ; PE 0x6AF930. The editable interface is +0; IBase and IHeightmapCluster are
// the cluster subobject (+4).
void* HeightmapClusterEditable::queryInterface(unsigned int iid) const
{
    HeightmapClusterEditable* self = const_cast<HeightmapClusterEditable*>(this);
    if (iid == IID_IHeightmapClusterEditable)
        return static_cast<IHeightmapClusterEditable*>(self);
    if (iid == IID_IBase)
        return static_cast<IHeightmapCluster*>(static_cast<HeightmapCluster*>(self));
    if (iid == IID_IHeightmapCluster)
        return static_cast<IHeightmapCluster*>(static_cast<HeightmapCluster*>(self));
    return 0;
}

// switches

bool  HeightmapClusterEditable::isDisabled()                       { return m_disabled; }
void  HeightmapClusterEditable::setSimulateWater(bool simulate)    { m_simulateWater = simulate; }
bool  HeightmapClusterEditable::getSimulateWater()                 { return m_simulateWater; }
void  HeightmapClusterEditable::setSimulatedWaterDepth(float depth){ m_simulatedWaterDepth = depth; }
float HeightmapClusterEditable::getSimulatedWaterDepth()           { return m_simulatedWaterDepth; }

// ; Set the switch; RE-enabling (with a primary tile)
// announces the primary's whole world rectangle as modified. The four boundary getters are
// read left to right in the ELF and right to left in the PE - a constructor-argument order, no
// side effects either way.
void HeightmapClusterEditable::disable(bool disabled)
{
    m_disabled = disabled;
    if (!disabled && m_primaryHeightmap)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083887D8..08388824: query each boundary in this order and store before dispatch.
        const float lowX = bf2x87::store(m_primaryHeightmap->getLowBoundaryX());
        const float lowZ = bf2x87::store(m_primaryHeightmap->getLowBoundaryZ());
        const float highX = bf2x87::store(m_primaryHeightmap->getHighBoundaryX());
        const float highZ = bf2x87::store(m_primaryHeightmap->getHighBoundaryZ());
        postHeightmapModified(lowX, lowZ, highX, highZ);
#else
        postHeightmapModified(static_cast<float>(m_primaryHeightmap->getLowBoundaryX()),
                              static_cast<float>(m_primaryHeightmap->getLowBoundaryZ()),
                              static_cast<float>(m_primaryHeightmap->getHighBoundaryX()),
                              static_cast<float>(m_primaryHeightmap->getHighBoundaryZ()));
#endif
    }
}

// queries - a disabled cluster answers as flat, dry, everywhere-inside ground

// ; The base's body, no disabled test.
IHeightmap* HeightmapClusterEditable::getHeightmapInSector(int sectorX, int sectorZ) const
{
    if (!isSectorValid(sectorX, sectorZ))
        return 0;
    return m_heightmaps[getGridIndex(sectorX, sectorZ)];
}


IHeightmap* HeightmapClusterEditable::getHeightmapInWorldCoords(float x, float z) const
{
    if (m_disabled)
        return 0;
    return HeightmapCluster::getHeightmapInWorldCoords(x, z);
}


TerrainContactHeight HeightmapClusterEditable::getHeightInWorldCoords(float x, float z) const
{
    if (m_disabled)
        return 0.0f;
    return HeightmapCluster::getHeightInWorldCoords(x, z);
}


TerrainContactHeight HeightmapClusterEditable::getWorldScaledHeightInWorldCoords(float x, float z) const
{
    if (m_disabled)
        return 0.0f;
    return HeightmapCluster::getWorldScaledHeightInWorldCoords(x, z);
}

// ; PE 0x6ACFB0. Disabled: an up normal, material 0, height 0.
TerrainContactHeight HeightmapClusterEditable::getHeightAndNormalInWorldCoords(float x, float z, Vec3& normal,
                                                                unsigned char& material) const
{
    if (!m_disabled)
        return HeightmapCluster::getHeightAndNormalInWorldCoords(x, z, normal, material);
    normal.x = 0.0f;
    normal.y = 1.0f;
    normal.z = 0.0f;
    material = 0;
    return 0.0f;
}

// ; The base's ray, always two-sided.
bool HeightmapClusterEditable::intersectRayInWorldCoords(const Vec3& from, const Vec3& to,
                                                         Vec3& hitPoint, float& hitFraction,
                                                         Vec3& hitNormal,
                                                         unsigned char& material) const
{
    if (m_disabled)
        return false;
    return HeightmapCluster::intersectRayInWorldCoords(from, to, hitPoint, hitFraction, hitNormal,
                                                       material, true);
}

// ; Simulated water answers the set depth over a disabled
// cluster; without it a disabled cluster has no sea (-10000); enabled, the base decides.
float HeightmapClusterEditable::getWaterLevelInWorldCoords(float x, float z) const
{
    if (m_simulateWater)
    {
        if (m_disabled)
            return m_simulatedWaterDepth;
    }
    else if (m_disabled)
    {
        return -10000.0f;
    }
    return HeightmapCluster::getWaterLevelInWorldCoords(x, z);
}


bool HeightmapClusterEditable::isInsideHeightmapCluster(float x, float z) const
{
    if (m_disabled)
        return true;
    return HeightmapCluster::isInsideHeightmapCluster(x, z);
}

// ; The smallest odd cluster that still holds every
// populated sector: 2 * max(|x|, |z|) + 1 over sectors with a tile.
int HeightmapClusterEditable::getUsedGridSize() const
{
    int used = 0;
    const int half = m_clusterSize / 2;
    for (int z = -(m_clusterSize / 2); z <= half; ++z)
    {
        for (int x = -half; x <= half; ++x)
        {
            if (getHeightmapInSector(x, z))
            {
                if (used < std::abs(x))
                    used = std::abs(x);
                if (used < std::abs(z))
                    used = std::abs(z);
            }
        }
    }
    return 2 * used + 1;
}

// point writes


void HeightmapClusterEditable::setHeightInWorldCoords(float x, float z, float height)
{
    _setHeight(x, z, height);
}

// ; PE 0x6ACF50. Both calls through the primary table.
void HeightmapClusterEditable::addHeightInWorldCoords(float x, float z, float delta)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08388975..0838898C: add to the live terrain return before the setter argument store.
    const auto height=getHeightInWorldCoords(x,z);
    setHeightInWorldCoords(x,z,bf2x87::store(bf2x87::add(height,bf2x87::wide(delta))));
#else
    setHeightInWorldCoords(x, z, getHeightInWorldCoords(x, z) + delta);
#endif
}

// ; Only inside the cluster (`== 1` in both images), and
// only onto a tile: the tile is taken as a HeightmapEditable (a static downcast - PE [tile+E4h] is
// its IHeightmapEditable table) and does the write.
void HeightmapClusterEditable::setWorldScaledHeightInWorldCoords(float x, float z, float height,
                                                                 int flags)
{
    if (isInsideHeightmapCluster(x, z) == true)
    {
        IHeightmap* tile = getHeightmapInWorldCoords(x, z);
        if (tile)
            static_cast<HeightmapEditable*>(tile)->setWorldScaledHeightInWorldCoords(x, z, height,
                                                                                     flags);
    }
}


void HeightmapClusterEditable::addWorldScaledHeightInWorldCoords(float x, float z, float delta,
                                                                 int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083889C5..083889E3: preserve the live height until the float setter argument.
    const auto height=getWorldScaledHeightInWorldCoords(x,z);
    setWorldScaledHeightInWorldCoords(x,z,bf2x87::store(bf2x87::add(height,bf2x87::wide(delta))),flags);
#else
    setWorldScaledHeightInWorldCoords(x, z, getWorldScaledHeightInWorldCoords(x, z) + delta, flags);
#endif
}

// ; Write one world height into every tile whose
// footprint contains (x, z), at the nearest grid sample, directly into the tile's grid (no
// flags, no modified flag, no quadtree refresh, no event). The footprint: the tile's local
// position (hw + x - posX) / w with w = (int)((sizeX - 1) * scale.x) and hw = w / 2 (integer),
// likewise z; inside when both lie in [0, 1]. The stored value is height / scale.y truncated.
// Depths other than 8/16: line 445, fatal.
void HeightmapClusterEditable::_setHeight(float x, float z, float height)
{
    const int half = m_clusterSize / 2;
    for (int sectorZ = -(m_clusterSize / 2); sectorZ <= half; ++sectorZ)
    {
        for (int sectorX = -half; sectorX <= half; ++sectorX)
        {
            Heightmap* tile = static_cast<Heightmap*>(getHeightmapInSector(sectorX, sectorZ));
            const Vec3 scale = tile->getScale();
            int sizeX, sizeZ;
            tile->getSize(sizeX, sizeZ);
#if DEDICATED && !defined(_MSC_VER)
            // ELF 08389221..083895D6: dimensions spill before truncation;
            // fractions remain live through bounds tests and the first FLOOR.
            using namespace bf2x87;
            const int cellsX=lowWord(static_cast<std::int64_t>(sizeX)-1);
            const int cellsZ=lowWord(static_cast<std::int64_t>(sizeZ)-1);
            const int width=toIntTruncate(wide(store(mul(wide(static_cast<float>(cellsX)),wide(scale.x)))));
            const int depth=toIntTruncate(wide(store(mul(wide(static_cast<float>(cellsZ)),wide(scale.z)))));
            int posX,posZ; tile->getPos(posX,posZ);
            const Real u=div(sub(add(wide(static_cast<float>(width/2)),wide(x)),wide(static_cast<float>(posX))),wide(static_cast<float>(width)));
            const Real v=div(sub(add(wide(static_cast<float>(depth/2)),wide(z)),wide(static_cast<float>(posZ))),wide(static_cast<float>(depth)));
            if (greaterEqual(u,wide(0)) && lessEqual(u,wide(1)) && greaterEqual(v,wide(0)) && lessEqual(v,wide(1))) {
                const float savedU=store(u);
                const int row=toIntTruncate(wide(static_cast<float>(std::floor(storeDouble(add(mul(wide(static_cast<float>(cellsZ)),v),wide(0.5f)))))));
                const int column=toIntTruncate(wide(static_cast<float>(std::floor(storeDouble(add(mul(wide(static_cast<float>(cellsX)),wide(savedU)),wide(0.5f)))))));
                const int index=lowWord(static_cast<std::int64_t>(column)+static_cast<std::int64_t>(sizeX)*row);
                if (tile->m_bitResolution==8)
                    static_cast<unsigned char*>(tile->m_heightData)[index]=static_cast<unsigned char>(toIntTruncate(wide(store(div(wide(height),wide(scale.y))))));
                else if (tile->m_bitResolution==16)
                    static_cast<unsigned short*>(tile->m_heightData)[index]=static_cast<unsigned short>(toIntTruncate(wide(store(div(wide(height),wide(scale.y))))));
                else Debug(DEBUGTYPE_6,"Physics/HeightmapClusterEditable.cpp",445,__FUNCTION__)
                    << "Heightmap bit depth of " << tile->m_bitResolution << " is not supported.";
            }
#else
            const int width = static_cast<int>(static_cast<float>(sizeX - 1) * scale.x);
            const int depth = static_cast<int>(static_cast<float>(sizeZ - 1) * scale.z);
            const int halfWidth = width / 2;
            const int halfDepth = depth / 2;
            int posX, posZ;
            tile->getPos(posX, posZ);

            const float u = (static_cast<float>(halfWidth) + x - static_cast<float>(posX))
                            / static_cast<float>(width);
            const float v = (static_cast<float>(halfDepth) + z - static_cast<float>(posZ))
                            / static_cast<float>(depth);
            if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f)
            {
                const int row = static_cast<int>(static_cast<float>(
                    std::floor(static_cast<double>(v * static_cast<float>(sizeZ - 1)) + 0.5)));
                const int column = static_cast<int>(static_cast<float>(
                    std::floor(static_cast<double>(u * static_cast<float>(sizeX - 1)) + 0.5)));
                const int index = column + sizeX * row;
                if (tile->m_bitResolution == 8)
                    static_cast<unsigned char*>(tile->m_heightData)[index] =
                        static_cast<unsigned char>(static_cast<int>(height / scale.y));
                else if (tile->m_bitResolution == 16)
                    static_cast<unsigned short*>(tile->m_heightData)[index] =
                        static_cast<unsigned short>(static_cast<int>(height / scale.y));
                else
                    Debug(DEBUGTYPE_6, "Physics/HeightmapClusterEditable.cpp", 445, __FUNCTION__)
                        << "Heightmap bit depth of " << tile->m_bitResolution << " is not supported.";
            }
#endif
        }
    }
}

// Raises or lowers samples within radius using a cosine falloff and tile-scale steps.
// Clamps the integer-centered brush box to cluster bounds, then announces that box after editing.
void HeightmapClusterEditable::modifyHeight(int x, int z, float radius, float strength, int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08389600..08389888: stored row square/inverse, live X square,
    // root and cosine argument; unordered cosine selects zero.
    using namespace bf2x87;
    const int count=getClusterSize(),size=getHeightmapSize();
    const BrushBox box=brushBox(count,size,x,z,radius);
    const float step=m_primaryHeightmap->getScale().x;
    const int rows=brushCount(brushSub(box.z1,box.z0),step),columns=brushCount(brushSub(box.x1,box.x0),step);
    const float inverse=store(div(wide(1),wide(radius)));
    const float startX=static_cast<float>(box.x0),startZ=static_cast<float>(box.z0);
    float sz=startZ;
    for (int row=0;row<rows;++row) {
        float sx=startX;
        const Real dz=sub(wide(sz),wide(static_cast<float>(z)));
        const float dz2=store(mul(dz,dz));
        for (int column=columns;column>0;--column) {
            const Real dx=sub(wide(sx),wide(static_cast<float>(x)));
            const Real distance=brushRoot(add(mul(dx,dx),wide(dz2)));
            if (greaterEqual(wide(radius),distance))
                addWorldScaledHeightInWorldCoords(sx,sz,store(mul(brushWeight(distance,inverse),wide(strength))),flags);
            sx=store(add(wide(sx),wide(step)));
        }
        sz=store(add(wide(sz),wide(step)));
    }
    postHeightmapModified(startX,startZ,static_cast<float>(box.x1),static_cast<float>(box.z1));
#else
    const int extent = getHeightmapSize() * getClusterSize() / 2;
    const int r = static_cast<int>(radius);
    const int x0 = (-extent < x - r) ? x - r : -extent;
    const int x1 = (x + r > extent) ? extent : x + r;
    const int z0 = (-extent < z - r) ? z - r : -extent;
    const int z1 = (z + r <= extent) ? z + r : extent;

    const float step = m_primaryHeightmap->getScale().x;
    const int countZ = static_cast<int>(static_cast<float>(z1 - z0) / step);
    const int countX = static_cast<int>(static_cast<float>(x1 - x0) / step);
    const float startX = static_cast<float>(x0);
    const float startZ = static_cast<float>(z0);

    float sampleZ = startZ;
    for (int iz = 0; iz < countZ; ++iz)
    {
        float sampleX = startX;
        const float dz = sampleZ - static_cast<float>(z);
        const float dz2 = dz * dz;
        for (int ix = countX; ix > 0; --ix)
        {
            const float dx = sampleX - static_cast<float>(x);
            const float distance = sqrtf(dx * dx + dz2);
            if (radius >= distance)
            {
                float weight = cosf(distance * (1.0f / radius) * 1.5707964f);
                if (weight <= 0.0f)
                    weight = 0.0f;
                addWorldScaledHeightInWorldCoords(sampleX, sampleZ, weight * strength, flags);
            }
            sampleX = sampleX + step;
        }
        sampleZ = sampleZ + step;
    }

    postHeightmapModified(startX, startZ, static_cast<float>(x1), static_cast<float>(z1));
#endif
}

// ; Level towards a target: `height` (or, when it is the
// -1 sentinel within FLT_EPSILON, the ground at the centre). Nothing happens unless the centre is
// on a tile. Each inside sample that is on a tile moves by weight * strength towards the target
// and stops at it.
void HeightmapClusterEditable::setHeight(int x, int z, float radius, float strength, float height,
                                         int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08389890..08389C50: root spills across the tile query, amount
    // spills across the height query, but the returned height stays live.
    using namespace bf2x87;
    const int count=getClusterSize(),size=getHeightmapSize();
    const BrushBox box=brushBox(count,size,x,z,radius);
    const float step=m_primaryHeightmap->getScale().x;
    const int rows=brushCount(brushSub(box.z1,box.z0),step),columns=brushCount(brushSub(box.x1,box.x0),step);
    const float cx=static_cast<float>(x),cz=static_cast<float>(z);
    if (!getHeightmapInWorldCoords(cx,cz)) return;
    float target=height;
    if (greaterEqual(wide(FLT_EPSILON),bf2x87::abs(wide(store(sub(wide(height),wide(-1)))))))
        target=store(getWorldScaledHeightInWorldCoords(cx,cz));
    const float inverse=store(div(wide(1),wide(radius)));
    const float startX=static_cast<float>(box.x0),startZ=static_cast<float>(box.z0);
    float sz=startZ;
    for (int row=0;row<rows;++row) {
        float sx=startX;
        const Real dz=sub(wide(sz),wide(cz));
        const float dz2=store(mul(dz,dz));
        for (int column=columns;column>0;--column) {
            const Real dx=sub(wide(sx),wide(cx));
            const Real distance=brushRoot(add(mul(dx,dx),wide(dz2)));
            if (greaterEqual(wide(radius),distance)) {
                const float savedDistance=store(distance);
                if (getHeightmapInWorldCoords(sx,sz)) {
                    const float amount=store(mul(brushWeight(wide(savedDistance),inverse),wide(strength)));
                    const Real current=getWorldScaledHeightInWorldCoords(sx,sz);
                    Real value;
                    if (greater(current,wide(target))) {
                        value=sub(current,wide(amount));
                        if (!greater(value,wide(target))) value=wide(target);
                    } else {
                        value=add(current,wide(amount));
                        if (greater(value,wide(target))) value=wide(target);
                    }
                    setWorldScaledHeightInWorldCoords(sx,sz,store(value),flags);
                }
            }
            sx=store(add(wide(sx),wide(step)));
        }
        sz=store(add(wide(sz),wide(step)));
    }
    postHeightmapModified(startX,startZ,static_cast<float>(box.x1),static_cast<float>(box.z1));
#else
    const int extent = getHeightmapSize() * getClusterSize() / 2;
    const int r = static_cast<int>(radius);
    const int x0 = (-extent >= x - r) ? -extent : x - r;
    const int x1 = (x + r > extent) ? extent : x + r;
    const int z0 = (-extent < z - r) ? z - r : -extent;
    const int z1 = (z + r <= extent) ? z + r : extent;

    const float step = m_primaryHeightmap->getScale().x;
    const int countZ = static_cast<int>(static_cast<float>(z1 - z0) / step);
    const int countX = static_cast<int>(static_cast<float>(x1 - x0) / step);
    const float centreX = static_cast<float>(x);
    const float centreZ = static_cast<float>(z);

    if (!getHeightmapInWorldCoords(centreX, centreZ))
        return;

    float target = height;
    if (fabsf(height - -1.0f) <= 0.00000011920929f)
        target = getWorldScaledHeightInWorldCoords(centreX, centreZ);

    const float startX = static_cast<float>(x0);
    const float startZ = static_cast<float>(z0);
    float sampleZ = startZ;
    for (int iz = 0; iz < countZ; ++iz)
    {
        float sampleX = startX;
        const float dz = sampleZ - centreZ;
        const float dz2 = dz * dz;
        for (int ix = countX; ix > 0; --ix)
        {
            const float dx = sampleX - centreX;
            const float distance = sqrtf(dx * dx + dz2);
            if (radius >= distance && getHeightmapInWorldCoords(sampleX, sampleZ))
            {
                float weight = cosf(distance * (1.0f / radius) * 1.5707964f);
                if (weight <= 0.0f)
                    weight = 0.0f;
                const float amount = weight * strength;
                const float current = getWorldScaledHeightInWorldCoords(sampleX, sampleZ);
                float value;
                if (current <= target)
                {
                    value = amount + current;
                    if (value > target)
                        value = target;
                }
                else
                {
                    value = current - amount;
                    if (value <= target)
                        value = target;
                }
                setWorldScaledHeightInWorldCoords(sampleX, sampleZ, value, flags);
            }
            sampleX = sampleX + step;
        }
        sampleZ = sampleZ + step;
    }

    postHeightmapModified(startX, startZ, static_cast<float>(x1), static_cast<float>(z1));
#endif
}

// ; Two passes over the box through a heap buffer of
// countZ * countX floats: first each inside sample's move towards the mean of its 3x3
// neighbourhood (one primary step apart), ((sum of nine) / 9 - centre) * strength * weight, 0
// outside; then every buffered move is added. PE multiplies by 0.11111111 and applies
// (weight * delta) * strength; the ELF's weight * ((sum / 9 - centre) * strength) is followed.
void HeightmapClusterEditable::smooth(int x, int z, float radius, float strength, int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 08389C60..0838A2B6: the root stores before comparison, every
    // neighbourhood addition stores across the next query, and only the
    // final neighbour stays live through /9, centre subtraction and strength.
    using namespace bf2x87;
    const int count=getClusterSize(),size=getHeightmapSize();
    const BrushBox box=brushBox(count,size,x,z,radius);
    const float step=m_primaryHeightmap->getScale().x;
    const int rows=brushCount(brushSub(box.z1,box.z0),step),columns=brushCount(brushSub(box.x1,box.x0),step);
    const float inverse=store(div(wide(1),wide(radius)));
    const int cells=brushWord(static_cast<std::uint32_t>(rows)*static_cast<std::uint32_t>(columns));
    float* moves=new float[cells];
    const float startX=static_cast<float>(box.x0),startZ=static_cast<float>(box.z0);
    int index=0; float sz=startZ;
    for (int row=0;row<rows;++row) {
        const float nextZ=store(add(wide(sz),wide(step)));
        float sx=startX;
        const Real dz=sub(wide(sz),wide(static_cast<float>(z)));
        const float dz2=store(mul(dz,dz));
        for (int column=0;column<columns;++column) {
            const Real dx=sub(wide(sx),wide(static_cast<float>(x)));
            const float distance=store(brushRoot(add(mul(dx,dx),wide(dz2))));
            if (greaterEqual(wide(radius),wide(distance))) {
                const float centre=store(getWorldScaledHeightInWorldCoords(sx,sz));
                const float prevZ=store(sub(wide(sz),wide(step)));
                const float prevX=store(sub(wide(sx),wide(step)));
                float sum=store(add(getWorldScaledHeightInWorldCoords(prevX,prevZ),wide(centre)));
                sum=store(add(getWorldScaledHeightInWorldCoords(prevX,sz),wide(sum)));
                sum=store(add(getWorldScaledHeightInWorldCoords(prevX,nextZ),wide(sum)));
                sum=store(add(getWorldScaledHeightInWorldCoords(sx,prevZ),wide(sum)));
                sum=store(add(getWorldScaledHeightInWorldCoords(sx,nextZ),wide(sum)));
                const float nextX=store(add(wide(sx),wide(step)));
                sum=store(add(getWorldScaledHeightInWorldCoords(nextX,prevZ),wide(sum)));
                sum=store(add(getWorldScaledHeightInWorldCoords(nextX,sz),wide(sum)));
                const Real last=getWorldScaledHeightInWorldCoords(nextX,nextZ);
                const float delta=store(mul(sub(div(add(last,wide(sum)),wide(9)),wide(centre)),wide(strength)));
                moves[index++]=store(mul(brushWeight(wide(distance),inverse),wide(delta)));
            } else moves[index++]=0;
            sx=store(add(wide(sx),wide(step)));
        }
        sz=nextZ;
    }
    index=0; sz=startZ;
    for (int row=rows;row>0;--row) {
        float sx=startX;
        for (int column=columns;column>0;--column) {
            addWorldScaledHeightInWorldCoords(sx,sz,moves[index++],flags);
            sx=store(add(wide(sx),wide(step)));
        }
        sz=store(add(wide(sz),wide(step)));
    }
    delete[] moves;
    postHeightmapModified(startX,startZ,static_cast<float>(box.x1),static_cast<float>(box.z1));
#else
    const int extent = getHeightmapSize() * getClusterSize() / 2;
    const int r = static_cast<int>(radius);
    const int x0 = (-extent < x - r) ? x - r : -extent;
    const int x1 = (x + r > extent) ? extent : x + r;
    const int z0 = (-extent < z - r) ? z - r : -extent;
    const int z1 = (z + r <= extent) ? z + r : extent;

    const float step = m_primaryHeightmap->getScale().x;
    const int countZ = static_cast<int>(static_cast<float>(z1 - z0) / step);
    const int countX = static_cast<int>(static_cast<float>(x1 - x0) / step);
    float* moves = new float[countZ * countX];

    const float startX = static_cast<float>(x0);
    const float startZ = static_cast<float>(z0);
    int index = 0;
    float sampleZ = startZ;
    for (int iz = 0; iz < countZ; ++iz)
    {
        const float nextZ = sampleZ + step;
        float sampleX = startX;
        const float dz = sampleZ - static_cast<float>(z);
        const float dz2 = dz * dz;
        for (int ix = 0; ix < countX; ++ix)
        {
            const float nextX = sampleX + step;
            const float dx = sampleX - static_cast<float>(x);
            const float distance = sqrtf(dx * dx + dz2);
            if (radius >= distance)
            {
                const float centre = getWorldScaledHeightInWorldCoords(sampleX, sampleZ);
                const float prevZ = sampleZ - step;
                const float prevX = sampleX - step;
                float sum = getWorldScaledHeightInWorldCoords(prevX, prevZ) + centre;
                sum = getWorldScaledHeightInWorldCoords(prevX, sampleZ) + sum;
                sum = getWorldScaledHeightInWorldCoords(prevX, nextZ) + sum;
                sum = getWorldScaledHeightInWorldCoords(sampleX, prevZ) + sum;
                sum = getWorldScaledHeightInWorldCoords(sampleX, nextZ) + sum;
                sum = getWorldScaledHeightInWorldCoords(nextX, prevZ) + sum;
                sum = getWorldScaledHeightInWorldCoords(nextX, sampleZ) + sum;
                const float delta =
                    ((getWorldScaledHeightInWorldCoords(nextX, nextZ) + sum) / 9.0f - centre) * strength;
                float weight = cosf(distance * (1.0f / radius) * 1.5707964f);
                if (weight <= 0.0f)
                    weight = 0.0f;
                moves[index++] = weight * delta;
            }
            else
            {
                moves[index++] = 0.0f;
            }
            sampleX = nextX;
        }
        sampleZ = nextZ;
    }

    index = 0;
    sampleZ = startZ;
    for (int iz = countZ; iz > 0; --iz)
    {
        float sampleX = startX;
        for (int ix = countX; ix > 0; --ix)
        {
            addWorldScaledHeightInWorldCoords(sampleX, sampleZ, moves[index++], flags);
            sampleX = sampleX + step;
        }
        sampleZ = sampleZ + step;
    }
    delete[] moves;

    postHeightmapModified(startX, startZ, static_cast<float>(x1), static_cast<float>(z1));
#endif
}

// ; Noise: every inside sample gets a uniform draw in
// [-strength, +strength] added (no falloff), from a local generator seeded with
// time(0) & 0x7FFFFFFF - not the engine's Rand.
void HeightmapClusterEditable::random(int x, int z, float radius, float strength, int flags)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0838A2C0..0838A5DE: the doubled strength and random affine map
    // remain live; row distances store before squaring and rows store squares.
    using namespace bf2x87;
    const int count=getClusterSize(),size=getHeightmapSize();
    const BrushBox box=brushBox(count,size,x,z,radius);
    const float step=m_primaryHeightmap->getScale().x;
    const int rows=brushCount(brushSub(box.z1,box.z0),step),columns=brushCount(brushSub(box.x1,box.x0),step);
    Random generator; generator.m_seed=static_cast<unsigned int>(time(0))&0x7FFFFFFFu;
    const float startX=static_cast<float>(box.x0),startZ=static_cast<float>(box.z0);
    float sz=startZ;
    for (int row=0;row<rows;++row) {
        float sx=startX;
        const Real dz=sub(wide(sz),wide(static_cast<float>(z)));
        const float dz2=store(mul(dz,dz));
        for (int column=columns;column>0;--column) {
            const Real dx=sub(wide(sx),wide(static_cast<float>(x)));
            const Real distance=brushRoot(add(mul(dx,dx),wide(dz2)));
            if (greaterEqual(wide(radius),distance)) {
                const Real span=sub(add(wide(strength),wide(strength)),wide(0));
                const float raw=static_cast<float>(((generator.getRaw()>>7)|1u)+1u);
                const Real u=mul(wide(raw),wide(0.000000059604645f));
                const Real offset=sub(add(mul(span,u),wide(0)),wide(strength));
                addWorldScaledHeightInWorldCoords(sx,sz,store(offset),flags);
            }
            sx=store(add(wide(sx),wide(step)));
        }
        sz=store(add(wide(sz),wide(step)));
    }
    postHeightmapModified(startX,startZ,static_cast<float>(box.x1),static_cast<float>(box.z1));
#else
    const int extent = getHeightmapSize() * getClusterSize() / 2;
    const int r = static_cast<int>(radius);
    const int x0 = (-extent < x - r) ? x - r : -extent;
    const int x1 = (x + r > extent) ? extent : x + r;
    const int z0 = (-extent < z - r) ? z - r : -extent;
    const int z1 = (z + r <= extent) ? z + r : extent;

    const float step = m_primaryHeightmap->getScale().x;
    const int countZ = static_cast<int>(static_cast<float>(z1 - z0) / step);
    const int countX = static_cast<int>(static_cast<float>(x1 - x0) / step);

    Random generator;
    generator.m_seed = static_cast<unsigned int>(time(0)) & 0x7FFFFFFFu;

    const float startX = static_cast<float>(x0);
    const float startZ = static_cast<float>(z0);
    float sampleZ = startZ;
    for (int iz = 0; iz < countZ; ++iz)
    {
        float sampleX = startX;
        const float dz = sampleZ - static_cast<float>(z);
        const float dz2 = dz * dz;
        for (int ix = countX; ix > 0; --ix)
        {
            const float dx = sampleX - static_cast<float>(x);
            if (radius >= sqrtf(dx * dx + dz2))
                addWorldScaledHeightInWorldCoords(
                    sampleX, sampleZ, randomRange(generator, 0.0f, strength + strength) - strength,
                    flags);
            sampleX = sampleX + step;
        }
        sampleZ = sampleZ + step;
    }

    postHeightmapModified(startX, startZ, static_cast<float>(x1), static_cast<float>(z1));
#endif
}

// Stitches surrounding tiles to the primary heightmap and interpolates between coarse samples.
// The existing interpolation writes each span one coarse step beyond its source heights.
void HeightmapClusterEditable::stitchEdges()
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 0838B100..0838B6A8: each getter has its own store boundary.
    IHeightmap* primary=getHeightmapInSector(0,0);
    int size;
    primary->getSize(size,size);
    const int scale=toIntTruncate(primary->getScale().x);
    const int extent=brushWord(static_cast<std::uint32_t>(brushSub(size,1))*static_cast<std::uint32_t>(scale));
    const float half=static_cast<float>(extent/2),step=primary->getScale().x,low=-half;
    for (int side=0;side<4;++side)
        for (float p=low;lessEqual(wide(p),wide(half));p=store(add(wide(p),wide(step)))) {
            const float x=side<2?(side==0?low:half):p;
            const float z=side<2?p:(side==2?low:half);
            _setHeight(x,z,store(primary->getHeightInWorldCoords(x,z)));
        }
    const float coarse=getHeightmapInSector(-1,-1)->getScale().x;
    for (int side=0;side<4;++side) {
        const float fixed=side==0||side==2?low:half;
        float previous=store(primary->getHeightInWorldCoords(side<2?fixed:low,side<2?low:fixed));
        for (float p=store(add(wide(low),wide(coarse)));lessEqual(wide(p),wide(half));p=store(add(wide(p),wide(coarse)))) {
            const Real current=primary->getHeightInWorldCoords(side<2?fixed:p,side<2?p:fixed);
            const float saved=store(current);
            // The fourth edge reloads the float copy before subtracting (0838B635).
            const float difference=store(sub(side==3?wide(saved):current,wide(previous)));
            for (Real t=wide(step);less(t,wide(coarse));) {
                const float savedT=store(t);
                const float height=store(add(mul(div(t,wide(step)),wide(difference)),wide(previous)));
                const float along=store(add(t,wide(p)));
                _setHeight(side<2?fixed:along,side<2?along:fixed,height);
                t=add(wide(savedT),wide(step));
            }
            previous=saved;
        }
    }
#else
    IHeightmap* primary = getHeightmapInSector(0, 0);
    int size;
    primary->getSize(size, size);
    const float half = static_cast<float>((size - 1) * static_cast<int>(primary->getScale().x) / 2);
    const float step = primary->getScale().x;
    const float low = -half;

    for (float z = low; z <= half; z = z + step)
        _setHeight(low, z, primary->getHeightInWorldCoords(low, z));
    for (float z = low; z <= half; z = z + step)
        _setHeight(half, z, primary->getHeightInWorldCoords(half, z));
    for (float x = low; x <= half; x = x + step)
        _setHeight(x, low, primary->getHeightInWorldCoords(x, low));
    for (float x = low; x <= half; x = x + step)
        _setHeight(x, half, primary->getHeightInWorldCoords(x, half));

    const float coarse = getHeightmapInSector(-1, -1)->getScale().x;

    // x = low, along z
    float previous = primary->getHeightInWorldCoords(low, low);
    for (float z = low + coarse; z <= half; z = z + coarse)
    {
        const float current = primary->getHeightInWorldCoords(low, z);
        for (float t = step; t < coarse; t = t + step)
            _setHeight(low, t + z, t / step * (current - previous) + previous);
        previous = current;
    }
    // x = half, along z
    previous = primary->getHeightInWorldCoords(half, low);
    for (float z = low + coarse; z <= half; z = z + coarse)
    {
        const float current = primary->getHeightInWorldCoords(half, z);
        for (float t = step; t < coarse; t = t + step)
            _setHeight(half, t + z, t / step * (current - previous) + previous);
        previous = current;
    }
    // z = low, along x
    previous = primary->getHeightInWorldCoords(low, low);
    for (float x = low + coarse; x <= half; x = x + coarse)
    {
        const float current = primary->getHeightInWorldCoords(x, low);
        for (float t = step; t < coarse; t = t + step)
            _setHeight(t + x, low, t / step * (current - previous) + previous);
        previous = current;
    }
    // z = half, along x
    previous = primary->getHeightInWorldCoords(low, half);
    for (float x = low + coarse; x <= half; x = x + coarse)
    {
        const float current = primary->getHeightInWorldCoords(x, half);
        for (float t = step; t < coarse; t = t + step)
            _setHeight(t + x, half, t / step * (current - previous) + previous);
        previous = current;
    }
#endif
}

// Blends a width-metre band between the primary tile and surrounding tiles.
// Walks paired boundary samples in 1 cm steps. Zero falloff adds engine-random height noise;
// otherwise uses the capped height-difference/falloff offset.
void HeightmapClusterEditable::smoothEdges(int width, float amplitude, float falloff)
{
    const float band = static_cast<float>(width);
    IHeightmap* primary = getHeightmapInSector(0, 0);
    int size;
    primary->getSize(size, size);
#if DEDICATED && !defined(_MSC_VER)
    size=brushWord(static_cast<std::uint32_t>(brushSub(size,1))*
        static_cast<std::uint32_t>(bf2x87::toIntTruncate(primary->getScale().x)));
#else
    --size;
    size *= static_cast<int>(primary->getScale().x);
#endif
    const float half = static_cast<float>(size / 2);
#if DEDICATED && !defined(_MSC_VER)
#if defined(BF2X87_SOFT_EXTENDED)
    const bf2x87::Real negativeHalf=-bf2x87::wide(half);
#else
    // [CHOSEN, not recovered] Keep host sign operations before rounded consumers.
    volatile bf2x87::Real negativeHalf=-bf2x87::wide(half);
#endif
    const float lo=bf2x87::store(bf2x87::sub(negativeHalf,bf2x87::wide(band)));
    const float hi=bf2x87::store(bf2x87::add(bf2x87::wide(half),bf2x87::wide(band)));
    const float innerLow=bf2x87::store(bf2x87::sub(bf2x87::wide(band),bf2x87::wide(half)));
    const float innerHigh=bf2x87::store(bf2x87::sub(bf2x87::wide(half),bf2x87::wide(band)));
#else
    const float lo = -half - band;
    const float hi = half + band;
    const float innerLow = band - half;
    const float innerHigh = half - band;
#endif
    const auto clampBoundary=[&](float value) {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0838A77F..0838A79F: equal values select the bound, including signed zero.
        using namespace bf2x87;
        const Real low=greater(wide(value),wide(innerLow))?wide(value):wide(innerLow);
        return store(less(low,wide(innerHigh))?low:wide(innerHigh));
#else
        return std::min(std::max(value,innerLow),innerHigh);
#endif
    };

    std::vector<Vec3> outer;
    std::vector<Vec3> inner;
    Vec3 a;
    Vec3 b;

    for (float z = lo; z <= hi; z = z + 1.0f)                   // west: x = lo
    {
        a.x = lo;
#if DEDICATED && !defined(_MSC_VER)
        a.y = bf2x87::store(getHeightInWorldCoords(lo, z)); // ELF 0838A788
#else
        a.y = static_cast<float>(getHeightInWorldCoords(lo, z));
#endif
        a.z = z;
        const float clamped = clampBoundary(z);
        b.x = innerLow;
#if DEDICATED && !defined(_MSC_VER)
        b.y = bf2x87::store(getHeightInWorldCoords(innerLow, clamped)); // ELF 0838A7C9
#else
        b.y = static_cast<float>(getHeightInWorldCoords(innerLow, clamped));
#endif
        b.z = clamped;
        outer.push_back(a);
        inner.push_back(b);
    }
    for (float z = lo; z <= hi; z = z + 1.0f)                   // east: x = hi
    {
        a.x = hi;
#if DEDICATED && !defined(_MSC_VER)
        a.y = bf2x87::store(getHeightInWorldCoords(hi, z)); // ELF 0838A90B
#else
        a.y = static_cast<float>(getHeightInWorldCoords(hi, z));
#endif
        a.z = z;
        const float clamped = clampBoundary(z);
        b.x = innerHigh;
#if DEDICATED && !defined(_MSC_VER)
        b.y = bf2x87::store(getHeightInWorldCoords(innerHigh, clamped)); // ELF 0838A944
#else
        b.y = static_cast<float>(getHeightInWorldCoords(innerHigh, clamped));
#endif
        b.z = clamped;
        outer.push_back(a);
        inner.push_back(b);
    }
    for (float x = lo; x <= hi; x = x + 1.0f)                   // z = hi
    {
        a.x = x;
#if DEDICATED && !defined(_MSC_VER)
        a.y = bf2x87::store(getHeightInWorldCoords(x, hi)); // ELF 0838AA8B
#else
        a.y = static_cast<float>(getHeightInWorldCoords(x, hi));
#endif
        a.z = hi;
        const float clamped = clampBoundary(x);
        b.x = clamped;
#if DEDICATED && !defined(_MSC_VER)
        b.y = bf2x87::store(getHeightInWorldCoords(clamped, innerHigh)); // ELF 0838AAC6
#else
        b.y = static_cast<float>(getHeightInWorldCoords(clamped, innerHigh));
#endif
        b.z = innerHigh;
        outer.push_back(a);
        inner.push_back(b);
    }
    for (float x = lo; x <= hi; x = x + 1.0f)                   // z = lo
    {
        a.x = x;
#if DEDICATED && !defined(_MSC_VER)
        a.y = bf2x87::store(getHeightInWorldCoords(x, lo)); // ELF 0838AC18
#else
        a.y = static_cast<float>(getHeightInWorldCoords(x, lo));
#endif
        a.z = lo;
        const float clamped = clampBoundary(x);
        b.x = clamped;
#if DEDICATED && !defined(_MSC_VER)
        b.y = bf2x87::store(getHeightInWorldCoords(clamped, innerLow)); // ELF 0838AC57
#else
        b.y = static_cast<float>(getHeightInWorldCoords(clamped, innerLow));
#endif
        b.z = innerLow;
        outer.push_back(a);
        inner.push_back(b);
    }

    for (unsigned int i = 0; i < outer.size(); ++i)
    {
        const Vec3& from = outer[i];
        const Vec3& to = inner[i];
#if DEDICATED && !defined(_MSC_VER)
        using namespace bf2x87;
        // ELF 0838AD2D..0838AF77: length remains live for the direction;
        // the loop limit reloads a binary64 copy, and t is stored across the setter.
        const Real dx=sub(wide(to.x),wide(from.x)),dy=sub(wide(to.y),wide(from.y)),dz=sub(wide(to.z),wide(from.z));
        const Real length=brushRoot(add(mul(dz,dz),add(mul(dy,dy),mul(dx,dx))));
        const float dirX=store(div(sub(wide(from.x),wide(to.x)),length));
        const float dirY=store(div(sub(wide(from.y),wide(to.y)),length));
        const float dirZ=store(div(sub(wide(from.z),wide(to.z)),length));
        const double savedLength=storeDouble(length);
        for (Real t=wide(0.01f);greater(sub(wide(savedLength),wide(0.01)),t);) {
            const Real px=sub(wide(from.x),mul(wide(dirX),t));
            const Real py=sub(wide(from.y),mul(wide(dirY),t));
            const Real pz=sub(wide(from.z),mul(wide(dirZ),t));
            Real offset;
            if (falloff==0.0f) {
#if defined(BF2X87_SOFT_EXTENDED)
                const Real low=-wide(amplitude);
#else
                volatile Real low=-wide(amplitude);
#endif
                const Real span=sub(wide(amplitude),low);
                const float draw=static_cast<float>(((Rand.getRaw()>>7)|1u)+1u);
                offset=add(mul(span,mul(wide(draw),wide(0x1p-24f))),low);
            } else {
                const Real ratio=div(sub(bf2x87::abs(sub(wide(from.y),wide(to.y))),wide(falloff)),wide(falloff));
                offset=less(ratio,wide(1))?ratio:wide(1);
            }
            const float savedT=store(t);
            _setHeight(store(px),store(pz),store(add(offset,py)));
            t=add(wide(savedT),wide(0.01f));
        }
#else
        const float dx = to.x - from.x;
        const float dy = to.y - from.y;
        const float dz = to.z - from.z;
        const float length = sqrtf(dx * dx + dy * dy + dz * dz);
        const float dirX = (from.x - to.x) / length;
        const float dirY = (from.y - to.y) / length;
        const float dirZ = (from.z - to.z) / length;

        for (float t = 0.01f; t < length - 0.01; t = t + 0.01f)
        {
            const float px = from.x - dirX * t;
            const float py = from.y - dirY * t;
            const float pz = from.z - dirZ * t;
            float offset;
            if (falloff == 0.0f)
            {
                offset = randomRange(Rand, -amplitude, amplitude);
            }
            else
            {
                offset = (fabsf(from.y - to.y) - falloff) / falloff;
                if (!(offset < 1.0f))
                    offset = 1.0f;
            }
            _setHeight(px, pz, offset + py);
        }
#endif
    }
}

// import and save

// ; Fill every surrounding tile from one square 8-bit
// .raw covering the 3 x 3 layout: side = 3 * tileSize - 2 (tiles share their border rows), the
// tile size taken from the first surrounding sector found in (z, x) order. The file must exist
// (line 300) and be exactly side^2 bytes (line 323); both are fatal, the answer false. Tile
// (sx, sz) reads rows (half + sz) * (size - 1) .. + size and columns (half + sx) * (size - 1) ..
// + size, one byte per sample, straight into its grid - the tile's depth is not consulted (the
// stock secondaries are 8-bit). No event, no modified flag.
bool HeightmapClusterEditable::importSurroundingRawHeightMap(std::string fileName)
{
    io::File file;
    file.open(fileName, (io::IFileSystem::FileMode)2, (io::IFileSystem::FileAccess)0, 0);
    if (!file.isOpen())
    {
        Debug(DEBUGTYPE_6, "Physics/HeightmapClusterEditable.cpp", 300, __FUNCTION__)
            << "TBM: File not found!";
        return false;
    }

    const int half = m_clusterSize / 2;
    IHeightmap* first = 0;
    for (int z = -(m_clusterSize / 2); z <= half && !first; ++z)
        for (int x = -half; x <= half && !first; ++x)
            if (x || z)
                first = getHeightmapInSector(x, z);

    int size;
    first->getSize(size, size);
    const int side = 3 * size - 2;
    const int expected = side * side;
    const unsigned int fileSize = static_cast<unsigned int>(file.getSize());
    if (fileSize != static_cast<unsigned int>(expected))
    {
        Debug(DEBUGTYPE_6, "Physics/HeightmapClusterEditable.cpp", 323, __FUNCTION__)
            << "TBM: file dont have the right size!, file size: " << fileSize
            << " : expected size: " << expected << " (" << side << "*" << side << ")";
        return false;
    }

    unsigned char* raw = new unsigned char[fileSize];
    file.read(raw, fileSize);

    for (int z = -half; z <= half; ++z)
    {
        for (int x = -half; x <= half; ++x)
        {
            if (!x && !z)
                continue;
            Heightmap* tile = static_cast<Heightmap*>(getHeightmapInSector(x, z));
            const int columnBase = (size - 1) * (half + x);
            const int rowBase = (half + z) * (size - 1);
            for (int row = 0; row < size; ++row)
            {
                const unsigned char* source = raw + columnBase + side * (row + rowBase);
                for (int column = 0; column < size; ++column)
                    static_cast<unsigned char*>(tile->m_heightData)[column + size * row] = source[column];
            }
        }
    }

    file.close();
    delete[] raw;
    return true;
}

// ; Write Heightdata.con and every tile's data.
//   `path` is the level path the .con will name ("Levels/<name>", a '/' appended unless it ends
//   in '/' or '\'); the files go under the setting Editor_LevelSavePath (+ '/').
//   The script - exactly the stock layout, including dice's "HeighmapCluster" spelling and the
//   blank lines - is built in an ostringstream: cluster size (getUsedGridSize), tile size, the
//   primary block (its .raw and .mat saved as it goes), then "rem --- secondary ---" and one block
//   per populated sector row by row (z, then x), each tile saved as HeightmapSecondary_<L|R><n>
//   <U|D><n>.raw (the digit is '0' + |coordinate|, one character), then the sea level. The .con
//   is opened for writing and the answer is whether the whole text went out.
bool HeightmapClusterEditable::save(const std::string& path)
{
    std::string levelPath(path);
    if (levelPath.length() != 0)
    {
        const char last = levelPath[levelPath.length() - 1];
        if (last != '/' && last != '\\')
            levelPath.append(std::string("/"));
    }
    std::string conName(levelPath);
    conName.append(std::string("Heightdata.con"));

    std::string saveRoot(settings->stringGet(std::string("Editor_LevelSavePath"), std::string(" ERROR ")));
    saveRoot.append("/");

    std::ostringstream out;
    out << "heightmapcluster.create HeighmapCluster" << std::endl;
    out << "heightmapcluster.setClusterSize " << getUsedGridSize() << std::endl;
    // ELF 083874D7: CVTTSS2SI, including the invalid-conversion result.
#if DEDICATED && !defined(_MSC_VER)
    out << "heightmapcluster.setHeightmapSize " << bf2x87::toIntTruncate(m_heightmapSize) << std::endl;
#else
    out << "heightmapcluster.setHeightmapSize " << static_cast<int>(m_heightmapSize) << std::endl;
#endif
    out << std::endl;

    int sizeX, sizeZ;
    m_primaryHeightmap->getSize(sizeX, sizeZ);
    out << "rem --- primary ---" << std::endl;
    out << "heightmapcluster.addHeightmap Heightmap 0 0" << std::endl;
    out << "heightmap.setSize " << sizeX << " " << sizeZ << std::endl;
    const Vec3& primaryScale = getPrimaryScale();
    out << "heightmap.setScale " << primaryScale.x << '/' << primaryScale.y << '/' << primaryScale.z
        << std::endl;
    out << "heightmap.setBitResolution " << m_primaryHeightmap->getBitResolution() << std::endl;
    out << "heightmap.setModified 1" << std::endl;
    std::string fileName = levelPath + "HeightmapPrimary.raw";
    out << "heightmap.loadHeightData " << fileName << std::endl;
    m_primaryHeightmap->saveHeightData(saveRoot + fileName);
    out << "heightmap.setMaterialScale " << m_primaryHeightmap->getMaterialScale() << std::endl;
    fileName.assign(levelPath + std::string("HeightmapPrimary.mat"));
    out << "heightmap.loadMaterialData " << fileName << std::endl;
    m_primaryHeightmap->saveMaterialData(saveRoot + fileName);

    const int used = getUsedGridSize() / 2;
    if (used > 0)
        out << std::endl << "rem --- secondary ---";
    for (int sectorZ = -used; sectorZ <= used; ++sectorZ)
    {
        out << std::endl;
        for (int sectorX = -used; sectorX <= used; ++sectorX)
        {
            if ((sectorX == 0 && sectorZ == 0) || !getHeightmapInSector(sectorX, sectorZ))
                continue;

            std::string name = levelPath + std::string("HeightmapSecondary_");
            char digit[2] = { static_cast<char>((sectorX < 0 ? -sectorX : sectorX) + '0'), 0 };
            if (sectorX < 0)
                name.append(std::string("L") + std::string(digit));
            else if (sectorX > 0)
                name.append(std::string("R") + std::string(digit));
            digit[0] = static_cast<char>((sectorZ < 0 ? -sectorZ : sectorZ) + '0');
            if (sectorZ < 0)
                name.append(std::string("U") + std::string(digit));
            else if (sectorZ > 0)
                name.append(std::string("D") + std::string(digit));

            IHeightmap* tile = getHeightmapInSector(sectorX, sectorZ);
            int tileX, tileZ;
            tile->getSize(tileX, tileZ);
            const bool modified = tile->getModified();
            out << "heightmapcluster.addHeightmap Heightmap " << sectorX << " " << sectorZ << std::endl;
            out << "heightmap.setSize " << tileX << " " << tileZ << std::endl;
            const Vec3& secondaryScale = getSecondaryScale();
            out << "heightmap.setScale " << secondaryScale.x << '/' << secondaryScale.y << '/'
                << secondaryScale.z << std::endl;
            out << "heightmap.setBitResolution "
                << getHeightmapInSector(sectorX, sectorZ)->getBitResolution() << std::endl;
            out << "heightmap.setModified " << modified << std::endl;
            out << "heightmap.loadHeightData " << name << std::string(".raw") << std::endl;
            tile->saveHeightData(saveRoot + name + std::string(".raw"));
        }
    }
    out << std::endl << "heightmapcluster.setSeaWaterLevel " << getSeaWaterLevel() << std::endl;

    io::IStream* stream = io::fileManager->open(saveRoot + conName, (io::IFileSystem::FileMode)0,
                                                (io::IFileSystem::FileAccess)2, 0);
    const std::string text = out.str();
    const bool complete = stream->write(text.c_str(), static_cast<unsigned int>(text.length()))
                          == out.str().length();
    stream->release();
    return complete;
}

} // namespace world
} // namespace hfe
} // namespace dice
