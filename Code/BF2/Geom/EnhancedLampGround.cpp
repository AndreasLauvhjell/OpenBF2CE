// [CHOSEN, not recovered] See EnhancedLampGround.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedLampGround.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"             // logf
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"          // classManager
#include "../Physics/HeightmapCluster.h"
#include "../RendDX9/RendDX9Base.h"
#include <algorithm>
#include <cmath>

namespace dice { namespace hfe {

namespace dx9rend {                                // BufferManager.cpp, as Terrain.cpp and EnhancedStillMeshes.h declare them
int   bufferManagerSwapPool(int value);
void* bufferManagerCreateVertexBuffer(unsigned int count, unsigned int stride, unsigned int usage, const char* name);
void* vertexBufferLock(void* wrapper, unsigned int offsetVerts, unsigned int countVerts, unsigned int flags);
bool  vertexBufferUnlock(void* wrapper);
void  vertexBufferRelease(void* wrapper);
void  vertexBufferBindStream(void* wrapper, unsigned int stream);
void* bufferManagerCreateIndexBuffer(unsigned int count, unsigned int usage, unsigned int format);
void* indexBufferLock(void* wrapper, unsigned int offsetIndices, unsigned int countIndices, unsigned int flags);
bool  indexBufferUnlock(void* wrapper);
void  indexBufferRelease(void* wrapper);
void  indexBufferBind(void* wrapper);
void  vertexDeclarationBind(void* wrapper);
void  rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);
}

namespace geom {

namespace {

constexpr int   kMostCells = 1024;                 // on a side
constexpr float kFinest = 2.0f;                    // metres: as fine as the height maps of the levels
constexpr int   kRowsPerFrame = 6;                 // about 6000 heights in a frame: ready after three seconds
constexpr float kSink = 0.5f;                      // metres
constexpr int   kRange = 16;                       // squares on a side of one entry of LampGround::ranges
constexpr unsigned int kSmallest = 32, kSizes = 4; // squares on a side of what is drawn: 32, 64, 128, 256

struct Making                                      // game thread only
{
    std::shared_ptr<LampGround>       next;
    std::shared_ptr<const LampGround> ready;
    std::vector<float>                truth;       // the heights as they are
    int                               row = 0;
    bool                              failed = false;
} g_making;

const world::IHeightmapCluster* cluster()
{
    return classManager ? static_cast<world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))) : 0;
}

struct Buffers                                     // draw thread only
{
    std::shared_ptr<const LampGround> of;
    void* vertices = 0;
    void* indices = 0;
    void* declaration = 0;
    unsigned int sizes = 0;                        // how many of the sizes fit into the grid
    unsigned int start[kSizes] = {};
    bool  failed = false;
} g_buffers;

bool fillBuffers(const LampGround& ground)
{
    const unsigned int points = static_cast<unsigned int>(ground.cells) + 1u;
    unsigned int count = 0;
    g_buffers.sizes = 0;
    for (unsigned int size = kSmallest; g_buffers.sizes < kSizes && size < points; size *= 2u)
    {
        g_buffers.start[g_buffers.sizes++] = count;
        count += size * size * 6u;
    }
    if (!g_buffers.sizes) return false;
    // The coordinates of holes are not read. They lie on the position, because the shader takes them from every mesh.
    static const D3DVERTEXELEMENT9 kElements[] = {
        { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        D3DDECL_END() };
    const int pool = dx9rend::bufferManagerSwapPool(D3DPOOL_MANAGED);
    g_buffers.vertices = dx9rend::bufferManagerCreateVertexBuffer(points * points, 3u * sizeof(float), D3DUSAGE_WRITEONLY, "EnhancedLampGround");
    g_buffers.indices = g_buffers.vertices ? dx9rend::bufferManagerCreateIndexBuffer(count, D3DUSAGE_WRITEONLY, D3DFMT_INDEX32) : 0;
    dx9rend::bufferManagerSwapPool(pool);
    if (!g_buffers.indices) return false;
    g_buffers.declaration = dx9rend::vertexDeclarationCreate(kElements);

    float* point = static_cast<float*>(dx9rend::vertexBufferLock(g_buffers.vertices, 0, points * points, 0));
    if (!point) return false;
    for (unsigned int z = 0; z < points; ++z)
        for (unsigned int x = 0; x < points; ++x)
        {
            *point++ = ground.low + ground.step * static_cast<float>(x);
            *point++ = ground.heights[static_cast<std::size_t>(z) * points + x];
            *point++ = ground.low + ground.step * static_cast<float>(z);
        }
    dx9rend::vertexBufferUnlock(g_buffers.vertices);
    unsigned int* index = static_cast<unsigned int*>(dx9rend::indexBufferLock(g_buffers.indices, 0, count, 0));
    if (!index) return false;
    for (unsigned int i = 0; i < g_buffers.sizes; ++i)
        for (unsigned int z = 0; z < kSmallest << i; ++z)
            for (unsigned int x = 0; x < kSmallest << i; ++x)
            {
                const unsigned int a = z * points + x, b = a + points;
                const unsigned int square[6] = { a, b, a + 1u, a + 1u, b, b + 1u };
                for (const unsigned int corner : square) *index++ = corner;
            }
    dx9rend::indexBufferUnlock(g_buffers.indices);
    return true;
}

void freeBuffers()
{
    if (g_buffers.vertices) dx9rend::vertexBufferRelease(g_buffers.vertices);
    if (g_buffers.indices) dx9rend::indexBufferRelease(g_buffers.indices);
    if (g_buffers.declaration) dx9rend::vertexDeclarationRelease(g_buffers.declaration);
    g_buffers.vertices = g_buffers.indices = g_buffers.declaration = 0;
}

} // namespace

