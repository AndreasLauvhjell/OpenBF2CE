#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// [CHOSEN, not recovered] TerrainLayerDraw.h.

#ifdef BF2_IMAGE_RENDDX9

#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../../RendDX9Abi/BfMemory.h"
#include <string>
#include "TerrainLayerDraw.h"
#include "Terrain.h"
#include "TerrainArithmetic.h"
#include "QuadPatch.h"
#include "../Core/PerfCache.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/EnvMapSystem/EnvMapManager.h"

#include <algorithm>
#include <vector>

namespace dice {
namespace hfe {

namespace dx9rend {
void vertexBufferBindStream(void* wrapper, unsigned int stream);
void indexBufferBind(void* wrapper);
void rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);
} // namespace dx9rend

namespace geom {

namespace {

const int kUnderWaterLayer = 6;     // blended over the others (pass 14)
const int kLayers = 7;
const int kLods = 3;

// The passes of Hi_Terrain that QuadPatch::drawFinal uses.
enum Pass { PassLowDetail = 3, PassDetail = 4, PassMountain = 5, PassEnvMap = 11, PassUnderWater = 14 };

struct IndexRange
{
    unsigned int start, count;
    bool operator<(const IndexRange& other) const { return start < other.start; }
};

// One patch in one layer (or in one detail level of the low detail pass): ranges [first, first + count) of Work::ranges.
struct PatchRanges
{
    QuadPatch*   patch;
    unsigned int first, count;
};

// Kept between frames for its memory only. One per thread: a draw list may be built on a worker.
struct Work
{
    std::vector<PatchRanges>              layer[kLayers];
    std::vector<PatchRanges>              lod[kLods];
    std::vector<IndexRange>               ranges;
    std::vector<IndexRange>               part;       // of the patch and layer in work
    std::vector<const TerrainCullerNode*> near0;      // the nodes with detail level 0 of the patch in work

    void clear()
    {
        for (int i = 0; i < kLayers; ++i)
            layer[i].clear();
        for (int i = 0; i < kLods; ++i)
            lod[i].clear();
        ranges.clear();
    }

