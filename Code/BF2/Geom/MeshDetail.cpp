#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../Platform/NumericPolicyCheck.h"
#endif

// [CHOSEN, not recovered] openbf2.gfx.autoLod: see MeshDetail.h. The joining of points itself is in MeshSimplify.cpp.

#ifdef BF2_IMAGE_RENDDX9

#include "MeshDetail.h"
#include "MeshSimplify.h"
#include "MeshTemplate.h"
#include "../Core/Mt/JobPool.h"             // physicalCores
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/Ra/RaShader.h"         // RenderQueueEntry
#include "../RendMisc/IRenderView.h"
#include "../../RendDX9Abi/BfMemory.h"
#include "../../RendDX9Abi/ThunkAbi.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <thread>

#include <windows.h>
#include <d3d9.h>

namespace dice {
namespace hfe {
namespace dx9rend { IDirect3DVertexDeclaration9* vertexDeclarationD3D(void* wrapper); }

namespace geom {

struct MeshDetail
{
    struct Level { unsigned int indexStart, primitiveCount; float error; };
    struct Material { unsigned int indexStart, primitiveCount, firstLevel, levelCount; };
    std::vector<Material> materials;        // by indexStart
    std::vector<Level> levels;              // of one material: finer first
    float radius;                           // from the origin of a part to its farthest heavy vertex

