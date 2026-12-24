// [CHOSEN, not recovered] See EnhancedGrass.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedGrass.h"
#include "EnhancedGrassShapes.h"
#include "EnhancedGrassTufts.h"
#include "EnhancedShaderRedirect.h"
#include "MeshTemplate.h"
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../Physics/HeightmapCluster.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Texture.h"
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace dice { namespace hfe {

namespace dx9rend
{
    void* vertexBufferLock(void* wrapper, unsigned int offsetVerts, unsigned int countVerts, unsigned int flags);        // BufferManager.cpp, as UndergrowthSystemRender.cpp declares them
    bool vertexBufferUnlock(void* wrapper);
    void* indexBufferLock(void* wrapper, unsigned int offsetIndices, unsigned int countIndices, unsigned int flags);
    bool indexBufferUnlock(void* wrapper);
}

namespace geom {

void undergrowthMapColor(const unsigned char* bits, unsigned int width, unsigned int height, const float uv[2], unsigned int* out);     // UndergrowthSystemRender.cpp

namespace {

struct Mode { bool shape, blend, tufts; };
Mode g_mode = { false, false, false };         // what the cells of now are built with
std::unordered_map<const UndergrowthVertex*, grassshape::Shape> g_shapes;      // one for each type of the level, by the address of its mesh

Mode wanted()
{
    const ::bf2gfx11::enhanced::Switches& s = ::bf2gfx11::enhanced::get();
    Mode m;
    m.shape = s.grassShape.load(std::memory_order_relaxed) != 0;
    m.blend = s.grassBlend.load(std::memory_order_relaxed) > 0.0f;
    m.tufts = s.grassTufts.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2020;      // 0 with D3D9. Older shaders do not know the byte with the side (swayIndex)
    return m;
}

const grassshape::Shape& shapeOf(const UndergrowthType& type)
{
    const UndergrowthVertex* const key = type.vertices.data();
    const std::unordered_map<const UndergrowthVertex*, grassshape::Shape>::const_iterator known = g_shapes.find(key);
    if (known != g_shapes.end()) return known->second;
    grassshape::Shape& shape = g_shapes[key];
    if (key)
        grassshape::makeShape(&key->position.x, sizeof(UndergrowthVertex), static_cast<unsigned int>(type.vertices.size()), type.indices.data(), static_cast<unsigned int>(type.indices.size()), type.skew, shape);
    return shape;
}

std::unordered_map<const UndergrowthVertex*, grasstufts::Tufts> g_tufts;       // as g_shapes; made for the buffer size in g_tuftsFor
unsigned int g_tuftsFor[2] = { 0u, 0u };

const grassshape::Scatter& scatter()
{
    static grassshape::Scatter s;
    static bool made = false;
    if (!made) { grassshape::makeScatter(s); made = true; }
    return s;
}

// Rows of planted crops stay rows: a plant (cards through its middle) that the level sets on the net with hardly any variation.
bool planted(const UndergrowthType& type, const grassshape::Shape& shape) { return type.variation >= 0.0f && type.variation <= 0.15f && (shape.crossing || shape.variants.empty()); }

grasstufts::Tufts tuftsOf(const UndergrowthType& type, float cellSize, unsigned int level)
{
    grasstufts::Tufts tufts;
    const grassshape::Shape& shape = shapeOf(type);
    if (type.density == 0.0f || shape.variants.empty() || planted(type, shape)) return tufts;
    std::vector<grasstufts::Source> mesh;
    mesh.reserve(type.vertices.size());
    for (const UndergrowthVertex& v : type.vertices)
    {
        const grasstufts::Source s = { v.position.x, v.position.y, v.position.z, static_cast<float>(v.texCoord[0]), static_cast<float>(v.texCoord[1]), v.sway, static_cast<float>(v.colorScale) };
        mesh.push_back(s);
    }
    grasstufts::makeTufts(mesh, type.indices, shape.crossing, static_cast<unsigned int>(static_cast<int>(std::sqrt(type.density) * cellSize)), level, tufts);
    return tufts;
}

// Vertices and indices of a cell that is full of one material, with tufts of this detail.
void tuftsNeed(const UndergrowthMaterial& material, float cellSize, unsigned int level, unsigned int need[2])
{
    need[0] = need[1] = 0u;
    for (const UndergrowthType& type : material.types)
    {
        const grasstufts::Tufts tufts = tuftsOf(type, cellSize, level);
        const unsigned int side = tufts.variants.empty() ? static_cast<unsigned int>(static_cast<int>(std::sqrt(type.density) * cellSize)) : tufts.lattice;
        need[0] += side * side * (tufts.variants.empty() ? static_cast<unsigned int>(type.vertices.size()) : tufts.vertexCount());
        need[1] += side * side * (tufts.variants.empty() ? static_cast<unsigned int>(type.indices.size()) : tufts.indexCount());
    }
}

const unsigned int kTuftVertices = 40000u;      // for one cell: 16-bit indices end at 65536, and every cell buffer gets the size of the fullest one

// The finest detail that fits into the buffers; kDetails = none.
unsigned int tuftsLevel(const UndergrowthMaterial& material, float cellSize, unsigned int vertices, unsigned int indices, unsigned int need[2])
{
    for (unsigned int level = 0; level < grasstufts::kDetails; ++level)
    {
        tuftsNeed(material, cellSize, level, need);
        if (need[0] <= vertices && need[1] <= indices) return level;
    }
    return grasstufts::kDetails;
}

// All tufts of the level, once. A level that was loaded without the switch has small buffers: then coarser tufts, or the shapes of grassShape when even those do not fit.
void prepareTufts(const std::vector<UndergrowthMaterial>& materials, float cellSize, unsigned int vertices, unsigned int indices)
{
    vertices = (std::min)(vertices, 65536u);
    if (g_tuftsFor[0] == vertices && g_tuftsFor[1] == indices) return;
    g_tuftsFor[0] = vertices; g_tuftsFor[1] = indices;
    g_tufts.clear();
    for (const UndergrowthMaterial& material : materials)
    {
        unsigned int need[2];
        const unsigned int level = tuftsLevel(material, cellSize, vertices, indices, need);
        if (level == grasstufts::kDetails) continue;
        for (const UndergrowthType& type : material.types)
            if (!type.vertices.empty()) g_tufts[type.vertices.data()] = tuftsOf(type, cellSize, level);
    }
}

short packed(float metres) { return static_cast<short>(metres * 131.068f); }       // 32767 / 250, the scale of the cell buffers

short between(short a, short b, float t) { return static_cast<short>(std::floor(static_cast<float>(a) + t * (static_cast<float>(b) - static_cast<float>(a)) + 0.5f)); }

world::IHeightmapCluster* heightmaps()
{
    return static_cast<world::IHeightmapCluster*>(static_cast<void*>(::dice::hfe::classManager->getSingleton(::renddx9abi::HostString("HeightmapCluster"))));
}

} // namespace

bool enhancedGrassChanged()
{
    const Mode now = wanted();
    if (now.shape == g_mode.shape && now.blend == g_mode.blend && now.tufts == g_mode.tufts) return false;
    g_mode = now;
    return true;
}

bool enhancedGrassScatters() { return g_mode.shape || g_mode.tufts; }

void enhancedGrassForget() { g_shapes.clear(); g_tufts.clear(); g_tuftsFor[0] = g_tuftsFor[1] = 0u; }

// what = 0: vertices, 1: indices that a cell needs with grassTufts. 0 when the switch is off.
static unsigned int tuftCapacity(const std::vector<UndergrowthMaterial>& materials, float cellSize, int what)
{
    unsigned int most = 0;
    if (!wanted().tufts) return most;
    for (const UndergrowthMaterial& material : materials)
    {
        unsigned int need[2];
        if (tuftsLevel(material, cellSize, kTuftVertices, 0xFFFFFFFFu, need) != grasstufts::kDetails) most = (std::max)(most, need[what]);
    }
    return most;
}

unsigned int enhancedGrassCapacity(const std::vector<UndergrowthMaterial>& materials, float cellSize, unsigned int stock, bool indices)
{
    unsigned int most = stock;
    for (const UndergrowthMaterial& material : materials)
    {
        unsigned int sum = 0;
        for (const UndergrowthType& type : material.types)
        {
            const grassshape::Shape& shape = shapeOf(type);
            const bool own = shape.variants.empty();
            const std::size_t each = indices ? (own ? type.indices.size() : shape.variants[0].indices.size()) : (own ? type.vertices.size() : shape.variants[0].vertices.size());
            sum += static_cast<unsigned int>(each) * static_cast<unsigned int>(static_cast<int>(type.density * cellSize * cellSize));
        }
        most = (std::max)(most, sum + sum / 10u);
    }
    return (std::max)(most, tuftCapacity(materials, cellSize, indices ? 1 : 0));
}

unsigned char enhancedGrassHeightByte(const UndergrowthType& type, float above, unsigned char heightByte)
{
    if (!g_mode.blend) return heightByte;
    if (shapeOf(type).variants.empty()) return 255;
    return static_cast<unsigned char>((std::min)((std::max)(above * 85.0f, 0.0f), 254.0f));
}

void UndergrowthSystem::restartPatches()
{
    for (unsigned int i = 0; i < m_patchCount; ++i)
    {
        UndergrowthPatch& p = m_patches[i];
        p.built = 0;
        p.primitiveCount = 0;
        p.buildMaterial = p.buildType = p.buildRow = p.buildColumn = 0;
        p.vertexCount = p.indexCount = 0;
    }
}

// The same work as buildPatch: which materials, how many tufts, slope, size, tilt with the ground, sway. Other places, other numbers from the dice, and one of eight shapes for each tuft.
// The dice depend only on the cell and the tuft, so grass looks the same each time one comes back to it.
void UndergrowthSystem::buildPatchScattered(UndergrowthCell* cell)
{
    UndergrowthPatch* const patch = cell->patch;
    if (cell->noDetail) return;
    world::IHeightmapCluster* const cluster = heightmaps();
    const unsigned int index = static_cast<unsigned int>(cell - m_cells), cellColumn = index % m_cellsPerSide, cellRow = index / m_cellsPerSide;
    const float halfSpan = static_cast<float>(m_cellsPerSide >> 1) * m_cellSize;
    const float originX = static_cast<float>(cellColumn) * m_cellSize - halfSpan, originZ = static_cast<float>(cellRow) * m_cellSize - halfSpan;

    unsigned char* vertexWrite = static_cast<unsigned char*>(dx9rend::vertexBufferLock(patch->vertexBuffer, 0, m_patchVertexCount, 0));
    unsigned short* indexWrite = static_cast<unsigned short*>(dx9rend::indexBufferLock(patch->indexBuffer, 0, m_patchIndexCount, 0));
    if (!vertexWrite || !indexWrite)
    {
        dx9rend::vertexBufferUnlock(patch->vertexBuffer);
        dx9rend::indexBufferUnlock(patch->indexBuffer);
        return;
    }
    patch->vertexCount = patch->indexCount = 0;

    MeshBounds bounds;
    std::memset(&bounds, 0, sizeof(bounds));
    bounds.dirty = 1;
    cellBounds(cell, &bounds, false);
    if (bounds.dirty) meshBoundsFinalize(bounds);
    const Vec3 center = bounds.center;

    // quality below High: the colour and the light of the ground go into the vertices
    D3DLOCKED_RECT colorRect = {}, lightRect = {};
    IDirect3DTexture9* const colorTexture = m_simpleShaderEnable ? static_cast<IDirect3DTexture9*>(cell->colorMap->baseTexture) : 0;
    IDirect3DTexture9* const lightTexture = m_simpleShaderEnable ? static_cast<IDirect3DTexture9*>(cell->lightMap->baseTexture) : 0;
    const bool colorLocked = colorTexture && SUCCEEDED(colorTexture->LockRect(0, &colorRect, 0, D3DLOCK_READONLY));
    const bool lightLocked = lightTexture && SUCCEEDED(lightTexture->LockRect(0, &lightRect, 0, D3DLOCK_READONLY));
    const unsigned int stride = m_simpleShaderEnable ? 24u : 16u;
    const grassshape::Scatter& places = scatter();
    if (g_mode.tufts) prepareTufts(m_materials, m_cellSize, m_patchVertexCount, m_patchIndexCount);

    for (unsigned int m = 0; m < m_materials.size(); ++m)
    {
        const UndergrowthMaterial& material = m_materials[m];
        if (cell->typeFractions[material.id] == 0.0f) continue;
        for (unsigned int t = 0; t < material.types.size(); ++t)
        {
            const UndergrowthType& type = material.types[t];
            if (type.vertices.empty() || type.density == 0.0f) continue;
            const float root = std::sqrt(type.density);
            const std::unordered_map<const UndergrowthVertex*, grasstufts::Tufts>::const_iterator found = g_mode.tufts ? g_tufts.find(type.vertices.data()) : g_tufts.end();
            const grasstufts::Tufts* const tufts = found != g_tufts.end() && !found->second.variants.empty() ? &found->second : 0;       // grassTufts, or 0
            const unsigned int lattice = tufts ? tufts->lattice : static_cast<unsigned int>(static_cast<int>(root * m_cellSize));      // the same number of tufts as in the original
            const float jitter = type.variation / root, spacing = lattice ? m_cellSize / static_cast<float>(lattice) : 0.0f;
            const grassshape::Shape& shape = shapeOf(type);
            const bool inRows = planted(type, shape);
            const unsigned int shift = grassshape::hash(static_cast<unsigned int>(material.id), t, 11u, 13u);      // another part of the scatter for each type, so that two types do not stand on one spot

            for (unsigned int slot = 0; slot < lattice * lattice; ++slot)
            {
                const unsigned int row = slot / lattice, column = slot % lattice;
                const unsigned int dice = grassshape::hash(index, m * 64u + t, slot, 17u), dice2 = grassshape::mix(dice + 0x51ED270Bu);
                const float diceX = static_cast<float>(dice2 & 0xFFFFu) / 65536.0f, diceZ = static_cast<float>(dice2 >> 16) / 65536.0f;       // 0..1
                float x, z;
                if (type.variation < 0.0f)
                {
                    x = originX + diceX * m_cellSize;
                    z = originZ + diceZ * m_cellSize;
                }
                else
                {
                    float wander = 0.0f;        // metres to each side
                    if (inRows)
                    {
                        x = originX + static_cast<float>(column) * spacing;
                        z = originZ + static_cast<float>(row) * spacing;
                        wander = jitter;
                    }
                    else
                    {
                        const unsigned int tileColumn = (cellColumn * lattice + column + shift) & (grassshape::kTile - 1u), tileRow = (cellRow * lattice + row + (shift >> 8)) & (grassshape::kTile - 1u);
                        const unsigned int place = tileRow * grassshape::kTile + tileColumn;
                        x = originX + (static_cast<float>(column) + places.x[place]) * spacing;
                        z = originZ + (static_cast<float>(row) + places.z[place]) * spacing;
                        wander = (std::max)(jitter - 0.5f / root, 0.0f);        // a level that asks for more disorder than the scatter has gets it
                    }
                    x += (2.0f * diceX - 1.0f) * wander;
                    z += (2.0f * diceZ - 1.0f) * wander;
                    if (x > bounds.max.x) x -= m_cellSize; else if (x < bounds.min.x) x += m_cellSize;
                    if (z > bounds.max.z) z -= m_cellSize; else if (z < bounds.min.z) z += m_cellSize;
                    if (tufts) grasstufts::clump(x, z);
                }

                int texelColumn, texelRow;
                float fracX, fracZ;
                worldToDensityCell(x, z, &texelColumn, &texelRow, &fracX, &fracZ);
                if (texelColumn < 0 || texelColumn >= m_densityWidth || texelRow < 0 || texelRow >= m_densityHeight || m_densityMap[texelRow * m_densityWidth + texelColumn] != material.id) continue;

                const grasstufts::Mesh* const tuft = tufts ? &tufts->variants[(dice >> 4) & (grasstufts::kVariants - 1u)] : 0;
                const grassshape::Mesh* const mesh = tuft || shape.variants.empty() ? 0 : &shape.variants[(dice >> 5) & (grassshape::kVariants - 1u)];
                const unsigned int vertexCount = static_cast<unsigned int>(tuft ? tuft->vertices.size() : mesh ? mesh->vertices.size() : type.vertices.size());
                const unsigned int indexCount = static_cast<unsigned int>(tuft ? tuft->indices.size() : mesh ? mesh->indices.size() : type.indices.size());
                if (patch->vertexCount + vertexCount > (std::min)(m_patchVertexCount, 65536u) || patch->indexCount + indexCount > m_patchIndexCount) continue;

                Vec3 up;
                up.x = up.y = up.z = 0.0f;
                cluster->getNormalInWorldCoords(x, z, up);
                if (up.y < type.slopeRange.x || up.y > type.slopeRange.y) continue;
                const float ground = cluster->getHeightInWorldCoords(x, z);
                const float size = (type.randomSizeScale.y - type.randomSizeScale.x) * (static_cast<float>((dice >> 16) & 0xFFu) / 256.0f) + type.randomSizeScale.x;

                // turned round the vertical, then set on the slope, as the original does
                const float angle = static_cast<float>((dice >> 8) & 0xFFu) * (6.2831853f / 256.0f);
                const float ax = std::sin(angle), az = std::cos(angle);
                const float rx = az * up.y, ry = ax * up.z - az * up.x, rz = -ax * up.y;                                  // right = up x ahead
                const float fx = ry * up.z - rz * up.y, fy = rz * up.x - rx * up.z, fz = rx * up.y - ry * up.x;       // ahead = right x up
                const unsigned char swayIndex = static_cast<unsigned char>((dice >> 24) & 0xFu);
                const unsigned char height = static_cast<unsigned char>(static_cast<long long>(size * type.size.y * 85.0f));

                for (unsigned int k = 0; k < vertexCount; ++k)
                {
                    const UndergrowthVertex& v = type.vertices[tuft ? 0 : mesh ? mesh->vertices[k].source : k];
                    const grasstufts::Vertex* const blade = tuft ? &tuft->vertices[k] : 0;
                    const float lx = size * (blade ? blade->x : mesh ? mesh->vertices[k].x : v.position.x), ly = size * (blade ? blade->y : v.position.y), lz = size * (blade ? blade->z : mesh ? mesh->vertices[k].z : v.position.z);
                    const bool straight = tuft && type.skew;        // Skew: upright also on a slope
                    const float ux = straight ? 0.0f : up.x, uy = straight ? 1.0f : up.y, uz = straight ? 0.0f : up.z;
                    const float px = lx * rx + ly * ux + lz * fx + x - center.x, py = lx * ry + ly * uy + lz * fy, pz = lx * rz + ly * uz + lz * fz + z - center.z;
                    UndergrowthPatchVertexSimple out;
                    out.base.position[0] = packed(px);
                    out.base.position[1] = packed(py);
                    out.base.position[2] = packed(pz);
                    out.base.position[3] = packed(ground - center.y);
                    const short texCoord[2] = { blade ? static_cast<short>(blade->u) : mesh ? between(type.vertices[mesh->vertices[k].texture].texCoord[0], type.vertices[mesh->vertices[k].textureEnd].texCoord[0], mesh->vertices[k].along) : v.texCoord[0],
                                                blade ? static_cast<short>(blade->v) : v.texCoord[1] };
                    std::memcpy(&out.base.texCoord, texCoord, sizeof(texCoord));
                    out.base.swayIndex = swayIndex;
                    if (blade)
                    {
                        // which side of the tuft this is, turned with the tuft: `angle` takes away from it
                        const unsigned int turned = (blade->side - 1u + 15u - (((dice >> 8) & 0xFFu) * 15u + 128u) / 256u) % 15u;
                        out.base.swayIndex = static_cast<unsigned char>(swayIndex | ((1u + turned) << 4));
                    }
                    out.base.swayAmount = static_cast<unsigned char>(static_cast<long long>(static_cast<float>(height) * (blade ? blade->sway : v.sway)));
                    out.base.heightByte = enhancedGrassHeightByte(type, ly, height);
                    out.base.colorScale = blade ? static_cast<unsigned char>(blade->color + 0.5f) : v.colorScale;
                    out.colorSample = out.lightSample = 0xFFFFFFFFu;
                    const float uv[2] = { (px + center.x) * cell->texScaleU + cell->texOffsetU, (pz + center.z) * cell->texScaleV + cell->texOffsetV };
                    if (colorLocked) undergrowthMapColor(static_cast<const unsigned char*>(colorRect.pBits), dx9rend::textureDims(cell->colorMap)[0], dx9rend::textureDims(cell->colorMap)[1], uv, &out.colorSample);
                    if (lightLocked) undergrowthMapColor(static_cast<const unsigned char*>(lightRect.pBits), dx9rend::textureDims(cell->lightMap)[0], dx9rend::textureDims(cell->lightMap)[1], uv, &out.lightSample);
                    std::memcpy(vertexWrite + k * stride, &out, stride);
                }
                if (!tuft && type.skew && vertexCount >= 8u)
                {
                    // the upper corners stand straight above the lower ones, also on a slope (Skew in Undergrowth.cfg)
                    static const unsigned int kPairs[4][2] = { { 2, 1 }, { 3, 0 }, { 6, 5 }, { 7, 4 } };
                    const int lift = static_cast<int>(size * type.size.y * 131.068f);
                    for (const unsigned int (&pair)[2] : kPairs)
                    {
                        short p[3];
                        std::memcpy(p, vertexWrite + pair[1] * stride, sizeof(p));
                        p[1] = static_cast<short>(p[1] + lift);
                        std::memcpy(vertexWrite + pair[0] * stride, p, sizeof(p));
                    }
                }
                const unsigned short* const from = tuft ? tuft->indices.data() : mesh ? mesh->indices.data() : type.indices.data();
                for (unsigned int k = 0; k < indexCount; ++k) indexWrite[k] = static_cast<unsigned short>(patch->vertexCount + from[k]);
                vertexWrite += vertexCount * stride;
                indexWrite += indexCount;
                patch->vertexCount += vertexCount;
                patch->indexCount += indexCount;
            }
        }
    }

    patch->primitiveCount = patch->indexCount / 3u;
    patch->buildMaterial = 0;
    patch->built = 1;
    dx9rend::vertexBufferUnlock(patch->vertexBuffer);
    dx9rend::indexBufferUnlock(patch->indexBuffer);
    if (colorLocked) colorTexture->UnlockRect(0);
    if (lightLocked) lightTexture->UnlockRect(0);
}

} } }
#endif