    // Moves `part` to `ranges`, neighbours joined, and notes them for the patch.
    void finishPart(QuadPatch* patch, std::vector<PatchRanges>& target)
    {
        if (part.empty())
            return;
        if (!std::is_sorted(part.begin(), part.end()))
            std::sort(part.begin(), part.end());
        PatchRanges entry = { patch, static_cast<unsigned int>(ranges.size()), 0 };
        for (std::size_t i = 0; i < part.size(); ++i)
        {
            if (entry.count && ranges.back().start + ranges.back().count == part[i].start)
                ranges.back().count += part[i].count;
            else
            {
                ranges.push_back(part[i]);
                ++entry.count;
            }
        }
        target.push_back(entry);
        part.clear();
    }
};

inline dx9rend::ShaderParameter* param(void* handle) { return static_cast<dx9rend::ShaderParameter*>(handle); }

inline const TerrainLodRecord& lodRecord(const void* table) { return *static_cast<const TerrainLodRecord*>(table); }

// Sorts the visible nodes into layers and detail levels. False: a detail level the tables do not have.
bool collect(Terrain& t, Work& work)
{
    const std::vector<TerrainCullerNode*>& nodes = *t.m_culler->visiblePatches();
    const std::size_t end = nodes.size();
    for (std::size_t i = 0; i < end; ++i)
        if (nodes[i]->lod < 0 || nodes[i]->lod >= kLods)
            return false;
    std::size_t next = 0;
    for (std::size_t first = 0; first < end; first = next)
    {
        QuadPatch* const patch = nodes[first]->patch;
        bool lodSeen[kLods] = { false, false, false };
        work.near0.clear();
        for (next = first; next < end && nodes[next]->patch == patch; ++next)
        {
            lodSeen[nodes[next]->lod] = true;
            if (nodes[next]->lod == 0)
                work.near0.push_back(nodes[next]);
        }
        if (lodSeen[0])
            for (int layer = 0; layer < kLayers && layer < static_cast<int>(patch->detailLayers.size()); ++layer)
            {
                if (!patch->detailLayers[layer] || layer == t.m_hiddenDetailLayer)
                    continue;
                for (std::size_t i = 0; i < work.near0.size(); ++i)
                {
                    const TerrainLodRecord& record = lodRecord(work.near0[i]->layerLodTables[layer]);
                    const IndexRange range = { static_cast<unsigned int>(record.starts[0][0]), static_cast<unsigned int>(record.counts[0][0]) };
                    if (range.count)
                        work.part.push_back(range);
                }
                work.finishPart(patch, work.layer[layer]);
            }
        for (int lod = 1; lod < kLods; ++lod)
        {
            if (!lodSeen[lod])
                continue;
            for (std::size_t i = first; i < next; ++i)
            {
                const TerrainCullerNode* const node = nodes[i];
                if (node->lod != lod)
                    continue;
                const TerrainLodRecord& record = lodRecord(node->lodTable);
                const IndexRange range = { static_cast<unsigned int>(record.starts[lod][node->crackMask]), static_cast<unsigned int>(record.counts[lod][node->crackMask]) };
                if (range.count)
                    work.part.push_back(range);
            }
            work.finishPart(patch, work.lod[lod]);
        }
        patch->lastDrawnFrame = dx9rend::rendererFrameOrdinal();
    }
    return true;
}

class Drawer
{
public:
    explicit Drawer(Terrain& terrain, const Work& work)
        : t(terrain), m_work(work), m_vertexCount(static_cast<unsigned int>((terrain.m_patchSize + 1) * (terrain.m_patchSize + 1)))
    {
        m_scaleTrans[0] = terrainarith::unpackScale(t.m_primaryWorldScale.x);
        m_scaleTrans[1] = terrainarith::unpackScale(t.m_primaryWorldScale.z);
        param(t.m_hScaleBaseUV)->setFloat(terrainarith::baseUvScale(t.m_patchSize));
    }

    void drawLayer(int layer)
    {
        const std::vector<PatchRanges>& patches = m_work.layer[layer];
        if (patches.empty())
            return;
        if (t.m_currentLod != 0)
            t.setMorphConstants(0);
        beginPass(layer == kUnderWaterLayer ? PassUnderWater : setLayer(layer, *patches.front().patch->detailLayers[layer]));
        for (std::size_t i = 0; i < patches.size(); ++i)
        {
            QuadPatch& patch = *patches[i].patch;
            const QuadPatchDetailLayer& detail = *patch.detailLayers[layer];
            if (layer != kUnderWaterLayer)          // that pass reads no texture
            {
                setTextures(patch);
                param(t.m_hTexLayer[2])->setValue(patch.detailMap[detail.detailIndex / 3], 0);
            }
            setPlace(patch);
            dx9rend::indexBufferBind(detail.indexBuffer);
            const unsigned int primitives = drawRanges(patches[i]);
            terrainRendererStat(628) += patches[i].count;
            terrainRendererStat(632) += primitives;
        }
    }