    const Material* find(unsigned int indexStart) const
    {
        std::size_t low = 0, high = materials.size();
        while (low < high)
        {
            const std::size_t middle = (low + high) / 2u;
            if (materials[middle].indexStart < indexStart)
                low = middle + 1u;
            else
                high = middle;
        }
        return low < materials.size() && materials[low].indexStart == indexStart ? &materials[low] : 0;
    }
};

namespace meshdetail {

std::atomic<float>& allowedPixels() { static std::atomic<float> value(0.0f); return value; }
std::atomic<int>& minTriangles() { static std::atomic<int> value(2000); return value; }

namespace {

const unsigned int LastTriangles = 200u;    // a list this short is cheap enough
const float NearestMetres = 0.3f;           // the camera inside the object: nothing nearer than this is judged

// The parts of the vertex, from the declaration of the file. False = something this code does not know.
bool readLayout(void* declaration, simplify::VertexLayout& layout)
{
    D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH + 1];
    UINT count = MAXD3DDECLLENGTH + 1;
    IDirect3DVertexDeclaration9* const d3d = declaration ? dx9rend::vertexDeclarationD3D(declaration) : 0;
    if (!d3d || FAILED(d3d->GetDeclaration(elements, &count)))
        return false;
    bool position = false;
    for (UINT i = 0; i < count && elements[i].Stream != 0xFF; ++i)
    {
        const D3DVERTEXELEMENT9& e = elements[i];
        if (e.Stream != 0)
            return false;
        switch (e.Usage)
        {
        case D3DDECLUSAGE_POSITION:
            if (e.Type != D3DDECLTYPE_FLOAT3 || position)
                return false;                                       // two positions: a mesh that changes its shape
            layout.position = e.Offset;
            position = true;
            break;
        case D3DDECLUSAGE_NORMAL:
            if (e.Type == D3DDECLTYPE_FLOAT3)
                layout.normal = e.Offset;
            break;
        case D3DDECLUSAGE_BLENDINDICES:
            if (e.Type != D3DDECLTYPE_D3DCOLOR && e.Type != D3DDECLTYPE_UBYTE4)
                return false;
            layout.bones = e.Offset;
            break;
        case D3DDECLUSAGE_BLENDWEIGHT:
            if (e.Type > D3DDECLTYPE_FLOAT4)
                return false;
            layout.weights = e.Offset;
            layout.weightCount = static_cast<int>(e.Type) + 1;
            break;
        case D3DDECLUSAGE_TEXCOORD:
            if (e.Type == D3DDECLTYPE_FLOAT2 && layout.uvCount < simplify::MaxUvSets)
                layout.uv[layout.uvCount++] = e.Offset;
            break;
        default:
            break;
        }
    }
    return position;
}

struct Place
{
    float x, y, z;
    bool operator<(const Place& o) const { return x != o.x ? x < o.x : y != o.y ? y < o.y : z < o.z; }
};

Place placeOf(const MeshTemplate& mesh, int offset, unsigned int vertex)
{
    Place p;
    std::memcpy(&p, static_cast<const char*>(mesh.m_vertexData) + static_cast<std::size_t>(vertex) * mesh.m_vertexStride + offset, 12);
    return p;
}

struct Job
{
    Range range;
    std::vector<unsigned char> locked;
    std::vector<simplify::Level> levels;
};

// The places that two or more materials of one level of detail use stay as they are: each material has its own list, and a
// border that moved in one of them only would let the sky shine through.
void lockCommonBorders(const MeshTemplate& mesh, int position, const std::vector<Range>& ranges, std::vector<Job>& jobs)
{
    std::map<Place, unsigned int> owner;    // place -> material number + 1, 0 = more than one
    unsigned int lod = 0xFFFFFFFFu;
    for (std::size_t first = 0; first < ranges.size(); )
    {
        lod = ranges[first].lod;
        std::size_t last = first;
        bool heavy = false;
        for (; last < ranges.size() && ranges[last].lod == lod; ++last)
            for (std::size_t j = 0; j < jobs.size(); ++j)
                heavy = heavy || jobs[j].range.indexStart == ranges[last].indexStart;
        if (heavy && last - first > 1u)
        {
            owner.clear();
            for (std::size_t r = first; r < last; ++r)
                for (unsigned int v = 0; v < ranges[r].vertexCount; ++v)
                {
                    unsigned int& who = owner.insert(std::make_pair(placeOf(mesh, position, ranges[r].vertexStart + v),
                                                                    static_cast<unsigned int>(r) + 1u)).first->second;
                    if (who != r + 1u)
                        who = 0u;
                }
            for (std::size_t j = 0; j < jobs.size(); ++j)
            {
                Job& job = jobs[j];
                if (job.range.lod != lod)
                    continue;
                job.locked.assign(job.range.vertexCount, 0u);
                for (unsigned int v = 0; v < job.range.vertexCount; ++v)
                    job.locked[v] = owner[placeOf(mesh, position, job.range.vertexStart + v)] == 0u ? 1u : 0u;
            }
        }
        first = last;
    }
}

} // namespace

void build(MeshTemplate& mesh, const std::vector<Range>& ranges)
{
    if (!(allowedPixels().load(std::memory_order_relaxed) > 0.0f) || mesh.m_detail || mesh.m_primitiveType != D3DPT_TRIANGLELIST
        || !mesh.m_vertexData || !mesh.m_indexData)
        return;
    const unsigned int heavy = static_cast<unsigned int>((std::max)(minTriangles().load(std::memory_order_relaxed), 2 * static_cast<int>(LastTriangles)));
    std::vector<Job> jobs;
    for (std::size_t i = 0; i < ranges.size(); ++i)
    {
        const Range& r = ranges[i];
        if (r.vertexStart > mesh.m_vertexCount || r.vertexCount > mesh.m_vertexCount - r.vertexStart)
            return;                                                 // a damaged file
        if (r.keep || r.primitiveCount < heavy || r.vertexCount > 65536u || r.indexStart > mesh.m_indexCount
            || r.primitiveCount > (mesh.m_indexCount - r.indexStart) / 3u)
            continue;
        jobs.push_back(Job());
        jobs.back().range = r;
    }
    if (jobs.empty())
        return;
    simplify::VertexLayout layout;
    if (!readLayout(mesh.m_vertexDeclaration, layout))
        return;

    const std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
    lockCommonBorders(mesh, layout.position, ranges, jobs);
    float radius = 0.0f;
    for (std::size_t j = 0; j < jobs.size(); ++j)
        for (unsigned int v = 0; v < jobs[j].range.vertexCount; ++v)
        {
            const Place p = placeOf(mesh, layout.position, jobs[j].range.vertexStart + v);
            radius = (std::max)(radius, p.x * p.x + p.y * p.y + p.z * p.z);
        }
    radius = std::sqrt(radius);

    // One material after the other on up to four threads; this thread is one of them.
    std::atomic<unsigned int> next(0u);
    const auto work = [&]()
    {
        for (unsigned int at; (at = next.fetch_add(1u)) < jobs.size(); )
        {
            Job& job = jobs[at];
            simplify::Input input;
            input.vertices = static_cast<const char*>(mesh.m_vertexData) + static_cast<std::size_t>(job.range.vertexStart) * mesh.m_vertexStride;
            input.vertexCount = job.range.vertexCount;
            input.stride = mesh.m_vertexStride;
            input.layout = layout;
            input.indices = mesh.m_indexData + job.range.indexStart;
            input.indexCount = 3u * job.range.primitiveCount;
            input.locked = job.locked.empty() ? 0 : &job.locked[0];
            simplify::makeLevels(input, LastTriangles, 0.1f * radius, job.levels);
        }
    };
    const unsigned int helpers = static_cast<unsigned int>((std::min)((std::min)(static_cast<int>(jobs.size()), 4),
        (std::max)(::dice::hfe::mt::JobPool::physicalCores() - 1, 1))) - 1u;
    std::vector<std::thread> threads;
    for (unsigned int i = 0; i < helpers; ++i)
        threads.push_back(std::thread(work));
    work();
    for (std::size_t i = 0; i < threads.size(); ++i)
        threads[i].join();

    MeshDetail* const detail = new MeshDetail;
    detail->radius = radius;
    unsigned int more = 0, triangles = 0;
    for (std::size_t j = 0; j < jobs.size(); ++j)
    {
        const Job& job = jobs[j];
        triangles += job.range.primitiveCount;
        if (job.levels.empty())
            continue;
        const MeshDetail::Material material = { job.range.indexStart, job.range.primitiveCount, static_cast<unsigned int>(detail->levels.size()),
                                                static_cast<unsigned int>(job.levels.size()) };
        detail->materials.push_back(material);
        for (std::size_t l = 0; l < job.levels.size(); ++l)
        {
            const unsigned int count = static_cast<unsigned int>(job.levels[l].indices.size());
            const MeshDetail::Level level = { mesh.m_indexCount + more, count / 3u, job.levels[l].error };
            detail->levels.push_back(level);
            more += count;
        }
    }
    if (detail->materials.empty())
    {
        delete detail;
        return;
    }
    std::sort(detail->materials.begin(), detail->materials.end(),
              [](const MeshDetail::Material& a, const MeshDetail::Material& b) { return a.indexStart < b.indexStart; });

    unsigned short* const all = static_cast<unsigned short*>(::renddx9abi::engineAlloc(2u * (mesh.m_indexCount + more)));
    std::memcpy(all, mesh.m_indexData, 2u * mesh.m_indexCount);
    unsigned short* out = all + mesh.m_indexCount;
    for (std::size_t j = 0; j < jobs.size(); ++j)
        for (std::size_t l = 0; l < jobs[j].levels.size(); ++l)
        {
            const std::vector<unsigned short>& indices = jobs[j].levels[l].indices;
            std::memcpy(out, &indices[0], 2u * indices.size());
            out += indices.size();
        }
    ::renddx9abi::engineFree(mesh.m_indexData);
    mesh.m_indexData = all;
    mesh.m_indexCount += more;
    mesh.m_detail = detail;

    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
    std::fprintf(stderr, "[autoLod] %s: %u heavy material(s), %u triangles, %u coarser lists, %.0f ms\n", mesh.m_name.c_str(),
                 static_cast<unsigned int>(detail->materials.size()), triangles, static_cast<unsigned int>(detail->levels.size()), ms);
}

void destroy(MeshDetail* detail)
{
    delete detail;
}

void shiftIndices(const MeshDetail* detail, unsigned int indexStart, unsigned short* indices, unsigned short delta)
{
    const MeshDetail::Material* const material = detail && delta ? detail->find(indexStart) : 0;
    if (!material)
        return;
    for (unsigned int l = 0; l < material->levelCount; ++l)
    {
        const MeshDetail::Level& level = detail->levels[material->firstLevel + l];
        for (unsigned int k = 0; k < 3u * level.primitiveCount; ++k)
            indices[level.indexStart + k] = static_cast<unsigned short>(indices[level.indexStart + k] + delta);
    }
}

namespace {
thread_local const Scope* t_scope = 0;
thread_local float t_pictureError = 0.0f;      // PictureScope

// The coarsest list of a material whose error is not above `allowed` (object units).
bool choose(const MeshDetail& detail, float allowed, unsigned int& indexStart, unsigned int& primitiveCount)
{
    const MeshDetail::Material* const material = detail.find(indexStart);
    if (!material || material->primitiveCount != primitiveCount)
        return false;
    const MeshDetail::Level* const levels = &detail.levels[material->firstLevel];
    unsigned int use = 0;
    while (use < material->levelCount && levels[use].error <= allowed)
        ++use;
    if (!use)
        return false;
    indexStart = levels[use - 1u].indexStart;
    primitiveCount = levels[use - 1u].primitiveCount;
    return true;
}
} // namespace

Scope::Scope(const MeshDetail* detail, const Mat4* const* places, unsigned int count, bool ownView)
    : m_detail(0), m_allowed(0.0f), m_before(t_scope)
{
    t_scope = this;
    const float pixels = detail ? allowedPixels().load(std::memory_order_relaxed) : 0.0f;
    if (!(pixels > 0.0f) || !count)
        return;
    dx9rend::IRenderView* view = ownView ? dx9rend::rendererGetRenderView2() : 0;
    if (!view)
        view = dx9rend::rendererGetRenderView();
    if (!view || view->getProjectionMode() == 1u)
        return;
    const Mat4& camera = *view->getViewMatrixPtr();                 // where the camera stands
    const float height = view->getViewport()[3];
    const float zoom = std::fabs(view->getProjectionMatrixPtr()->m[5]);
    if (!(height > 0.0f) || !(zoom > 0.0f))
        return;
    float nearest = 3.4e38f;
    float scale = 1.0f;
    for (unsigned int i = 0; i < count; ++i)
    {
        if (!places[i])
            return;
        const float* const m = places[i]->m;
        const float x = m[12] - camera.m[12], y = m[13] - camera.m[13], z = m[14] - camera.m[14];
        nearest = (std::min)(nearest, x * x + y * y + z * z);
        scale = (std::max)(scale, m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    }
    scale = std::sqrt(scale);
    const float distance = (std::max)(std::sqrt(nearest) - detail->radius * scale, NearestMetres);
    m_allowed = (std::max)(pixels * distance * 2.0f / (height * zoom), t_pictureError) / scale;
    m_detail = detail;
}

Scope::~Scope()
{
    t_scope = m_before;
}

PictureScope::PictureScope(float allowed)
    : m_before(t_pictureError)
{
    t_pictureError = allowed;
}

PictureScope::~PictureScope()
{
    t_pictureError = m_before;
}

bool Scope::range(unsigned int& indexStart, unsigned int& primitiveCount) const
{
    return m_detail && choose(*m_detail, m_allowed, indexStart, primitiveCount);
}

bool rangeForError(const MeshDetail* detail, float allowed, unsigned int& indexStart, unsigned int& primitiveCount)
{
    return detail && allowedPixels().load(std::memory_order_relaxed) > 0.0f && choose(*detail, allowed, indexStart, primitiveCount);
}

void apply(dx9rend::RenderQueueEntry* entry)
{
    entry->detailPrimitives = 0;
    if (!t_scope || !t_scope->active() || !entry->material)
        return;
    // The getters of the material interface that RaShader::draw uses: +0x10 primitives, +0x20 index start.
    typedef int (__thiscall* IntSlotFn)(void*);
    void** const slots = *static_cast<void***>(entry->material);
    unsigned int primitives = static_cast<unsigned int>(reinterpret_cast<IntSlotFn>(slots[0x10 / 4])(entry->material));
    unsigned int start = static_cast<unsigned int>(reinterpret_cast<IntSlotFn>(slots[0x20 / 4])(entry->material));
    if (!t_scope->range(start, primitives))
        return;
    entry->detailStart = start;
    entry->detailPrimitives = primitives;
}

} // namespace meshdetail
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