void lampGroundForget()
{
    g_making.next.reset();
    g_making.ready.reset();
    g_making.failed = false;
}

std::shared_ptr<const LampGround> lampGroundOfLevel()
{
    if (g_making.ready || g_making.failed) return g_making.ready;
    const world::IHeightmapCluster* const heights = cluster();
    if (!heights) return g_making.ready;
    if (!g_making.next)
    {
        const float wide = static_cast<float>(heights->getHeightmapSize());
        if (!(wide >= kSmallest * kFinest * 2.0f)) { g_making.failed = true; return g_making.ready; }
        g_making.next = std::make_shared<LampGround>();
        LampGround& ground = *g_making.next;
        ground.step = (std::max)(kFinest, wide / static_cast<float>(kMostCells));
        ground.cells = static_cast<int>(wide / ground.step) / kRange * kRange;
        ground.low = -0.5f * ground.step * static_cast<float>(ground.cells);
        const std::size_t points = static_cast<std::size_t>(ground.cells) + 1, ranges = static_cast<std::size_t>(ground.cells / kRange);
        ground.heights.resize(points * points);
        ground.ranges.resize(ranges * ranges * 2);
        for (std::size_t i = 0; i < ground.ranges.size(); i += 2) { ground.ranges[i] = 1e9f; ground.ranges[i + 1] = -1e9f; }
        g_making.truth.resize(points * points);
        g_making.row = 0;
    }
    LampGround& ground = *g_making.next;
    const int points = ground.cells + 1, ranges = ground.cells / kRange;
    // Beyond the last point there is no height: the edge reads a little inside of it.
    const float edge = -ground.low - 0.01f;
    const auto lowest = [&](int row)               // of the row and its neighbours, which are read
    {
        for (int x = 0; x < points; ++x)
        {
            float least = 1e9f;
            for (int j = (std::max)(row - 1, 0); j <= (std::min)(row + 1, points - 1); ++j)
                for (int i = (std::max)(x - 1, 0); i <= (std::min)(x + 1, points - 1); ++i)
                    least = (std::min)(least, g_making.truth[static_cast<std::size_t>(j) * points + i]);
            ground.heights[static_cast<std::size_t>(row) * points + x] = least - kSink;
        }
    };
    for (int n = 0; n < kRowsPerFrame && g_making.row < points; ++n, ++g_making.row)
    {
        const int row = g_making.row;
        const float z = (std::max)(-edge, (std::min)(edge, ground.low + ground.step * static_cast<float>(row)));
        for (int x = 0; x < points; ++x)
        {
            const float height = static_cast<float>(heights->getWorldScaledHeightInWorldCoords((std::max)(-edge, (std::min)(edge, ground.low + ground.step * static_cast<float>(x))), z));
            g_making.truth[static_cast<std::size_t>(row) * points + x] = height;
            for (int j = (std::max)(row - 1, 0) / kRange; j <= (std::min)(row / kRange, ranges - 1); ++j)            // a point on the border counts for both
                for (int i = (std::max)(x - 1, 0) / kRange; i <= (std::min)(x / kRange, ranges - 1); ++i)
                {
                    float* const range = &ground.ranges[(static_cast<std::size_t>(j) * ranges + i) * 2];
                    range[0] = (std::min)(range[0], height);
                    range[1] = (std::max)(range[1], height);
                }
        }
        if (row) lowest(row - 1);
    }
    if (g_making.row < points) return g_making.ready;
    lowest(points - 1);
    ::renddx9abi::logf("[enhanced light] lamp shadows: ground of %d x %d points, %.1f m apart", points, points, ground.step);
    g_making.ready = g_making.next;
    g_making.next.reset();
    std::vector<float>().swap(g_making.truth);
    return g_making.ready;
}