    void drawLowDetail()
    {
        dx9rend::indexBufferBind(t.m_lodIndexBuffer);
        beginPass(PassLowDetail);                   // also without a patch: what follows the ground finds the states of this pass, as in retail
        for (int lod = 1; lod < kLods; ++lod)
        {
            const std::vector<PatchRanges>& patches = m_work.lod[lod];
            if (!patches.empty() && t.m_currentLod != lod)
                t.setMorphConstants(lod);
            for (std::size_t i = 0; i < patches.size(); ++i)
            {
                setTextures(*patches[i].patch);
                setPlace(*patches[i].patch);
                drawRanges(patches[i]);
            }
        }
    }

private:
    // The values that belong to a layer, and its pass. The layer that was set last (it can be the last one of the frame before) keeps its values, as in retail.
    Pass setLayer(int layer, const QuadPatchDetailLayer& detail)
    {
        const TerrainDetailTexture& record = *t.m_detailTextures[detail.detailIndex];
        void* const envTexture = record.planeMap ? 0 : static_cast<void*>(static_cast<Rend::EnvMapManager*>(terrainEnvMapManager())->m_currentTexture);
        const Pass pass = record.planeMap ? PassMountain : envTexture && record.envMap ? PassEnvMap : PassDetail;
        if (layer == t.m_currentDetailLayer)
            return pass;
        t.m_currentDetailLayer = layer;
        if (pass != PassDetail)
            param(t.m_hTexLayer[6])->setValue(pass == PassMountain ? record.sideTexture : envTexture, 0);
        const float tiling[4] = { record.sideTiling.x, record.sideTiling.y, record.topTiling, record.yOffset };
        param(t.m_hNearTexTiling)->setValue(tiling, 0);
        param(t.m_hTexLayer[3])->setValue(record.texture, 0);
        param(t.m_hComponentSelector)->setValue(&detail.selectorX, 0);
        return pass;
    }

    void beginPass(Pass pass)
    {
        if (t.m_currentPass == pass)
            return;
        dx9rend::effectBeginPass(t.m_effect, static_cast<unsigned int>(pass));
        t.m_currentPass = pass;
    }

    void setTextures(QuadPatch& patch)
    {
        param(t.m_hTexLayer[0])->setValue(patch.colormap, 0);
        param(t.m_hTexLayer[5])->setValue(patch.lowDetailmap, 0);
    }

    void setPlace(QuadPatch& patch)
    {
        m_scaleTrans[2] = patch.worldXf;
        m_scaleTrans[3] = patch.worldZf;
        param(t.m_hScaleTransXZ)->setValue(m_scaleTrans, 0);
        const unsigned int width = static_cast<dx9rend::EngineTexture*>(patch.lightmap)->width;
        if (!m_lightWidthSet || width != m_lightWidth)
        {
            float colorLightTex[2];
            terrainarith::textureScaleOffset(width, colorLightTex);
            param(t.m_hColorLightTex)->setValue(colorLightTex, 0);
            m_lightWidth = width;
            m_lightWidthSet = true;
        }
        dx9rend::vertexBufferBindStream(patch.vertexBuffer, t.m_compactVertices ? 1u : 0u);
    }

    unsigned int drawRanges(const PatchRanges& patch)
    {
        unsigned int primitives = 0;
        for (unsigned int i = patch.first; i < patch.first + patch.count; ++i)
        {
            const IndexRange& range = m_work.ranges[i];
            dx9rend::rendererDrawIndexedPrimitive(range.count / 3, static_cast<unsigned int>(t.m_primitiveType), 0, 0u, m_vertexCount, range.start);
            primitives += range.count / 3;
        }
        terrainStatsAdd(1, patch.count);
        return primitives;
    }

    Terrain&     t;
    const Work&  m_work;
    unsigned int m_vertexCount;
    float        m_scaleTrans[4];
    unsigned int m_lightWidth = 0;
    bool         m_lightWidthSet = false;
};

} // anonymous namespace

bool terrainDrawLayers(Terrain& terrain)
{
    if (!perfcache::on(perfcache::TerrainLayers) || terrain.m_lowQuality || terrain.m_lowQualityB || terrain.m_drawDebugFlags)
        return false;
    static thread_local Work work;
    work.clear();
    if (terrain.m_culler->visiblePatches()->empty() || !collect(terrain, work))
        return false;
    Drawer drawer(terrain, work);
    const int kept = terrain.m_currentDetailLayer;      // first the layer whose values are still set, as in retail
    if (kept >= 0 && kept < kUnderWaterLayer)
        drawer.drawLayer(kept);
    for (int layer = 0; layer < kLayers; ++layer)
        if (layer != kept)
            drawer.drawLayer(layer);
    drawer.drawLowDetail();
    return true;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
