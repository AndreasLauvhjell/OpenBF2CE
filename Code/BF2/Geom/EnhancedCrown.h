// [CHOSEN, not recovered] Own feature, no part of the original game: a tree has depth. Leaves inside the crown and under it get less sun and less sky than leaves on the outside.
// Only with the zip "2026 realistic" and openbf2.gfx.enhanced.realLight. The shader side is OpenBF2_Crown.hlsli, with the same formula.
//
// The crown is taken as an ellipsoid with leaves spread evenly in it. Light that goes through d metres of it keeps exp(-density * d). The part of the sky was fitted to a computed
// ball of leaves (0.63 and 0.42, mean error 0.015 of 1) and is 20 % weaker here, because leaves also pass light on to each other. The ellipsoid and the density come from the triangles of the leaves when the mesh is loaded.
//
// Trees close by: the shader gets the ellipsoid ("OBF2CrownCentre", "OBF2CrownSize") and does the work for each corner.
// Trees far away: many trees share one vertex buffer, so the result goes into the shadow value of each corner when the buffer is filled (enhancedCrownPack).
#pragma once

#include "StaticMeshTemplate.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"
#include <algorithm>
#include <cmath>

namespace dice { namespace hfe { namespace geom {

/// True when the far trees of this level carry the shade of the crown in their shadow value. EnhancedRealLight.cpp.
bool enhancedCrownPacked();

/// The shade of the level at the foot of a tree (the shadow map of the overgrowth, 0..1), as our light needs it. The original game multiplies the colours of sun and sky with it, so a tree on a texel of 0 is black but
/// for the lamps beside it, and OBF2_TreePlace cannot find the open light again from colours that are 0 (a palm on Clean Sweep, 2026-12-28). A tree sees at least the part of the sky that the darkest ground
/// under a building sees: the 0.132 of OBF2_RealGround in OpenBF2_RealLight.hlsli. The part of the sun is the square of this, below 2 %. Other zips and the original shaders keep the value of the level.
inline float enhancedTreeShade(float shadow) { return enhancedCrownPacked() ? (std::max)(shadow, 0.132f) : shadow; }

struct EnhancedCrownLight { float sun = 1.0f, sky = 1.0f; };

/// centre = xyz, w = density for each metre. size = 1 / half size for x, y, z, w = density * mean half size, 0 = no crown. toSun has the length 1. Everything in the space of the mesh.
inline EnhancedCrownLight enhancedCrownLight(const float (&centre)[4], const float (&size)[4], const Vec3& point, const Vec3& toSun)
{
    EnhancedCrownLight out;
    if (!(size[3] > 0.0f))
        return out;
    const float q[3] = { (point.x - centre[0]) * size[0], (point.y - centre[1]) * size[1], (point.z - centre[2]) * size[2] };
    const float d[3] = { toSun.x * size[0], toSun.y * size[1], toSun.z * size[2] };
    const float perMetre = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float b = (q[0] * d[0] + q[1] * d[1] + q[2] * d[2]) / perMetre, r2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
    const float s = std::sqrt((std::max)(b * b + 1.0f - r2, 0.0f));
    out.sun = std::exp(-centre[3] * ((std::max)(s - b, 0.0f) - (std::max)(-s - b, 0.0f)) / perMetre);
    const float far2 = (std::max)(r2, 1.0f);
    out.sky = std::exp(-size[3] * (0.50f * (1.0f - (std::min)(r2, 1.0f)) + 0.34f * (1.0f - q[1] / std::sqrt(far2))) / far2);
    return out;
}

/// Finds the crown of a tree and gives it to all its materials. Call it when the triangles of the vegetation are copied (finalizeMaterials). No tree, no leaves: nothing is written.
inline void enhancedCrownFill(StaticMeshTemplate& tree)
{
    if (!tree.m_isVegetation || tree.m_materials.empty() || tree.m_materials[0].empty())
        return;
    double area = 0.0, sum[3] = { 0.0, 0.0, 0.0 }, squares[3] = { 0.0, 0.0, 0.0 };
    const bool strip = tree.m_primitiveType == 5;
    if (!strip && tree.m_primitiveType != 4)
        return;
    for (unsigned int i = 0; i < staticMeshFirstLodMaterialCount(&tree); ++i)
    {
        const StaticMeshMaterial& leaf = *staticMeshFirstLodMaterial(&tree, i);
        if (!leaf.m_vegetationNonTiled || !leaf.m_vegetationVertices || !leaf.m_vegetationIndices)
            continue;
        const float* const corners = static_cast<const float*>(leaf.m_vegetationVertices);      // 8 numbers for each corner, the place first
        for (unsigned int k = 0; k + 2 < leaf.m_vegetationIndexCount; k += strip ? 1 : 3)
        {
            const unsigned short* const index = leaf.m_vegetationIndices + k;
            if ((std::max)(index[0], (std::max)(index[1], index[2])) >= leaf.m_vegetationVertexCount)
                continue;
            const float *const p0 = corners + 8 * index[0], *const p1 = corners + 8 * index[1], *const p2 = corners + 8 * index[2];
            const float u[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] }, v[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
            const float n[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
            const double a = 0.5 * std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            area += a;
            for (int axis = 0; axis < 3; ++axis)
            {
                sum[axis] += a * (p0[axis] + p1[axis] + p2[axis]) / 3.0;
                squares[axis] += a * (p0[axis] * p0[axis] + p1[axis] * p1[axis] + p2[axis] * p2[axis]) / 3.0;
            }
        }
    }
    if (!(area > 0.01) || !std::isfinite(area + squares[0] + squares[1] + squares[2]))
        return;
    float centre[4], size[4];
    double volume = 4.18879;
    for (int axis = 0; axis < 3; ++axis)
    {
        const double middle = sum[axis] / area, half = (std::max)(2.0 * std::sqrt((std::max)(squares[axis] / area - middle * middle, 0.0)), 0.15);      // evenly filled 2.24, a shell 1.73
        centre[axis] = static_cast<float>(middle);
        size[axis] = static_cast<float>(1.0 / half);
        volume *= half;
    }
    const double mean = std::cbrt(volume / 4.18879);
    // 0.36 = part of a leaf texture that is leaf (0.45 [INFERRED from pictures]), less the light that goes through the leaves; six traced trees fit best with it. 0.5 = mean shade of a leaf that is turned in any direction.
    size[3] = static_cast<float>((std::min)((std::max)(0.5 * 0.36 * area / volume * mean, 0.20), 0.88));
    centre[3] = static_cast<float>(size[3] / mean);
    for (StaticMeshLodMaterialLists::iterator lod = tree.m_materials[0].begin(); lod != tree.m_materials[0].end(); ++lod)
        for (StaticMeshMaterialList::iterator material = lod->begin(); material != lod->end(); ++material)
        {
            RaMaterialParameters& p = *reinterpret_cast<RaMaterialParameters*>(material->m_parameters);
            std::copy(centre, centre + 4, p.crownCentre.value);
            std::copy(size, size + 4, p.crownSize.value);
        }
}

/// The crown of one tree in the vertex buffer of the far trees.
struct EnhancedCrownPacker
{
    /// tree = the mesh, world = its place (turned and scaled the same in all directions), toSun = zero length when there is no sun yet.
    EnhancedCrownPacker(const StaticMeshTemplate& tree, const Mat4& world, const Vec3& toSun)
    {
        if (!enhancedCrownPacked() || !staticMeshFirstLodMaterialCount(&tree))
            return;
        m_on = true;
        const RaMaterialParameters& p = *reinterpret_cast<const RaMaterialParameters*>(staticMeshFirstLodMaterial(&tree, 0)->m_parameters);
        std::copy(p.crownCentre.value, p.crownCentre.value + 4, m_centre);
        std::copy(p.crownSize.value, p.crownSize.value + 4, m_size);
        m_toSun.x = world.m[0] * toSun.x + world.m[1] * toSun.y + world.m[2] * toSun.z;
        m_toSun.y = world.m[4] * toSun.x + world.m[5] * toSun.y + world.m[6] * toSun.z;
        m_toSun.z = world.m[8] * toSun.x + world.m[9] * toSun.y + world.m[10] * toSun.z;
        const float length = std::sqrt(m_toSun.x * m_toSun.x + m_toSun.y * m_toSun.y + m_toSun.z * m_toSun.z);
        if (!(length > 1e-6f)) { m_size[3] = 0.0f; return; }
        m_toSun.x /= length; m_toSun.y /= length; m_toSun.z /= length;
    }

    /// `word` = the value of the original game, `shadow` = the same as 0..1. The new value holds the shadow in 6 bits, the sun in 5 and the sky in 4. A shader that knows nothing of it
    /// reads the shadow with an error below 0.02.
    short pack(short word, float shadow, const float* place) const
    {
        if (!m_on)
            return word;
        Vec3 point;
        point.x = place[0]; point.y = place[1]; point.z = place[2];
        const EnhancedCrownLight light = enhancedCrownLight(m_centre, m_size, point, m_toSun);
        return static_cast<short>(steps(enhancedTreeShade(shadow), 63) << 9 | steps(light.sun, 31) << 4 | steps(light.sky, 15));
    }

private:
    static int steps(float value, int highest) { return static_cast<int>((std::min)((std::max)(value, 0.0f), 1.0f) * static_cast<float>(highest) + 0.5f); }
    bool m_on = false;
    float m_centre[4] = {}, m_size[4] = {};
    Vec3 m_toSun = {};
};

} } }