LampGroundPart lampGroundRound(const LampGround& ground, const float* place, float reach)
{
    LampGroundPart part;
    unsigned int size = kSmallest;
    while (size < (kSmallest << (kSizes - 1u)) && static_cast<float>(size - 2u) * ground.step < 2.0f * reach) size *= 2u;
    while (static_cast<int>(size) > ground.cells) size /= 2u;
    if (size < kSmallest) return part;
    const int most = ground.cells - static_cast<int>(size), points = ground.cells + 1, ranges = ground.cells / kRange;
    const float x = (place[0] - ground.low) / ground.step, z = (place[2] - ground.low) / ground.step;
    if (!(x >= 0.0f && z >= 0.0f && x < static_cast<float>(ground.cells) && z < static_cast<float>(ground.cells))) return part;
    const int left = (std::max)(0, (std::min)(most, static_cast<int>(x) - static_cast<int>(size) / 2)), top = (std::max)(0, (std::min)(most, static_cast<int>(z) - static_cast<int>(size) / 2));

    float low = 1e9f, high = -1e9f;                // of the true ground in the light
    for (int j = (std::max)(0, static_cast<int>(z - reach / ground.step)) / kRange; j < ranges && static_cast<float>(j * kRange) <= z + reach / ground.step; ++j)
        for (int i = (std::max)(0, static_cast<int>(x - reach / ground.step)) / kRange; i < ranges && static_cast<float>(i * kRange) <= x + reach / ground.step; ++i)
        {
            const float* const range = &ground.ranges[(static_cast<std::size_t>(j) * ranges + i) * 2];
            low = (std::min)(low, range[0]);
            high = (std::max)(high, range[1]);
        }
    if (high - low <= kSink) return part;          // the grid lies below all that the light can reach
    const float* const corner = &ground.heights[static_cast<std::size_t>(static_cast<int>(z)) * points + static_cast<int>(x)];
    if (place[1] < (std::max)((std::max)(corner[0], corner[1]), (std::max)(corner[points], corner[points + 1]))) return part;       // the light is in the ground: it would light nothing
    part.first = static_cast<unsigned int>(top * points + left);
    part.size = size;
    part.highest = high - kSink;
    return part;
}

bool lampGroundReady(const std::shared_ptr<const LampGround>& ground)
{
    if (g_buffers.of == ground) return !g_buffers.failed;
    lampGroundRelease();
    if (!ground) return false;
    g_buffers.of = ground;
    g_buffers.failed = !fillBuffers(*ground);
    if (g_buffers.failed)
    {
        freeBuffers();
        ::renddx9abi::logf("[enhanced light] lamp shadows: no buffers for the ground, hills stop no light of lamps");
    }
    return !g_buffers.failed;
}

void lampGroundDraw(const LampGround& ground, const LampGroundPart& part)
{
    unsigned int size = 0;
    while (size < g_buffers.sizes && (kSmallest << size) != part.size) ++size;
    if (size == g_buffers.sizes) return;
    const unsigned int points = static_cast<unsigned int>(ground.cells) + 1u;
    dx9rend::vertexBufferBindStream(g_buffers.vertices, 0);
    dx9rend::indexBufferBind(g_buffers.indices);
    dx9rend::vertexDeclarationBind(g_buffers.declaration);
    dx9rend::rendererDrawIndexedPrimitive(part.size * part.size * 2u, D3DPT_TRIANGLELIST, static_cast<int>(part.first), 0u, part.size * points + part.size + 1u, g_buffers.start[size]);
}

void lampGroundRelease()
{
    freeBuffers();
    g_buffers.of.reset();
    g_buffers.failed = false;
}

} } }
#endif
